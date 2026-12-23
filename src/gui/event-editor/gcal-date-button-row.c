/* gcal-date-button-row.c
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

#define G_LOG_DOMAIN "GcalDateButtonRow"

#include "config.h"

#include "gcal-date-button-row.h"
#include "gcal-date-sheet.h"
#include "gcal-date-time-utils.h"
#include "gcal-utils.h"

#include <glib/gi18n.h>

/**
 * GcalDateButtonRow:
 *
 * Shows a date, and opens a sheet to change it. It takes the place of a
 * #GcalDateChooserRow in narrow windows, where its popover has no room.
 */

struct _GcalDateButtonRow
{
  AdwActionRow        parent_instance;

  GDateTime          *date;
};

G_DEFINE_FINAL_TYPE (GcalDateButtonRow, gcal_date_button_row, ADW_TYPE_ACTION_ROW)

enum
{
  PROP_0,
  PROP_DATE,
  N_PROPS,
};

enum
{
  DATE_SELECTED,
  N_SIGNALS,
};

static GParamSpec *properties[N_PROPS] = { NULL, };
static guint signals[N_SIGNALS] = { 0, };


/*
 * Auxiliary methods
 */

static void
set_date (GcalDateButtonRow *self,
          GDateTime         *date)
{
  g_autofree gchar *text = NULL;

  if (!date || (self->date && gcal_date_time_compare_date (self->date, date) == 0))
    return;

  gcal_set_date_time (&self->date, date);

  /*
   * Translators: %a is the short day name, %B is the month name, %-d is the
   * day of the month as a number between 1 and 31, and %Y is the year. This
   * format string results in dates like "Thu, November 21, 2024".
   * More formats can be found on the doc:
   * https://docs.gtk.org/glib/method.DateTime.format.html
   */
  text = g_date_time_format (date, _("%a, %B %-d, %Y"));
  adw_action_row_set_subtitle (ADW_ACTION_ROW (self), text);

  g_object_notify_by_pspec (G_OBJECT (self), properties[PROP_DATE]);
}


/*
 * Callbacks
 */

static void
on_date_selected_cb (GcalDateSheet     *sheet,
                     GDateTime         *date,
                     GcalDateButtonRow *self)
{
  g_signal_emit (self, signals[DATE_SELECTED], 0, date);
}


/*
 * AdwActionRow overrides
 */

static void
gcal_date_button_row_activate (AdwActionRow *row)
{
  GcalDateButtonRow *self = GCAL_DATE_BUTTON_ROW (row);
  AdwDialog *sheet;

  if (!self->date)
    return;

  sheet = gcal_date_sheet_new (adw_preferences_row_get_title (ADW_PREFERENCES_ROW (self)), self->date);
  g_signal_connect_object (sheet, "date-selected", G_CALLBACK (on_date_selected_cb), self, 0);
  adw_dialog_present (sheet, GTK_WIDGET (self));
}


/*
 * GObject overrides
 */

static void
gcal_date_button_row_finalize (GObject *object)
{
  GcalDateButtonRow *self = GCAL_DATE_BUTTON_ROW (object);

  gcal_clear_date_time (&self->date);

  G_OBJECT_CLASS (gcal_date_button_row_parent_class)->finalize (object);
}

static void
gcal_date_button_row_get_property (GObject    *object,
                                   guint       property_id,
                                   GValue     *value,
                                   GParamSpec *pspec)
{
  GcalDateButtonRow *self = GCAL_DATE_BUTTON_ROW (object);

  switch (property_id)
    {
    case PROP_DATE:
      g_value_set_boxed (value, self->date);
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, property_id, pspec);
    }
}

static void
gcal_date_button_row_set_property (GObject      *object,
                                   guint         property_id,
                                   const GValue *value,
                                   GParamSpec   *pspec)
{
  switch (property_id)
    {
    case PROP_DATE:
      set_date (GCAL_DATE_BUTTON_ROW (object), g_value_get_boxed (value));
      break;

    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, property_id, pspec);
    }
}

static void
gcal_date_button_row_class_init (GcalDateButtonRowClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->finalize = gcal_date_button_row_finalize;
  object_class->get_property = gcal_date_button_row_get_property;
  object_class->set_property = gcal_date_button_row_set_property;

  ADW_ACTION_ROW_CLASS (klass)->activate = gcal_date_button_row_activate;

  properties[PROP_DATE] = g_param_spec_boxed ("date", NULL, NULL,
                                              G_TYPE_DATE_TIME,
                                              G_PARAM_READWRITE | G_PARAM_EXPLICIT_NOTIFY | G_PARAM_STATIC_STRINGS);

  g_object_class_install_properties (object_class, N_PROPS, properties);

  /**
   * GcalDateButtonRow::date-selected:
   * @self: a #GcalDateButtonRow
   * @date: the new date
   *
   * Someone chose a date. The row still shows the old one, until its owner
   * accepts the new one and sets #GcalDateButtonRow:date.
   */
  signals[DATE_SELECTED] = g_signal_new ("date-selected",
                                         GCAL_TYPE_DATE_BUTTON_ROW,
                                         G_SIGNAL_RUN_LAST,
                                         0, NULL, NULL, NULL,
                                         G_TYPE_NONE,
                                         1,
                                         G_TYPE_DATE_TIME);
}

static void
gcal_date_button_row_init (GcalDateButtonRow *self)
{
  gtk_list_box_row_set_activatable (GTK_LIST_BOX_ROW (self), TRUE);
  gtk_widget_add_css_class (GTK_WIDGET (self), "property");
}
