/* gcal-compact-month.c
 *
 * Copyright 2026 Pascal Garber <pascal@artandcode.studio>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 *
 * SPDX-License-Identifier: GPL-3.0-or-later
 */

#define G_LOG_DOMAIN "GcalCompactMonth"

#include "config.h"

#include "gcal-application.h"
#include "gcal-clock.h"
#include "gcal-compact-month.h"
#include "gcal-compact-month-day.h"
#include "gcal-context.h"
#include "gcal-date-time-utils.h"
#include "gcal-event.h"
#include "gcal-gizmo.h"
#include "gcal-timeline-subscriber.h"
#include "gcal-utils.h"
#include "gcal-view-private.h"

#include <adwaita.h>
#include <math.h>

/**
 * GcalCompactMonth:
 *
 * A month for narrow windows. Every day has a dot per calendar with events,
 * and the names of the events are up to the list next to it.
 *
 * A swipe leads to the next and the previous month. The month collapses to
 * the week of the selected day, then a swipe leads to the next and the
 * previous week.
 *
 * There are three pages: the one that shows, and its neighbors, which only
 * show during a swipe.
 */

#define N_PAGES 3
#define N_ROWS 6
#define MIN_ROW_HEIGHT 48

typedef struct
{
  /* The day this page was made for. It gives the month, and the week if collapsed */
  GDateTime          *date;
  /* The day in the first cell, often one of the month before */
  GDateTime          *first;

  gint                n_rows;
  gint                row;

  GtkWidget          *days[N_ROWS][N_WEEKDAYS];
} Page;

struct _GcalCompactMonth
{
  GtkWidget           parent_instance;

  GtkWidget          *header;
  GtkWidget          *weekdays[N_WEEKDAYS];
  GtkWidget          *grid;
  Page                pages[N_PAGES];

  GDateTime          *date;

  /* -1 is the previous page, 1 is the next one */
  gdouble             offset;
  AdwSwipeTracker    *tracker;
  AdwAnimation       *offset_animation;

  /* 0 is the month, 1 is the week */
  gdouble             collapse;
  gboolean            collapsed;
  AdwAnimation       *collapse_animation;

  GSignalGroup       *model_signal_group;
  guint               update_events_idle_id;
};

static void          gcal_view_interface_init                    (GcalViewInterface               *iface);

static void          gcal_timeline_subscriber_interface_init     (GcalTimelineSubscriberInterface *iface);

static void          adw_swipeable_interface_init                (AdwSwipeableInterface           *iface);

G_DEFINE_FINAL_TYPE_WITH_CODE (GcalCompactMonth, gcal_compact_month, GTK_TYPE_WIDGET,
                               G_IMPLEMENT_INTERFACE (GCAL_TYPE_VIEW, gcal_view_interface_init)
                               G_IMPLEMENT_INTERFACE (GCAL_TYPE_TIMELINE_SUBSCRIBER,
                                                      gcal_timeline_subscriber_interface_init)
                               G_IMPLEMENT_INTERFACE (ADW_TYPE_SWIPEABLE, adw_swipeable_interface_init))

enum
{
  PROP_0,
  PROP_COLLAPSED,
  N_PROPS,

  PROP_DATE,
  PROP_TIME_DIRECTION,
};

enum
{
  DAY_ACTIVATED,
  N_SIGNALS,
};

static GParamSpec *properties[N_PROPS] = { NULL, };
static guint signals[N_SIGNALS] = { 0, };


/*
 * Auxiliary methods
 */

static gint
get_julian (GDateTime *date)
{
  GDate day;

  g_date_clear (&day, 1);
  g_date_set_dmy (&day,
                  g_date_time_get_day_of_month (date),
                  g_date_time_get_month (date),
                  g_date_time_get_year (date));

  return g_date_get_julian (&day);
}

static gboolean
is_same_month (GDateTime *a,
               GDateTime *b)
{
  return g_date_time_get_year (a) == g_date_time_get_year (b) &&
         g_date_time_get_month (a) == g_date_time_get_month (b);
}

static GDateTime*
get_start_of_month (GDateTime *date)
{
  return g_date_time_new (g_date_time_get_timezone (date),
                          g_date_time_get_year (date),
                          g_date_time_get_month (date),
                          1, 0, 0, 0);
}

/* Where a swipe leads: the day to select in the next week or month */
static GDateTime*
get_neighbor_date (GcalCompactMonth *self,
                   gint              direction)
{
  g_autoptr (GDateTime) start_of_month = NULL;
  g_autoptr (GDateTime) now = NULL;
  GDateTime *date;

  if (self->collapsed)
    return g_date_time_add_weeks (self->date, direction);

  start_of_month = get_start_of_month (self->date);
  date = g_date_time_add_months (start_of_month, direction);

  /* In the current month, today is of more interest than the first */
  now = g_date_time_new_now_local ();
  if (is_same_month (date, now))
    {
      GDateTime *today = g_date_time_add_days (date, g_date_time_get_day_of_month (now) - 1);

      g_date_time_unref (date);
      date = today;
    }

  return date;
}

/* The date is on another page than the middle one while that slides in */
static GtkWidget*
get_selected_day (GcalCompactMonth *self)
{
  const gint order[N_PAGES] = { 1, 0, 2 };

  for (gint i = 0; i < N_PAGES; i++)
    {
      Page *page = &self->pages[order[i]];
      gint day = get_julian (self->date) - get_julian (page->first);

      if (day >= 0 && day < page->n_rows * N_WEEKDAYS)
        return page->days[day / N_WEEKDAYS][day % N_WEEKDAYS];
    }

  return NULL;
}

static void
update_marks (GcalCompactMonth *self)
{
  g_autoptr (GDateTime) now = g_date_time_new_now_local ();
  gint selected = get_julian (self->date);
  gint today = get_julian (now);
  gboolean had_focus;
  GtkWidget *selected_day;

  /*
   * The selected day is the only one that takes the focus, the arrow keys lead
   * to the others. Move the focus before the old day stops to take it.
   */
  had_focus = gtk_widget_get_focus_child (self->grid) != NULL;
  selected_day = get_selected_day (self);

  if (selected_day)
    {
      gtk_widget_set_focusable (selected_day, TRUE);

      if (had_focus)
        {
          gtk_widget_set_child_visible (selected_day, TRUE);
          gtk_widget_grab_focus (selected_day);
        }
    }

  for (gint i = 0; i < N_PAGES; i++)
    {
      Page *page = &self->pages[i];
      gint first = get_julian (page->first);

      for (gint day = 0; day < N_ROWS * N_WEEKDAYS; day++)
        {
          GcalCompactMonthDay *widget = GCAL_COMPACT_MONTH_DAY (page->days[day / N_WEEKDAYS][day % N_WEEKDAYS]);

          gcal_compact_month_day_set_today (widget, first + day == today);
          gcal_compact_month_day_set_selected (widget, first + day == selected);
          gtk_widget_set_focusable (GTK_WIDGET (widget), GTK_WIDGET (widget) == selected_day);
        }
    }
}

static void
update_events (GcalCompactMonth *self)
{
  g_autoptr (GListModel) events = NULL;
  guint n_events;

  for (gint i = 0; i < N_PAGES; i++)
    {
      for (gint day = 0; day < N_ROWS * N_WEEKDAYS; day++)
        gcal_compact_month_day_clear_events (GCAL_COMPACT_MONTH_DAY (self->pages[i].days[day / N_WEEKDAYS][day % N_WEEKDAYS]));
    }

  events = g_signal_group_dup_target (self->model_signal_group);
  n_events = events ? g_list_model_get_n_items (events) : 0;

  for (guint i = 0; i < n_events; i++)
    {
      g_autoptr (GcalEvent) event = g_list_model_get_item (events, i);
      g_autoptr (GDateTime) start = NULL;
      g_autoptr (GDateTime) end = NULL;
      gint start_day, end_day;

      if (gcal_event_get_all_day (event))
        {
          /* Days have no time zone, and the last one is before the end */
          start = g_date_time_ref (gcal_event_get_date_start (event));
          end = g_date_time_ref (gcal_event_get_date_end (event));
        }
      else
        {
          start = g_date_time_to_local (gcal_event_get_date_start (event));
          end = g_date_time_to_local (gcal_event_get_date_end (event));
        }

      start_day = get_julian (start);
      end_day = get_julian (end);

      /* An event that ends at midnight is not on the day that begins then */
      if (g_date_time_get_hour (end) == 0 && g_date_time_get_minute (end) == 0 && g_date_time_get_second (end) == 0)
        end_day--;

      for (gint j = 0; j < N_PAGES; j++)
        {
          Page *page = &self->pages[j];
          gint first = get_julian (page->first);
          gint from = MAX (start_day - first, 0);
          gint to = MIN (MAX (start_day, end_day) - first, N_ROWS * N_WEEKDAYS - 1);

          for (gint day = from; day <= to; day++)
            gcal_compact_month_day_add_event (GCAL_COMPACT_MONTH_DAY (page->days[day / N_WEEKDAYS][day % N_WEEKDAYS]),
                                              gcal_event_get_color (event));
        }
    }

  for (gint i = 0; i < N_PAGES; i++)
    {
      for (gint day = 0; day < N_ROWS * N_WEEKDAYS; day++)
        gcal_compact_month_day_update_events (GCAL_COMPACT_MONTH_DAY (self->pages[i].days[day / N_WEEKDAYS][day % N_WEEKDAYS]));
    }
}

static gboolean
update_events_in_idle_cb (gpointer data)
{
  GcalCompactMonth *self = GCAL_COMPACT_MONTH (data);

  self->update_events_idle_id = 0;
  update_events (self);

  return G_SOURCE_REMOVE;
}

static void
queue_update_events (GcalCompactMonth *self)
{
  if (self->update_events_idle_id == 0)
    self->update_events_idle_id = g_idle_add (update_events_in_idle_cb, self);
}

static void
set_page (GcalCompactMonth *self,
          gint              index,
          GDateTime        *date)
{
  g_autoptr (GDateTime) start_of_month = get_start_of_month (date);
  Page *page = &self->pages[index];
  gint n_days_before;

  gcal_set_date_time (&page->date, date);

  gcal_clear_date_time (&page->first);
  page->first = gcal_date_time_get_start_of_week (start_of_month);

  n_days_before = get_julian (start_of_month) - get_julian (page->first);
  page->n_rows = (n_days_before +
                  g_date_get_days_in_month (g_date_time_get_month (date), g_date_time_get_year (date)) +
                  N_WEEKDAYS - 1) / N_WEEKDAYS;
  page->row = (n_days_before + g_date_time_get_day_of_month (date) - 1) / N_WEEKDAYS;

  for (gint day = 0; day < N_ROWS * N_WEEKDAYS; day++)
    {
      g_autoptr (GDateTime) day_date = g_date_time_add_days (page->first, day);

      gcal_compact_month_day_set_date (GCAL_COMPACT_MONTH_DAY (page->days[day / N_WEEKDAYS][day % N_WEEKDAYS]),
                                       day_date,
                                       !is_same_month (day_date, date));
    }
}

static void
set_offset (GcalCompactMonth *self,
            gdouble           offset)
{
  self->offset = offset;

  gtk_widget_queue_resize (self->grid);
}

/* Brings the page of the selected day to the middle */
static void
update_pages (GcalCompactMonth *self)
{
  g_autoptr (GDateTime) previous = get_neighbor_date (self, -1);
  g_autoptr (GDateTime) next = get_neighbor_date (self, 1);

  set_page (self, 0, previous);
  set_page (self, 1, self->date);
  set_page (self, 2, next);

  update_marks (self);
  update_events (self);
  set_offset (self, 0);
}

static void
change_date (GcalCompactMonth *self,
             GDateTime        *date)
{
  gcal_set_date_time (&self->date, date);
  update_marks (self);

  gcal_timeline_subscriber_range_changed (GCAL_TIMELINE_SUBSCRIBER (self));
  g_object_notify (G_OBJECT (self), "active-date");
}

/* Moves to the page before or after this one, or back to this one */
static void
slide (GcalCompactMonth *self,
       gint              direction,
       gdouble           velocity)
{
  AdwSpringAnimation *animation = ADW_SPRING_ANIMATION (self->offset_animation);

  adw_spring_animation_set_value_from (animation, self->offset);
  adw_spring_animation_set_value_to (animation, direction);
  adw_spring_animation_set_initial_velocity (animation, velocity);
  adw_animation_play (self->offset_animation);
}

static gdouble
get_n_rows (GcalCompactMonth *self)
{
  gint neighbor = self->offset < 0 ? 0 : 2;
  gdouble n_rows;

  n_rows = adw_lerp (self->pages[1].n_rows, self->pages[neighbor].n_rows, MIN (fabs (self->offset), 1.0));

  return adw_lerp (n_rows, 1, self->collapse);
}

static gint
get_row_height (GcalCompactMonth *self)
{
  gint natural;

  gtk_widget_measure (self->pages[1].days[0][0], GTK_ORIENTATION_VERTICAL, -1, NULL, &natural, NULL, NULL);

  return MAX (natural, MIN_ROW_HEIGHT);
}


/*
 * Callbacks
 */

static void
on_offset_animation_done_cb (AdwAnimation     *animation,
                             GcalCompactMonth *self)
{
  if (adw_spring_animation_get_value_to (ADW_SPRING_ANIMATION (animation)) != 0)
    update_pages (self);
  else
    set_offset (self, 0);
}

static void
set_offset_cb (gdouble           value,
               GcalCompactMonth *self)
{
  set_offset (self, value);
}

static void
set_collapse_cb (gdouble           value,
                 GcalCompactMonth *self)
{
  self->collapse = CLAMP (value, 0.0, 1.0);

  gtk_widget_queue_resize (self->grid);
}

static void
on_begin_swipe_cb (GcalCompactMonth *self)
{
  if (adw_animation_get_state (self->offset_animation) == ADW_ANIMATION_PLAYING)
    adw_animation_skip (self->offset_animation);
}

static void
on_update_swipe_cb (GcalCompactMonth *self,
                    gdouble           progress)
{
  set_offset (self, progress);
}

static void
on_end_swipe_cb (GcalCompactMonth *self,
                 gdouble           velocity,
                 gdouble           to)
{
  gint direction = lround (to);

  if (direction != 0)
    {
      g_autoptr (GDateTime) date = g_date_time_ref (self->pages[direction + 1].date);

      change_date (self, date);
    }

  slide (self, direction, velocity);
}

static void
on_day_clicked_cb (GcalCompactMonthDay *day,
                   GcalCompactMonth    *self)
{
  gcal_view_set_date (GCAL_VIEW (self), gcal_compact_month_day_get_date (day));
  g_signal_emit (self, signals[DAY_ACTIVATED], 0);
}

static void
on_day_changed_cb (GcalCompactMonth *self)
{
  update_marks (self);
}

static gboolean
move_date_cb (GtkWidget *widget,
              GVariant  *args,
              gpointer   user_data)
{
  GcalCompactMonth *self = GCAL_COMPACT_MONTH (widget);
  g_autoptr (GDateTime) date = NULL;
  gboolean is_horizontal;
  gint n_days;

  g_variant_get (args, "(ib)", &n_days, &is_horizontal);

  if (is_horizontal && gtk_widget_get_direction (widget) == GTK_TEXT_DIR_RTL)
    n_days = -n_days;

  date = g_date_time_add_days (self->date, n_days);
  gcal_view_set_date (GCAL_VIEW (self), date);
  gtk_window_set_focus_visible (GTK_WINDOW (gtk_widget_get_root (widget)), TRUE);

  return GDK_EVENT_STOP;
}


/*
 * The grid
 */

static void
measure_grid (GcalGizmo      *grid,
              GtkOrientation  orientation,
              gint            for_size,
              gint           *minimum,
              gint           *natural,
              gint           *minimum_baseline,
              gint           *natural_baseline,
              gpointer        user_data)
{
  GcalCompactMonth *self = GCAL_COMPACT_MONTH (user_data);

  if (orientation == GTK_ORIENTATION_HORIZONTAL)
    {
      gint width = 0;

      for (gint column = 0; column < N_WEEKDAYS; column++)
        {
          gint day_width;

          gtk_widget_measure (self->pages[1].days[3][column], orientation, -1, &day_width, NULL, NULL, NULL);
          width = MAX (width, day_width);
        }

      *minimum = *natural = width * N_WEEKDAYS;
    }
  else
    {
      gint row_height = get_row_height (self);

      /* The week always fits, then as much of the month as there is room for */
      *minimum = row_height;
      *natural = MAX (lround (get_n_rows (self) * row_height), row_height);
    }
}

static void
allocate_grid (GcalGizmo *grid,
               gint       width,
               gint       height,
               gint       baseline,
               gpointer   user_data)
{
  GcalCompactMonth *self = GCAL_COMPACT_MONTH (user_data);
  gboolean is_rtl = gtk_widget_get_direction (GTK_WIDGET (grid)) == GTK_TEXT_DIR_RTL;
  gint row_height = get_row_height (self);

  for (gint i = 0; i < N_PAGES; i++)
    {
      Page *page = &self->pages[i];
      gdouble collapse = self->collapse;
      gint page_x = lround ((i - 1 - self->offset) * width);
      gint page_y;

      if (is_rtl)
        page_x = -page_x;

      /* Without room for the month, keep the week in view */
      if (height < lround (get_n_rows (self) * row_height) && page->n_rows > 1)
        collapse = MAX (collapse, 1.0 - (height - row_height) / (gdouble) ((page->n_rows - 1) * row_height));

      page_y = -lround (CLAMP (collapse, 0.0, 1.0) * page->row * row_height);

      for (gint row = 0; row < N_ROWS; row++)
        {
          gint y = page_y + row * row_height;
          gboolean visible = row < page->n_rows &&
                             page_x > -width && page_x < width &&
                             y > -row_height && y < height;

          for (gint column = 0; column < N_WEEKDAYS; column++)
            {
              GtkWidget *day = page->days[row][column];
              gint left = width * column / N_WEEKDAYS;
              gint right = width * (column + 1) / N_WEEKDAYS;

              gtk_widget_set_child_visible (day, visible);

              if (visible)
                gtk_widget_size_allocate (day,
                                          &(GtkAllocation) {
                                            page_x + (is_rtl ? width - right : left), y, right - left, row_height
                                          },
                                          -1);
            }
        }
    }
}


/*
 * GcalView interface
 */

static GDateTime*
gcal_compact_month_get_date (GcalView *view)
{
  return GCAL_COMPACT_MONTH (view)->date;
}

static void
gcal_compact_month_set_date (GcalView  *view,
                             GDateTime *date)
{
  GcalCompactMonth *self = GCAL_COMPACT_MONTH (view);
  gboolean same_page;
  gint direction;

  direction = gcal_date_time_compare_date (date, self->date);

  if (direction == 0)
    return;

  /* A page that is still on its way has arrived now */
  if (adw_animation_get_state (self->offset_animation) == ADW_ANIMATION_PLAYING)
    adw_animation_skip (self->offset_animation);

  if (self->collapsed)
    {
      g_autoptr (GDateTime) old_week = gcal_date_time_get_start_of_week (self->date);
      g_autoptr (GDateTime) new_week = gcal_date_time_get_start_of_week (date);

      same_page = gcal_date_time_compare_date (old_week, new_week) == 0;
    }
  else
    {
      same_page = is_same_month (self->date, date);
    }

  if (same_page || !gtk_widget_get_mapped (GTK_WIDGET (self)))
    {
      change_date (self, date);
      update_pages (self);
    }
  else
    {
      direction = direction > 0 ? 1 : -1;
      set_page (self, direction + 1, date);
      change_date (self, date);
      update_events (self);
      slide (self, direction, 0);
    }
}

static GList*
gcal_compact_month_get_children_by_uuid (GcalView              *view,
                                         GcalRecurrenceModType  mod,
                                         const gchar           *uuid)
{
  return NULL;
}

static void
gcal_compact_month_clear_marks (GcalView *view)
{
}

static GDateTime*
gcal_compact_month_get_next_date (GcalView *view)
{
  return get_neighbor_date (GCAL_COMPACT_MONTH (view), 1);
}

static GDateTime*
gcal_compact_month_get_previous_date (GcalView *view)
{
  return get_neighbor_date (GCAL_COMPACT_MONTH (view), -1);
}

static void
gcal_view_interface_init (GcalViewInterface *iface)
{
  iface->get_date = gcal_compact_month_get_date;
  iface->set_date = gcal_compact_month_set_date;
  iface->get_children_by_uuid = gcal_compact_month_get_children_by_uuid;
  iface->clear_marks = gcal_compact_month_clear_marks;
  iface->get_next_date = gcal_compact_month_get_next_date;
  iface->get_previous_date = gcal_compact_month_get_previous_date;
}


/*
 * GcalTimelineSubscriber interface
 */

static GcalRange*
gcal_compact_month_get_range (GcalTimelineSubscriber *subscriber)
{
  GcalCompactMonth *self = GCAL_COMPACT_MONTH (subscriber);
  g_autoptr (GDateTime) month = get_start_of_month (self->date);
  g_autoptr (GDateTime) start_month = g_date_time_add_months (month, -1);
  g_autoptr (GDateTime) end_month = g_date_time_add_months (month, 1);
  g_autoptr (GDateTime) end_first = gcal_date_time_get_start_of_week (end_month);

  /* The month, and the ones a swipe leads to */
  return gcal_range_new_take (gcal_date_time_get_start_of_week (start_month),
                              g_date_time_add_days (end_first, N_ROWS * N_WEEKDAYS),
                              GCAL_RANGE_DEFAULT);
}

static void
gcal_compact_month_set_model (GcalTimelineSubscriber *subscriber,
                              GListModel             *model)
{
  GcalCompactMonth *self = GCAL_COMPACT_MONTH (subscriber);

  g_signal_group_set_target (self->model_signal_group, model);
  queue_update_events (self);
}

static void
gcal_timeline_subscriber_interface_init (GcalTimelineSubscriberInterface *iface)
{
  iface->get_range = gcal_compact_month_get_range;
  iface->set_model = gcal_compact_month_set_model;
}


/*
 * AdwSwipeable interface
 */

static gdouble
gcal_compact_month_get_distance (AdwSwipeable *swipeable)
{
  return MAX (gtk_widget_get_width (GTK_WIDGET (swipeable)), 1);
}

static gdouble*
gcal_compact_month_get_snap_points (AdwSwipeable *swipeable,
                                    gint         *n_snap_points)
{
  gdouble *points = g_new (gdouble, N_PAGES);

  for (gint i = 0; i < N_PAGES; i++)
    points[i] = i - 1;

  *n_snap_points = N_PAGES;

  return points;
}

static gdouble
gcal_compact_month_get_progress (AdwSwipeable *swipeable)
{
  return GCAL_COMPACT_MONTH (swipeable)->offset;
}

static gdouble
gcal_compact_month_get_cancel_progress (AdwSwipeable *swipeable)
{
  return 0;
}

static void
adw_swipeable_interface_init (AdwSwipeableInterface *iface)
{
  iface->get_distance = gcal_compact_month_get_distance;
  iface->get_snap_points = gcal_compact_month_get_snap_points;
  iface->get_progress = gcal_compact_month_get_progress;
  iface->get_cancel_progress = gcal_compact_month_get_cancel_progress;
}


/*
 * GtkWidget overrides
 */

static void
gcal_compact_month_direction_changed (GtkWidget        *widget,
                                      GtkTextDirection  previous_direction)
{
  GcalCompactMonth *self = GCAL_COMPACT_MONTH (widget);

  adw_swipe_tracker_set_reversed (self->tracker, gtk_widget_get_direction (widget) == GTK_TEXT_DIR_RTL);

  GTK_WIDGET_CLASS (gcal_compact_month_parent_class)->direction_changed (widget, previous_direction);
}

static gboolean
gcal_compact_month_grab_focus (GtkWidget *widget)
{
  GtkWidget *day = get_selected_day (GCAL_COMPACT_MONTH (widget));

  return day && gtk_widget_grab_focus (day);
}


/*
 * GObject overrides
 */

static void
gcal_compact_month_dispose (GObject *object)
{
  GcalCompactMonth *self = GCAL_COMPACT_MONTH (object);

  g_clear_handle_id (&self->update_events_idle_id, g_source_remove);
  g_clear_object (&self->model_signal_group);
  g_clear_object (&self->tracker);

  if (self->offset_animation)
    adw_animation_reset (self->offset_animation);
  g_clear_object (&self->offset_animation);

  if (self->collapse_animation)
    adw_animation_reset (self->collapse_animation);
  g_clear_object (&self->collapse_animation);

  g_clear_pointer (&self->header, gtk_widget_unparent);

  if (self->grid)
    {
      for (gint i = 0; i < N_PAGES; i++)
        {
          for (gint day = 0; day < N_ROWS * N_WEEKDAYS; day++)
            g_clear_pointer (&self->pages[i].days[day / N_WEEKDAYS][day % N_WEEKDAYS], gtk_widget_unparent);
        }
    }
  g_clear_pointer (&self->grid, gtk_widget_unparent);

  G_OBJECT_CLASS (gcal_compact_month_parent_class)->dispose (object);
}

static void
gcal_compact_month_finalize (GObject *object)
{
  GcalCompactMonth *self = GCAL_COMPACT_MONTH (object);

  gcal_clear_date_time (&self->date);

  for (gint i = 0; i < N_PAGES; i++)
    {
      gcal_clear_date_time (&self->pages[i].date);
      gcal_clear_date_time (&self->pages[i].first);
    }

  G_OBJECT_CLASS (gcal_compact_month_parent_class)->finalize (object);
}

static void
gcal_compact_month_get_property (GObject    *object,
                                 guint       property_id,
                                 GValue     *value,
                                 GParamSpec *pspec)
{
  GcalCompactMonth *self = GCAL_COMPACT_MONTH (object);

  switch (property_id)
    {
    case PROP_COLLAPSED:
      g_value_set_boolean (value, self->collapsed);
      break;

    case PROP_DATE:
      g_value_set_boxed (value, self->date);
      break;

    case PROP_TIME_DIRECTION:
      g_value_set_enum (value, GTK_ORIENTATION_HORIZONTAL);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, property_id, pspec);
    }
}

static void
gcal_compact_month_set_property (GObject      *object,
                                 guint         property_id,
                                 const GValue *value,
                                 GParamSpec   *pspec)
{
  switch (property_id)
    {
    case PROP_COLLAPSED:
      gcal_compact_month_set_collapsed (GCAL_COMPACT_MONTH (object), g_value_get_boolean (value));
      break;

    case PROP_DATE:
      gcal_view_set_date (GCAL_VIEW (object), g_value_get_boxed (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, property_id, pspec);
    }
}

static void
gcal_compact_month_class_init (GcalCompactMonthClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);
  const struct {
    guint    keyval;
    guint    keypad_keyval;
    gint     n_days;
    gboolean is_horizontal;
  } keys[] = {
    { GDK_KEY_Left, GDK_KEY_KP_Left, -1, TRUE },
    { GDK_KEY_Right, GDK_KEY_KP_Right, 1, TRUE },
    { GDK_KEY_Up, GDK_KEY_KP_Up, -N_WEEKDAYS, FALSE },
    { GDK_KEY_Down, GDK_KEY_KP_Down, N_WEEKDAYS, FALSE },
  };

  object_class->dispose = gcal_compact_month_dispose;
  object_class->finalize = gcal_compact_month_finalize;
  object_class->get_property = gcal_compact_month_get_property;
  object_class->set_property = gcal_compact_month_set_property;

  widget_class->direction_changed = gcal_compact_month_direction_changed;
  widget_class->grab_focus = gcal_compact_month_grab_focus;

  /**
   * GcalCompactMonth:collapsed:
   *
   * Whether only the week of the selected day shows.
   */
  properties[PROP_COLLAPSED] = g_param_spec_boolean ("collapsed", NULL, NULL,
                                                     FALSE,
                                                     G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, properties);

  /**
   * GcalCompactMonth::day-activated:
   *
   * A day was chosen, and not only passed on the way to another month.
   */
  signals[DAY_ACTIVATED] = g_signal_new ("day-activated",
                                         GCAL_TYPE_COMPACT_MONTH,
                                         G_SIGNAL_RUN_LAST,
                                         0, NULL, NULL, NULL,
                                         G_TYPE_NONE,
                                         0);

  g_object_class_override_property (object_class, PROP_DATE, "active-date");
  g_object_class_override_property (object_class, PROP_TIME_DIRECTION, "time-direction");

  for (size_t i = 0; i < G_N_ELEMENTS (keys); i++)
    {
      gtk_widget_class_add_binding (widget_class, keys[i].keyval, 0, move_date_cb,
                                    "(ib)", keys[i].n_days, keys[i].is_horizontal);
      gtk_widget_class_add_binding (widget_class, keys[i].keypad_keyval, 0, move_date_cb,
                                    "(ib)", keys[i].n_days, keys[i].is_horizontal);
    }

  gtk_widget_class_set_css_name (widget_class, "compactmonth");
  gtk_widget_class_set_layout_manager_type (widget_class, GTK_TYPE_BOX_LAYOUT);
}

static AdwAnimation*
create_animation (GcalCompactMonth       *self,
                  AdwAnimationTargetFunc  set_value)
{
  AdwAnimation *animation;

  animation = adw_spring_animation_new (GTK_WIDGET (self), 0, 0,
                                        adw_spring_params_new (1, 0.5, 500),
                                        adw_callback_animation_target_new (set_value, self, NULL));
  adw_spring_animation_set_clamp (ADW_SPRING_ANIMATION (animation), TRUE);

  return animation;
}

static void
gcal_compact_month_init (GcalCompactMonth *self)
{
  GApplication *application = g_application_get_default ();
  gint first_weekday = get_first_weekday ();

  gtk_orientable_set_orientation (GTK_ORIENTABLE (gtk_widget_get_layout_manager (GTK_WIDGET (self))),
                                  GTK_ORIENTATION_VERTICAL);

  self->header = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 0);
  gtk_box_set_homogeneous (GTK_BOX (self->header), TRUE);
  gtk_widget_add_css_class (self->header, "header");
  gtk_widget_set_parent (self->header, GTK_WIDGET (self));

  for (gint i = 0; i < N_WEEKDAYS; i++)
    {
      self->weekdays[i] = gtk_label_new (gcal_get_weekday ((i + first_weekday) % N_WEEKDAYS));
      gtk_box_append (GTK_BOX (self->header), self->weekdays[i]);
    }

  self->grid = GTK_WIDGET (gcal_gizmo_new ());
  gcal_gizmo_set_measure_func (GCAL_GIZMO (self->grid), measure_grid, self);
  gcal_gizmo_set_size_allocate_func (GCAL_GIZMO (self->grid), allocate_grid, self);
  gtk_widget_set_overflow (self->grid, GTK_OVERFLOW_HIDDEN);
  gtk_widget_set_parent (self->grid, GTK_WIDGET (self));

  for (gint i = 0; i < N_PAGES; i++)
    {
      for (gint day = 0; day < N_ROWS * N_WEEKDAYS; day++)
        {
          GtkWidget *widget = gcal_compact_month_day_new ();

          g_signal_connect (widget, "clicked", G_CALLBACK (on_day_clicked_cb), self);
          gtk_widget_set_parent (widget, self->grid);
          self->pages[i].days[day / N_WEEKDAYS][day % N_WEEKDAYS] = widget;
        }
    }

  self->tracker = adw_swipe_tracker_new (ADW_SWIPEABLE (self));
  adw_swipe_tracker_set_allow_mouse_drag (self->tracker, TRUE);
  adw_swipe_tracker_set_reversed (self->tracker, gtk_widget_get_direction (GTK_WIDGET (self)) == GTK_TEXT_DIR_RTL);
  g_signal_connect_swapped (self->tracker, "begin-swipe", G_CALLBACK (on_begin_swipe_cb), self);
  g_signal_connect_swapped (self->tracker, "update-swipe", G_CALLBACK (on_update_swipe_cb), self);
  g_signal_connect_swapped (self->tracker, "end-swipe", G_CALLBACK (on_end_swipe_cb), self);

  self->offset_animation = create_animation (self, (AdwAnimationTargetFunc) set_offset_cb);
  g_signal_connect (self->offset_animation, "done", G_CALLBACK (on_offset_animation_done_cb), self);

  self->collapse_animation = create_animation (self, (AdwAnimationTargetFunc) set_collapse_cb);

  self->model_signal_group = g_signal_group_new (G_TYPE_LIST_MODEL);
  g_signal_group_connect_swapped (self->model_signal_group, "items-changed", G_CALLBACK (queue_update_events), self);

  /* There is no application in the tests */
  if (GCAL_IS_APPLICATION (application))
    g_signal_connect_object (gcal_context_get_clock (gcal_application_get_context (GCAL_APPLICATION (application))),
                             "day-changed",
                             G_CALLBACK (on_day_changed_cb),
                             self,
                             G_CONNECT_SWAPPED);

  self->date = g_date_time_new_now_local ();
  update_pages (self);
}

GtkWidget*
gcal_compact_month_new (void)
{
  return g_object_new (GCAL_TYPE_COMPACT_MONTH, NULL);
}

gboolean
gcal_compact_month_get_collapsed (GcalCompactMonth *self)
{
  g_return_val_if_fail (GCAL_IS_COMPACT_MONTH (self), FALSE);

  return self->collapsed;
}

void
gcal_compact_month_set_collapsed (GcalCompactMonth *self,
                                  gboolean          collapsed)
{
  g_return_if_fail (GCAL_IS_COMPACT_MONTH (self));

  if (self->collapsed == !!collapsed)
    return;

  gcal_compact_month_begin_collapse (self);
  gcal_compact_month_end_collapse (self, collapsed, 0);
}

/**
 * gcal_compact_month_get_collapse_distance:
 * @self: a #GcalCompactMonth
 *
 * Returns: how far a finger has to go to collapse the month, in pixels
 */
gdouble
gcal_compact_month_get_collapse_distance (GcalCompactMonth *self)
{
  g_return_val_if_fail (GCAL_IS_COMPACT_MONTH (self), 1);

  return MAX ((self->pages[1].n_rows - 1) * get_row_height (self), 1);
}

/**
 * gcal_compact_month_begin_collapse:
 * @self: a #GcalCompactMonth
 *
 * Takes hold of the month, for a finger that collapses or expands it.
 *
 * Returns: how much of the month is collapsed, from 0 to 1
 */
gdouble
gcal_compact_month_begin_collapse (GcalCompactMonth *self)
{
  g_return_val_if_fail (GCAL_IS_COMPACT_MONTH (self), 0);

  if (adw_animation_get_state (self->offset_animation) == ADW_ANIMATION_PLAYING)
    adw_animation_skip (self->offset_animation);
  adw_animation_pause (self->collapse_animation);

  return self->collapse;
}

void
gcal_compact_month_update_collapse (GcalCompactMonth *self,
                                    gdouble           progress)
{
  g_return_if_fail (GCAL_IS_COMPACT_MONTH (self));

  set_collapse_cb (progress, self);
}

/**
 * gcal_compact_month_end_collapse:
 * @self: a #GcalCompactMonth
 * @collapsed: whether to go on to the week or to the month
 * @velocity: the speed of the finger, in months per second
 *
 * Lets go of the month.
 */
void
gcal_compact_month_end_collapse (GcalCompactMonth *self,
                                 gboolean          collapsed,
                                 gdouble           velocity)
{
  AdwSpringAnimation *animation;

  g_return_if_fail (GCAL_IS_COMPACT_MONTH (self));

  if (self->collapsed != !!collapsed)
    {
      self->collapsed = !!collapsed;
      /* A swipe leads to the next week now, or to the next month again */
      update_pages (self);
      g_object_notify_by_pspec (G_OBJECT (self), properties[PROP_COLLAPSED]);
    }

  animation = ADW_SPRING_ANIMATION (self->collapse_animation);
  adw_spring_animation_set_value_from (animation, self->collapse);
  adw_spring_animation_set_value_to (animation, self->collapsed ? 1 : 0);
  adw_spring_animation_set_initial_velocity (animation, velocity);
  adw_animation_play (self->collapse_animation);
}

/**
 * gcal_compact_month_find_event:
 * @self: a #GcalCompactMonth
 * @uuid: the unique id of an event
 *
 * Looks for an event in the month that shows and the ones next to it.
 *
 * Returns: (transfer full)(nullable): the event
 */
GcalEvent*
gcal_compact_month_find_event (GcalCompactMonth *self,
                               const gchar      *uuid)
{
  g_autoptr (GListModel) events = NULL;
  guint n_events;

  g_return_val_if_fail (GCAL_IS_COMPACT_MONTH (self), NULL);

  events = g_signal_group_dup_target (self->model_signal_group);
  n_events = events ? g_list_model_get_n_items (events) : 0;

  for (guint i = 0; i < n_events; i++)
    {
      g_autoptr (GcalEvent) event = g_list_model_get_item (events, i);

      if (g_str_equal (gcal_event_get_uid (event), uuid))
        return g_steal_pointer (&event);
    }

  return NULL;
}
