/* gcal-time-sheet.h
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

#include <adwaita.h>

#include "gcal-enums.h"

G_BEGIN_DECLS

#define GCAL_TYPE_TIME_SHEET (gcal_time_sheet_get_type ())

G_DECLARE_FINAL_TYPE (GcalTimeSheet, gcal_time_sheet, GCAL, TIME_SHEET, AdwDialog)

AdwDialog*           gcal_time_sheet_new                         (const gchar    *title,
                                                                  gint            hour,
                                                                  gint            minute,
                                                                  GcalTimeFormat  time_format,
                                                                  const gchar    *time_zone);

G_END_DECLS
