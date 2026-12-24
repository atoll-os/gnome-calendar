/* gcal-time-sheet-priel.c
 *
 * Copyright 2026 The Atoll authors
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

#include <priel.h>

/**
 * GcalTimeSheet:
 *
 * Asks for a time with the time picker of Priel, for narrow windows: a finger
 * rolls its numbers, and a tap on one opens the on-screen keyboard.
 *
 * Built instead of gcal-time-sheet.c, with the same functions and signals.
 */

struct _GcalTimeSheet
{
  AdwDialog           parent_instance;

  GtkBox             *content_box;
  PrielTimePicker    *picker;
  AdwButtonContent   *time_zone_content;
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
select_time (GcalTimeSheet *self)
{
  gint minutes = priel_time_picker_get_seconds (self->picker) / 60;

  g_signal_emit (self, signals[TIME_SELECTED], 0, minutes / 60, minutes % 60);
}


/*
 * Callbacks
 */

static void
on_time_zone_button_clicked_cb (GtkButton     *button,
                                GcalTimeSheet *self)
{
  /* The time that is set so far goes along */
  select_time (self);
  g_signal_emit (self, signals[TIME_ZONE_ACTIVATED], 0);
  adw_dialog_close (ADW_DIALOG (self));
}

static void
on_set_button_clicked_cb (GtkButton     *button,
                          GcalTimeSheet *self)
{
  select_time (self);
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

  gtk_widget_class_set_template_from_resource (widget_class, "/org/gnome/calendar/ui/event-editor/gcal-time-sheet-priel.ui");

  gtk_widget_class_bind_template_child (widget_class, GcalTimeSheet, content_box);
  gtk_widget_class_bind_template_child (widget_class, GcalTimeSheet, time_zone_content);

  gtk_widget_class_bind_template_callback (widget_class, on_set_button_clicked_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_time_zone_button_clicked_cb);
}

static void
gcal_time_sheet_init (GcalTimeSheet *self)
{
  GtkEventController *controller;

  gtk_widget_init_template (GTK_WIDGET (self));

  self->picker = PRIEL_TIME_PICKER (priel_time_picker_new ());
  gtk_widget_set_halign (GTK_WIDGET (self->picker), GTK_ALIGN_CENTER);
  gtk_box_prepend (self->content_box, GTK_WIDGET (self->picker));

  /* The picker leaves Enter to the dialog, where it only reaches the default button from entries */
  controller = gtk_shortcut_controller_new ();
  gtk_shortcut_controller_add_shortcut (GTK_SHORTCUT_CONTROLLER (controller),
                                        gtk_shortcut_new (gtk_shortcut_trigger_parse_string ("Return|ISO_Enter|KP_Enter"),
                                                          gtk_named_action_new ("default.activate")));
  gtk_widget_add_controller (GTK_WIDGET (self->picker), controller);

  adw_dialog_set_focus (ADW_DIALOG (self), GTK_WIDGET (self->picker));
}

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

  priel_time_picker_set_twelve_hour (self->picker, time_format == GCAL_TIME_FORMAT_12H);
  priel_time_picker_set_seconds (self->picker, (hour * 60 + minute) * 60);
  adw_button_content_set_label (self->time_zone_content, time_zone);

  return ADW_DIALOG (self);
}
