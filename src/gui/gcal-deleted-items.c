/* gcal-deleted-items.c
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

#define G_LOG_DOMAIN "GcalDeletedItems"

#include "gcal-deleted-items.h"

#include <glib/gi18n.h>

/* The toast is dismissed when it begins to go away, and its button can still be pressed then */
#define TOAST_HIDE_TIME 500

/**
 * GcalDeletedItems:
 *
 * The events or calendars that were deleted, but can still be brought back.
 *
 * Toasts are shown one after the other, so items that are deleted while the toast shows share it.
 * Its time begins again with each of them, and "Undo" brings back all. None is removed before the
 * toast is off the screen.
 */
struct _GcalDeletedItems
{
  GObject             parent;

  AdwToastOverlay    *overlay; /* weak */
  AdwToast           *toast;
  GPtrArray          *items;
  guint               remove_id;
  guint               timeout;
};

typedef struct
{
  GObject            *object;
  gint                detail;
} Item;

enum
{
  REMOVE,
  RESTORE,
  N_SIGNALS
};

static guint signals[N_SIGNALS];

G_DEFINE_FINAL_TYPE (GcalDeletedItems, gcal_deleted_items, G_TYPE_OBJECT)

static void
item_free (gpointer data)
{
  Item *item = data;

  g_object_unref (item->object);
  g_free (item);
}

/* The handlers may delete something themselves, so the list is a new one by then */
static void
emit_for_all (GcalDeletedItems *self,
              guint              signal_id)
{
  g_autoptr (GPtrArray) items = g_steal_pointer (&self->items);

  self->items = g_ptr_array_new_with_free_func (item_free);
  g_clear_handle_id (&self->remove_id, g_source_remove);

  for (guint i = 0; i < items->len; i++)
    {
      Item *item = g_ptr_array_index (items, i);

      g_signal_emit (self, signals[signal_id], 0, item->object, item->detail);
    }
}

static gboolean
remove_events_cb (gpointer user_data)
{
  GcalDeletedItems *self = GCAL_DELETED_ITEMS (user_data);

  self->remove_id = 0;
  emit_for_all (self, REMOVE);

  return G_SOURCE_REMOVE;
}

static void
on_toast_dismissed_cb (AdwToast          *toast,
                       GcalDeletedItems *self)
{
  if (toast != self->toast)
    return;

  g_clear_object (&self->toast);

  if (self->items->len > 0)
    self->remove_id = g_timeout_add (TOAST_HIDE_TIME, remove_events_cb, self);
}

static void
gcal_deleted_items_dispose (GObject *object)
{
  GcalDeletedItems *self = GCAL_DELETED_ITEMS (object);

  gcal_deleted_items_flush (self);
  g_clear_weak_pointer (&self->overlay);

  G_OBJECT_CLASS (gcal_deleted_items_parent_class)->dispose (object);
}

static void
gcal_deleted_items_finalize (GObject *object)
{
  GcalDeletedItems *self = GCAL_DELETED_ITEMS (object);

  g_ptr_array_unref (self->items);

  G_OBJECT_CLASS (gcal_deleted_items_parent_class)->finalize (object);
}

static void
gcal_deleted_items_class_init (GcalDeletedItemsClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->dispose = gcal_deleted_items_dispose;
  object_class->finalize = gcal_deleted_items_finalize;

  /* The item cannot be brought back any more */
  signals[REMOVE] = g_signal_new ("remove",
                                  GCAL_TYPE_DELETED_ITEMS,
                                  G_SIGNAL_RUN_LAST,
                                  0, NULL, NULL, NULL,
                                  G_TYPE_NONE,
                                  2,
                                  G_TYPE_OBJECT,
                                  G_TYPE_INT);

  /* The item was brought back */
  signals[RESTORE] = g_signal_new ("restore",
                                   GCAL_TYPE_DELETED_ITEMS,
                                   G_SIGNAL_RUN_LAST,
                                   0, NULL, NULL, NULL,
                                   G_TYPE_NONE,
                                   2,
                                   G_TYPE_OBJECT,
                                   G_TYPE_INT);
}

static void
gcal_deleted_items_init (GcalDeletedItems *self)
{
  self->items = g_ptr_array_new_with_free_func (item_free);
}

/**
 * gcal_deleted_items_new:
 * @overlay: where the toast is shown
 * @timeout: how long it shows after the last deletion, in seconds
 *
 * Returns: (transfer full): a #GcalDeletedItems
 */
GcalDeletedItems*
gcal_deleted_items_new (AdwToastOverlay *overlay,
                        guint            timeout)
{
  GcalDeletedItems *self = g_object_new (GCAL_TYPE_DELETED_ITEMS, NULL);

  g_set_weak_pointer (&self->overlay, overlay);
  self->timeout = timeout;

  return self;
}

/**
 * gcal_deleted_items_add:
 * @self: a #GcalDeletedItems
 * @object: what is deleted
 * @detail: a number that is handed to the signals
 * @title: what the toast says when @object is the only one
 *
 * Shows a toast that can bring @object back. GcalDeletedItems::remove is emitted when it is gone.
 */
void
gcal_deleted_items_add (GcalDeletedItems *self,
                        GObject          *object,
                        gint              detail,
                        const gchar      *title)
{
  Item *item;

  g_return_if_fail (GCAL_IS_DELETED_ITEMS (self));
  g_return_if_fail (G_IS_OBJECT (object));

  /* The toast of those that wait is going away, so the new one takes them over */
  g_clear_handle_id (&self->remove_id, g_source_remove);

  item = g_new0 (Item, 1);
  item->object = g_object_ref (object);
  item->detail = detail;
  g_ptr_array_add (self->items, item);

  if (!self->toast)
    {
      self->toast = adw_toast_new ("");
      adw_toast_set_priority (self->toast, ADW_TOAST_PRIORITY_HIGH);
      adw_toast_set_timeout (self->toast, self->timeout);
      adw_toast_set_button_label (self->toast, _("_Undo"));
      g_signal_connect_object (self->toast, "button-clicked", G_CALLBACK (gcal_deleted_items_undo), self, G_CONNECT_SWAPPED);
      g_signal_connect_object (self->toast, "dismissed", G_CALLBACK (on_toast_dismissed_cb), self, 0);
    }

  if (self->items->len == 1)
    {
      adw_toast_set_title (self->toast, title);
    }
  else
    {
      g_autofree gchar *shared_title = NULL;

      /* Translators: events or calendars */
      shared_title = g_strdup_printf (ngettext ("%u deleted", "%u deleted", self->items->len), self->items->len);
      adw_toast_set_title (self->toast, shared_title);
    }

  if (self->overlay)
    adw_toast_overlay_add_toast (self->overlay, g_object_ref (self->toast));
}

/**
 * gcal_deleted_items_undo:
 * @self: a #GcalDeletedItems
 *
 * Brings back everything that can still be brought back.
 */
void
gcal_deleted_items_undo (GcalDeletedItems *self)
{
  g_autoptr (AdwToast) toast = NULL;

  g_return_if_fail (GCAL_IS_DELETED_ITEMS (self));

  toast = g_steal_pointer (&self->toast);
  emit_for_all (self, RESTORE);
  if (toast)
    adw_toast_dismiss (toast);
}

/**
 * gcal_deleted_items_flush:
 * @self: a #GcalDeletedItems
 *
 * Removes what waits, now. For a window that closes.
 */
void
gcal_deleted_items_flush (GcalDeletedItems *self)
{
  g_autoptr (AdwToast) toast = NULL;

  g_return_if_fail (GCAL_IS_DELETED_ITEMS (self));

  toast = g_steal_pointer (&self->toast);
  emit_for_all (self, REMOVE);
  if (toast)
    adw_toast_dismiss (toast);
}
