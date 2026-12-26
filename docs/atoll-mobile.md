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
| Date and time are rows that open a sheet: a month, or `PrielTimePicker`, whose numbers a finger rolls. 12 and 24 hours, as the system has it | arrows, or a tap on a number and the keyboard; Enter sets the time |
| The main menu is a sheet, with Manage Calendars and without the keyboard shortcuts | - |
| Search opens a row over the full width, with the keyboard. Leaving it or opening a result closes both | Ctrl+F |

Targets are at least 44 px high; the buttons at the ends of a header bar are painted 34 px high, as in other
apps, and get the rest from the class `priel-touch`. The button with the name of the month is in the middle of the bar,
where the class does not reach, so it has a rule of its own until [Priel](https://github.com/atoll-os/priel/issues/59)
has one. The month, the sheets and the editor fit at 150 % text size, where the header bar has the short name of the month, and are mirrored for
languages that are written from right to left.

For wide windows too: events that are deleted in a row share one message, and Undo brings back all of them. They are
removed from their calendar when the message is off the screen or the window closes. Calendars that are removed do the
same; their message stays while another calendar is opened to remove that one too. A new event has "Add" instead of
"Save".

For wide windows too: whoever changes the start of an event moves all of it, so the end keeps its distance. Changing
the end changes how long it takes. The end of an all-day event of several days in the list is its last day, not the
day after, and the map opens for a place with a space in its name (Calendar ended there).

## Left out

- **The view pager of Priel.** It wants a fixed set of pages, and months have no end. Its pull to refresh would fight with
  dragging the month down.
- **The adaptive pane of Priel for the details of an event.** It would be one widget for the sheet and the popover of the
  wide window. The page stays, because
  - it shares its dialog with the editor and the list of people: Edit goes on to the next page and Cancel comes back. The
    pane has no pages, so the editor would be a second dialog on top of it.
  - what the pane is good at is there: the page stays open, at the same line, when the phone is turned. Twelve paragraphs
    of notes and 15 people were tried; they scroll, and Delete and Edit stay at the bottom.
  - the popover of the wide window is upstream's. It would have to be replaced and carried, for nothing one can see.
- **A date picker of Priel.** There is none; its design names `GtkCalendar`, which the date sheet has.
- **Names of events in the month.** A column is 50 px wide. The names are in the list.
- **The week view.** Seven columns with hours do not fit; the folded month with the list does its work.

## Known limits

- Held sideways, a phone is 780 px wide and gets the layout for wide windows.
- The dots of a deleted event stay until the message with "Undo" is gone.
- An event that is asked for by its id is found in the months around the one that shows, as in the wide window.
- The editor cannot set "every two weeks". The page of an event says "By a custom rule" for that.
