/* test-event-details.c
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
 */

#include "gcal-event-details-page.h"
#include "gcal-stub-calendar.h"
#include "gcal-utils.h"

static GcalEvent*
create_event (const gchar *lines)
{
  g_autoptr (ECalComponent) component = NULL;
  g_autoptr (GcalCalendar) calendar = NULL;
  g_autoptr (GError) error = NULL;
  g_autofree gchar *string = NULL;
  GcalEvent *event;

  string = g_strconcat ("BEGIN:VEVENT\nSUMMARY:Stub event\nUID:example@uid\n", lines, "END:VEVENT\n", NULL);
  component = e_cal_component_new_from_string (string);
  calendar = gcal_stub_calendar_new (NULL, &error);
  g_assert_no_error (error);

  event = gcal_event_new (calendar, component, &error);
  g_assert_no_error (error);

  return event;
}

static void
assert_schedule (const gchar    *lines,
                 GcalTimeFormat  time_format,
                 const gchar    *expected)
{
  g_autoptr (GcalEvent) event = create_event (lines);
  g_autofree gchar *schedule = gcal_event_details_format_schedule (event, time_format);

  g_assert_cmpstr (schedule, ==, expected);
}

static void
assert_recurrence (const gchar *rule,
                   const gchar *expected)
{
  g_autofree gchar *lines = g_strconcat ("DTSTART:20180714T100000Z\nDTEND:20180714T110000Z\n", rule, NULL);
  g_autoptr (GcalEvent) event = create_event (lines);
  g_autofree gchar *recurrence = gcal_event_details_format_recurrence (event);

  g_assert_cmpstr (recurrence, ==, expected);
}

/*********************************************************************************************************************/

static void
event_details_schedule (void)
{
  assert_schedule ("DTSTART:20180714T170000Z\nDTEND:20180714T183000Z\n",
                   GCAL_TIME_FORMAT_24H,
                   "Saturday, July 14, 2018\n17:00 – 18:30");
  assert_schedule ("DTSTART:20180714T170000Z\nDTEND:20180714T183000Z\n",
                   GCAL_TIME_FORMAT_12H,
                   "Saturday, July 14, 2018\n05:00 pm – 06:30 pm");
  assert_schedule ("DTSTART:20180714T170000Z\nDTEND:20180714T170000Z\n",
                   GCAL_TIME_FORMAT_24H,
                   "Saturday, July 14, 2018\n17:00");
  assert_schedule ("DTSTART:20180714T220000Z\nDTEND:20180715T010000Z\n",
                   GCAL_TIME_FORMAT_24H,
                   "Saturday, July 14, 2018, 22:00 –\nSunday, July 15, 2018, 01:00");
}

/*********************************************************************************************************************/

static void
event_details_schedule_all_day (void)
{
  assert_schedule ("DTSTART;VALUE=DATE:20231108\nDTEND;VALUE=DATE:20231109\n",
                   GCAL_TIME_FORMAT_24H,
                   "Wednesday, November 8, 2023\nAll day");
  /* The end of an event is the first day without it */
  assert_schedule ("DTSTART;VALUE=DATE:20231108\nDTEND;VALUE=DATE:20231111\n",
                   GCAL_TIME_FORMAT_24H,
                   "Wednesday, November 8, 2023 –\nFriday, November 10, 2023");
  assert_schedule ("DTSTART;VALUE=DATE:20231108\n",
                   GCAL_TIME_FORMAT_24H,
                   "Wednesday, November 8, 2023\nAll day");
}

/*********************************************************************************************************************/

static void
event_details_recurrence (void)
{
  assert_recurrence ("", NULL);
  assert_recurrence ("RRULE:FREQ=DAILY\n", "Daily");
  assert_recurrence ("RRULE:FREQ=YEARLY\n", "Yearly");
  assert_recurrence ("RRULE:FREQ=WEEKLY;COUNT=3\n", "Weekly, 3 times");
  assert_recurrence ("RRULE:FREQ=MONTHLY;UNTIL=20190101T000000Z\n", "Monthly, until 01/01/19");
  assert_recurrence ("RRULE:FREQ=WEEKLY;BYDAY=SA\n", "Weekly");
  assert_recurrence ("RRULE:FREQ=WEEKLY;BYDAY=MO,TU,WE,TH,FR\n", "Monday – Friday");
  assert_recurrence ("RRULE:FREQ=WEEKLY;BYDAY=TU,SA\n", "By a custom rule");
  assert_recurrence ("RRULE:FREQ=WEEKLY;INTERVAL=2\n", "By a custom rule");
}

/*********************************************************************************************************************/

static void
event_details_notes (void)
{
  const struct {
    const gchar *notes;
    const gchar *markup;
    const gchar *text;
  } notes[] = {
    { "", "", "" },
    { "Salt & pepper < 3", "Salt &amp; pepper &lt; 3", "Salt & pepper < 3" },
    { "Ask <name> or <mara@example.org>",
      "Ask &lt;name&gt; or &lt;mara@example.org&gt;",
      "Ask <name> or <mara@example.org>" },
    { "one\n\n\n two", "one\n\n\n two", "one\n\n\n two" },
    { "a\001b\302", "a&#x1;b\357\277\275", "a\001b\357\277\275" },

    /* Addresses in plain text */
    { "See https://example.org/a?b=1&c=2.",
      "See <a href=\"https://example.org/a?b=1&amp;c=2\">https://example.org/a?b=1&amp;c=2</a>.",
      "See https://example.org/a?b=1&c=2." },
    { "See \"https://example.org\"",
      "See &quot;<a href=\"https://example.org\">https://example.org</a>&quot;",
      "See \"https://example.org\"" },
    { "See 'https://example.org', now",
      "See &apos;<a href=\"https://example.org\">https://example.org</a>&apos;, now",
      "See 'https://example.org', now" },
    { "„https://example.org“",
      "„<a href=\"https://example.org\">https://example.org</a>“",
      "„https://example.org“" },
    { "<https://example.org/x>",
      "&lt;<a href=\"https://example.org/x\">https://example.org/x</a>&gt;",
      "<https://example.org/x>" },

    /* Styles, also where tags do not match */
    { "<b>Bring</b> cake", "<b>Bring</b> cake", "Bring cake" },
    { "<b>Bring cake", "<b>Bring cake</b>", "Bring cake" },
    { "Bring</b> <i>one<b>two</i>three", "Bring <i>one</i><b><i>two</i></b><b>three</b>", "Bring onetwothree" },

    /* Links, as online calendars write them */
    { "See <a href=\"https://example.org\">here</a>", "See <a href=\"https://example.org\">here</a>", "See here" },
    { "<a href=\"https://example.org/x\" id=\"ow1\" __is_owner=\"true\">x</a>",
      "<a href=\"https://example.org/x\">x</a>",
      "x" },
    { "<a target=\"_blank\" HREF='https://example.org/?a=1&amp;b=\"2\"'>x <b>y</b></a> z",
      "<a href=\"https://example.org/?a=1&amp;b=&quot;2&quot;\">x <b>y</b></a> z",
      "x y z" },
    { "<a href=\"https://example.org\">https://example.org</a>",
      "<a href=\"https://example.org\">https://example.org</a>",
      "https://example.org" },
    { "<a href=\"mailto:mara@example.org\">Mara</a>", "<a href=\"mailto:mara@example.org\">Mara</a>", "Mara" },
    { "<a href=\"javascript:alert(1)\">x</a> <a href=\"file:///etc\">y</a> <a name=\"z\">z</a>", "x y z", "x y z" },
    { "<a href=\"https://example.org\">one <a href=\"https://example.org/2\">two",
      "<a href=\"https://example.org\">one </a><a href=\"https://example.org/2\">two</a>",
      "one two" },

    /* Lines */
    { "one<br>two<BR/><br />three", "one\ntwo\n\nthree", "one\ntwo\n\nthree" },
    { "<html-blob><p>one</p>\n<p class=\"x\">two</p></html-blob>", "one\ntwo", "one\ntwo" },
    { "<div>one<div><span style=\"color: red\">two</span></div></div>three", "one\ntwo\nthree", "one\ntwo\nthree" },
    { "Bring:<ul>\n<li>cake</li>\n<li><p>tea &amp; milk</p></li></ul>Bye",
      "Bring:\n• cake\n• tea &amp; milk\nBye",
      "Bring:\n• cake\n• tea & milk\nBye" },
    { "<style>p { color: red }</style><!-- <b> --><p>one&nbsp;&lt;b&gt;&#39;&#x20AC;&#0;</p>",
      "one &lt;b&gt;&apos;€&amp;#0;",
      "one <b>'€&#0;" },
    { "<p><br></p>", "", "" },
  };
  g_autoptr (GtkLabel) label = NULL;

  /* Only a label knows what a label takes */
  if (gdk_display_get_default ())
    label = g_object_ref_sink (GTK_LABEL (gtk_label_new (NULL)));

  for (size_t i = 0; i < G_N_ELEMENTS (notes); i++)
    {
      g_autofree gchar *markup = gcal_event_details_format_notes (notes[i].notes);

      g_assert_cmpstr (markup, ==, notes[i].markup);

      if (label)
        {
          gtk_label_set_text (label, "The notes of another event");
          gtk_label_set_markup (label, markup);
          g_assert_cmpstr (gtk_label_get_text (label), ==, notes[i].text);
        }
    }
}

/*********************************************************************************************************************/

static void
event_details_notes_of_two_events (void)
{
  g_autoptr (GtkLabel) label = NULL;

  if (!gdk_display_get_default ())
    {
      g_test_skip ("No display");
      return;
    }

  label = g_object_ref_sink (GTK_LABEL (gtk_label_new (NULL)));

  gcal_event_details_show_notes (label, "Private");
  g_assert_cmpstr (gtk_label_get_text (label), ==, "Private");

  gcal_event_details_show_notes (label, "<a href=\"https://example.org/x\" id=\"ow1\">Agenda</a>");
  g_assert_cmpstr (gtk_label_get_text (label), ==, "Agenda");

  gcal_event_details_show_notes (label, "See \"https://example.org\"");
  g_assert_cmpstr (gtk_label_get_text (label), ==, "See \"https://example.org\"");

  gcal_event_details_show_notes (label, "");
  g_assert_cmpstr (gtk_label_get_text (label), ==, "");
}

/*********************************************************************************************************************/

gint
main (gint   argc,
      gchar *argv[])
{
  g_setenv ("TZ", "UTC", TRUE);

  /* There is no session bus where packages are built */
  g_setenv ("GTK_A11Y", "none", TRUE);

  g_test_init (&argc, &argv, NULL);

  /* Only labels need a display */
  gtk_init_check ();

  g_test_add_func ("/event-details/schedule", event_details_schedule);
  g_test_add_func ("/event-details/schedule/all-day", event_details_schedule_all_day);
  g_test_add_func ("/event-details/recurrence", event_details_recurrence);
  g_test_add_func ("/event-details/notes", event_details_notes);
  g_test_add_func ("/event-details/notes/two-events", event_details_notes_of_two_events);

  return g_test_run ();
}
