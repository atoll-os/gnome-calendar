/* test-window.c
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

/* The window of the application, and the page of an event in it, at the widths of a phone and of a desktop */

#include "config.h"

#include "gcal-application.h"
#include "gcal-event-details-page.h"
#include "gcal-stub-calendar.h"

#include <adwaita.h>
#include <glib/gi18n.h>
#include <locale.h>

#define EVENT                             \
  "BEGIN:VEVENT\n"                        \
  "SUMMARY:Dentist\n"                     \
  "UID:example@uid\n"                     \
  "DTSTAMP:20261201T000000Z\n"            \
  "DTSTART:20261224T090000Z\n"            \
  "DTEND:20261224T100000Z\n"              \
  "END:VEVENT\n"

static GtkWindow *window = NULL;

#define SKIP_WITHOUT_WINDOW()       \
  G_STMT_START {                    \
    if (!window)                    \
      {                             \
        g_test_skip ("No display"); \
        return;                     \
      }                             \
  } G_STMT_END

/*
 * Auxiliary methods
 */

static void
wait_ms (guint ms)
{
  g_autoptr (GMainLoop) loop = g_main_loop_new (NULL, FALSE);

  g_timeout_add_once (ms, (GSourceOnceFunc) g_main_loop_quit, loop);
  g_main_loop_run (loop);
}

static void
set_width (gint width)
{
  gtk_window_set_default_size (window, width, 780);

  /* The shadow is a part of it */
  for (guint i = 0; i < 50 && ABS (gtk_widget_get_width (GTK_WIDGET (window)) - width) > 60; i++)
    wait_ms (100);
  g_assert_cmpint (ABS (gtk_widget_get_width (GTK_WIDGET (window)) - width), <=, 60);
  wait_ms (300);
}

static void
collect (GtkWidget *widget,
         GType      type,
         GPtrArray *found)
{
  if (!gtk_widget_get_mapped (widget))
    return;

  if (G_TYPE_CHECK_INSTANCE_TYPE (widget, type))
    g_ptr_array_add (found, widget);

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child))
    collect (child, type, found);
}

#ifdef HAVE_PRIEL

static GtkWidget*
find_header_bar (GtkWidget *widget)
{
  g_autoptr (GPtrArray) bars = g_ptr_array_new ();

  collect (widget, ADW_TYPE_HEADER_BAR, bars);
  g_assert_cmpuint (bars->len, >, 0);

  return g_ptr_array_index (bars, bars->len - 1);
}

/* The title is not in one of the boxes at the ends */
static gboolean
is_at_an_end (GtkWidget *widget)
{
  for (; widget && !ADW_IS_HEADER_BAR (widget); widget = gtk_widget_get_parent (widget))
    {
      if (GTK_IS_BOX (widget) && (gtk_widget_has_css_class (widget, "start") || gtk_widget_has_css_class (widget, "end")))
        return TRUE;
    }

  return FALSE;
}

static void
assert_buttons (GtkWidget *widget,
                gint       size)
{
  g_autoptr (GPtrArray) buttons = g_ptr_array_new ();
  guint n = 0;

  collect (find_header_bar (widget), GTK_TYPE_BUTTON, buttons);

  for (guint i = 0; i < buttons->len; i++)
    {
      GtkWidget *button = g_ptr_array_index (buttons, i);
      graphene_rect_t bounds;

      if (!is_at_an_end (button))
        continue;

      g_assert_true (gtk_widget_compute_bounds (button, button, &bounds));
      g_test_message ("%d px: %s of %g × %g px",
                      gtk_widget_get_width (GTK_WIDGET (window)), gtk_widget_get_name (button),
                      bounds.size.width, bounds.size.height);
      g_assert_cmpfloat (bounds.size.height, ==, size);
      g_assert_cmpfloat (bounds.size.width, >=, size);
      n++;
    }

  g_assert_cmpuint (n, >, 0);
}

#endif

static GcalEvent*
create_event (void)
{
  g_autoptr (GcalCalendar) calendar = NULL;
  g_autoptr (GError) error = NULL;
  ECalComponent *component;
  GcalEvent *event;

  component = e_cal_component_new_from_string (EVENT);
  calendar = gcal_stub_calendar_new (NULL, &error);
  g_assert_no_error (error);

  event = gcal_event_new (calendar, component, &error);
  g_assert_no_error (error);
  g_object_unref (component);

  return event;
}

static AdwDialog*
open_event (void)
{
  g_autoptr (GcalEvent) event = create_event ();
  GtkWidget *page = g_object_new (GCAL_TYPE_EVENT_DETAILS_PAGE, NULL);
  AdwDialog *dialog = adw_dialog_new ();

  gcal_event_details_page_set_event (GCAL_EVENT_DETAILS_PAGE (page), event);
  adw_dialog_set_child (dialog, page);
  adw_dialog_present (dialog, GTK_WIDGET (window));
  wait_ms (600);

  return dialog;
}

static void
close_dialog (AdwDialog *dialog)
{
  adw_dialog_force_close (dialog);
  wait_ms (400);
}

/*********************************************************************************************************************/

#ifdef HAVE_PRIEL

/* 44 px for a finger, the usual size in a wide window, and back */
static void
window_header_buttons (void)
{
  const struct {
    gint width;
    gint size;
  } sizes[] = { { 360, 44 }, { 800, 34 }, { 360, 44 }, { 1200, 34 }, { 360, 44 } };

  SKIP_WITHOUT_WINDOW ();

  for (size_t i = 0; i < G_N_ELEMENTS (sizes); i++)
    {
      set_width (sizes[i].width);
      assert_buttons (GTK_WIDGET (window), sizes[i].size);
    }
}

/*********************************************************************************************************************/

/* A dialog follows the window, also while it is open */
static void
window_dialog_buttons (void)
{
  AdwDialog *dialog;

  SKIP_WITHOUT_WINDOW ();

  set_width (360);
  dialog = open_event ();
  assert_buttons (GTK_WIDGET (dialog), 44);
  set_width (800);
  assert_buttons (GTK_WIDGET (dialog), 34);
  set_width (360);
  assert_buttons (GTK_WIDGET (dialog), 44);
  close_dialog (dialog);
}

#endif

/*********************************************************************************************************************/

/* A label has a text cursor while it has the focus */
static void
window_no_cursor_in_title (void)
{
  g_autoptr (GPtrArray) labels = g_ptr_array_new ();
  AdwDialog *dialog;
  gboolean found = FALSE;

  SKIP_WITHOUT_WINDOW ();

  set_width (360);
  dialog = open_event ();

  collect (GTK_WIDGET (dialog), GTK_TYPE_LABEL, labels);
  for (guint i = 0; i < labels->len; i++)
    {
      GtkLabel *label = g_ptr_array_index (labels, i);

      if (g_strcmp0 (gtk_label_get_label (label), "Dentist") != 0)
        continue;

      found = TRUE;
      g_assert_true (gtk_label_get_selectable (label));
      /* What a tap does */
      gtk_widget_grab_focus (GTK_WIDGET (label));
      g_assert_true (gtk_window_get_focus (window) != GTK_WIDGET (label));
    }

  g_assert_true (found);
  close_dialog (dialog);
}

/*********************************************************************************************************************/

/* The only button with an icon and no tooltip, so its name matters */
static void
window_close_translated (void)
{
  g_autoptr (GPtrArray) buttons = g_ptr_array_new ();
  GtkWidget *close = NULL;
  AdwDialog *dialog;

  SKIP_WITHOUT_WINDOW ();

  if (g_strcmp0 (dgettext ("libadwaita", "Close"), "Schließen") != 0)
    {
      g_test_skip ("No German here");
      return;
    }

  set_width (360);
  dialog = open_event ();
  collect (GTK_WIDGET (dialog), GTK_TYPE_BUTTON, buttons);
  for (guint i = 0; i < buttons->len; i++)
    {
      if (gtk_widget_has_css_class (g_ptr_array_index (buttons, i), "close"))
        close = g_ptr_array_index (buttons, i);
    }

  g_assert_nonnull (close);
  gtk_test_accessible_assert_property (close, GTK_ACCESSIBLE_PROPERTY_LABEL, "Schließen");
  gtk_test_accessible_assert_property (close, GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, "Fenster schließen");
  close_dialog (dialog);
}

/*********************************************************************************************************************/

gint
main (gint   argc,
      gchar *argv[])
{
  const gchar *locales[] = { "de_DE.UTF-8", "en_US.UTF-8", "C.UTF-8" };
  const gchar *domains[] = { "Adwaita", "GLib", "GLib-GIO", "GLib-GObject", "Gtk" };
  g_autoptr (GcalApplication) application = NULL;
  g_autofree gchar *locale_dir = NULL;
  g_autofree gchar *home = NULL;
  g_autoptr (GError) error = NULL;
  gint status;

  g_setenv ("TZ", "UTC", TRUE);
  g_setenv ("GTK_A11Y", "test", TRUE);
  g_setenv ("ADW_DISABLE_PORTAL", "1", TRUE);
  g_setenv ("LANGUAGE", "de", TRUE);

  /* No calendars of whoever runs this */
  home = g_dir_make_tmp ("gcal-test-XXXXXX", &error);
  g_assert_no_error (error);
  g_setenv ("XDG_DATA_HOME", home, TRUE);
  g_setenv ("XDG_CONFIG_HOME", home, TRUE);
  g_setenv ("XDG_CACHE_HOME", home, TRUE);

  /* The C locale has no translations. GTK reads it from the environment again */
  for (size_t i = 0; i < G_N_ELEMENTS (locales); i++)
    {
      g_setenv ("LC_ALL", locales[i], TRUE);
      if (setlocale (LC_ALL, ""))
        break;
    }

  g_test_init (&argc, &argv, NULL);
  /* A build has not got all the services of a session, and a stub of a calendar has no client: both are missed */
  g_log_set_always_fatal (G_LOG_LEVEL_ERROR);
  for (size_t i = 0; i < G_N_ELEMENTS (domains); i++)
    g_log_set_fatal_mask (domains[i], G_LOG_LEVEL_CRITICAL | G_LOG_LEVEL_ERROR);

  locale_dir = g_test_build_filename (G_TEST_BUILT, "..", "po", NULL);
  bindtextdomain (GETTEXT_PACKAGE, locale_dir);
  bind_textdomain_codeset (GETTEXT_PACKAGE, "UTF-8");
  textdomain (GETTEXT_PACKAGE);

  if (gtk_init_check ())
    {
      g_autoptr (GSettings) settings = g_settings_new ("org.gnome.calendar");

      /* In memory. It starts like on a phone */
      g_settings_set_boolean (settings, "window-maximized", FALSE);
      g_settings_set (settings, "window-size", "(ii)", 360, 780);

      application = gcal_application_new ();
      g_application_set_flags (G_APPLICATION (application), G_APPLICATION_NON_UNIQUE);
      g_application_set_default (G_APPLICATION (application));
      g_application_register (G_APPLICATION (application), NULL, &error);
      g_assert_no_error (error);

      g_object_set (gtk_settings_get_default (),
                    "gtk-decoration-layout", ":close",
                    "gtk-enable-animations", FALSE,
                    NULL);
      g_application_activate (G_APPLICATION (application));
      window = gtk_application_get_active_window (GTK_APPLICATION (application));
      g_assert_nonnull (window);
      wait_ms (500);
    }

#ifdef HAVE_PRIEL
  g_test_add_func ("/window/header-buttons", window_header_buttons);
  g_test_add_func ("/window/dialog-buttons", window_dialog_buttons);
#endif
  g_test_add_func ("/window/no-cursor-in-title", window_no_cursor_in_title);
  g_test_add_func ("/window/close-translated", window_close_translated);

  status = g_test_run ();

  if (window)
    gtk_window_destroy (window);

  return status;
}
