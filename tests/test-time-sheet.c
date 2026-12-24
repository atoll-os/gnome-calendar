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

#include "config.h"

#include "gcal-time-sheet.h"
#include "gcal-utils.h"

#include <adwaita.h>
#include <locale.h>

#ifdef HAVE_PRIEL
#include <priel.h>
#endif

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

#ifdef HAVE_PRIEL

static gboolean
is_number (GtkWidget     *widget,
           gconstpointer  data)
{
  return g_strcmp0 (gtk_widget_get_css_name (widget), "time-column") == 0;
}

static gboolean
is_half_of_day (GtkWidget     *widget,
                gconstpointer  data)
{
  return ADW_IS_TOGGLE_GROUP (widget) && gtk_widget_get_visible (widget);
}

static gboolean
is_any (GtkWidget     *widget,
        gconstpointer  data)
{
  return TRUE;
}

/* Types into the focused number, as an on-screen keyboard does */
static void
type_digits (AdwDialog   *sheet,
             const gchar *digits)
{
  for (; *digits; digits++)
    {
      g_autoptr (GListModel) controllers = NULL;
      gchar digit[] = { *digits, '\0' };
      GtkWidget *number;

      number = gtk_root_get_focus (gtk_widget_get_root (GTK_WIDGET (sheet)));
      while (number && !is_number (number, NULL))
        number = gtk_widget_get_parent (number);
      g_assert_nonnull (number);

      controllers = gtk_widget_observe_controllers (number);
      for (guint i = 0; i < g_list_model_get_n_items (controllers); i++)
        {
          g_autoptr (GtkEventController) controller = g_list_model_get_item (controllers, i);

          if (GTK_IS_EVENT_CONTROLLER_KEY (controller))
            {
              GtkIMContext *im = gtk_event_controller_key_get_im_context (GTK_EVENT_CONTROLLER_KEY (controller));

              if (im)
                g_signal_emit_by_name (im, "commit", digit);
            }
        }
    }
}

static void
choose_time (AdwDialog   *sheet,
             const gchar *digits)
{
  GtkWidget *hour = find_widget (adw_dialog_get_child (sheet), GTK_TYPE_WIDGET, is_number, NULL);

  g_assert_nonnull (hour);

  if (!digits)
    return;

  g_assert_true (gtk_widget_grab_focus (hour));
  type_digits (sheet, digits);
}

static void
on_clicked_cb (GtkButton *button,
               gboolean  *clicked)
{
  *clicked = TRUE;
}

/* Presses Enter where the numbers are: the button of the sheet, and not the default one of the window behind it */
static void
time_sheet_enter (void)
{
  g_autoptr (GListModel) controllers = NULL;
  GtkWidget *window;
  GtkWidget *behind;
  GtkWidget *picker;
  AdwDialog *sheet;
  gboolean behind_clicked = FALSE;
  gboolean found = FALSE;
  gint time = -1;

  behind = gtk_button_new_with_label ("Behind");
  g_signal_connect (behind, "clicked", G_CALLBACK (on_clicked_cb), &behind_clicked);

  window = adw_window_new ();
  adw_window_set_content (ADW_WINDOW (window), behind);
  gtk_window_set_default_widget (GTK_WINDOW (window), behind);
  gtk_window_present (GTK_WINDOW (window));

  sheet = gcal_time_sheet_new ("Start", 9, 7, GCAL_TIME_FORMAT_24H, "UTC");
  g_signal_connect (sheet, "time-selected", G_CALLBACK (on_time_selected_cb), &time);
  adw_dialog_present (sheet, window);

  picker = find_widget (adw_dialog_get_child (sheet), PRIEL_TYPE_TIME_PICKER, is_any, NULL);
  g_assert_nonnull (picker);

  while (!gtk_widget_get_mapped (picker))
    g_main_context_iteration (NULL, TRUE);

  controllers = gtk_widget_observe_controllers (picker);
  for (guint i = 0; !found && i < g_list_model_get_n_items (controllers); i++)
    {
      g_autoptr (GtkEventController) controller = g_list_model_get_item (controllers, i);

      for (guint j = 0; GTK_IS_SHORTCUT_CONTROLLER (controller) && j < g_list_model_get_n_items (G_LIST_MODEL (controller)); j++)
        {
          g_autoptr (GtkShortcut) shortcut = g_list_model_get_item (G_LIST_MODEL (controller), j);
          g_autofree gchar *trigger = gtk_shortcut_trigger_to_string (gtk_shortcut_get_trigger (shortcut));

          if (strstr (trigger, "Return"))
            found = gtk_shortcut_action_activate (gtk_shortcut_get_action (shortcut), 0, picker, NULL);
        }
    }
  g_assert_true (found);

  /* The button is pressed for a moment first */
  while (time == -1)
    g_main_context_iteration (NULL, TRUE);
  g_assert_cmpint (time, ==, 907);
  g_assert_false (behind_clicked);

  gtk_window_destroy (GTK_WINDOW (window));
}

#else

/* "HH MM", the labels of the two keys */
static void
choose_time (AdwDialog   *sheet,
             const gchar *keys)
{
  g_auto (GStrv) labels = keys ? g_strsplit (keys, " ", -1) : NULL;

  for (guint i = 0; labels && labels[i]; i++)
    g_signal_emit_by_name (find_widget (adw_dialog_get_child (sheet), GTK_TYPE_TOGGLE_BUTTON, has_label, labels[i]), "clicked");
}

#endif

static void
assert_time (gint            hour,
             gint            minute,
             GcalTimeFormat  time_format,
             const gchar    *choice,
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

#ifdef HAVE_PRIEL
  /* AM and PM are only there with twelve hours */
  g_assert_true ((find_widget (adw_dialog_get_child (sheet), GTK_TYPE_WIDGET, is_half_of_day, NULL) != NULL) ==
                 (time_format == GCAL_TIME_FORMAT_12H));
#endif

  choose_time (sheet, choice);

  g_signal_emit_by_name (find_widget (adw_dialog_get_child (sheet), GTK_TYPE_BUTTON, has_label, "_Set Time"), "clicked");
  g_assert_cmpint (time, ==, expected);

  gtk_window_destroy (GTK_WINDOW (window));
}

static void
time_sheet (void)
{
  assert_time (9, 7, GCAL_TIME_FORMAT_24H, NULL, 907);
#ifdef HAVE_PRIEL
  assert_time (9, 7, GCAL_TIME_FORMAT_24H, "17", 1707);
  assert_time (9, 7, GCAL_TIME_FORMAT_24H, "1743", 1743);
  /* The hours stay in the half of the day */
  assert_time (9, 0, GCAL_TIME_FORMAT_12H, "1230", 30);
  assert_time (21, 0, GCAL_TIME_FORMAT_12H, "1230", 1230);
  assert_time (21, 0, GCAL_TIME_FORMAT_12H, "03", 1500);
#else
  assert_time (9, 7, GCAL_TIME_FORMAT_24H, "17", 1707);
  assert_time (9, 7, GCAL_TIME_FORMAT_24H, "17 45", 1745);
  /* The hours stay in the half of the day */
  assert_time (9, 0, GCAL_TIME_FORMAT_12H, "12 30", 30);
  assert_time (21, 0, GCAL_TIME_FORMAT_12H, "12 30", 1230);
  assert_time (21, 0, GCAL_TIME_FORMAT_12H, "3", 1500);
#endif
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
#ifdef HAVE_PRIEL
  g_test_add_func ("/time-sheet/enter", time_sheet_enter);
#endif

  return g_test_run ();
}
