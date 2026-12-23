/* gcal-compact-month.h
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

#pragma once

#include "gcal-event.h"

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define GCAL_TYPE_COMPACT_MONTH (gcal_compact_month_get_type ())

G_DECLARE_FINAL_TYPE (GcalCompactMonth, gcal_compact_month, GCAL, COMPACT_MONTH, GtkWidget)

GtkWidget*           gcal_compact_month_new                      (void);

gboolean             gcal_compact_month_get_collapsed            (GcalCompactMonth *self);

void                 gcal_compact_month_set_collapsed            (GcalCompactMonth *self,
                                                                  gboolean          collapsed);

GcalEvent*           gcal_compact_month_find_event               (GcalCompactMonth *self,
                                                                  const gchar      *uuid);

gdouble              gcal_compact_month_get_collapse_distance    (GcalCompactMonth *self);

gdouble              gcal_compact_month_begin_collapse           (GcalCompactMonth *self);

void                 gcal_compact_month_update_collapse          (GcalCompactMonth *self,
                                                                  gdouble           progress);

void                 gcal_compact_month_end_collapse             (GcalCompactMonth *self,
                                                                  gboolean          collapsed,
                                                                  gdouble           velocity);

G_END_DECLS
