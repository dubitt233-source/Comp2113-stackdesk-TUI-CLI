# StackDesk — Terminal Library Desk

StackDesk is a C++17 terminal application for a small campus library desk. It runs
entirely in the terminal: the default interface is a full-screen, keyboard-driven TUI,
and a line-based menu remains available for redirected or scripted sessions. Data is
saved to a plain text snapshot file. There is no network service, no browser, and no
scripting language: the program is C++ and a `Makefile` only.

Staff and students use the same program in one of two modes: a line-based session asks
which mode to use when it starts, while the TUI starts in User mode. `F2` switches mode at
any time in the TUI, and `M` does the same in the line-based menu. No login is required.
The mode only controls which actions are offered.

- **User** — borrow, return, renew, join a waiting queue, and search the catalog.
  Reports are Admin-only, so the User sidebar has five sections.
- **Admin** — everything a user can do, plus Reports, adding and editing books and
  users, editing subject topics, and moving the desk date to test overdue behaviour.
  Switching from Admin in Reports back to User returns to Overview.

## Build and run on the CS Academy server

From the repository directory:

~~~bash
make
./stackdesk
~~~

`./stackdesk` opens the full-screen TUI when both standard input and standard output
are terminals. When either is redirected — a piped test script or a captured log — the
program falls back to the line-based menu so automated sessions still work. `--cli`
forces the line-based menu even on an interactive terminal.

The Makefile compiles every source file with:

~~~bash
g++ -std=c++17 -pedantic-errors -Wall -Wextra -Wpedantic
~~~

and adds `-pthread` for the standard threading primitives (`std::mutex`,
`std::condition_variable`) that FTXUI uses; FTXUI itself requires C++17. The vendored
header is included by its repository-relative path
(`third_party/ftxui/ftxui_all.hpp`), so no include flag is needed either, and even the
plain `g++ -std=c++17 -pedantic-errors *.cpp` command from the specification works from
the repository root. Nothing has to be installed system-wide and no package
manager runs: `make` is enough, including offline on the CS Academy server. On
Windows/MinGW the Makefile relaxes `-pedantic-errors` for the single translation unit
that includes the third-party header, because the header redefines `NOMINMAX`, which
MinGW's libstdc++ predefines; the Linux build used for grading stays fully strict.

Useful options:

~~~bash
./stackdesk                                    # full-screen TUI (interactive terminal)
./stackdesk --cli                              # line-based menu instead of the TUI
./stackdesk --frame 100x30                     # print one rendered TUI frame and exit
./stackdesk --frame 100x30 --frame-section catalog   # frame preview of one section
./stackdesk --db library.db                    # choose the snapshot file
./stackdesk --date 2026-11-01                  # fix the desk date for a reproducible test
./stackdesk --seed                             # fill a new empty database with demo records
./stackdesk --help
~~~

`--frame` renders the TUI once at the given width and height and prints it to standard
output without needing a terminal, which makes the screen layout deterministic to check
and easy to capture. `--frame-section` accepts `overview`, `catalog`, `users`,
`circulation`, `reservations`, or `reports`.

`make demo` recreates `demo.db` from scratch and runs the seeded demonstration database —
ten titles, six student readers, two faculty readers, seven open loans, five closed
history records and three reservations — `make frame` prints one sample full-screen frame,
`make test` builds and runs the C++ test suite, and `make clean` removes build output.

Object files are platform-specific, so `build/` records which platform produced them:
switching the same working copy between a Windows and a Linux build (for example MinGW to
WSL) makes `make` clear the objects and rebuild automatically on the next run.
`make clean` is only needed to throw the build output away deliberately; a fresh clone on
the CS Academy server never needs either.

## Seeded demonstration data

`./stackdesk --seed` (on a new, empty database) or `make demo` fills the desk with the
following fictional records. `make demo` first removes `demo.db`, its backup and any
stale lock directory, so a previous run that advanced the desk date cannot block the
fixed `2026-11-01` demo date. Admin can also use **Reset demo data** on the Overview to replace a damaged or edited snapshot with the same seeded records at the current desk date; the previous snapshot remains as the `.bak` backup.

| Book | Title | Author | Copies | Topics |
| --- | --- | --- | --- | --- |
| BK101 | Practical C++ | Ana Reed | 2 | c++, programming, beginner |
| BK202 | Data Structures | Jun Wu | 2 | data structures, algorithms, programming |
| BK314 | Computer Systems | Maya Patel | 1 | computer architecture, systems |
| BK410 | Algorithms in Practice | Lena Torres | 2 | algorithms, problem solving, programming |
| BK532 | Database Design | Nora Bennett | 1 | databases, sql |
| BK645 | Operating Systems | Ethan Cole | 1 | operating systems, systems, concurrency |
| BK708 | Software Engineering | Priya Nair | 2 | software engineering, testing, teamwork |
| BK816 | Discrete Mathematics | Iris Feng | 1 | discrete mathematics, mathematics, logic |
| BK903 | Human-Computer Interaction | Owen Park | 2 | hci, design, usability |
| BK950 | Compiler Construction | Ruth Imani | 1 | compiler construction, programming, systems |

| Reader | Name | Tier |
| --- | --- | --- |
| S01 | Alex Chan | Student |
| S02 | Jamie Ho | Student |
| S03 | Morgan Lam | Student |
| S04 | Riley Tsang | Student |
| S05 | Casey Ng | Student |
| S06 | Priya Shah | Student |
| F01 | Taylor Lee | Faculty |
| F02 | Jordan Wong | Faculty |

The desk starts with seven open loans, five closed loans and three reservations:

- **Overdue:** BK314 loaned to S03 is 26 days overdue. BK101 and BK708 are due in two
  days, so the Active view shows both red and amber states.
- **History:** S01 renewed BK202 before returning it; S03 and F02 returned late; S02
  and F01 have on-time returns. The All users report has non-zero borrowed, renewal,
  returned and late-returned counts.
- **Queues:** S04 and S06 wait for BK532. BK816 has a ready pickup for S05, offered
  yesterday and valid through tomorrow; advancing the desk date past tomorrow expires
  the offer and makes the copy available again.
- **Empty cases:** S05 and S06 have no loan history, and BK950 has no loans or queue,
  so those screens also have a meaningful empty state.

## CS Academy server compatibility

The committed tree was checked from a fresh clone on Ubuntu 24.04 (the CS Academy
platform family) with g++ 13.3.0:

- `make` compiles every file with `-std=c++17 -pedantic-errors -Wall -Wextra -Wpedantic`
  and reports no warnings or errors.
- The specification's plain command `g++ -pedantic-errors -std=c++17 *.cpp -o main`
  also works from the repository root, because the vendored header is included by its
  repository-relative path. No `-I` flag is needed.
- The binary links only the C++ standard library, `libm` and `libc`; `ldd ./stackdesk`
  shows no third-party library. Nothing is installed, downloaded or configured, so a
  grading account needs no root access and no network.
- The only compiler requirement is C++17 (g++ 9 or newer, which `std::filesystem` in
  `storage.cpp` needs; FTXUI itself needs GCC 7 or newer). The specification explicitly
  allows `-std=c++17` for projects using modern C++ or header-only libraries.
- `make test`, `make frame`, `--frame` and `--cli` need no terminal, so they also work
  over a non-interactive SSH session. The interactive TUI itself uses only standard
  ANSI escapes plus POSIX terminal calls and needs no terminfo database.

## Third-party library

The TUI is built on FTXUI, vendored inside the repository as one self-contained header:

| Property    | Value                                                                                                                                                     |
| ----------- | --------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Library     | FTXUI (Functional Terminal User Interface)                                                                                                                |
| Version     | 7.0.3, amalgamated build `f921fad`                                                                                                                        |
| Licence     | MIT, copyright Arthur Sonzogni; `LICENSE` shipped next to the header                                                                                      |
| Path        | `third_party/ftxui/ftxui_all.hpp`                                                                                                                         |
| Integration | Header-only; `#define FTXUI_IMPLEMENTATION` appears in exactly one translation unit, `tui_app.cpp`, which is also the only file that includes the header. |

The amalgamated single header contains both the declarations and the implementation, so
copying the directory is the whole installation step; upstream FTXUI otherwise ships its
implementation as `.cpp` sources, and the amalgamated release is the distribution it
documents for header-only use. Provenance — the upstream URL, the exact version tag and
the SHA-256 checksum — is recorded in `third_party/ftxui/README.md`. Because the header
lives in the working tree, the grader can run `make` with no network access, no root
installation and no dependency resolution; the only requirements are a C++17 compiler and
a terminal, and the Makefile supplies the include path and the threading flag.

## What the screens show

| Screen       | Contents                                                                                                                                                                                                             |
| ------------ | -------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| Overview     | Web-UI-style dashboard: four static metric cards, a selectable Catalog at a glance (Enter opens that title in Catalog), a Pickup queue listing every title with a queue (PageUp/PageDown flip pages; Enter opens the title in Reservations), loan policies with a short newcomer explanation, and quick actions. In Admin mode the action bar also has **Reset demo data**, which asks for confirmation and replaces the whole snapshot with the default demo set at the current desk date. |
| Catalog      | Searchable book table with copies, copies left, copies on loan and queue length. A detail view shows the brief, topics and the reservation queue, and offers borrow/reserve; admin can add a book, edit one (title, author, brief, topics, copies and its 5-character Book ID) or delete one. Right from the book list enters the queue detail, Up/Down walk the waiting readers and Left returns to the list; Enter on a queue row offers Cancel a reservation. |
| Users        | Searchable user table with tier and open/overdue counts. Below the reader summary the detail shows one **Loan history** area with three foldable groups under a single shared Book/Borrowed/Due/Rnw/Status header: **Current reservation** first (book id under Book and `queue position N` under Status), then **Currently borrowed**, then **Past loans**. Rows are selectable: Enter on a reservation offers Cancel reservation, on an open loan offers Return book/Renew book, and on a past loan offers Show Record, which switches to the Circulation Returned tab with that record selected. Right/Left move between the user list and this foldable area. Offers borrow/return/renew; the Admin buttons are ordered Add user, Edit user, Delete user. |
| Circulation  | Loan register showing the book title with its id and the reader name with their id, borrowed date, due date and a one-line status such as `5d overdue`, `due in 9d` or `returned 2026-11-20`. A record search box sits at the right of the filter row and narrows the current tab by book or reader id/name. Filter buttons **Active** / **Recent** / **Returned**: Active has foldable *Overdue* and *On loan* groups (overdue first, oldest due date, then on loan due soonest); Recent sorts newest borrow first, with a later same-day checkout on top; Returned sorts newest return first, with a later same-day return on top. Borrow, return, renew, and (admin) set the desk date, hit **Reset Time** to return to today's real date, or **Delete record** the selected loan in any of the three tabs. Invalid loans show `Invalid (due to set date)` in Active/Recent and `Returned … (invalid)` in Returned, in red. In Admin mode the latest recorded activity date — the one that blocks moving the desk date earlier — is purple. |
| Reservations | Searchable list of titles (title, author, id or topic) with each title's FIFO queue, position and pickup promise; join or cancel a reservation. The detail shows Copies total, Available, On loan and Waiting; Available 0 is red, Available >0 green and Waiting >0 magenta, and Right enters the queue, Up/Down walk the readers and Left returns to the title list; Enter on a queue row offers Cancel a reservation. The "Pick a title to see its FIFO reservation queue." hint sits below the two buttons. |
| Reports      | Admin-only. Three preview tabs: **Individual user** (searchable reader list with the reader's loan history and current reservation on the right; Enter on a reader opens that reader's download confirmation), **All users** (User, Tier, Borrowed, Renewals, Returned, Late Returned) and **Inventory** (catalog stock and queue table). The bottom **Download** button opens a confirmation page that explains the report, lets the file name be changed, and writes the CSV matching the current tab; All users exports exactly the summary columns shown in its tab. The default file name follows the tab (`report_<reader-id>.csv`, `report_all_users.csv` or `report_inventory.csv`) and stays editable. |

## Colour semantics

Colour is used for state, not decoration, and only the status word or number is tinted so
the tables stay readable without colour:

| Colour | Meaning | Examples |
| --- | --- | --- |
| Red | Needs attention | `5d overdue`, `late ret …`, `Invalid (due to set date)`, 0 available copies, overdue count |
| Amber | Due soon | `due today`, `due in 1d`, `due in 2d` (heading and `(Shift + Up)` hints) |
| Green | Healthy / success | available copies above zero, ready for pickup, saved changes |
| Cyan | Identity / heading | detail titles and neutral dashboard numbers |
| Magenta | Reservations / waiting; latest recorded activity (Admin) | queue position, readers waiting, the date that limits Set desk date |
| Dim | Secondary / done | returned loans, hints, zero counts |

Every coloured state also keeps its words, so the screens remain usable with colour
disabled.

Every successful action is saved immediately by rewriting the snapshot exactly as the
line-based menu does. A rejected action leaves the data untouched and reports the reason
in the status footer, in red; a successful one reports it in green.

## Real-time date

The desk is day-based: a loan is due on a date, not at a time, so the only real-world
input is **today's local date**. `Date::today()` reads it with the standard C++ library
(`std::chrono` / `std::localtime`), and a fresh database starts on that date. Admin mode
can move the desk date for demos with **Set desk date**, and **Reset Time** (or option 5
in the line-based Circulation menu) calls the same `advanceDay` path with `Date::today()`,
saves the snapshot and tells the footer the date was reset to real time. No dependency
beyond the C++ standard library is involved, so the repository stays header-only plus the
vendored FTXUI; the time of day is deliberately not stored, which keeps the text snapshot
deterministic.

Moving the desk date backward is limited by the **latest recorded activity** — the newest
loan issue/renewal date, return date or ready pickup-offer date. A desk with no recorded
activity can move freely, but after borrowing on 2026-12-11 it cannot be moved earlier
than 2026-12-11, so borrow/renew/return actions cannot end up dated after the desk date.
`--date` remains a testing override for inspecting older snapshots. Data created before
this rule (or loaded with `--date`) is labelled automatically: Active/Recent rows show
`Invalid (due to set date)` and Returned rows show `Returned … (invalid)`, in red; such
loans cannot be returned or renewed. The blocking date itself is purple in the Admin register and in the rejection message when an earlier date is refused. Date travel from a
valid snapshot cannot create new invalid rows, so the bulk Remove Invalid button was
removed; any legacy invalid row can still be removed individually with **Delete record**.

## TUI layout and key bindings

The screen has a header (project name, current role, desk date and key hints), a left
sidebar listing five sections in User mode or six in Admin mode plus `Switch role (F2)`, `Help (F1)` and `Quit (F10)`,
a main panel, and a status footer showing the result of the last action.

| Key             | Action                                                                                                                     |
| --------------- | -------------------------------------------------------------------------------------------------------------------------- |
| Up / Down       | Move the highlight in the current list or menu.                                                                            |
| Shift+Up        | Jump to the search box of the Catalog, Users, Circulation or Reservations page.                                            |
| Shift+Left      | Jump back to the section menu from any page (the sidebar shows this hint at its bottom-left).                                |
| Shift+Down      | Jump to the first button of the current page's bottom action bar.                                                          |
| Tab / Shift+Tab | Move to the next or previous control in the current panel.                                                                 |
| Left / Right    | Move between the sidebar and the main panel.                                                                               |
| Enter           | Open the highlighted section, or activate the focused button; in a form, move to the next field or submit on the last one. |
| Esc             | Return to the section menu, close a dialog, or close the help overlay (its Close button or Enter work too).                 |
| F1              | Open or close the help overlay.                                                                                            |
| F2              | Switch between User and Admin mode; switching to User while in Reports returns to Overview.                                |
| F10             | Quit.                                                                                                                      |

The Catalog, Users, Circulation and Reservations search rows end with an amber
`(Shift + Up)` hint, and the sidebar shows an orange `(Shift + Left)` pinned to its
bottom-left corner.

Forms — add book, add user, edit book, edit user, delete book, delete user, set desk date,
borrow, return, renew, join the waiting queue and cancel a reservation — open as modal
dialogs with labelled text fields and Submit/Cancel buttons. Invalid input is reported
inline in red and does not close the dialog. Book IDs are exactly **2 letters + 3 digits**
(e.g. `BK101`); editing the ID moves the book's loans and hold queue to the new id.
User IDs in the Add/Edit user dialogs are exactly **1 letter + 2 digits** (e.g. `S01`).
Deleting a book or reader is refused while it still has an active loan or reservation.
The Delete book and Delete user buttons first open a one-field search dialog (Book id or
title / User id or name); choosing a record opens the confirmation page. Deleting a loan
record from Circulation is an Admin action available in Active, Recent and Returned, and
always asks for confirmation because it cannot be undone.

The Reports page has three tabs (Individual user, All users, Inventory) switched with
`Left`/`Right` and `Enter`, like the Circulation filters. Its **Download** button opens a
confirmation dialog that names the selected report, explains that the CSV is written with
the file name shown and that an existing file is refused, and lets that name be edited before
`Submit` writes the file.

Every page except Reports also has a **Refresh** button at the end of its action bar. Refresh re-offers every free copy to the head of that title's waiting queue, saves the snapshot when a waiting reader becomes ready, then redraws all pages and shows either `Refreshed · no changes` or `Refreshed · offered N reservation(s)`. It does not change the desk date or expire pickup offers.

The dialogs that ask for a book or a reader — Borrow, Return, Renew, Join the waiting
queue and Cancel a reservation — use live searches instead of plain id boxes, the same
idea as the search bar on the Catalog screen. Typing part of an id, title, name or tier
shows up to five matching records under the field; `Up`/`Down` moves through them and
cycles through the hidden remainder at the top/bottom edge, and `Enter` takes the
highlighted record and moves to the next field. The Catalog and Circulation
`Borrow` buttons and the Users screen `Borrow book` button all open the Borrow dialog,
with the currently selected record already filled in.

Inside any dialog, `Left`/`Right` move the text cursor one letter at a time as usual. When
the cursor is already at the first letter, `Left` steps back to the previous part of the
cycle; when it is at the last position, `Right` steps on. The cycle is
`Submit` → `Cancel` → first field start → first field end → second field start → second
field end → … → `Submit`, and `Left` reverses it. An empty field counts as a single stop;
`Tab` still steps forward as before.

Every book/user dialog puts the cursor where input is still needed: when the book was
already chosen (Catalog, Reservations) it starts in the **User** box; when the reader was
already chosen (Users) it starts in the **Book** box; from a Circulation loan both defaults
are filled, so it starts on **Submit**. The arrow and Tab navigation is unchanged, so a
default can still be changed. Return and Renew list **Book first and User second**; once a
user is entered, their open loans are printed under the fields (or the dialog says there
are none). In the Circulation register, `Enter` on an Active or Recent row opens a small
**Loan actions** box with `Return` and `Renew` buttons already matched to that loan.

The five loan/hold actions — Borrow, Return, Renew, Join the waiting queue and Cancel a
reservation — end with a **final check**: submitting the form opens a confirmation box
that restates the book (with its book id in parentheses), author, user (with their user id
in parentheses), tier and the dates or queue position, with `Confirm` and `Cancel` at the
bottom. `Confirm` (or `Enter`) applies the action; `Cancel` (or `Esc`) returns to the form
so its values can still be changed. Nothing is written to the snapshot until `Confirm` is
chosen, and a rejected action shows its reason back in the form.

Pressing `Enter` on a row opens a small **Record actions** box for the selected record on
every list screen except Reports and Overview: Catalog offers Borrow and Reserve (plus
Edit book/Delete book in Admin mode), Users offers Borrow book, Return book and Renew
book (plus Edit user/Delete user in Admin mode), Circulation offers Return and Renew for
an open loan (plus Delete record in Admin mode on any tab), and Reservations offers Join
the queue and Cancel a reservation for that title. These are the same actions as the
buttons below the list, already matched to the selected record.

On the Circulation screen, `Active`, `Recent` and `Returned` are buttons: move to one and
press `Enter` (or click it) to switch the register. In the Active view the `Overdue` and
`On loan` group titles are buttons too — activate one to fold or unfold that group. The
group titles stay visible with a `0` count when a group is empty. The `Returned` view only
needs `Borrow` (the loans are already closed), so it hides the bottom `Return` and `Renew`
buttons. In User mode, pressing `Enter` on a Returned record reports
`Record deletion only available in Admin mode`; deleting a loan record is an Admin action.

The Circulation panel is walked with `Left`/`Right`: `Active` → `Recent` → `Returned` →
the record search box → `Borrow` → `Return` → `Renew` (then `Set desk date` in Admin
mode) → `Active`. `Left` reverses the walk; from `Active` it returns to the section menu.
Inside the search box the arrows move the text cursor first: at the start, `Left` goes on
to `Returned`, and at the end, `Right` goes on to `Borrow`. `Up`/`Down` step from the
filter row or the action row into the loan records (first row from the top, last row from
the bottom). The search box can also be reached with `Tab` or `Shift+Up`; typing narrows
the records of the current tab by book or reader id/name, and clearing it restores the
list.

## Line-based menu

`./stackdesk --cli` (or running without a terminal, which falls back automatically) opens
the line-based menu. It shares the same snapshot, domain rules and saved data as the TUI,
and now covers the same actions:

- **H** opens a Help page; **M** switches role; **R** reconciles waiting queues.
- Catalog, Users and Reservations show their tables immediately, without an empty search
  first. Lists show at most 20 rows; type `?term` at an ID prompt to filter the list and
  Enter to go back.
- Borrow, Return, Renew, Reserve, Cancel, Edit and Delete actions show the matching book
  or user table before asking for an ID.
- Admin also has Reports, Add/Delete book, Add/Delete user, Delete loan record and
  **Reset demo data**. Reports are Admin-only in both interfaces and the All users CSV is
  the same summary as the TUI tab.
- Book IDs use `BK101` and reader IDs use `S01` in both interfaces. Delete and Reset ask
  for a `y/N` confirmation; ordinary actions execute as soon as the ID is entered.

## How the code meets the technical requirements

| Requirement                                                    | Implementation                                                                                                                                                                                                                                                                 |
| -------------------------------------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Self-learned non-syllabus topic                                | Runtime polymorphism and smart-pointer ownership: `LoanPolicy` is an abstract base class with `virtual` methods; `StudentPolicy` and `FacultyPolicy` override them, and `Policies` owns both through `std::unique_ptr`. See `policy.h` and `policy.cpp`.                       |
| Additional self-learned topic: header-only third-party library | FTXUI 7.0.3 is vendored as one amalgamated header in `third_party/ftxui/ftxui_all.hpp` and integrated with the single-translation-unit `FTXUI_IMPLEMENTATION` pattern in `tui_app.cpp`. See "Third-party library" above and Chapter 2 of the learning materials.               |
| Dynamic memory management                                      | `std::unique_ptr<LoanPolicy>` members own heap objects and release them automatically; the base class has a virtual destructor so deletion through the base type is correct. No manual `delete` is written.                                                                    |
| Structured data organisation                                   | `std::map` indexes books and users by ID; `std::vector` stores the loan log and report rows; `std::deque` keeps each title's FIFO reservation queue with cheap removal.                                                                                                        |
| File input/output                                              | `storage.cpp` reads and writes a versioned text snapshot (`STACKDESK 2`), validates every record on load, and replaces the primary file only after a complete validated draft is written. A one-generation backup (`FILE.db.bak`) is kept.                                     |
| Multi-file architecture                                        | Declarations in `date.h`, `policy.h`, `model.h`, `storage.h`, `desk.h`, `tui.h`, `app.h`; implementations in the matching `.cpp` files; `tui_app.cpp` implements the full-screen TUI; `main.cpp` is the entry point.                                                           |
| Modular functions and modes                                    | Domain modules (`catalog`, `users`, `circulation`, `reservations`, `reports`) are independent of the presentation layer; the full-screen TUI (`tui_app.cpp`) and the line-based menu (`tui.cpp`, `app.cpp`) both drive them. Two operating modes change the available actions. |
| External header-only libraries                                 | FTXUI 7.0.3 (MIT) for the TUI, vendored in-tree and built from source by the Makefile. The standard library is otherwise the only dependency.                                                                                                                                  |

## Storage format

A snapshot is a small line-based text file:

~~~
STACKDESK 2
DATE 2026-11-01
BOOK "BK101" "Practical C++" "Ana Reed" "A hands-on introduction." 2
TOPICS "BK101" "c++,programming"
USER "S01" "Alex Chan" "alex@example.invalid" STUDENT
LOAN "BK101" "S01" STUDENT 2026-11-01 2026-11-15 0 -
HOLD "BK532" "S03" WAITING -
END
~~~

Loading validates field counts, identifiers, dates, foreign keys and stock, and
reports the failing line. A missing primary with a backup present is refused rather
than silently started empty. A second desk process cannot open the same database
until the first exits.

The lock directory records the id of the process that owns it, so a directory left
behind by a process that was killed (closing the terminal window is the usual cause) is
detected and recovered automatically on the next start instead of blocking it. Only a
lock owned by a still-running process is refused.

The TUI and the line-based menu share this format; switching between them changes only
the presentation layer, never the file.

## Team roster and work areas

| Team member   | Student ID          |
| ------------- | ------------------- |
| Kevin         | To fill             |
| William Shi   | To fill             |
| Eunice        | To fill             |
| Team member 4 | Name and ID to fill |
| Chen Xuan Tao | 3036472431          |

| Role | Module and integration responsibility                                                                                                                                |
| ---- | -------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| A    | Catalog add, search and edit in `catalog.cpp`.                                                                                                                       |
| B    | User registration, query and editing in `users.cpp`.                                                                                                                 |
| C    | Borrowing, renewals and returns in `circulation.cpp` with `policy.cpp`.                                                                                              |
| D    | FIFO reservations and pickup expiry in `reservations.cpp`; reports in `reports.cpp`.                                                                                 |
| E    | Persistence in `storage.cpp`, terminal presentation in `tui.cpp`/`app.cpp`, full-screen TUI in `tui_app.cpp`, third-party header vendoring, and build in `Makefile`. |

## Project evidence

- [Learning materials](LEARNING_MATERIALS.md)
- [Testing report](TESTING_REPORT.md)
- [AI usage declaration and log](AI_USAGE.md)

The course requires an accessible hosted video demonstration link; add it here before
the final submission.
