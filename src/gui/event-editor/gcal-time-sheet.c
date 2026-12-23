/* gcal-time-sheet.c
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

#define G_LOG_DOMAIN "GcalTimeSheet"

#include "config.h"

#include "gcal-time-sheet.h"

/**
 * GcalTimeSheet:
 *
 * Asks for a time with keys that a finger can hit, for narrow windows: one for
 * each hour, one for every fifth minute, and two for the minutes in between.
 */

#define N_COLUMNS 6
#define N_HOURS 24
#define MINUTE_STEP 5
#define N_MINUTES (60 / MINUTE_STEP)
#define MINUTES_PER_DAY (24 * 60)

struct _GcalTimeSheet
{
  AdwDialog           parent_instance;

  GtkGrid            *hour_grid;
  GtkGrid            *minute_grid;
  AdwToggleGroup     *period_toggle_group;
  GtkLabel           *time_label;
  AdwButtonContent   *time_zone_content;

  GtkWidget          *hours[N_HOURS];
  gint                n_hours;
  GtkWidget          *minutes[N_MINUTES];

  /* Since midnight */
  gint                time;
  GcalTimeFormat      time_format;

  gboolean            updating;
};

G_DEFINE_FINAL_TYPE (GcalTimeSheet, gcal_time_sheet, ADW_TYPE_DIALOG)

enum
{
  TIME_SELECTED,
  TIME_ZONE_ACTIVATED,
  N_SIGNALS,
};

static guint signals[N_SIGNALS] = { 0, };


/*
 * Auxiliary methods
 */

static void
set_time (GcalTimeSheet *self,
          gint           time)
{
  g_autoptr (GDateTime) date_time = NULL;
  g_autofree gchar *text = NULL;
  gint hour, minute;

  self->time = (time + MINUTES_PER_DAY) % MINUTES_PER_DAY;
  self->updating = TRUE;

  hour = self->time / 60;
  minute = self->time % 60;

  for (gint i = 0; i < self->n_hours; i++)
    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (self->hours[i]), hour % self->n_hours == i);

  for (gint i = 0; i < N_MINUTES; i++)
    gtk_toggle_button_set_active (GTK_TOGGLE_BUTTON (self->minutes[i]), i * MINUTE_STEP == minute);

  adw_toggle_group_set_active_name (self->period_toggle_group, hour < 12 ? "am" : "pm");

  date_time = g_date_time_new_utc (2000, 1, 1, hour, minute, 0);
  text = g_date_time_format (date_time, self->time_format == GCAL_TIME_FORMAT_24H ? "%R" : "%I:%M %p");
  gtk_label_set_label (self->time_label, text);

  self->updating = FALSE;
}


/*
 * Callbacks
 */

static void
on_hour_clicked_cb (GtkButton     *button,
                    GcalTimeSheet *self)
{
  gint hour = GPOINTER_TO_INT (g_object_get_data (G_OBJECT (button), "value"));

  if (self->time_format == GCAL_TIME_FORMAT_12H && self->time >= MINUTES_PER_DAY / 2)
    hour += 12;

  set_time (self, hour * 60 + self->time % 60);
}

static void
on_minute_clicked_cb (GtkButton     *button,
                      GcalTimeSheet *self)
{
  gint minute = GPOINTER_TO_INT (g_object_get_data (G_OBJECT (button), "value"));

  set_time (self, self->time - self->time % 60 + minute);
}

static void
on_period_changed_cb (AdwToggleGroup *toggle_group,
                      GParamSpec     *pspec,
                      GcalTimeSheet  *self)
{
  if (!self->updating)
    set_time (self, self->time + MINUTES_PER_DAY / 2);
}

static void
on_earlier_button_clicked_cb (GtkButton     *button,
                              GcalTimeSheet *self)
{
  set_time (self, self->time - 1);
}

static void
on_later_button_clicked_cb (GtkButton     *button,
                            GcalTimeSheet *self)
{
  set_time (self, self->time + 1);
}

static void
on_time_zone_button_clicked_cb (GtkButton     *button,
                                GcalTimeSheet *self)
{
  /* The time that is set so far goes along */
  g_signal_emit (self, signals[TIME_SELECTED], 0, self->time / 60, self->time % 60);
  g_signal_emit (self, signals[TIME_ZONE_ACTIVATED], 0);
  adw_dialog_close (ADW_DIALOG (self));
}

static void
on_set_button_clicked_cb (GtkButton     *button,
                          GcalTimeSheet *self)
{
  g_signal_emit (self, signals[TIME_SELECTED], 0, self->time / 60, self->time % 60);
  adw_dialog_close (ADW_DIALOG (self));
}


/*
 * GObject overrides
 */

static void
gcal_time_sheet_dispose (GObject *object)
{
  gtk_widget_dispose_template (GTK_WIDGET (object), GCAL_TYPE_TIME_SHEET);

  G_OBJECT_CLASS (gcal_time_sheet_parent_class)->dispose (object);
}

static void
gcal_time_sheet_class_init (GcalTimeSheetClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = gcal_time_sheet_dispose;

  signals[TIME_SELECTED] = g_signal_new ("time-selected",
                                         GCAL_TYPE_TIME_SHEET,
                                         G_SIGNAL_RUN_LAST,
                                         0, NULL, NULL, NULL,
                                         G_TYPE_NONE,
                                         2,
                                         G_TYPE_INT,
                                         G_TYPE_INT);

  signals[TIME_ZONE_ACTIVATED] = g_signal_new ("time-zone-activated",
                                               GCAL_TYPE_TIME_SHEET,
                                               G_SIGNAL_RUN_LAST,
                                               0, NULL, NULL, NULL,
                                               G_TYPE_NONE,
                                               0);

  gtk_widget_class_set_template_from_resource (widget_class, "/org/gnome/calendar/ui/event-editor/gcal-time-sheet.ui");

  gtk_widget_class_bind_template_child (widget_class, GcalTimeSheet, hour_grid);
  gtk_widget_class_bind_template_child (widget_class, GcalTimeSheet, minute_grid);
  gtk_widget_class_bind_template_child (widget_class, GcalTimeSheet, period_toggle_group);
  gtk_widget_class_bind_template_child (widget_class, GcalTimeSheet, time_label);
  gtk_widget_class_bind_template_child (widget_class, GcalTimeSheet, time_zone_content);

  gtk_widget_class_bind_template_callback (widget_class, on_earlier_button_clicked_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_later_button_clicked_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_period_changed_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_set_button_clicked_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_time_zone_button_clicked_cb);
}

static void
gcal_time_sheet_init (GcalTimeSheet *self)
{
  self->updating = TRUE;

  gtk_widget_init_template (GTK_WIDGET (self));
}

static GtkWidget*
add_key (GcalTimeSheet *self,
         GtkGrid       *grid,
         gint           index,
         const gchar   *format,
         gint           label,
         gint           value,
         GCallback      callback)
{
  g_autofree gchar *text = g_strdup_printf (format, label);
  GtkWidget *key = gtk_toggle_button_new_with_label (text);

  gtk_widget_add_css_class (key, "time-key");
  g_object_set_data (G_OBJECT (key), "value", GINT_TO_POINTER (value));
  g_signal_connect (key, "clicked", callback, self);
  gtk_grid_attach (grid, key, index % N_COLUMNS, index / N_COLUMNS, 1, 1);

  return key;
}

/**
 * gcal_time_sheet_new:
 * @title: what the time is for
 * @hour: the hour to begin with, from 0 to 23
 * @minute: the minute to begin with
 * @time_format: 12 or 24 hours
 * @time_zone: the name of the time zone
 *
 * Returns: (transfer full): a new #GcalTimeSheet
 */
AdwDialog*
gcal_time_sheet_new (const gchar    *title,
                     gint            hour,
                     gint            minute,
                     GcalTimeFormat  time_format,
                     const gchar    *time_zone)
{
  GcalTimeSheet *self;

  self = g_object_new (GCAL_TYPE_TIME_SHEET,
                       "title", title,
                       NULL);

  self->time_format = time_format;
  self->n_hours = time_format == GCAL_TIME_FORMAT_24H ? 24 : 12;

  for (gint i = 0; i < self->n_hours; i++)
    self->hours[i] = add_key (self, self->hour_grid, i, "%d",
                              time_format == GCAL_TIME_FORMAT_12H && i == 0 ? 12 : i, i,
                              G_CALLBACK (on_hour_clicked_cb));

  for (gint i = 0; i < N_MINUTES; i++)
    self->minutes[i] = add_key (self, self->minute_grid, i, "%02d",
                                i * MINUTE_STEP, i * MINUTE_STEP,
                                G_CALLBACK (on_minute_clicked_cb));

  gtk_widget_set_visible (GTK_WIDGET (self->period_toggle_group), time_format == GCAL_TIME_FORMAT_12H);
  adw_button_content_set_label (self->time_zone_content, time_zone);

  set_time (self, hour * 60 + minute);

  return ADW_DIALOG (self);
}
