/* gcal-compact-month-day.h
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

#include <gtk/gtk.h>

G_BEGIN_DECLS

#define GCAL_TYPE_COMPACT_MONTH_DAY (gcal_compact_month_day_get_type ())

G_DECLARE_FINAL_TYPE (GcalCompactMonthDay, gcal_compact_month_day, GCAL, COMPACT_MONTH_DAY, GtkButton)

GtkWidget*           gcal_compact_month_day_new                  (void);

GDateTime*           gcal_compact_month_day_get_date             (GcalCompactMonthDay *self);

void                 gcal_compact_month_day_set_date             (GcalCompactMonthDay *self,
                                                                  GDateTime           *date,
                                                                  gboolean             other_month);

void                 gcal_compact_month_day_set_today            (GcalCompactMonthDay *self,
                                                                  gboolean             today);

void                 gcal_compact_month_day_set_selected         (GcalCompactMonthDay *self,
                                                                  gboolean             selected);

void                 gcal_compact_month_day_clear_events         (GcalCompactMonthDay *self);

void                 gcal_compact_month_day_add_event            (GcalCompactMonthDay *self,
                                                                  const GdkRGBA       *color);

void                 gcal_compact_month_day_update_events        (GcalCompactMonthDay *self);

guint                gcal_compact_month_day_get_n_dots           (GcalCompactMonthDay *self);

gchar*               gcal_compact_month_day_describe             (GcalCompactMonthDay *self);

G_END_DECLS
