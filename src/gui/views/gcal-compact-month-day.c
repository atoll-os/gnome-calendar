/* gcal-compact-month-day.c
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

#define G_LOG_DOMAIN "GcalCompactMonthDay"

#include "config.h"

#include "gcal-compact-month-day.h"
#include "gcal-date-time-utils.h"
#include "gcal-utils.h"

#include <glib/gi18n.h>

/**
 * GcalCompactMonthDay:
 *
 * A day of a #GcalCompactMonth: its number, and under it a dot in the color
 * of each calendar that has an event on this day.
 */

#define MAX_DOTS 3
#define DOT_SIZE 6
#define DOT_SPACING 3
#define DOTS_TOP 3

struct _GcalCompactMonthDay
{
  GtkButton           parent_instance;

  GtkWidget          *label;

  GDateTime          *date;

  GdkRGBA             dots[MAX_DOTS];
  guint               n_dots;
  guint               n_events;
};

G_DEFINE_FINAL_TYPE (GcalCompactMonthDay, gcal_compact_month_day, GTK_TYPE_BUTTON)


/*
 * Auxiliary methods
 */

static void
set_css_class (GcalCompactMonthDay *self,
               const gchar         *css_class,
               gboolean             enabled)
{
  if (enabled)
    gtk_widget_add_css_class (GTK_WIDGET (self), css_class);
  else
    gtk_widget_remove_css_class (GTK_WIDGET (self), css_class);
}


/*
 * GtkWidget overrides
 */

static void
gcal_compact_month_day_snapshot (GtkWidget   *widget,
                                 GtkSnapshot *snapshot)
{
  GcalCompactMonthDay *self = GCAL_COMPACT_MONTH_DAY (widget);
  gint n_dots = self->n_dots;
  gfloat x, y;

  GTK_WIDGET_CLASS (gcal_compact_month_day_parent_class)->snapshot (widget, snapshot);

  x = (gtk_widget_get_width (widget) - n_dots * DOT_SIZE - (n_dots - 1) * DOT_SPACING) / 2.0f;
  /* Below the number, in the padding of the button */
  y = gtk_widget_get_height (widget) + DOTS_TOP;

  for (gint i = 0; i < n_dots; i++)
    {
      GskRoundedRect dot;

      gsk_rounded_rect_init_from_rect (&dot, &GRAPHENE_RECT_INIT (x, y, DOT_SIZE, DOT_SIZE), DOT_SIZE / 2.0f);
      gtk_snapshot_push_rounded_clip (snapshot, &dot);
      gtk_snapshot_append_color (snapshot, &self->dots[i], &dot.bounds);
      gtk_snapshot_pop (snapshot);

      x += DOT_SIZE + DOT_SPACING;
    }
}


/*
 * GObject overrides
 */

static void
gcal_compact_month_day_finalize (GObject *object)
{
  GcalCompactMonthDay *self = GCAL_COMPACT_MONTH_DAY (object);

  gcal_clear_date_time (&self->date);

  G_OBJECT_CLASS (gcal_compact_month_day_parent_class)->finalize (object);
}

static void
gcal_compact_month_day_class_init (GcalCompactMonthDayClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->finalize = gcal_compact_month_day_finalize;

  widget_class->snapshot = gcal_compact_month_day_snapshot;

  gtk_widget_class_set_accessible_role (widget_class, GTK_ACCESSIBLE_ROLE_TOGGLE_BUTTON);
}

static void
gcal_compact_month_day_init (GcalCompactMonthDay *self)
{
  self->label = gtk_label_new (NULL);
  gtk_widget_set_halign (self->label, GTK_ALIGN_CENTER);
  gtk_widget_set_valign (self->label, GTK_ALIGN_START);
  gtk_button_set_child (GTK_BUTTON (self), self->label);

  gtk_widget_add_css_class (GTK_WIDGET (self), "flat");
  gtk_widget_add_css_class (GTK_WIDGET (self), "compact-day");
  gtk_widget_set_focusable (GTK_WIDGET (self), FALSE);
}

GtkWidget*
gcal_compact_month_day_new (void)
{
  return g_object_new (GCAL_TYPE_COMPACT_MONTH_DAY, NULL);
}

GDateTime*
gcal_compact_month_day_get_date (GcalCompactMonthDay *self)
{
  return self->date;
}

void
gcal_compact_month_day_set_date (GcalCompactMonthDay *self,
                                 GDateTime           *date,
                                 gboolean             other_month)
{
  g_autofree gchar *text = NULL;

  gcal_set_date_time (&self->date, date);

  text = g_strdup_printf ("%d", g_date_time_get_day_of_month (date));
  gtk_label_set_label (GTK_LABEL (self->label), text);

  set_css_class (self, "other-month", other_month);
  set_css_class (self, "non-workday", !is_workday (g_date_time_get_day_of_week (date) % N_WEEKDAYS));
}

void
gcal_compact_month_day_set_today (GcalCompactMonthDay *self,
                                  gboolean             today)
{
  set_css_class (self, "today", today);
}

void
gcal_compact_month_day_set_selected (GcalCompactMonthDay *self,
                                     gboolean             selected)
{
  if (selected)
    gtk_widget_set_state_flags (GTK_WIDGET (self), GTK_STATE_FLAG_SELECTED, FALSE);
  else
    gtk_widget_unset_state_flags (GTK_WIDGET (self), GTK_STATE_FLAG_SELECTED);

  gtk_accessible_update_state (GTK_ACCESSIBLE (self),
                               GTK_ACCESSIBLE_STATE_PRESSED,
                               selected ? GTK_ACCESSIBLE_TRISTATE_TRUE : GTK_ACCESSIBLE_TRISTATE_FALSE,
                               -1);
}

void
gcal_compact_month_day_clear_events (GcalCompactMonthDay *self)
{
  self->n_dots = 0;
  self->n_events = 0;
}

/**
 * gcal_compact_month_day_add_event:
 * @self: a #GcalCompactMonthDay
 * @color: the color of the event's calendar
 *
 * Counts an event in, and gives it a dot if its color has none yet. Call
 * gcal_compact_month_day_update_events() after the last one.
 */
void
gcal_compact_month_day_add_event (GcalCompactMonthDay *self,
                                  const GdkRGBA       *color)
{
  self->n_events++;

  for (guint i = 0; i < self->n_dots; i++)
    {
      if (gdk_rgba_equal (&self->dots[i], color))
        return;
    }

  if (self->n_dots < MAX_DOTS)
    self->dots[self->n_dots++] = *color;
}

void
gcal_compact_month_day_update_events (GcalCompactMonthDay *self)
{
  g_autofree gchar *description = gcal_compact_month_day_describe (self);

  gtk_accessible_update_property (GTK_ACCESSIBLE (self),
                                  GTK_ACCESSIBLE_PROPERTY_LABEL, description,
                                  -1);
  gtk_widget_queue_draw (GTK_WIDGET (self));
}

guint
gcal_compact_month_day_get_n_dots (GcalCompactMonthDay *self)
{
  return self->n_dots;
}

/**
 * gcal_compact_month_day_describe:
 * @self: a #GcalCompactMonthDay
 *
 * Returns: (transfer full): the day and the number of its events in words
 */
gchar*
gcal_compact_month_day_describe (GcalCompactMonthDay *self)
{
  g_autofree gchar *day = NULL;

  /*
   * Translators: %A is the full day name, %B is the month name
   * and %d is the day of the month as a number between 0 and 31.
   * More formats can be found on the doc:
   * https://docs.gtk.org/glib/method.DateTime.format.html
   */
  day = g_date_time_format (self->date, _("%A %B %d"));

  if (self->n_events == 0)
    return g_steal_pointer (&day);

  return g_strdup_printf (g_dngettext (GETTEXT_PACKAGE,
                                       /* Translators: %1$s is a day, e.g. "Wednesday December 23" */
                                       "%1$s, %2$u event",
                                       "%1$s, %2$u events",
                                       self->n_events),
                          day,
                          self->n_events);
}
