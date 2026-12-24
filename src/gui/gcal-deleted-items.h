/* gcal-deleted-items.h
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

#pragma once

#include <adwaita.h>

G_BEGIN_DECLS

#define GCAL_TYPE_DELETED_ITEMS (gcal_deleted_items_get_type ())
G_DECLARE_FINAL_TYPE (GcalDeletedItems, gcal_deleted_items, GCAL, DELETED_ITEMS, GObject)

GcalDeletedItems*   gcal_deleted_items_new                      (AdwToastOverlay       *overlay,
                                                                  guint                  timeout);

void                 gcal_deleted_items_add                     (GcalDeletedItems     *self,
                                                                  GObject               *object,
                                                                  gint                   detail,
                                                                  const gchar           *title);

void                 gcal_deleted_items_undo                    (GcalDeletedItems     *self);

void                 gcal_deleted_items_flush                   (GcalDeletedItems     *self);

G_END_DECLS
