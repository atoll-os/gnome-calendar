/* test-compact-month.c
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

#include "gcal-compact-month.h"
#include "gcal-compact-month-day.h"
#include "gcal-event.h"
#include "gcal-stub-calendar.h"
#include "gcal-timeline-subscriber.h"
#include "gcal-utils.h"
#include "gcal-view.h"

#include <adwaita.h>
#include <locale.h>

static GtkWidget*
create_month (gint year,
              gint month,
              gint day)
{
  g_autoptr (GDateTime) date = g_date_time_new_local (year, month, day, 0, 0, 0);
  GtkWidget *widget = g_object_ref_sink (gcal_compact_month_new ());

  gcal_view_set_date (GCAL_VIEW (widget), date);

  return widget;
}

static void
assert_date (GDateTime   *date,
             const gchar *expected)
{
  g_autofree gchar *text = g_date_time_format (date, "%Y-%m-%d");

  g_assert_cmpstr (text, ==, expected);
}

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
has_date (GtkWidget     *widget,
          gconstpointer  data)
{
  g_autofree gchar *date = g_date_time_format (gcal_compact_month_day_get_date (GCAL_COMPACT_MONTH_DAY (widget)), "%F");

  return g_str_equal (date, data);
}

static void
add_event (GListStore   *events,
           GcalCalendar *calendar,
           const gchar  *uid,
           const gchar  *start,
           const gchar  *end)
{
  g_autoptr (ECalComponent) component = NULL;
  g_autoptr (GcalEvent) event = NULL;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *string = NULL;

  string = g_strdup_printf ("BEGIN:VEVENT\nUID:%s\nSUMMARY:Stub\nDTSTART%s\nDTEND%s\nEND:VEVENT\n", uid, start, end);
  component = e_cal_component_new_from_string (string);
  event = gcal_event_new (calendar, component, &error);
  g_assert_no_error (error);

  g_list_store_append (events, event);
}

static void
assert_day (GtkWidget   *month,
            const gchar *date,
            guint        n_dots,
            const gchar *description)
{
  GtkWidget *day = find_widget (month, GCAL_TYPE_COMPACT_MONTH_DAY, has_date, date);
  g_autofree gchar *text = NULL;

  g_assert_nonnull (day);
  text = gcal_compact_month_day_describe (GCAL_COMPACT_MONTH_DAY (day));

  g_assert_cmpstr (text, ==, description);
  g_assert_cmpuint (gcal_compact_month_day_get_n_dots (GCAL_COMPACT_MONTH_DAY (day)), ==, n_dots);
}

/*********************************************************************************************************************/

static void
compact_month_swipe (void)
{
  g_autoptr (GtkWidget) month = create_month (2018, 1, 31);
  g_autoptr (GDateTime) next = NULL;
  g_autoptr (GDateTime) previous = NULL;

  /* The first of the month, there is no February 31 */
  next = gcal_view_get_next_date (GCAL_VIEW (month));
  assert_date (next, "2018-02-01");
  previous = gcal_view_get_previous_date (GCAL_VIEW (month));
  assert_date (previous, "2017-12-01");
}

/*********************************************************************************************************************/

static void
compact_month_swipe_collapsed (void)
{
  g_autoptr (GtkWidget) month = create_month (2018, 1, 31);
  g_autoptr (GDateTime) next = NULL;
  g_autoptr (GDateTime) previous = NULL;

  gcal_compact_month_set_collapsed (GCAL_COMPACT_MONTH (month), TRUE);
  g_assert_true (gcal_compact_month_get_collapsed (GCAL_COMPACT_MONTH (month)));

  next = gcal_view_get_next_date (GCAL_VIEW (month));
  assert_date (next, "2018-02-07");
  previous = gcal_view_get_previous_date (GCAL_VIEW (month));
  assert_date (previous, "2018-01-24");
}

/*********************************************************************************************************************/

static void
compact_month_events (void)
{
  g_autoptr (GtkWidget) month = create_month (2018, 7, 10);
  g_autoptr (GListStore) events = g_list_store_new (GCAL_TYPE_EVENT);
  g_autoptr (GcalCalendar) calendar = NULL;
  g_autoptr (GcalCalendar) other_calendar = NULL;
  g_autoptr (GcalEvent) event = NULL;
  g_autoptr (GcalEvent) found = NULL;
  g_autoptr (GError) error = NULL;

  calendar = gcal_stub_calendar_new (NULL, &error);
  g_assert_no_error (error);
  gcal_calendar_set_color (calendar, &(GdkRGBA) { 1, 0, 0, 1 });
  other_calendar = gcal_stub_calendar_new (NULL, &error);
  g_assert_no_error (error);
  gcal_calendar_set_color (other_calendar, &(GdkRGBA) { 0, 0, 1, 1 });

  /* The end of an all-day event is the first day without it */
  add_event (events, calendar, "trip", ";VALUE=DATE:20180714", ";VALUE=DATE:20180716");
  /* An event that ends at midnight is not on the next day */
  add_event (events, calendar, "party", ":20180717T200000Z", ":20180718T000000Z");
  add_event (events, calendar, "night", ":20180718T220000Z", ":20180719T010000Z");
  add_event (events, other_calendar, "lunch", ":20180719T100000Z", ":20180719T110000Z");
  add_event (events, other_calendar, "dinner", ":20180719T180000Z", ":20180719T190000Z");
  /* From the month before to the one after */
  add_event (events, calendar, "long", ";VALUE=DATE:20180830", ";VALUE=DATE:20181001");

  GCAL_TIMELINE_SUBSCRIBER_GET_IFACE (month)->set_model (GCAL_TIMELINE_SUBSCRIBER (month), G_LIST_MODEL (events));
  while (g_main_context_iteration (NULL, FALSE));

  assert_day (month, "2018-07-13", 0, "Friday July 13");
  assert_day (month, "2018-07-14", 1, "Saturday July 14, 1 event");
  assert_day (month, "2018-07-15", 1, "Sunday July 15, 1 event");
  assert_day (month, "2018-07-16", 0, "Monday July 16");
  assert_day (month, "2018-07-17", 1, "Tuesday July 17, 1 event");
  assert_day (month, "2018-07-18", 1, "Wednesday July 18, 1 event");
  /* One dot per calendar, but all events count */
  assert_day (month, "2018-07-19", 2, "Thursday July 19, 3 events");
  assert_day (month, "2018-08-31", 1, "Friday August 31, 1 event");

  event = g_list_model_get_item (G_LIST_MODEL (events), 3);
  found = gcal_compact_month_find_event (GCAL_COMPACT_MONTH (month), gcal_event_get_uid (event));
  g_assert_true (found == event);
  g_assert_null (gcal_compact_month_find_event (GCAL_COMPACT_MONTH (month), "unknown"));

  g_list_store_remove_all (events);
  while (g_main_context_iteration (NULL, FALSE));

  assert_day (month, "2018-07-19", 0, "Thursday July 19");
}

/*********************************************************************************************************************/

static void
compact_month_focus_during_slide (void)
{
  g_autoptr (GDateTime) date = g_date_time_new_local (2018, 6, 5, 0, 0, 0);
  g_autoptr (GtkWidget) month = create_month (2018, 7, 10);
  GtkWidget *window;

  window = gtk_window_new ();
  gtk_window_set_child (GTK_WINDOW (window), month);
  gtk_window_present (GTK_WINDOW (window));
  while (!gtk_widget_get_mapped (month))
    g_main_context_iteration (NULL, TRUE);

  g_assert_true (gtk_widget_grab_focus (month));

  /* The selected day is before all the days of the page that slides out */
  gcal_view_set_date (GCAL_VIEW (month), date);
  gtk_widget_grab_focus (month);
  assert_date (gcal_view_get_date (GCAL_VIEW (month)), "2018-06-05");
  g_assert_true (has_date (gtk_root_get_focus (GTK_ROOT (window)), "2018-06-05"));

  gtk_window_destroy (GTK_WINDOW (window));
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

  /* Without a bus there is a warning that the portal's first weekday is unknown */
  g_log_set_always_fatal (G_LOG_FATAL_MASK | G_LOG_LEVEL_CRITICAL);

  /* Meson takes 77 for a skipped test */
  if (!gtk_init_check ())
    return 77;

  adw_init ();

  g_test_add_func ("/compact-month/swipe", compact_month_swipe);
  g_test_add_func ("/compact-month/swipe/collapsed", compact_month_swipe_collapsed);
  g_test_add_func ("/compact-month/events", compact_month_events);
  g_test_add_func ("/compact-month/focus-during-slide", compact_month_focus_during_slide);

  return g_test_run ();
}
