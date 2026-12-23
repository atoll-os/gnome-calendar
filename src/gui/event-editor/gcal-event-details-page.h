/* gcal-event-details-page.h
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

#pragma once

#include <adwaita.h>

#include "gcal-enums.h"
#include "gcal-event.h"

G_BEGIN_DECLS

#define GCAL_TYPE_EVENT_DETAILS_PAGE (gcal_event_details_page_get_type ())

G_DECLARE_FINAL_TYPE (GcalEventDetailsPage, gcal_event_details_page, GCAL, EVENT_DETAILS_PAGE, AdwNavigationPage)

void                 gcal_event_details_page_set_event           (GcalEventDetailsPage *self,
                                                                  GcalEvent            *event);

gchar*               gcal_event_details_format_schedule          (GcalEvent            *event,
                                                                  GcalTimeFormat        time_format);

gchar*               gcal_event_details_format_recurrence        (GcalEvent            *event);

gchar*               gcal_event_details_format_notes             (const gchar          *notes);

void                 gcal_event_details_show_notes               (GtkLabel             *label,
                                                                  const gchar          *notes);

G_END_DECLS
