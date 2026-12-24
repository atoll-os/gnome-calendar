/* test-deleted-items.c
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

#include "gcal-deleted-items.h"
#include "gcal-stub-calendar.h"
#include "gcal-utils.h"

typedef struct
{
  GtkWidget         *window;
  GcalDeletedItems  *deleted;
  GString           *log;
} Fixture;

static void
on_remove_cb (GcalDeletedItems      *deleted,
              GcalEvent             *event,
              GcalRecurrenceModType  modifier,
              GString               *log)
{
  g_string_append_printf (log, "-%s", gcal_event_get_summary (event));
}

static void
on_restore_cb (GcalDeletedItems      *deleted,
               GcalEvent             *event,
               GcalRecurrenceModType  modifier,
               GString               *log)
{
  g_string_append_printf (log, "+%s", gcal_event_get_summary (event));
}

static void
add (Fixture     *fixture,
     const gchar *name)
{
  g_autoptr (ECalComponent) component = NULL;
  g_autoptr (GcalCalendar) calendar = NULL;
  g_autoptr (GcalEvent) event = NULL;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *string = NULL;

  string = g_strdup_printf ("BEGIN:VEVENT\nSUMMARY:%s\nUID:%s\nDTSTART:20180714T100000Z\nEND:VEVENT\n", name, name);
  component = e_cal_component_new_from_string (string);
  calendar = gcal_stub_calendar_new (NULL, &error);
  g_assert_no_error (error);
  event = gcal_event_new (calendar, component, &error);
  g_assert_no_error (error);

  gcal_deleted_items_add (fixture->deleted, G_OBJECT (event), GCAL_RECURRENCE_MOD_THIS_ONLY, name);
}

static void
wait_ms (guint ms)
{
  gint64 end = g_get_monotonic_time () + ms * 1000;

  while (g_get_monotonic_time () < end)
    {
      if (!g_main_context_iteration (NULL, FALSE))
        g_usleep (5000);
    }
}

/* A button that can be seen, by its label or icon */
static GtkWidget*
find_button (GtkWidget   *widget,
             const gchar *name)
{
  if (GTK_IS_BUTTON (widget) && gtk_widget_get_mapped (widget) &&
      (g_strcmp0 (gtk_button_get_label (GTK_BUTTON (widget)), name) == 0 ||
       g_strcmp0 (gtk_button_get_icon_name (GTK_BUTTON (widget)), name) == 0))
    return widget;

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child))
    {
      GtkWidget *found = find_button (child, name);

      if (found)
        return found;
    }

  return NULL;
}

static void
set_up (Fixture       *fixture,
        gconstpointer  data)
{
  GtkWidget *overlay;

  if (!gdk_display_get_default ())
    return;

  overlay = adw_toast_overlay_new ();
  adw_toast_overlay_set_child (ADW_TOAST_OVERLAY (overlay), gtk_label_new ("Events"));

  fixture->window = gtk_window_new ();
  gtk_window_set_default_size (GTK_WINDOW (fixture->window), 360, 300);
  gtk_window_set_child (GTK_WINDOW (fixture->window), overlay);
  gtk_window_present (GTK_WINDOW (fixture->window));

  fixture->log = g_string_new (NULL);
  fixture->deleted = gcal_deleted_items_new (ADW_TOAST_OVERLAY (overlay), 5);
  g_signal_connect (fixture->deleted, "remove", G_CALLBACK (on_remove_cb), fixture->log);
  g_signal_connect (fixture->deleted, "restore", G_CALLBACK (on_restore_cb), fixture->log);

  wait_ms (200);
}

static void
tear_down (Fixture       *fixture,
           gconstpointer  data)
{
  if (!fixture->window)
    return;

  g_clear_object (&fixture->deleted);
  gtk_window_destroy (GTK_WINDOW (fixture->window));
  g_string_free (fixture->log, TRUE);
}

#define SKIP_WITHOUT_DISPLAY(fixture)            \
  if (!(fixture)->window)                        \
    {                                            \
      g_test_skip ("There is no display");       \
      return;                                    \
    }

/*********************************************************************************************************************/

/* Deleting one more must not make the one before it final */
static void
deleted_items_undo_all (Fixture       *fixture,
                         gconstpointer  data)
{
  GtkWidget *undo;

  SKIP_WITHOUT_DISPLAY (fixture);

  add (fixture, "a");
  wait_ms (1000);
  add (fixture, "b");
  wait_ms (4500);

  /* Longer than the first toast alone would have been there */
  g_assert_cmpstr (fixture->log->str, ==, "");
  undo = find_button (fixture->window, "_Undo");
  g_assert_nonnull (undo);

  g_signal_emit_by_name (undo, "clicked");
  g_assert_cmpstr (fixture->log->str, ==, "+a+b");

  wait_ms (1500);
  g_assert_cmpstr (fixture->log->str, ==, "+a+b");
  g_assert_null (find_button (fixture->window, "_Undo"));
}

/*********************************************************************************************************************/

static void
deleted_items_remove (Fixture       *fixture,
                       gconstpointer  data)
{
  gint64 end;

  SKIP_WITHOUT_DISPLAY (fixture);

  add (fixture, "a");
  add (fixture, "b");

  /* As long as there is a button, nothing is final */
  end = g_get_monotonic_time () + 15 * G_USEC_PER_SEC;
  wait_ms (300);
  while (find_button (fixture->window, "_Undo") && g_get_monotonic_time () < end)
    {
      g_assert_cmpstr (fixture->log->str, ==, "");
      wait_ms (20);
    }
  wait_ms (1000);
  g_assert_cmpstr (fixture->log->str, ==, "-a-b");

  /* The next one is not mixed with them */
  add (fixture, "c");
  gcal_deleted_items_undo (fixture->deleted);
  g_assert_cmpstr (fixture->log->str, ==, "-a-b+c");
}

/*********************************************************************************************************************/

/* The toast is going away, but what waits for it is not final yet */
static void
deleted_items_add_late (Fixture       *fixture,
                        gconstpointer  data)
{
  GtkWidget *close;

  SKIP_WITHOUT_DISPLAY (fixture);

  add (fixture, "a");
  wait_ms (500);
  close = find_button (fixture->window, "window-close-symbolic");
  g_assert_nonnull (close);
  g_signal_emit_by_name (close, "clicked");
  wait_ms (100);

  add (fixture, "b");
  wait_ms (1500);
  g_assert_cmpstr (fixture->log->str, ==, "");
  g_assert_nonnull (find_button (fixture->window, "_Undo"));

  gcal_deleted_items_undo (fixture->deleted);
  g_assert_cmpstr (fixture->log->str, ==, "+a+b");
}

/*********************************************************************************************************************/

/* The window closes */
static void
deleted_items_close (Fixture       *fixture,
                      gconstpointer  data)
{
  SKIP_WITHOUT_DISPLAY (fixture);

  add (fixture, "a");
  add (fixture, "b");
  wait_ms (200);
  g_clear_object (&fixture->deleted);
  g_assert_cmpstr (fixture->log->str, ==, "-a-b");
}

/*********************************************************************************************************************/

gint
main (gint   argc,
      gchar *argv[])
{
  g_setenv ("TZ", "UTC", TRUE);

  g_test_init (&argc, &argv, NULL);

  if (gtk_init_check ())
    adw_init ();

  g_test_add ("/deleted-items/undo-all", Fixture, NULL, set_up, deleted_items_undo_all, tear_down);
  g_test_add ("/deleted-items/remove", Fixture, NULL, set_up, deleted_items_remove, tear_down);
  g_test_add ("/deleted-items/add-late", Fixture, NULL, set_up, deleted_items_add_late, tear_down);
  g_test_add ("/deleted-items/close", Fixture, NULL, set_up, deleted_items_close, tear_down);

  return g_test_run ();
}
