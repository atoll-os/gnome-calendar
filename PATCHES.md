# Atoll's patches to GNOME Calendar

`atoll-51` is upstream's [gnome-calendar](https://gitlab.gnome.org/GNOME/gnome-calendar) tag `51.0`
(the version in Debian sid) plus the commits below, rebased onto every upstream tag. Atoll builds it
as the Debian package `gnome-calendar` (`atoll/calendar` in [atoll-os/atoll](https://github.com/atoll-os/atoll)).
Every commit is written so that it could go upstream; offering one there is done by hand, not by an agent.

| Commit | From | State |
| --- | --- | --- |
| event-widget: block drag and drop on touchscreens | upstream !847, Markus Göllnitz | until upstream has it |
| views/month-view: Initial touch & drag support | upstream !847, Markus Göllnitz | until upstream has it |
| views/month-view+event-widget: adjust event styling for adaptive mobile view | upstream !847, Markus Göllnitz | until upstream has it |
| window: enable month view on mobile | upstream !847, Markus Göllnitz | until upstream has it |
| gui/event-widget: Return early in on_click_gesture_release_cb() if no popover is made | upstream !825, Zelda Ahmed | until upstream has it |
| gui/window: Add property if the window is narrow | upstream !825, Zelda Ahmed | until upstream has it |
| gui/window: Set window to narrow when breakpoint is hit | upstream !825, Zelda Ahmed | until upstream has it |
| event-popover: Escape the location for the map | Atoll | carried |
| event-widget: Show the last day of all-day events | Atoll | carried |
| event-editor: Add a page that shows an event | Atoll, after !825 | goes when !825 is merged |
| views: Add a month for narrow windows | Atoll | carried |
| agenda-view: Use the new month above the list | Atoll | carried |
| window: Begin new events with the next hour | Atoll | carried |
| window: Open events by their id when narrow | Atoll | carried |
| window: Put the actions in reach of a thumb | Atoll | carried |
| event-editor: Fit the dialog in a narrow window | Atoll | carried |
| event-editor: Choose dates and times in sheets | Atoll | carried; its time sheet is only built without Priel |
| event-editor: Move the end along with the start | Atoll | carried; for wide windows too |
| event-editor: Set times with Priel's time picker | Atoll | carried; the widget is from [Priel](https://github.com/atoll-os/priel) |
| event-editor: Leave Enter to Priel's time picker | Atoll | carried; can be squashed into the one above it |
| window: One undo for events deleted in a row | Atoll | carried; for wide windows too |
| calendar-management: One undo for calendars removed in a row | Atoll | carried; for wide windows too |
| window: Short month for large text when narrow | Atoll | carried |
| window: Search in a row of its own when narrow | Atoll | carried |
| window: Main menu as a sheet when narrow | Atoll | carried; needs Priel |
| window: Header buttons that look as usual | Atoll | can be squashed into "Header buttons with the class of Priel", which replaces it |
| event-editor: Say "Add" for a new event | Atoll | carried; for wide windows too |
| tests: Skip the details page without a display | Atoll | carried |
| Update German translation | Atoll | carried |
| window: Header buttons with the class of Priel | Atoll | carried; needs Priel |
| window: The name of the month for a finger | Atoll | goes when [Priel](https://github.com/atoll-os/priel/issues/59) has it; needs Priel |
| event-editor: No text cursor in the title | Atoll | carried; for wide windows too |
| event-editor: Translate the close button | Atoll | goes when libadwaita looks the word up in its own translations |
| docs: Describe Atoll's changes | Atoll | stays here |

What they change and why is in [docs/atoll-mobile.md](docs/atoll-mobile.md).

## Why !847 is here as a whole and !825 is not

[!847](https://gitlab.gnome.org/GNOME/gnome-calendar/-/merge_requests/847) is four small commits that apply to 51.0:
touch in the month view, and a month that fits a narrow window. They are here unchanged. The month with names that it
shows in a narrow window is replaced by one with dots, because a column is 50 px wide on a phone and a name is cut
after five letters. What it does for touch in a wide window stays.

[!825](https://gitlab.gnome.org/GNOME/gnome-calendar/-/merge_requests/825) is about 40 commits. Of what they do, a user
of a phone sees one thing: a page that shows an event. The others rebuild the editor inside. They were left out:

- They sit on 177 commits of `main` that are not in 51.0. On 51.0 they stop at conflicts, nine files in one merge and
  again commit by commit, and both merge requests change the month view in ways that exclude each other.
- Everything Atoll carries has to be rebased onto each upstream tag. A rebuilt editor would clash with every upstream
  change to it, for nothing one can see.

So three small commits are taken as they are, and the page was written anew after the one in !825, with its author named
in the commit. It also does right what that one does not yet: dates in the order and the language of the user,
repetitions other than monthly, the last day of an event of several days, a time zone at the end that is not the one at
the start, and places with spaces in the address of the map.

## Priel

Version 0.0.9 or later. The time picker is `PrielTimePicker`. The feature `priel` of meson is `auto`: without the library
the sheet has keys for the hours and minutes instead. A package passes `-Dpriel=enabled`, so that a missing library stops
the build. The main menu of a narrow window is `PrielMenuSheet`; without the library it stays a popover. The buttons in the
header bars get 44 px from its class `priel-touch`; without the library they have GNOME's 34 px. The two sheets are `gcal-time-sheet-priel.c` and `gcal-time-sheet.c`; one of them is built.

## Tests

`meson test` covers the new code: `test-compact-month` (the steps of a swipe, the dots, what a screen reader says, the
keyboard focus while a page slides), `test-event-details` (the texts on the page of an event, and that a label takes
the notes as online calendars write them), `test-time-sheet` (typing into the picker, 12 and 24 hours, Enter; or the
keys, without Priel), `test-deleted-items` (Undo brings back all, nothing is final while its button shows, a window that
closes), `test-search-row` (the entry of a narrow window), `test-window` (the size of the header buttons and of the month's name while the
window turns narrow and wide, no cursor in the title of an event, the word on the close button; the last one needs the
locale `de_DE.UTF-8` or `en_US.UTF-8`), cases in `test-internals` for the end that moves with the start and one in `test-utils` for the
map. What needs a display is skipped without one.
