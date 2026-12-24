/* test-search-row.c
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

#include "gcal-search-button.h"

#include <adwaita.h>

static GtkWidget*
find (GtkWidget *widget,
      GType      type)
{
  if (G_TYPE_CHECK_INSTANCE_TYPE (widget, type) && gtk_widget_get_child_visible (widget))
    return widget;

  for (GtkWidget *child = gtk_widget_get_first_child (widget); child; child = gtk_widget_get_next_sibling (child))
    {
      GtkWidget *found = find (child, type);

      if (found)
        return found;
    }

  return NULL;
}

static void
on_closed_cb (GcalSearchButton *button,
              guint            *n_closed)
{
  (*n_closed)++;
}

/*********************************************************************************************************************/

/* The row of a narrow window is an entry from the beginning, and tells when it is left */
static void
narrow_search_row (void)
{
  g_autoptr (GtkWidget) row = g_object_ref_sink (g_object_new (GCAL_TYPE_SEARCH_BUTTON, "always-open", TRUE, NULL));
  GtkWidget *window = gtk_window_new ();
  GtkWidget *entry, *focus;
  guint n_closed = 0;

  gtk_window_set_child (GTK_WINDOW (window), row);
  gtk_window_present (GTK_WINDOW (window));
  g_signal_connect (row, "closed", G_CALLBACK (on_closed_cb), &n_closed);

  g_assert_cmpstr (gtk_stack_get_visible_child_name (GTK_STACK (find (row, GTK_TYPE_STACK))), ==, "entry");
  g_assert_true (gtk_widget_grab_focus (row));
  entry = find (row, GTK_TYPE_SEARCH_ENTRY);
  g_assert_nonnull (entry);
  focus = gtk_window_get_focus (GTK_WINDOW (window));
  g_assert_true (focus && gtk_widget_is_ancestor (focus, entry));

  gtk_editable_set_text (GTK_EDITABLE (entry), "dentist");
  g_signal_emit_by_name (entry, "stop-search");
  g_assert_cmpuint (n_closed, ==, 1);
  g_assert_cmpstr (gtk_editable_get_text (GTK_EDITABLE (entry)), ==, "");
  g_assert_cmpstr (gtk_stack_get_visible_child_name (GTK_STACK (find (row, GTK_TYPE_STACK))), ==, "entry");

  gtk_window_destroy (GTK_WINDOW (window));
}

/*********************************************************************************************************************/

gint
main (gint   argc,
      gchar *argv[])
{
  g_test_init (&argc, &argv, NULL);

  /* Meson takes 77 for a skipped test */
  if (!gtk_init_check ())
    return 77;

  adw_init ();

  g_test_add_func ("/narrow/search-row", narrow_search_row);

  return g_test_run ();
}
