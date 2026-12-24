/* gcal-deleted-events.c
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

#define G_LOG_DOMAIN "GcalDeletedEvents"

#include "gcal-deleted-events.h"

#include <glib/gi18n.h>

/* The toast is dismissed when it begins to go away, and its button can still be pressed then */
#define TOAST_HIDE_TIME 500

/**
 * GcalDeletedEvents:
 *
 * The events that were deleted, but can still be brought back.
 *
 * Toasts are shown one after the other, so events that are deleted while the toast shows share it.
 * Its time begins again with each of them, and "Undo" brings back all. None is removed from its
 * calendar before the toast is off the screen.
 */
struct _GcalDeletedEvents
{
  GObject             parent;

  AdwToastOverlay    *overlay; /* weak */
  AdwToast           *toast;
  GPtrArray          *items;
  guint               remove_id;
};

typedef struct
{
  GcalEvent             *event;
  GcalRecurrenceModType  modifier;
} Item;

enum
{
  REMOVE,
  RESTORE,
  N_SIGNALS
};

static guint signals[N_SIGNALS];

G_DEFINE_FINAL_TYPE (GcalDeletedEvents, gcal_deleted_events, G_TYPE_OBJECT)

static void
item_free (gpointer data)
{
  Item *item = data;

  g_object_unref (item->event);
  g_free (item);
}

/* The handlers may delete something themselves, so the list is a new one by then */
static void
emit_for_all (GcalDeletedEvents *self,
              guint              signal_id)
{
  g_autoptr (GPtrArray) items = g_steal_pointer (&self->items);

  self->items = g_ptr_array_new_with_free_func (item_free);
  g_clear_handle_id (&self->remove_id, g_source_remove);

  for (guint i = 0; i < items->len; i++)
    {
      Item *item = g_ptr_array_index (items, i);

      g_signal_emit (self, signals[signal_id], 0, item->event, item->modifier);
    }
}

static gboolean
remove_events_cb (gpointer user_data)
{
  GcalDeletedEvents *self = GCAL_DELETED_EVENTS (user_data);

  self->remove_id = 0;
  emit_for_all (self, REMOVE);

  return G_SOURCE_REMOVE;
}

static void
on_toast_dismissed_cb (AdwToast          *toast,
                       GcalDeletedEvents *self)
{
  if (toast != self->toast)
    return;

  g_clear_object (&self->toast);

  if (self->items->len > 0)
    self->remove_id = g_timeout_add (TOAST_HIDE_TIME, remove_events_cb, self);
}

static void
gcal_deleted_events_dispose (GObject *object)
{
  GcalDeletedEvents *self = GCAL_DELETED_EVENTS (object);

  gcal_deleted_events_flush (self);
  g_clear_weak_pointer (&self->overlay);

  G_OBJECT_CLASS (gcal_deleted_events_parent_class)->dispose (object);
}

static void
gcal_deleted_events_finalize (GObject *object)
{
  GcalDeletedEvents *self = GCAL_DELETED_EVENTS (object);

  g_ptr_array_unref (self->items);

  G_OBJECT_CLASS (gcal_deleted_events_parent_class)->finalize (object);
}

static void
gcal_deleted_events_class_init (GcalDeletedEventsClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->dispose = gcal_deleted_events_dispose;
  object_class->finalize = gcal_deleted_events_finalize;

  /* The event cannot be brought back any more */
  signals[REMOVE] = g_signal_new ("remove",
                                  GCAL_TYPE_DELETED_EVENTS,
                                  G_SIGNAL_RUN_LAST,
                                  0, NULL, NULL, NULL,
                                  G_TYPE_NONE,
                                  2,
                                  GCAL_TYPE_EVENT,
                                  G_TYPE_INT);

  /* The event was brought back */
  signals[RESTORE] = g_signal_new ("restore",
                                   GCAL_TYPE_DELETED_EVENTS,
                                   G_SIGNAL_RUN_LAST,
                                   0, NULL, NULL, NULL,
                                   G_TYPE_NONE,
                                   2,
                                   GCAL_TYPE_EVENT,
                                   G_TYPE_INT);
}

static void
gcal_deleted_events_init (GcalDeletedEvents *self)
{
  self->items = g_ptr_array_new_with_free_func (item_free);
}

/**
 * gcal_deleted_events_new:
 * @overlay: where the toast is shown
 *
 * Returns: (transfer full): a #GcalDeletedEvents
 */
GcalDeletedEvents*
gcal_deleted_events_new (AdwToastOverlay *overlay)
{
  GcalDeletedEvents *self = g_object_new (GCAL_TYPE_DELETED_EVENTS, NULL);

  g_set_weak_pointer (&self->overlay, overlay);

  return self;
}

/**
 * gcal_deleted_events_add:
 * @self: a #GcalDeletedEvents
 * @event: the event to delete
 * @modifier: which of its occurrences
 *
 * Shows a toast that can bring @event back. GcalDeletedEvents::remove is emitted when it is gone.
 */
void
gcal_deleted_events_add (GcalDeletedEvents     *self,
                         GcalEvent             *event,
                         GcalRecurrenceModType  modifier)
{
  g_autofree gchar *title = NULL;
  Item *item;

  g_return_if_fail (GCAL_IS_DELETED_EVENTS (self));
  g_return_if_fail (GCAL_IS_EVENT (event));

  /* The toast of those is going away */
  if (self->remove_id)
    emit_for_all (self, REMOVE);

  item = g_new0 (Item, 1);
  item->event = g_object_ref (event);
  item->modifier = modifier;
  g_ptr_array_add (self->items, item);

  if (!self->toast)
    {
      self->toast = adw_toast_new ("");
      adw_toast_set_priority (self->toast, ADW_TOAST_PRIORITY_HIGH);
      adw_toast_set_button_label (self->toast, _("_Undo"));
      g_signal_connect_object (self->toast, "button-clicked", G_CALLBACK (gcal_deleted_events_undo), self, G_CONNECT_SWAPPED);
      g_signal_connect_object (self->toast, "dismissed", G_CALLBACK (on_toast_dismissed_cb), self, 0);
    }

  if (self->items->len == 1)
    title = g_strdup (_("Event deleted"));
  else
    title = g_strdup_printf (ngettext ("%u event deleted", "%u events deleted", self->items->len), self->items->len);
  adw_toast_set_title (self->toast, title);

  if (self->overlay)
    adw_toast_overlay_add_toast (self->overlay, g_object_ref (self->toast));
}

/**
 * gcal_deleted_events_undo:
 * @self: a #GcalDeletedEvents
 *
 * Brings back every event that can still be brought back.
 */
void
gcal_deleted_events_undo (GcalDeletedEvents *self)
{
  g_autoptr (AdwToast) toast = NULL;

  g_return_if_fail (GCAL_IS_DELETED_EVENTS (self));

  toast = g_steal_pointer (&self->toast);
  emit_for_all (self, RESTORE);
  if (toast)
    adw_toast_dismiss (toast);
}

/**
 * gcal_deleted_events_flush:
 * @self: a #GcalDeletedEvents
 *
 * Removes what waits, now. For a window that closes.
 */
void
gcal_deleted_events_flush (GcalDeletedEvents *self)
{
  g_autoptr (AdwToast) toast = NULL;

  g_return_if_fail (GCAL_IS_DELETED_EVENTS (self));

  toast = g_steal_pointer (&self->toast);
  emit_for_all (self, REMOVE);
  if (toast)
    adw_toast_dismiss (toast);
}
