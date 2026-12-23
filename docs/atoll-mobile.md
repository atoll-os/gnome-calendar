# Calendar on a phone

What Atoll changes in GNOME Calendar 51 for a phone, and why. Measured at 360x780 logical pixels in German, with invented
events; the pictures are on the `media` branch. A wide window looks as before: the week view at 1100x750 is the same
pixel for pixel, light and dark.

## What gets in the way

| On a phone I want to | Calendar 51.0 |
| --- | --- |
| see which days are busy | impossible: the month above the list shows numbers only |
| see what is on today | the list opens in the middle of yesterday or today, not at its beginning |
| go to the next month | two arrows at the top, no swipe |
| have more room for the list | the month takes half the screen, always |
| read an event | a popover that points at the event and covers the days around it |
| add an event | a "+" without a name; it begins as one for the whole day |
| set a time | small spin buttons in a popover |
| go back to today | "Today" stays off on other days of the same week |

## What changes in a narrow window

| Change | Second way |
| --- | --- |
| The month has a dot per calendar for each day with events. The list below begins with the selected day and goes on for two weeks | a screen reader says date and number of events |
| Swipe sideways for the next month; the page follows the finger | arrow keys, the button with the month's name |
| Drag the month up to fold it to one week; swipe sideways then for the next week | the button "Week 52" below it, which also tells the week |
| Today and New Event at the bottom edge. New Event begins with the next full hour | Ctrl+N |
| An event opens in a sheet with time, place, people, notes, and Delete and Edit at the bottom | - |
| Date and time are rows that open a sheet: a month, or a key for each hour and every fifth minute, and two buttons for the minutes in between. 12 and 24 hours | keys are buttons, so Tab and Enter work |
| Manage Calendars is in the main menu | - |

Targets are at least 48 px high. The month, the sheets and the editor fit at 150 % text size, and are mirrored for
languages that are written from right to left.

For wide windows too: the end of an all-day event of several days in the list is its last day, not the day after, and
the map opens for a place with a space in its name (Calendar ended there).

## Left out

- **Priel.** Its view pager wants a fixed set of pages, and months have no end. Its pull to refresh would fight with
  dragging the month down. The time picker is atoll-os/priel#22; when it is there, it takes the place of the time sheet.
- **Names of events in the month.** A column is 50 px wide. The names are in the list.
- **The week view.** Seven columns with hours do not fit; the folded month with the list does its work.

## Known limits

- An earlier start leaves the end where it was, a later one moves it along. That is upstream's rule, shared with wide windows.
- Held sideways, a phone is 780 px wide and gets the layout for wide windows.
- The dots of a deleted event stay until the message with "Undo" is gone.
- An event that is asked for by its id is found in the months around the one that shows, as in the wide window.
- The editor cannot set "every two weeks". The page of an event says "By a custom rule" for that.
