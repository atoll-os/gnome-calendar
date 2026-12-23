/* gcal-event-details-page.c
 *
 * Copyright 2026 Zelda Ahmed <zoeyahmed10@proton.me>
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

/**
 * GcalEventDetailsPage:
 *
 * Shows an event and offers to edit or to delete it. The page of the event
 * dialog in a narrow window, where a popover next to the event has no room.
 */

#define G_LOG_DOMAIN "GcalEventDetailsPage"

#include "config.h"

#include "gcal-alarm-row.h"
#include "gcal-application.h"
#include "gcal-context.h"
#include "gcal-event-details-page.h"
#include "gcal-utils.h"

#include <glib/gi18n.h>
#include <libsoup/soup.h>

struct _GcalEventDetailsPage
{
  AdwNavigationPage   parent_instance;

  GtkWidget          *attendees_row;
  GtkImage           *calendar_color;
  GtkWidget          *calendar_row;
  GtkWidget          *edit_button;
  GtkWidget          *export_button;
  GtkWidget          *location_row;
  GtkWidget          *meeting_row;
  GtkWidget          *notes_box;
  GtkLabel           *notes_label;
  GtkWidget          *recurrence_row;
  GtkWidget          *reminders_row;
  GtkLabel           *schedule_label;
  GtkLabel           *summary_label;
  AdwToolbarView     *toolbar_view;

  GcalEvent          *event;
  gchar              *meeting_url;
};

G_DEFINE_FINAL_TYPE (GcalEventDetailsPage, gcal_event_details_page, ADW_TYPE_NAVIGATION_PAGE)


/*
 * Auxiliary methods
 */

static gchar*
format_day (GDateTime *date)
{
  g_autoptr (GDateTime) now = g_date_time_new_now_local ();

  if (g_date_time_get_year (now) == g_date_time_get_year (date))
    /*
     * Translators: %A is the full day name, %B is the month name
     * and %d is the day of the month as a number between 0 and 31.
     * More formats can be found on the doc:
     * https://docs.gtk.org/glib/method.DateTime.format.html
     */
    return g_date_time_format (date, _("%A %B %d"));
  else
    /*
     * Translators: %A is the full day name, %B is the month name, %-d is the
     * day of the month as a number between 1 and 31, and %Y is the year. This
     * format string results in dates like "Thursday, November 21, 2024".
     * More formats can be found on the doc:
     * https://docs.gtk.org/glib/method.DateTime.format.html
     */
    return g_date_time_format (date, _("%A, %B %-d, %Y"));
}

static gchar*
format_time (GDateTime      *date,
             GcalTimeFormat  time_format)
{
  return g_date_time_format (date, time_format == GCAL_TIME_FORMAT_24H ? "%R" : "%I:%M %P");
}

static gboolean
is_web_address (const gchar *text)
{
  g_autoptr (GUri) uri = NULL;

  uri = g_uri_parse (text, SOUP_HTTP_URI_FLAGS | G_URI_FLAGS_PARSE_RELAXED, NULL);

  return uri && (g_str_equal (g_uri_get_scheme (uri), "http") || g_str_equal (g_uri_get_scheme (uri), "https"));
}

/* GcalRecurrence knows neither intervals nor several days of the week */
static gboolean
has_custom_rule (GcalEvent *event)
{
  ICalComponent *component;
  ICalRecurrence *rule;
  ICalProperty *property;
  gboolean custom;

  component = e_cal_component_get_icalcomponent (gcal_event_get_component (event));
  property = i_cal_component_get_first_property (component, I_CAL_RRULE_PROPERTY);

  if (!property)
    return FALSE;

  rule = i_cal_property_get_rrule (property);

  custom = i_cal_recurrence_get_interval (rule) > 1 ||
           (gcal_event_get_recurrence (event)->frequency == GCAL_RECURRENCE_WEEKLY &&
            i_cal_recurrence_get_by_day (rule, 0) != I_CAL_RECURRENCE_ARRAY_MAX &&
            i_cal_recurrence_get_by_day (rule, 1) != I_CAL_RECURRENCE_ARRAY_MAX);

  g_object_unref (rule);
  g_object_unref (property);

  return custom;
}

static void
set_row_text (GtkWidget   *row,
              const gchar *text)
{
  gtk_widget_set_visible (row, text && *text);
  adw_action_row_set_subtitle (ADW_ACTION_ROW (row), text ? text : "");
}

static void
update_reminders (GcalEventDetailsPage *self)
{
  g_autoptr (GPtrArray) lines = NULL;
  g_autofree gchar *text = NULL;
  g_autoptr (GList) alarms = NULL;

  lines = g_ptr_array_new_with_free_func (g_free);
  alarms = gcal_event_get_alarms (self->event);

  for (GList *l = alarms; l; l = l->next)
    {
      gchar *line = gcal_alarm_row_format_alarm (l->data);

      if (line)
        g_ptr_array_add (lines, line);
    }

  g_ptr_array_add (lines, NULL);
  text = g_strjoinv ("\n", (gchar **) lines->pdata);
  set_row_text (self->reminders_row, text);
}

static void
update_schedule (GcalEventDetailsPage *self)
{
  GcalContext *context = gcal_application_get_context (GCAL_DEFAULT_APPLICATION);
  g_autofree gchar *schedule = NULL;

  if (!self->event)
    return;

  schedule = gcal_event_details_format_schedule (self->event, gcal_context_get_time_format (context));
  gtk_label_set_label (self->schedule_label, schedule);
}

/* Collects the markup of notes. Tags are written around each piece of text, so that they always match */
typedef struct
{
  GString            *markup;
  GRegex             *links;

  guint               bold;
  guint               italic;
  guint               underline;
  guint               strikethrough;

  /* The link that is open, and where it begins in the markup */
  gchar              *href;
  gsize               href_start;

  /* Line breaks to write before the next text */
  guint               n_breaks;
  gboolean            after_block;
  gboolean            after_bullet;
} NotesWriter;

static void
write_link (GString     *markup,
            const gchar *href,
            const gchar *content)
{
  g_autofree gchar *escaped = g_markup_escape_text (href, -1);

  g_string_append_printf (markup, "<a href=\"%s\">%s</a>", escaped, content);
}

static void
write_text (NotesWriter *writer,
            const gchar *text)
{
  g_autoptr (GMatchInfo) match = NULL;
  gint position = 0;

  if (!*text)
    return;

  if (writer->bold > 0)
    g_string_append (writer->markup, "<b>");
  if (writer->italic > 0)
    g_string_append (writer->markup, "<i>");
  if (writer->underline > 0)
    g_string_append (writer->markup, "<u>");
  if (writer->strikethrough > 0)
    g_string_append (writer->markup, "<s>");

  /* Look for addresses before escaping, "&quot;" is not a part of them */
  if (!writer->href)
    {
      for (g_regex_match (writer->links, text, 0, &match); g_match_info_matches (match); g_match_info_next (match, NULL))
        {
          g_autofree gchar *address = g_match_info_fetch (match, 0);
          g_autofree gchar *content = g_markup_escape_text (address, -1);
          g_autofree gchar *before = NULL;
          gint start, end;

          g_match_info_fetch_pos (match, 0, &start, &end);
          before = g_markup_escape_text (text + position, start - position);
          g_string_append (writer->markup, before);
          write_link (writer->markup, address, content);
          position = end;
        }
    }

  if (text[position])
    {
      g_autofree gchar *after = g_markup_escape_text (text + position, -1);

      g_string_append (writer->markup, after);
    }

  if (writer->strikethrough > 0)
    g_string_append (writer->markup, "</s>");
  if (writer->underline > 0)
    g_string_append (writer->markup, "</u>");
  if (writer->italic > 0)
    g_string_append (writer->markup, "</i>");
  if (writer->bold > 0)
    g_string_append (writer->markup, "</b>");
}

static gchar*
decode_entities (const gchar *text)
{
  const struct {
    const gchar *name;
    const gchar *text;
  } entities[] = {
    { "&amp;", "&" },
    { "&lt;", "<" },
    { "&gt;", ">" },
    { "&quot;", "\"" },
    { "&apos;", "'" },
    { "&nbsp;", " " },
  };
  GString *decoded = g_string_new (NULL);

  while (*text)
    {
      gboolean found = FALSE;

      for (size_t i = 0; i < G_N_ELEMENTS (entities) && !found; i++)
        {
          if (g_str_has_prefix (text, entities[i].name))
            {
              g_string_append (decoded, entities[i].text);
              text += strlen (entities[i].name);
              found = TRUE;
            }
        }

      if (!found && g_str_has_prefix (text, "&#"))
        {
          gboolean hexadecimal = text[2] == 'x' || text[2] == 'X';
          const gchar *digits = text + (hexadecimal ? 3 : 2);
          gchar *end = NULL;
          guint64 character = 0;

          if (g_ascii_isxdigit (*digits))
            character = g_ascii_strtoull (digits, &end, hexadecimal ? 16 : 10);

          if (character > 0 && character <= 0x10ffff && *end == ';' && g_unichar_validate (character))
            {
              g_string_append_unichar (decoded, character == 0xa0 ? ' ' : character);
              text = end + 1;
              found = TRUE;
            }
        }

      if (!found)
        g_string_append_c (decoded, *text++);
    }

  return g_string_free (decoded, FALSE);
}

static void
begin_block (NotesWriter *writer)
{
  if (writer->after_bullet)
    return;

  writer->n_breaks = MAX (writer->n_breaks, 1);
  writer->after_block = TRUE;
}

static void
write_html_text (NotesWriter *writer,
                 const gchar *text,
                 gssize       length)
{
  g_autofree gchar *raw = length < 0 ? g_strdup (text) : g_strndup (text, length);
  g_autofree gchar *decoded = decode_entities (raw);
  g_auto (GStrv) lines = NULL;

  g_strdelimit (decoded, "\r", ' ');
  lines = g_strsplit (decoded, "\n", -1);

  for (size_t i = 0; lines[i]; i++)
    {
      const gchar *line = lines[i];

      /* Online calendars mean a line break by it, but not next to a tag that is one already */
      if (i > 0)
        writer->n_breaks = writer->after_block ? MAX (writer->n_breaks, 1) : writer->n_breaks + 1;

      if (writer->n_breaks > 0 || writer->after_bullet || writer->markup->len == 0)
        {
          while (g_ascii_isspace (*line))
            line++;
        }

      if (!*line)
        continue;

      if (writer->markup->len > 0 && !writer->after_bullet)
        {
          for (guint n = MIN (writer->n_breaks, 2); n > 0; n--)
            g_string_append_c (writer->markup, '\n');
        }

      writer->n_breaks = 0;
      writer->after_block = FALSE;
      writer->after_bullet = FALSE;
      write_text (writer, line);
    }
}

static void
end_link (NotesWriter *writer)
{
  g_autofree gchar *content = NULL;

  if (!writer->href)
    return;

  content = g_strdup (writer->markup->str + writer->href_start);

  if (*content)
    {
      g_string_truncate (writer->markup, writer->href_start);
      write_link (writer->markup, writer->href, content);
    }

  g_clear_pointer (&writer->href, g_free);
}

static void
begin_link (NotesWriter *writer,
            const gchar *attributes)
{
  g_autoptr (GMatchInfo) match = NULL;
  g_autoptr (GRegex) regex = NULL;
  g_autofree gchar *value = NULL;
  g_autofree gchar *href = NULL;

  end_link (writer);

  regex = g_regex_new ("\\shref\\s*=\\s*(?|\"([^\"]*)\"|'([^']*)'|([^\\s\"'>]+))", G_REGEX_CASELESS, 0, NULL);
  if (!g_regex_match (regex, attributes, 0, &match))
    return;

  value = g_match_info_fetch (match, 1);
  href = g_strstrip (decode_entities (value));

  if (g_ascii_strncasecmp (href, "http://", strlen ("http://")) != 0 &&
      g_ascii_strncasecmp (href, "https://", strlen ("https://")) != 0 &&
      g_ascii_strncasecmp (href, "mailto:", strlen ("mailto:")) != 0)
    return;

  writer->href = g_steal_pointer (&href);
  writer->href_start = writer->markup->len;
}

static void
count_style (guint    *depth,
             gboolean  closing)
{
  if (!closing)
    (*depth)++;
  else if (*depth > 0)
    (*depth)--;
}

static void
write_tag (NotesWriter *writer,
           const gchar *tag,
           gboolean     closing,
           const gchar *attributes)
{
  const gchar *blocks[] = {
    "blockquote", "div", "h1", "h2", "h3", "h4", "h5", "h6", "hr", "ol", "p", "pre", "table", "tr", "ul", NULL
  };
  g_autofree gchar *name = g_ascii_strdown (tag, -1);

  if (g_str_equal (name, "br"))
    {
      writer->n_breaks++;
      writer->after_block = TRUE;
      writer->after_bullet = FALSE;
    }
  else if (g_str_equal (name, "li"))
    {
      writer->after_bullet = FALSE;
      begin_block (writer);

      if (!closing)
        {
          if (writer->markup->len > 0)
            g_string_append_c (writer->markup, '\n');

          g_string_append (writer->markup, "• ");
          writer->n_breaks = 0;
          writer->after_bullet = TRUE;
        }
    }
  else if (g_strv_contains (blocks, name))
    {
      begin_block (writer);
    }
  else if (g_str_equal (name, "a"))
    {
      if (closing)
        end_link (writer);
      else
        begin_link (writer, attributes);
    }
  else if (g_str_equal (name, "b") || g_str_equal (name, "strong"))
    {
      count_style (&writer->bold, closing);
    }
  else if (g_str_equal (name, "i") || g_str_equal (name, "em"))
    {
      count_style (&writer->italic, closing);
    }
  else if (g_str_equal (name, "u"))
    {
      count_style (&writer->underline, closing);
    }
  else if (g_str_equal (name, "s"))
    {
      count_style (&writer->strikethrough, closing);
    }
  else if (g_str_equal (name, "td") || g_str_equal (name, "th"))
    {
      /* Cells of a row must not grow together */
      if (closing)
        write_html_text (writer, " ", -1);
    }
}

static gchar*
notes_writer_finish (NotesWriter *writer)
{
  end_link (writer);
  g_regex_unref (writer->links);

  return g_string_free (writer->markup, FALSE);
}

static void
launch_uri (GcalEventDetailsPage *self,
            const gchar          *uri)
{
  g_autoptr (GtkUriLauncher) launcher = gtk_uri_launcher_new (uri);

  gtk_uri_launcher_launch (launcher, GTK_WINDOW (gtk_widget_get_root (GTK_WIDGET (self))), NULL, NULL, NULL);
}


/*
 * Callbacks
 */

static void
on_file_dialog_save_cb (GObject      *object,
                        GAsyncResult *result,
                        gpointer      user_data)
{
  g_autoptr (GcalEvent) event = user_data;
  g_autofree gchar *contents = NULL;
  g_autoptr (GError) error = NULL;
  g_autoptr (GFile) file = NULL;
  ICalComponent *icalcomp;
  ECalClient *client;

  file = gtk_file_dialog_save_finish (GTK_FILE_DIALOG (object), result, &error);

  if (file)
    {
      icalcomp = e_cal_component_get_icalcomponent (gcal_event_get_component (event));
      client = gcal_calendar_get_client (gcal_event_get_calendar (event));
      contents = e_cal_client_get_component_as_string (client, icalcomp);

      g_file_replace_contents (file, contents, strlen (contents), NULL, FALSE,
                               G_FILE_CREATE_REPLACE_DESTINATION, NULL, NULL, &error);
    }

  if (error && !g_error_matches (error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED))
    g_warning ("Error saving file: %s", error->message);
}

static void
on_export_button_clicked_cb (GtkButton            *button,
                             GcalEventDetailsPage *self)
{
  g_autoptr (GtkFileDialog) file_dialog = NULL;
  g_autofree gchar *filename = NULL;

  filename = g_strconcat (gcal_event_get_summary (self->event), ".ics", NULL);
  /* The name of a file has no directories in it */
  g_strdelimit (filename, "/", '-');

  file_dialog = gtk_file_dialog_new ();
  gtk_file_dialog_set_title (file_dialog, _("Export Event"));
  gtk_file_dialog_set_initial_name (file_dialog, filename);

  gtk_file_dialog_save (file_dialog,
                        GTK_WINDOW (gtk_widget_get_root (GTK_WIDGET (self))),
                        NULL,
                        on_file_dialog_save_cb,
                        g_object_ref (self->event));
}

static void
on_map_button_clicked_cb (GtkButton            *button,
                          GcalEventDetailsPage *self)
{
  g_autofree gchar *uri = gcal_utils_get_map_uri (gcal_event_get_location (self->event));

  launch_uri (self, uri);
}

static void
on_join_button_clicked_cb (GtkButton            *button,
                           GcalEventDetailsPage *self)
{
  launch_uri (self, self->meeting_url);
}


/*
 * GtkWidget overrides
 */

static gboolean
gcal_event_details_page_grab_focus (GtkWidget *widget)
{
  GcalEventDetailsPage *self = GCAL_EVENT_DETAILS_PAGE (widget);

  if (adw_toolbar_view_get_reveal_bottom_bars (self->toolbar_view))
    return gtk_widget_grab_focus (self->edit_button);
  else
    return gtk_widget_grab_focus (self->export_button);
}


/*
 * GObject overrides
 */

static void
gcal_event_details_page_dispose (GObject *object)
{
  GcalEventDetailsPage *self = GCAL_EVENT_DETAILS_PAGE (object);

  g_clear_object (&self->event);
  g_clear_pointer (&self->meeting_url, g_free);

  gtk_widget_dispose_template (GTK_WIDGET (self), GCAL_TYPE_EVENT_DETAILS_PAGE);

  G_OBJECT_CLASS (gcal_event_details_page_parent_class)->dispose (object);
}

static void
gcal_event_details_page_class_init (GcalEventDetailsPageClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);
  GtkWidgetClass *widget_class = GTK_WIDGET_CLASS (klass);

  object_class->dispose = gcal_event_details_page_dispose;

  widget_class->grab_focus = gcal_event_details_page_grab_focus;

  gtk_widget_class_set_template_from_resource (widget_class, "/org/gnome/calendar/ui/event-editor/gcal-event-details-page.ui");

  gtk_widget_class_bind_template_child (widget_class, GcalEventDetailsPage, attendees_row);
  gtk_widget_class_bind_template_child (widget_class, GcalEventDetailsPage, calendar_color);
  gtk_widget_class_bind_template_child (widget_class, GcalEventDetailsPage, calendar_row);
  gtk_widget_class_bind_template_child (widget_class, GcalEventDetailsPage, edit_button);
  gtk_widget_class_bind_template_child (widget_class, GcalEventDetailsPage, export_button);
  gtk_widget_class_bind_template_child (widget_class, GcalEventDetailsPage, location_row);
  gtk_widget_class_bind_template_child (widget_class, GcalEventDetailsPage, meeting_row);
  gtk_widget_class_bind_template_child (widget_class, GcalEventDetailsPage, notes_box);
  gtk_widget_class_bind_template_child (widget_class, GcalEventDetailsPage, notes_label);
  gtk_widget_class_bind_template_child (widget_class, GcalEventDetailsPage, recurrence_row);
  gtk_widget_class_bind_template_child (widget_class, GcalEventDetailsPage, reminders_row);
  gtk_widget_class_bind_template_child (widget_class, GcalEventDetailsPage, schedule_label);
  gtk_widget_class_bind_template_child (widget_class, GcalEventDetailsPage, summary_label);
  gtk_widget_class_bind_template_child (widget_class, GcalEventDetailsPage, toolbar_view);

  gtk_widget_class_bind_template_callback (widget_class, on_export_button_clicked_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_join_button_clicked_cb);
  gtk_widget_class_bind_template_callback (widget_class, on_map_button_clicked_cb);
}

static void
gcal_event_details_page_init (GcalEventDetailsPage *self)
{
  gtk_widget_init_template (GTK_WIDGET (self));

  gtk_actionable_set_action_target (GTK_ACTIONABLE (self->attendees_row), "u", GCAL_EVENT_ATTENDEE_TYPE_FILTER_NONE);

  g_signal_connect_object (gcal_application_get_context (GCAL_DEFAULT_APPLICATION),
                           "notify::time-format",
                           G_CALLBACK (update_schedule),
                           self,
                           G_CONNECT_SWAPPED);
}

/**
 * gcal_event_details_page_set_event:
 * @self: a #GcalEventDetailsPage
 * @event: (nullable): the event to show
 *
 * Shows @event, or lets go of the event if it is %NULL.
 */
void
gcal_event_details_page_set_event (GcalEventDetailsPage *self,
                                   GcalEvent            *event)
{
  g_autoptr (GdkPaintable) color = NULL;
  g_autofree gchar *recurrence = NULL;
  g_autofree gchar *location = NULL;
  g_autofree gchar *n_attendees = NULL;
  g_autofree gchar *notes = NULL;
  GcalCalendar *calendar;
  guint n_people;

  g_return_if_fail (GCAL_IS_EVENT_DETAILS_PAGE (self));

  g_set_object (&self->event, event);
  g_clear_pointer (&self->meeting_url, g_free);

  if (!event)
    return;

  gtk_label_set_label (self->summary_label, gcal_event_get_summary (event));
  update_schedule (self);
  update_reminders (self);

  recurrence = gcal_event_details_format_recurrence (event);
  set_row_text (self->recurrence_row, recurrence);

  /* The address of a video conference is in the notes, or it is the location */
  gcal_utils_extract_meeting_url (gcal_event_get_description (event), &notes, &self->meeting_url);

  location = g_strstrip (g_strdup (gcal_event_get_location (event) ? gcal_event_get_location (event) : ""));
  if (is_web_address (location))
    {
      if (!self->meeting_url)
        self->meeting_url = g_strdup (location);
      set_row_text (self->location_row, NULL);
    }
  else
    {
      set_row_text (self->location_row, location);
    }
  set_row_text (self->meeting_row, self->meeting_url);

  n_people = gcal_event_get_organizer (event) ? g_list_model_get_n_items (gcal_event_get_attendees (event)) : 0;
  n_attendees = n_people > 0 ? g_strdup_printf ("%u", n_people) : NULL;
  set_row_text (self->attendees_row, n_attendees);

  calendar = gcal_event_get_calendar (event);
  set_row_text (self->calendar_row, gcal_calendar_get_name (calendar));
  color = get_circle_paintable_from_color (gcal_calendar_get_color (calendar), 16);
  gtk_image_set_from_paintable (self->calendar_color, color);

  notes = notes ? g_strstrip (notes) : NULL;
  gcal_event_details_show_notes (self->notes_label, notes ? notes : "");
  gtk_widget_set_visible (self->notes_box, *gtk_label_get_text (self->notes_label));

  adw_toolbar_view_set_reveal_bottom_bars (self->toolbar_view, !gcal_calendar_is_read_only (calendar));
}

/**
 * gcal_event_details_format_schedule:
 * @event: a #GcalEvent
 * @time_format: 12 or 24 hours
 *
 * When @event takes place, in local time and in two lines at most.
 *
 * Returns: (transfer full): the text
 */
gchar*
gcal_event_details_format_schedule (GcalEvent      *event,
                                    GcalTimeFormat  time_format)
{
  g_autoptr (GDateTime) start = NULL;
  g_autoptr (GDateTime) end = NULL;
  g_autofree gchar *start_day = NULL;
  g_autofree gchar *start_time = NULL;
  g_autofree gchar *end_day = NULL;
  g_autofree gchar *end_time = NULL;

  g_return_val_if_fail (GCAL_IS_EVENT (event), NULL);

  if (gcal_event_get_all_day (event))
    {
      start = g_date_time_ref (gcal_event_get_date_start (event));
      /* The end is the first day without the event */
      end = g_date_time_add_days (gcal_event_get_date_end (event), -1);
      start_day = format_day (start);
      end_day = format_day (end);

      if (gcal_date_time_compare_date (start, end) >= 0)
        return g_strdup_printf ("%s\n%s", start_day, _("All day"));

      return g_strdup_printf ("%s –\n%s", start_day, end_day);
    }

  start = g_date_time_to_local (gcal_event_get_date_start (event));
  end = g_date_time_to_local (gcal_event_get_date_end (event));
  start_day = format_day (start);
  end_day = format_day (end);
  start_time = format_time (start, time_format);
  end_time = format_time (end, time_format);

  if (g_date_time_equal (start, end))
    return g_strdup_printf ("%s\n%s", start_day, start_time);

  if (gcal_date_time_compare_date (start, end) == 0)
    return g_strdup_printf ("%s\n%s – %s", start_day, start_time, end_time);

  return g_strdup_printf ("%s, %s –\n%s, %s", start_day, start_time, end_day, end_time);
}

/**
 * gcal_event_details_format_recurrence:
 * @event: a #GcalEvent
 *
 * How @event repeats.
 *
 * Returns: (transfer full) (nullable): the text, or %NULL if it does not
 */
gchar*
gcal_event_details_format_recurrence (GcalEvent *event)
{
  GcalRecurrence *recurrence;
  const gchar *frequency = NULL;

  g_return_val_if_fail (GCAL_IS_EVENT (event), NULL);

  recurrence = gcal_event_get_recurrence (event);

  if (!recurrence)
    return NULL;

  if (has_custom_rule (event))
    /* Translators: an event repeats by a rule that Calendar can't put in words */
    return g_strdup (_("By a custom rule"));

  switch (recurrence->frequency)
    {
    case GCAL_RECURRENCE_NO_REPEAT:
      return NULL;

    case GCAL_RECURRENCE_DAILY:
      frequency = _("Daily");
      break;

    case GCAL_RECURRENCE_MON_FRI:
      frequency = _("Monday – Friday");
      break;

    case GCAL_RECURRENCE_WEEKLY:
      frequency = _("Weekly");
      break;

    case GCAL_RECURRENCE_MONTHLY:
      frequency = _("Monthly");
      break;

    case GCAL_RECURRENCE_YEARLY:
      frequency = _("Yearly");
      break;

    case GCAL_RECURRENCE_OTHER:
    default:
      return g_strdup (_("By a custom rule"));
    }

  if (recurrence->limit_type == GCAL_RECURRENCE_COUNT)
    return g_strdup_printf (g_dngettext (GETTEXT_PACKAGE,
                                         /* Translators: %1$s is how often an event repeats, e.g. "Weekly" */
                                         "%1$s, %2$u time",
                                         "%1$s, %2$u times",
                                         recurrence->limit.count),
                            frequency,
                            recurrence->limit.count);

  if (recurrence->limit_type == GCAL_RECURRENCE_UNTIL && recurrence->limit.until)
    {
      g_autofree gchar *until = g_date_time_format (recurrence->limit.until, "%x");

      /* Translators: %1$s is how often an event repeats, e.g. "Weekly", and %2$s is a date */
      return g_strdup_printf (_("%1$s, until %2$s"), frequency, until);
    }

  return g_strdup (frequency);
}

/**
 * gcal_event_details_format_notes:
 * @notes: the notes of an event
 *
 * Notes are plain text, or the HTML that online calendars put there. Of HTML
 * the lines, the links and simple styles stay. Every tag in the result is
 * written here and none is copied, because #GtkLabel takes no markup with a
 * tag or an attribute that it does not know.
 *
 * Returns: (transfer full): the markup for a label, with links
 */
gchar*
gcal_event_details_format_notes (const gchar *notes)
{
  g_autoptr (GMatchInfo) match = NULL;
  g_autoptr (GRegex) html = NULL;
  g_autoptr (GRegex) tags = NULL;
  g_autofree gchar *text = NULL;
  NotesWriter writer = { 0, };
  gint position = 0;

  text = g_utf8_make_valid (notes, -1);
  writer.markup = g_string_new (NULL);

  /* What ends a sentence, or stands in quotes with the address, is not a part of it */
  writer.links = g_regex_new ("https?://[^\\s<>\"“”„«»]*[^\\s<>\"“”„«»'‘’.,;:!?)\\]]", G_REGEX_CASELESS, 0, NULL);

  /* "<name>" and "<name@example.org>" are not HTML, and stay as they are */
  html = g_regex_new ("</?(a|b|br|blockquote|body|div|em|font|h[1-6]|hr|html|html-blob|i|img|li|ol|p|pre|s|span|strong|"
                      "table|tbody|td|th|tr|u|ul)(\\s[^<>]*)?/?>|&(amp|lt|gt|quot|apos|nbsp|#\\d+|#x[0-9a-f]+);",
                      G_REGEX_CASELESS, 0, NULL);

  if (!g_regex_match (html, text, 0, NULL))
    {
      write_text (&writer, text);
      return notes_writer_finish (&writer);
    }

  tags = g_regex_new ("<!--.*?-->|<!doctype[^>]*>|"
                      "<(style|script|title)\\b[^>]*>.*?</\\1\\s*>|"
                      "<(/?)([a-z][a-z0-9:-]*)((?:[\\s/](?:\"[^\"]*\"|'[^']*'|[^'\">])*+)?)>",
                      G_REGEX_CASELESS | G_REGEX_DOTALL, 0, NULL);

  for (g_regex_match (tags, text, 0, &match); g_match_info_matches (match); g_match_info_next (match, NULL))
    {
      g_autofree gchar *name = g_match_info_fetch (match, 3);
      gint start, end;

      g_match_info_fetch_pos (match, 0, &start, &end);
      write_html_text (&writer, text + position, start - position);
      position = end;

      if (name && *name)
        {
          g_autofree gchar *slash = g_match_info_fetch (match, 2);
          g_autofree gchar *attributes = g_match_info_fetch (match, 4);

          write_tag (&writer, name, *slash != '\0', attributes);
        }
    }

  write_html_text (&writer, text + position, -1);

  return notes_writer_finish (&writer);
}

/**
 * gcal_event_details_show_notes:
 * @label: a #GtkLabel
 * @notes: the notes of an event
 *
 * Shows @notes in @label, with links.
 */
void
gcal_event_details_show_notes (GtkLabel    *label,
                               const gchar *notes)
{
  g_autofree gchar *markup = gcal_event_details_format_notes (notes);

  /* A label keeps its text when it can't read the markup, and that would be the notes of another event */
  gtk_label_set_text (label, "");
  gtk_label_set_markup (label, markup);

  if (*markup && !*gtk_label_get_text (label))
    gtk_label_set_text (label, notes);
}
