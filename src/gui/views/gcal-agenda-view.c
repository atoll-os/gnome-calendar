/* gcal-agenda-view.c
 *
 * Copyright (C) 2022 Purism SPC
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation; either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

#define G_LOG_DOMAIN "GcalAgendaView"

#include "gcal-agenda-view.h"
#include "gcal-agenda-view-day.h"
#include "gcal-agenda-view-day-row.h"
#include "gcal-compact-month.h"
#include "gcal-debug.h"
#include "gcal-enums.h"
#include "gcal-event-widget.h"
#include "gcal-timeline-subscriber.h"
#include "gcal-utils.h"
#include "gcal-view-private.h"

#include <glib/gi18n.h>
#include <math.h>

/* The selected day and the ones after it, which show if they have events */
#define N_DAYS 14

#define DRAG_THRESHOLD 8
/* Pixels per second */
#define FLING_VELOCITY 300

struct _GcalAgendaView
{
  GtkBox              parent;

  GtkWidget          *collapse_button;
  GtkImage           *collapse_icon;
  GtkWidget          *list_view;
  GcalCompactMonth   *month;
  GtkWidget          *scrolled_window;
  GtkLabel           *week_label;

  /* property */
  GDateTime          *date;
  GListStore         *days_model;
  GtkFilterListModel *filtered_days;

  struct {
    gboolean          active;
    gdouble           collapse;
    gdouble           start_y;
    gdouble           y;
    guint32           time;
    gdouble           velocity;
  } drag;
};

static void          gcal_view_interface_init                    (GcalViewInterface  *iface);

static void          gcal_timeline_subscriber_interface_init     (GcalTimelineSubscriberInterface *iface);

enum
{
  PROP_0,
  PROP_DATE,
  PROP_TIME_DIRECTION,
  N_PROPS,
};


G_DEFINE_TYPE_WITH_CODE (GcalAgendaView, gcal_agenda_view, GTK_TYPE_BOX,
                         G_IMPLEMENT_INTERFACE (GCAL_TYPE_VIEW, gcal_view_interface_init)
                         G_IMPLEMENT_INTERFACE (GCAL_TYPE_TIMELINE_SUBSCRIBER,
                                                gcal_timeline_subscriber_interface_init));

/*
 * Auxiliary methods
 */

static GcalEvent*
get_row_event (GtkListBoxRow *row)
{
  return gcal_event_widget_get_event (GCAL_EVENT_WIDGET (gtk_list_box_row_get_child (row)));
}

static void
update_collapse_button (GcalAgendaView *self)
{
  gboolean collapsed = gcal_compact_month_get_collapsed (self->month);
  g_autofree gchar *week = NULL;

  /* Translators: %d is the number of a week, from 1 to 53 */
  week = g_strdup_printf (_("Week %d"), g_date_time_get_week_of_year (self->date));
  gtk_label_set_label (self->week_label, week);

  gtk_image_set_from_icon_name (self->collapse_icon, collapsed ? "pan-down-symbolic" : "pan-up-symbolic");
  gtk_widget_set_tooltip_text (self->collapse_button, collapsed ? _("Show Whole Month") : _("Show Only This Week"));
  gtk_accessible_update_state (GTK_ACCESSIBLE (self->collapse_button),
                               GTK_ACCESSIBLE_STATE_EXPANDED, !collapsed,
                               -1);
}

/*
 * A finger moves the month in two cases: it goes up, which collapses the month
 * before the list scrolls, or it goes down on the week. On the list it scrolls
 * back to the top first.
 */
static gboolean
should_drag_month (GcalAgendaView *self,
                   gdouble         start_y,
                   gdouble         offset_y)
{
  GtkAdjustment *vadjustment;
  graphene_rect_t list;

  if (offset_y < 0)
    return !gcal_compact_month_get_collapsed (self->month);

  if (!gcal_compact_month_get_collapsed (self->month))
    return FALSE;

  if (!gtk_widget_compute_bounds (self->scrolled_window, GTK_WIDGET (self), &list) || start_y < list.origin.y)
    return TRUE;

  vadjustment = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (self->scrolled_window));

  return gtk_adjustment_get_value (vadjustment) <= gtk_adjustment_get_lower (vadjustment);
}


/*
 * Callbacks
 */

static void
on_month_date_changed_cb (GcalCompactMonth *month,
                          GParamSpec       *pspec,
                          GcalAgendaView   *self)
{
  GDateTime *date = gcal_view_get_date (GCAL_VIEW (month));

  if (self->date && gcal_date_time_compare_date (self->date, date) == 0)
    return;

  gcal_view_set_date (GCAL_VIEW (self), date);
  g_object_notify (G_OBJECT (self), "active-date");
}

static void
on_month_collapsed_changed_cb (GcalCompactMonth *month,
                               GParamSpec       *pspec,
                               GcalAgendaView   *self)
{
  update_collapse_button (self);
}

static void
on_collapse_button_clicked_cb (GtkButton      *button,
                               GcalAgendaView *self)
{
  gcal_compact_month_set_collapsed (self->month, !gcal_compact_month_get_collapsed (self->month));
}

static void
on_drag_begin_cb (GtkGestureDrag *gesture,
                  gdouble         start_x,
                  gdouble         start_y,
                  GcalAgendaView *self)
{
  memset (&self->drag, 0, sizeof (self->drag));
}

static void
on_drag_update_cb (GtkGestureDrag *gesture,
                   gdouble         offset_x,
                   gdouble         offset_y,
                   GcalAgendaView *self)
{
  guint32 time = gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (gesture));
  gdouble distance;

  if (!self->drag.active)
    {
      gdouble start_x, start_y;

      if (MAX (fabs (offset_x), fabs (offset_y)) < DRAG_THRESHOLD)
        return;

      gtk_gesture_drag_get_start_point (gesture, &start_x, &start_y);

      if (fabs (offset_x) >= fabs (offset_y) || !should_drag_month (self, start_y, offset_y))
        {
          gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_DENIED);
          return;
        }

      gtk_gesture_set_state (GTK_GESTURE (gesture), GTK_EVENT_SEQUENCE_CLAIMED);

      self->drag.active = TRUE;
      self->drag.collapse = gcal_compact_month_begin_collapse (self->month);
      self->drag.start_y = offset_y;
      self->drag.y = offset_y;
      self->drag.time = time;
    }

  /* A few milliseconds are too few to tell the speed */
  if (time - self->drag.time >= 10)
    {
      self->drag.velocity = (offset_y - self->drag.y) * 1000.0 / (time - self->drag.time);
      self->drag.y = offset_y;
      self->drag.time = time;
    }

  distance = gcal_compact_month_get_collapse_distance (self->month);
  gcal_compact_month_update_collapse (self->month,
                                      self->drag.collapse - (offset_y - self->drag.start_y) / distance);
}

static void
on_drag_end_cb (GtkGestureDrag *gesture,
                gdouble         offset_x,
                gdouble         offset_y,
                GcalAgendaView *self)
{
  guint32 time = gtk_event_controller_get_current_event_time (GTK_EVENT_CONTROLLER (gesture));
  gdouble distance, progress;
  gboolean collapsed;

  if (!self->drag.active)
    return;

  self->drag.active = FALSE;

  /* The finger rested before it let go */
  if (time - self->drag.time > 100)
    self->drag.velocity = 0;

  distance = gcal_compact_month_get_collapse_distance (self->month);
  progress = self->drag.collapse - (offset_y - self->drag.start_y) / distance;

  if (fabs (self->drag.velocity) > FLING_VELOCITY)
    collapsed = self->drag.velocity < 0;
  else
    collapsed = progress > 0.5;

  gcal_compact_month_end_collapse (self->month, collapsed, -self->drag.velocity / distance);
}

static void
on_drag_cancel_cb (GtkGesture       *gesture,
                   GdkEventSequence *sequence,
                   GcalAgendaView   *self)
{
  if (!self->drag.active)
    return;

  self->drag.active = FALSE;
  gcal_compact_month_end_collapse (self->month, gcal_compact_month_get_collapsed (self->month), 0);
}

static gboolean
n_items_and_date_to_boolean (GcalAgendaViewDay *day,
                             unsigned int       n_items,
                             GDateTime         *date,
                             gpointer           user_data)
{
  GcalAgendaView *self = (GcalAgendaView *) user_data;
  g_autoptr (GcalRange) view_range = NULL;

  g_assert (GCAL_IS_AGENDA_VIEW (self));
  g_assert (GCAL_IS_AGENDA_VIEW_DAY (day));
  g_assert (self->date != NULL);

  view_range = gcal_timeline_subscriber_get_range (GCAL_TIMELINE_SUBSCRIBER (self));
  if (!gcal_range_contains_datetime (view_range, date))
    return FALSE;

  if (n_items > 0)
    return TRUE;

  if (gcal_date_time_compare_date (date, self->date) == 0)
    return TRUE;

  return FALSE;
}


/*
 * GcalView interface
 */

static GDateTime*
gcal_agenda_view_get_date (GcalView *view)
{
  GcalAgendaView *self = GCAL_AGENDA_VIEW (view);

  return self->date;
}

static void
gcal_agenda_view_set_date (GcalView  *view,
                           GDateTime *date)
{
  GcalAgendaView *self = GCAL_AGENDA_VIEW (view);
  GtkAdjustment *vadjustment;

  GCAL_ENTRY;

  gcal_set_date_time (&self->date, date);
  gcal_view_set_date (GCAL_VIEW (self->month), date);
  update_collapse_button (self);

  for (unsigned int i = 0; i < g_list_model_get_n_items (G_LIST_MODEL (self->days_model)); i++)
    {
      g_autoptr (GcalAgendaViewDay) day = NULL;
      g_autoptr (GDateTime) next_date = NULL;

      day = g_list_model_get_item (G_LIST_MODEL (self->days_model), i);
      next_date = g_date_time_add_days (date, i);

      gcal_agenda_view_day_set_date (day, next_date);
    }

  vadjustment = gtk_scrolled_window_get_vadjustment (GTK_SCROLLED_WINDOW (self->scrolled_window));
  gtk_adjustment_set_value (vadjustment, gtk_adjustment_get_lower (vadjustment));

  gcal_timeline_subscriber_range_changed (GCAL_TIMELINE_SUBSCRIBER (view));

  GCAL_EXIT;
}

static GList*
gcal_agenda_view_get_children_by_uuid (GcalView              *view,
                                       GcalRecurrenceModType  mod,
                                       const gchar           *uuid)
{
  GcalAgendaView *self = GCAL_AGENDA_VIEW (view);
  g_autoptr (GList) rows = NULL;
  g_autofree gchar *id_prefix = NULL;
  GcalEvent *event = NULL;
  GList *result = NULL;

  GCAL_ENTRY;

  /* The list has one child for each day that shows */
  for (GtkWidget *child = gtk_widget_get_first_child (self->list_view);
       child;
       child = gtk_widget_get_next_sibling (child))
    {
      GtkWidget *day_row = gtk_widget_get_first_child (child);

      if (GCAL_IS_AGENDA_VIEW_DAY_ROW (day_row))
        rows = g_list_concat (rows, gcal_agenda_view_day_row_get_event_rows (GCAL_AGENDA_VIEW_DAY_ROW (day_row)));
    }

  for (GList *l = rows; l && !event; l = l->next)
    {
      GcalEvent *row_event = get_row_event (l->data);

      if (g_str_equal (gcal_event_get_uid (row_event), uuid))
        event = row_event;
    }

  if (!event)
    GCAL_RETURN (NULL);

  if (mod != GCAL_RECURRENCE_MOD_THIS_ONLY)
    {
      ECalComponentId *id = e_cal_component_get_id (gcal_event_get_component (event));

      id_prefix = g_strdup_printf ("%s:%s",
                                   gcal_calendar_get_id (gcal_event_get_calendar (event)),
                                   e_cal_component_id_get_uid (id));
      e_cal_component_id_free (id);
    }

  /* An event of several days has several rows. Hide the rows, not only what is in them */
  for (GList *l = rows; l; l = l->next)
    {
      GcalEvent *row_event = get_row_event (l->data);
      const gchar *uid = gcal_event_get_uid (row_event);

      if (g_str_equal (uid, uuid) ||
          (id_prefix &&
           g_str_has_prefix (uid, id_prefix) &&
           (mod == GCAL_RECURRENCE_MOD_ALL ||
            g_date_time_compare (gcal_event_get_date_start (event), gcal_event_get_date_start (row_event)) < 0)))
        result = g_list_prepend (result, l->data);
    }

  GCAL_RETURN (result);
}

static void
gcal_agenda_view_clear_marks (GcalView *view)
{
  /* Nothing is marked for a new event here */
}

static GDateTime*
gcal_agenda_view_get_next_date (GcalView *view)
{
  GcalAgendaView *self = GCAL_AGENDA_VIEW (view);

  return gcal_view_get_next_date (GCAL_VIEW (self->month));
}


static GDateTime*
gcal_agenda_view_get_previous_date (GcalView *view)
{
  GcalAgendaView *self = GCAL_AGENDA_VIEW (view);

  return gcal_view_get_previous_date (GCAL_VIEW (self->month));
}

static void
gcal_view_interface_init (GcalViewInterface *iface)
{
  iface->get_date = gcal_agenda_view_get_date;
  iface->set_date = gcal_agenda_view_set_date;
  iface->get_children_by_uuid = gcal_agenda_view_get_children_by_uuid;
  iface->clear_marks = gcal_agenda_view_clear_marks;
  iface->get_next_date = gcal_agenda_view_get_next_date;
  iface->get_previous_date = gcal_agenda_view_get_previous_date;
}


/*
 * GcalTimelineSubscriber iface
 */

static void
on_day_row_event_activated_cb (GcalAgendaViewDayRow *day_row,
                               GcalEventWidget      *event_widget,
                               gpointer              user_data)
{
  GcalAgendaView *self;

  self = GCAL_AGENDA_VIEW (gtk_widget_get_ancestor (GTK_WIDGET (day_row), GCAL_TYPE_AGENDA_VIEW));
  g_assert (GCAL_IS_AGENDA_VIEW (self));

  gcal_view_event_activated (GCAL_VIEW (self), event_widget);
}

static GcalRange*
gcal_agenda_view_get_range (GcalTimelineSubscriber *subscriber)
{
  GcalAgendaView *self = GCAL_AGENDA_VIEW (subscriber);

  return gcal_range_new_take (g_date_time_ref (self->date),
                              g_date_time_add_days (self->date, N_DAYS),
                              GCAL_RANGE_DEFAULT);
}

static void
gcal_agenda_view_set_model (GcalTimelineSubscriber *subscriber,
                            GListModel             *model)
{
  GcalAgendaView *self;

  GCAL_ENTRY;

  self = GCAL_AGENDA_VIEW (subscriber);

  for (unsigned int i = 0; i < g_list_model_get_n_items (G_LIST_MODEL (self->days_model)); i++)
    {
      g_autoptr (GcalAgendaViewDay) day = g_list_model_get_item (G_LIST_MODEL (self->days_model), i);

      gcal_agenda_view_day_set_model (day, model);
    }

  GCAL_EXIT;
}

static void
gcal_timeline_subscriber_interface_init (GcalTimelineSubscriberInterface *iface)
{
  iface->get_range = gcal_agenda_view_get_range;
  iface->set_model = gcal_agenda_view_set_model;
}


/*
 * GObject overrides
 */

static void
gcal_agenda_view_dispose (GObject *object)
{
  GcalAgendaView *self = GCAL_AGENDA_VIEW (object);

  gtk_widget_dispose_template (GTK_WIDGET (self), GCAL_TYPE_AGENDA_VIEW);

  G_OBJECT_CLASS (gcal_agenda_view_parent_class)->dispose (object);
}

static void
gcal_agenda_view_finalize (GObject       *object)
{
  GcalAgendaView *self = GCAL_AGENDA_VIEW (object);

  g_clear_pointer (&self->date, g_date_time_unref);

  /* Chain up to parent's finalize() method. */
  G_OBJECT_CLASS (gcal_agenda_view_parent_class)->finalize (object);
}

static void
gcal_agenda_view_set_property (GObject      *object,
                               guint         property_id,
                               const GValue *value,
                               GParamSpec   *pspec)
{
  switch (property_id)
    {
    case PROP_DATE:
      gcal_view_set_date (GCAL_VIEW (object), g_value_get_boxed (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, property_id, pspec);
      break;
    }
}

static void
gcal_agenda_view_get_property (GObject    *object,
                               guint       property_id,
                               GValue     *value,
                               GParamSpec *pspec)
{
  GcalAgendaView *self;

  g_return_if_fail (GCAL_IS_AGENDA_VIEW (object));
  self = GCAL_AGENDA_VIEW (object);

  switch (property_id)
    {
    case PROP_DATE:
      g_value_set_boxed (value, self->date);
      break;

    case PROP_TIME_DIRECTION:
      g_value_set_enum (value, GTK_ORIENTATION_VERTICAL);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, property_id, pspec);
      break;
    }
}

static void
gcal_agenda_view_class_init (GcalAgendaViewClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  g_type_ensure (GCAL_TYPE_AGENDA_VIEW_DAY_ROW);
  g_type_ensure (GCAL_TYPE_COMPACT_MONTH);

  object_class->dispose = gcal_agenda_view_dispose;
  object_class->finalize = gcal_agenda_view_finalize;
  object_class->set_property = gcal_agenda_view_set_property;
  object_class->get_property = gcal_agenda_view_get_property;

  g_object_class_override_property (object_class, PROP_DATE, "active-date");
  g_object_class_override_property (object_class, PROP_TIME_DIRECTION, "time-direction");

  gtk_widget_class_set_template_from_resource (widget_class, "/org/gnome/calendar/ui/views/gcal-agenda-view.ui");

  gtk_widget_class_bind_template_child (widget_class, GcalAgendaView, collapse_button);
  gtk_widget_class_bind_template_child (widget_class, GcalAgendaView, collapse_icon);
  gtk_widget_class_bind_template_child (widget_class, GcalAgendaView, filtered_days);
  gtk_widget_class_bind_template_child (widget_class, GcalAgendaView, list_view);
  gtk_widget_class_bind_template_child (widget_class, GcalAgendaView, month);
  gtk_widget_class_bind_template_child (widget_class, GcalAgendaView, scrolled_window);
  gtk_widget_class_bind_template_child (widget_class, GcalAgendaView, week_label);

  gtk_widget_class_bind_template_callback (widget_class, n_items_and_date_to_boolean);
  gtk_widget_class_bind_template_callback (widget_class, on_collapse_button_clicked_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_day_row_event_activated_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_drag_begin_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_drag_cancel_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_drag_end_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_drag_update_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_month_collapsed_changed_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_month_date_changed_cb);

  gtk_widget_class_set_css_name (widget_class, "agenda-view");
}

static void
gcal_agenda_view_init (GcalAgendaView *self)
{
  self->date = g_date_time_new_now_local ();

  gtk_widget_init_template (GTK_WIDGET (self));

  update_collapse_button (self);

  self->days_model = g_list_store_new (GCAL_TYPE_AGENDA_VIEW_DAY);

  for (size_t i = 0; i < N_DAYS; i++)
    {
      g_autoptr (GcalAgendaViewDay) day = NULL;
      g_autoptr (GDateTime) date = NULL;

      date = g_date_time_add_days (self->date, i);

      day = gcal_agenda_view_day_new ();
      gcal_agenda_view_day_set_date (day, date);

      g_list_store_append (self->days_model, day);
    }

  gtk_filter_list_model_set_model (self->filtered_days, G_LIST_MODEL (self->days_model));
}

/**
 * gcal_agenda_view_get_month:
 * @self: a #GcalAgendaView
 *
 * Returns: (transfer none): the month above the list, which needs the events
 *   of a longer time than the list
 */
GcalCompactMonth*
gcal_agenda_view_get_month (GcalAgendaView *self)
{
  g_return_val_if_fail (GCAL_IS_AGENDA_VIEW (self), NULL);

  return self->month;
}
