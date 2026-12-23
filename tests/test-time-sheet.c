/* test-time-sheet.c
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

#include "gcal-time-sheet.h"
#include "gcal-utils.h"

#include <adwaita.h>
#include <locale.h>

static GtkWidget*
find_widget (GtkWidget   *widget,
             GType        type,
             gboolean   (*matches) (GtkWidget *widget, gconstpointer data),
             gconstpointer data)
{
  if (G_TYPE_CHECK_INSTANCE_TYPE (widget, type) && matches (widget, data))
    return widget;

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child))
    {
      GtkWidget *found = find_widget (child, type, matches, data);

      if (found)
        return found;
    }

  return NULL;
}

static gboolean
has_label (GtkWidget     *widget,
           gconstpointer  data)
{
  return g_strcmp0 (gtk_button_get_label (GTK_BUTTON (widget)), data) == 0;
}

static void
on_time_selected_cb (GcalTimeSheet *sheet,
                     gint           hour,
                     gint           minute,
                     gint          *time)
{
  *time = hour * 100 + minute;
}

static void
assert_time (gint            hour,
             gint            minute,
             GcalTimeFormat  time_format,
             const gchar    *hour_key,
             const gchar    *minute_key,
             gint            expected)
{
  GtkWidget *window;
  AdwDialog *sheet;
  gint time = -1;

  window = adw_window_new ();
  gtk_window_present (GTK_WINDOW (window));

  sheet = gcal_time_sheet_new ("Start", hour, minute, time_format, "UTC");
  g_signal_connect (sheet, "time-selected", G_CALLBACK (on_time_selected_cb), &time);
  adw_dialog_present (sheet, window);

  if (hour_key)
    g_signal_emit_by_name (find_widget (adw_dialog_get_child (sheet), GTK_TYPE_TOGGLE_BUTTON, has_label, hour_key), "clicked");
  if (minute_key)
    g_signal_emit_by_name (find_widget (adw_dialog_get_child (sheet), GTK_TYPE_TOGGLE_BUTTON, has_label, minute_key), "clicked");

  g_signal_emit_by_name (find_widget (adw_dialog_get_child (sheet), GTK_TYPE_BUTTON, has_label, "_Set Time"), "clicked");
  g_assert_cmpint (time, ==, expected);

  gtk_window_destroy (GTK_WINDOW (window));
}

static void
time_sheet (void)
{
  assert_time (9, 7, GCAL_TIME_FORMAT_24H, NULL, NULL, 907);
  assert_time (9, 7, GCAL_TIME_FORMAT_24H, "17", NULL, 1707);
  assert_time (9, 7, GCAL_TIME_FORMAT_24H, "17", "45", 1745);
  /* The hours stay in the half of the day */
  assert_time (9, 0, GCAL_TIME_FORMAT_12H, "12", "30", 30);
  assert_time (21, 0, GCAL_TIME_FORMAT_12H, "12", "30", 1230);
  assert_time (21, 0, GCAL_TIME_FORMAT_12H, "3", NULL, 1500);
}

/*********************************************************************************************************************/

gint
main (gint   argc,
      gchar *argv[])
{
  g_setenv ("TZ", "UTC", TRUE);
  g_setenv ("LC_ALL", "C.UTF-8", TRUE);
  setlocale (LC_ALL, "");
  /* There is no session bus where packages are built */
  g_setenv ("GTK_A11Y", "none", TRUE);
  g_setenv ("ADW_DISABLE_PORTAL", "1", TRUE);

  g_test_init (&argc, &argv, NULL);

  /* Meson takes 77 for a skipped test */
  if (!gtk_init_check ())
    return 77;

  adw_init ();

  g_test_add_func ("/time-sheet", time_sheet);

  return g_test_run ();
}
