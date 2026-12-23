/* gcal-date-sheet.c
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

#define G_LOG_DOMAIN "GcalDateSheet"

#include "config.h"

#include "gcal-calendar-navigation-button.h"
#include "gcal-compact-month.h"
#include "gcal-date-sheet.h"
#include "gcal-view.h"

/**
 * GcalDateSheet:
 *
 * Asks for a date with keys that a finger can hit, for narrow windows.
 */

struct _GcalDateSheet
{
  AdwDialog           parent_instance;

  GtkWidget          *month;
};

G_DEFINE_FINAL_TYPE (GcalDateSheet, gcal_date_sheet, ADW_TYPE_DIALOG)

enum
{
  DATE_SELECTED,
  N_SIGNALS,
};

static guint signals[N_SIGNALS] = { 0, };


/*
 * Callbacks
 */

static void
select_date (GcalDateSheet *self)
{
  g_signal_emit (self, signals[DATE_SELECTED], 0, gcal_view_get_date (GCAL_VIEW (self->month)));
  adw_dialog_close (ADW_DIALOG (self));
}

static void
on_day_activated_cb (GcalCompactMonth *month,
                     GcalDateSheet    *self)
{
  select_date (self);
}

static void
on_set_button_clicked_cb (GtkButton     *button,
                          GcalDateSheet *self)
{
  select_date (self);
}


/*
 * GObject overrides
 */

static void
gcal_date_sheet_dispose (GObject *object)
{
  gtk_widget_dispose_template (GTK_WIDGET (object), GCAL_TYPE_DATE_SHEET);

  G_OBJECT_CLASS (gcal_date_sheet_parent_class)->dispose (object);
}

static void
gcal_date_sheet_class_init (GcalDateSheetClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  g_type_ensure (GCAL_TYPE_CALENDAR_NAVIGATION_BUTTON);
  g_type_ensure (GCAL_TYPE_COMPACT_MONTH);

  object_class->dispose = gcal_date_sheet_dispose;

  signals[DATE_SELECTED] = g_signal_new ("date-selected",
                                         GCAL_TYPE_DATE_SHEET,
                                         G_SIGNAL_RUN_LAST,
                                         0, NULL, NULL, NULL,
                                         G_TYPE_NONE,
                                         1,
                                         G_TYPE_DATE_TIME);

  gtk_widget_class_set_template_from_resource (widget_class, "/org/gnome/calendar/ui/event-editor/gcal-date-sheet.ui");

  gtk_widget_class_bind_template_child (widget_class, GcalDateSheet, month);

  gtk_widget_class_bind_template_callback (widget_class, on_day_activated_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_set_button_clicked_cb);
}

static void
gcal_date_sheet_init (GcalDateSheet *self)
{
  gtk_widget_init_template (GTK_WIDGET (self));
}

/**
 * gcal_date_sheet_new:
 * @title: what the date is for
 * @date: the date to begin with
 *
 * Returns: (transfer full): a new #GcalDateSheet
 */
AdwDialog*
gcal_date_sheet_new (const gchar *title,
                     GDateTime   *date)
{
  GcalDateSheet *self;

  self = g_object_new (GCAL_TYPE_DATE_SHEET,
                       "title", title,
                       NULL);
  gcal_view_set_date (GCAL_VIEW (self->month), date);

  return ADW_DIALOG (self);
}
