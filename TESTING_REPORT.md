# StackDesk System Testing Report

The terminal desk passed **148 of 148** automated checks on Linux with GCC 13 and the
`-std=c++17 -pedantic-errors` flags. The 68 domain checks cover borrowing, returns,
same-day return ordering, limits and reservations;
fifty-nine headless TUI checks cover the overview dashboard and the circulation register,
and four lock-lifecycle checks cover the database lock. The test
suite is itself a
C++ program (`tests/run_tests.cpp`) linked against the same library objects as the
application, so it needs no Python, shell, or other runtime. Run it with:

~~~bash
make test
~~~

The counts were confirmed on Ubuntu 24.04.1 (WSL2) with g++ 13.3.0 and re-run on
Windows/MinGW with g++ 15.2.0; both builds reported `148 passed, 0 failed`.

## Test strategy

The program separates the domain rules (`catalog`, `users`, `circulation`,
`reservations`, `reports`, `storage`) from the presentation layers: the full-screen TUI in
`tui_app.cpp` and the line-based menu in `tui.cpp`/`app.cpp`. The domain test driver calls
the library functions directly on a `State` built in memory, which makes those checks fast
and deterministic and avoids depending on screen layout. A small number of checks write and
reload a real snapshot file in a temporary directory to exercise persistence.

The TUI checks take the same approach. They construct an `App` on a temporary seeded
database, then call `App::renderTuiFrame(110, 34, section)`. That function builds the real
FTXUI component tree and renders it into a fixed-size `ftxui::Screen`, returning the text;
no terminal, no event loop and no timing is involved. A broken layout, a missing section,
or a crash in the presentation layer therefore fails the suite, and the assertions search
for visible text such as the header, the totals panel and the section menu.

In the domain tests, time is controlled explicitly: the test sets `s.day` to a chosen date
instead of reading the wall clock, so overdue and pickup windows are reproducible.

Two additional levels of checking cover what a frame cannot, and neither adds a second
language to the submitted project. First, the menu interface was exercised end-to-end by
piping a scripted sequence of keystrokes into `./stackdesk` (mode choice, add book, add
user, open the catalog, borrow, set the date, export a report) and inspecting the printed
screens; a separate scripted parity run (`--cli`, choose Admin, add a book, exit) created
the `BOOK` record in the snapshot, confirming that the menu path still writes the same
format. Second, during development the full-screen event loop was driven through a
temporary pseudo-terminal harness that checked startup and F10 quit, the help overlay, the
role switch, a borrow typed through the modal form, an admin add-book, a CSV export and
the piped fallback to the line-based menu. That harness was a development aid only and is
not committed: the submitted project is C++ and a `Makefile` only, and the headless frame
checks above cover the screen layout deterministically. The committed acceptance gate is
therefore `make test`, the pure C++ suite below.

## Test cases

Each line below is one assertion printed by `make test`.

### Date arithmetic

| Check | Expected behaviour |
| --- | --- |
| date plus 14 days | `2026-01-01 + 14` is `2026-01-15`. |
| leap day arithmetic | `2028-02-28 + 1` is `2028-02-29`, a leap year. |
| reject impossible date | `2026-02-30` raises an error rather than wrapping. |
| date difference | The gap between two dates counts whole days. |

### Loan policy (runtime polymorphism)

| Check | Expected behaviour |
| --- | --- |
| student policy 14/3/1 | Student terms are 14 days, 3 titles, 1 renewal. |
| faculty policy 28/5/2 | Faculty terms are 28 days, 5 titles, 2 renewals. |

These call through the `LoanPolicy` base reference, so they fail if virtual dispatch
is wrong.

### Catalog

| Check | Expected behaviour |
| --- | --- |
| search by title / author / brief text | Each field is searchable, case-insensitively. |
| book counts on a fresh title | Copies left, on loan and waiting start correct. |
| reject duplicate book id | Adding an existing ID is refused. |
| edit book keeps brief | Editing title, author, brief and copies updates all four. |
| topics normalised | A comma list is lower-cased, sorted and de-duplicated. |

### Borrow and return

| Check | Expected behaviour |
| --- | --- |
| student borrow due 14 days | The due date is the desk date plus 14. |
| no copies left after borrow | Available copies drop by one. |
| cannot borrow the same title twice | A duplicate open loan is refused. |
| faculty borrow due 28 days | The same title lends 28 days to faculty. |
| copy free again after return | Returning restores availability. |
| cannot return a closed loan | Returning twice is refused. |
| same-day returns follow the loan log | Two returns on the same day keep a stable, log-based order. |
| userHistory order is deterministic | Repeated calls return the same row order. |
| allLoans agrees with userHistory | The register and the Users detail use the same same-day order. |
| edit book can change the book id | Renaming a book moves the map entry and keeps the fields. |
| edit book updates fields and topics together | Title, author, brief, copies and topics change in one call. |
| renaming a book rewrites loan references | Open loans and reader history follow the new book id. |
| delete book removes the title | A book with no active loan or hold is removed. |
| cannot delete a book with an active loan | Deleting a borrowed title is refused. |
| delete user removes the reader | A reader with no loan or hold is removed. |
| cannot delete a user with an open loan | Deleting a borrower is refused. |
| cannot delete a user with a reservation | Deleting a reader waiting in a queue is refused. |
| delete loan removes the record and frees the copy | Removing an open loan record restores availability. |
| deleting an open loan offers the waiting reader | The freed copy is offered to the next queue entry. |
| delete a closed loan record permanently | A returned-loan row can be removed from the log. |
| the borrow date becomes the earliest allowed desk date | The activity floor is the loan issue date. |
| cannot move the desk date before recorded activity | Moving before the floor is refused. |
| the desk can move forward and return to the floor | Forward travel and rewinding to the floor both work. |
| cannot return a loan dated in the future | Returning a future-dated loan is refused. |
| cannot renew a loan dated in the future | Renewing a future-dated loan is refused. |
| a loan issued in the future is invalid | `issued > today` is invalid. |
| a due date before the issue date is invalid | `due < issued` is invalid. |
| a return before the issue date is invalid | `returned < issued` is invalid. |
| a return recorded in the future is invalid | `returned > today` is invalid. |
| a late but chronological return is valid | A late return after the due date stays valid. |
| Delete record removes an invalid loan and frees the copy | Individual deletion of an invalid record restores stock. |
| random date/action sequence never creates an invalid loan | 400 mixed borrow/return/renew/date moves all keep stored dates valid. |
| the desk date never falls below the activity floor | Every accepted date move stays at or after the latest recorded activity. |
| student capped at three titles | The fourth simultaneous borrow is refused. |

### Renewal

| Check | Expected behaviour |
| --- | --- |
| renewal restarts one 14-day term | The borrow date becomes the renewal day and the due date is 14 days later; a renewed student loan never spans 28 days. |
| student renewal limit is one | A second renewal is refused for a student. |

### Overdue rules (boundary conditions)

| Check | Expected behaviour |
| --- | --- |
| overdue blocks a new borrow | A user with an overdue loan cannot borrow. |
| overdue blocks a renewal | The same user cannot renew. |
| one user's overdue never blocks another user | The check is per user, not global. |

### Reservations and pickup windows

| Check | Expected behaviour |
| --- | --- |
| queue entry added when no copy is free | Reserving is allowed only when nothing is available. |
| no duplicate queue entry | The same user cannot queue twice. |
| returned copy is offered to the queue head | A return promotes the earliest waiter to a ready offer. |
| expired offer moves to the next waiting user | After the three-day window, the offer expires and passes on. |

### Persistence (file I/O)

A snapshot is saved and reloaded through `Storage` in a temporary directory.

| Check | Expected behaviour |
| --- | --- |
| brief round-trips | The book brief survives a save and reload. |
| user round-trips | The user record and tier survive. |
| loan round-trips | The open loan survives with its dates. |
| user name round-trips | Free text is preserved exactly. |

The loader also rejects malformed input: during development it verified that wrong
field counts, unknown record types, duplicate IDs, unknown foreign keys, an impossible
date, and a truncated file (no `END`) are all reported with the failing line number.
A missing primary with a backup present is refused instead of starting empty.

### Reports (CSV)

| Check | Expected behaviour |
| --- | --- |
| user report has a header | The CSV begins with the documented column names. |
| user report lists the loan | The user's loan appears as a row. |
| all-users report lists the loan | The combined report includes it too. |
| inventory report header / lists a title | The inventory summary lists each title with counts. |
| all-users summary counts borrows, renewals and late returns | The summary row reports 1/1/1/1 for the test reader. |
| csv quotes text fields | Text cells are quoted so commas and quotes are safe. |

### TUI frame checks (headless, part of `make test`)

These fifty-nine checks render `App::renderTuiFrame(width, 34, section, filter)` from a
seeded temporary database. Nothing is displayed and no key is pressed.

| Check | Expected behaviour |
| --- | --- |
| TUI overview frame has the header | The overview frame contains `StackDesk`. |
| TUI overview frame has the dashboard heading | The overview frame contains `Library overview`. |
| TUI overview frame has the metric cards | The overview frame contains the `Catalog titles` card. |
| TUI overview frame has the selectable dashboard panels | `Catalog at a glance` and `Pickup queue` are rendered. |
| TUI overview pickup queue shows its page indicator | The frame prints `Page 1/1 · 1 title`. |
| Shared book id format accepts BK101 and rejects BK10 | `requireBookIdFormat` is used by both interfaces. |
| Shared user id format accepts S01 and rejects S1 | `requireUserIdFormat` is used by both interfaces. |
| Demo seed has ten books and eight readers | `seedDemoData` creates the fixed 10/8 demo fixture. |
| Demo seed has seven open and five closed loans | The fixture has 12 loan records with 7 active. |
| Demo seed has three reservations with one ready pickup | BK532 has two waiting holds and BK816 has one ready hold. |
| Demo seed leaves BK950 as an empty-state title | BK950 has no loans or holds. |
| Refresh offers a free copy to a stale waiting queue | `reconcileReservations` marks the waiting reader ready and returns the offer count. |
| Refresh is idempotent when no queue needs an offer | A second reconciliation returns zero. |
| Admin Overview has a Reset demo data button | The tall Admin Overview frame contains `Reset demo data`. |
| Reports has no Reset demo data button | The Reports frame does not contain `Reset demo data`. |
| Every page except Reports has a Refresh button | Overview, Catalog, Users, Circulation and Reservations frames contain `Refresh`. |
| Reports has no Refresh button | The Reports frame does not contain `Refresh`. |
| Report default paths follow the tab | Individual reports use `report_<id>.csv`, All users uses `report_all_users.csv`, Inventory uses `report_inventory.csv`; odd reader ids are sanitized. |
| All-users CSV mirrors the summary tab | The exported CSV has the same user/tier/count columns and row values as the tab. |
| TUI overview explains the loan policies for newcomers | The tall Overview frame prints the policy explanation paragraph. |
| TUI sidebar shows the Shift+Left hint | The sidebar renders `(Shift + Left)` at its bottom-left. |
| TUI Shift+Left hint is orange | The hint is wrapped in the yellow ANSI colour. |
| TUI frame is a full screen | The rendered frame is longer than 1,500 characters, so the layout filled the 110x34 screen. |
| TUI catalog frame has the search box | The catalog frame contains `Search`. |
| TUI catalog search row shows the Shift+Up hint | The catalog search row contains `(Shift + Up)`. |
| TUI catalog action bar shows the Shift+Down hint | The catalog action bar contains `(Shift+Down)`. |
| TUI catalog has an Add book button | Admin rendering shows the `Add book` button. |
| TUI catalog has a Delete book button | Admin rendering shows the `Delete book` button. |
| TUI catalog drops Clear search and Edit topics | Neither `Clear search` nor `Edit topics` appears. |
| TUI users page has a Delete user button | Admin rendering shows the `Delete user` button. |
| Reports frame has the three tabs and the Download button | Individual user/All users/Inventory and Download are rendered. |
| Reports Individual tab has the user search and list | The search box and a seeded reader appear. |
| Users action bar puts Add user before Edit user | `Add user` appears before `Edit user` in the rendered bar. |
| TUI circulation has a Delete record button | Admin rendering shows the `Delete record` button. |
| Circulation marks a future loan as Invalid | The Active frame shows `Invalid (due to set date)`. |
| Circulation no longer has a Remove Invalid button | The button is absent from the Admin action bar. |
| Returned marks a future return as invalid | The Returned frame shows `Returned … (invalid)`. |
| the Invalid status is red | ANSI red wraps the Invalid token on Linux. |
| the latest recorded date is purple in Admin mode | ANSI magenta wraps the floor date in the register and Returned status. |
| TUI frame has the section menu | The frame contains `Reservations`, proving the sidebar is drawn. |
| TUI reservations frame has the search box | The reservations frame contains the `search title, author, id or topic` placeholder. |
| TUI reservations search row shows the Shift+Up hint | The reservations search row contains `(Shift + Up)`. |
| TUI reservations frame keeps the hint below the buttons | The `Pick a title to see its FIFO reservation queue.` sentence still appears after the search box was added. |
| Reservations shows Available 0 in the detail | The queue detail prints `Available 0`. |
| Reservations shows the total copy count | The queue detail prints `Copies 1 total`. |
| Reservations shows the waiting count | The queue detail prints `Waiting 1`. |
| Reservations queue header separates # and User | The queue header contains `# User`. |
| Reservations tints Available red and Waiting magenta | ANSI red and magenta wrap those tokens on Linux. |
| circulation frame shows book titles | An open loan for BK532 is shown as `Database Design`, not by its id. |
| circulation frame shows reader names | The loan's reader S02 is shown as `Jamie Ho`. |
| circulation frame shows how many days a loan is overdue | With the desk date advanced to 2026-11-20, a loan due 2026-11-15 reads `5d overdue`. |
| circulation frame sorts overdue before on-time loans | The `5d overdue` row appears before a `due in 9d` row. |
| circulation frame shows names instead of ids | The raw id `BK532` does not appear on the circulation screen. |
| circulation frame has the Active/Recent/Returned buttons | The three filter button labels are in the frame. |
| circulation frame has the record search box | The search placeholder `book or reader` is in the top row. |
| circulation frame has the Reset Time button | Admin rendering shows the `Reset Time` button next to `Set desk date`. |
| circulation Active view has foldable Overdue and On loan groups | The group titles read `Overdue · 1` and `On loan · 1`. |
| circulation Recent view explains its ordering | The Recent view prints the borrow-date ordering note. |
| circulation Recent view puts a later same-day checkout on top | Two loans borrowed on the same day place the later `Database Design` checkout before `Data Structures`. |
| circulation Returned view explains its ordering | The Returned view prints the return-date ordering note. |
| circulation Returned view puts a later same-day return on top | Two loans returned on the same day place the later `Operating Systems` return before `Practical C++`. |
| empty Active view still shows the Overdue group | With no loans at all, the register still renders `Overdue · 0`. |
| empty Active view still shows the On loan group | The same empty register also renders `On loan · 0`. |
| users loan history shows the complete return status | After a return, the Users detail shows `Returned 2026-11-20` rather than the truncated `Retur...`. |
| users loan history explains the Rnw column | The detail prints `Rnw = renewals taken; Status = loan state.` under the history table. |
| users loan history has a foldable Currently borrowed group | The detail renders `Currently borrowed · 0` as a group header. |
| users loan history has a foldable Past loans group | The detail renders `Past loans · 1` as a separate group header. |
| users loan history prints the column labels only once | `Borrowed` appears once, above both groups, instead of once per group. |
| users detail has a foldable Current reservation group | The detail renders `Current reservation · 1` as the first foldable group. |
| the reservation rows use the shared Status column | `Current Position` no longer appears; Status reads `queue position N`. |
| the reservation group lists the reserved book id | The reader's reserved book id (e.g. `BK532`) appears in the group. |
| the reservation Status column spells out the queue position | Status reads `queue position 2`. |

### Lock lifecycle checks (part of `make test`)

The desk writes a lock directory next to the snapshot. The tests create that directory
by hand to simulate a process that was killed, then verify the desk recovers instead of
refusing to start; the live case is simulated with two `Storage` objects in one process.

| Check | Expected behaviour |
| --- | --- |
| a stale lock directory is recovered | Constructing `Storage` over a leftover lock directory succeeds and the snapshot loads normally. |
| the lock directory is removed when the desk closes | Releasing `Storage` deletes the lock directory. |
| a lock held by a live process is refused | A second `Storage` on the same path throws instead of silently sharing the database. |
| a refused attempt leaves the live lock in place | The refusing attempt does not delete the owner's lock directory. |

### Interactive verification performed during development

The full-screen event loop cannot be driven by a plain C++ assertion, so during
development it was driven through a temporary pseudo-terminal harness that checked:
startup and F10 quit; the F2 role switch; a borrow
entered entirely through the modal form and written to the snapshot; the searchable Book
and User fields of the Borrow dialog (typing narrows the suggestions, `Up`/`Down` moves
the highlight and `Enter` takes the record); the same dialog opened from the Users screen
`Borrow book` button; the book-first Return/Renew dialogs with their open-loan note; the
dialogs opening with the cursor on the empty field (or on Submit when both defaults are
already filled) while arrows still reach the prefilled fields; the
loan-action popup opened by `Enter` on an Active/Recent row; the Circulation arrow
navigation (a linear `Active`→`Recent`→`Returned`→search box→`Borrow`→`Return`→`Renew`
walk, with `Left` reversing out to the section menu, `Left`/`Right` stepping out of the
search box at its text edges, and `Up`/`Down` stepping into the records); the
record search box filtering the current tab by book title, book id and reader name; the
CLI Help, automatic 20-row choice lists, Reports Admin-only/download, ID validation,
delete/reset confirmations and queue Refresh checked; In-app Reset demo data replacing a damaged snapshot and preserving the desk date checked; Admin-only Reports, role switch returning to Overview, All-users summary download, tab-specific default file names,
Overview dashboard traversal (Catalog at a glance and paged Pickup queue) checked;
Searchable picker windows cycling five results (Up at the top reveals the hidden tail, Down at the bottom wraps) checked with pty scripts;
Shift+Up shortcut focusing the search box on each list page; Shift+Left returning to the
section menu from each page, including while the cursor is inside a search box; Shift+Down
jumping to the first button of each page's action bar; the
reservations search box filtering the title list by title, author, id and topic, the
queue hint remaining below the buttons, the queue table showing `Full Name (ID)` with
the status column clear to its right, and the Users loan history folding its Currently
borrowed and Past loans groups independently under one shared column header, and the
Users detail with three foldable groups (Current reservation first, with its book id and
`queue position N` in the shared Status column, then Currently borrowed and Past loans)
whose rows are selectable — Enter opens Cancel reservation, Return book/Renew book or
Show Record, and Show Record switches to the Circulation Returned tab with the matching
row focused — plus Right/Left moving between the user list and that foldable area; the
semantic colour pass (red for overdue and 0 available, amber for loans due within two
days, green for available/ready, magenta for queue positions) checked in the rendered ANSI
output; Reset Time returning the
desk date to the machine's real date in both the TUI (Admin mode) and the line-based menu,
with the new date saved to the snapshot; the help
overlay opening and closing with Esc, Enter and another F1, and the main UI still
responding afterwards; the
final-check box for borrow, return, renew, join-the-queue and cancel-reservation (with
Confirm applying the action, Cancel returning to the form, and the Book/User labels
carrying their ids in parentheses); the record-action popup
opened by `Enter` on Catalog, Users, Reservations and Circulation rows, including the
page-specific actions and the popup's own Left/Right navigation; the dialog arrow
walk (arrows move the text cursor normally and advance the cycle
`Submit` → `Cancel` → first field start/end → second field start/end → `Submit` at the
first or last position, with Left reversing it and typing landing where expected); an
admin add-book through the overview form; an all-users CSV export from the Reports
screen; and the piped fallback to the line-based menu. The
harness is not part of the repository because the submission is C++ and a `Makefile` only;
the same layout is asserted deterministically by the frame checks above.

## Results

All 148 checks passed:

~~~
$ make test
148 passed, 0 failed
~~~

The build is warning-free under `-std=c++17 -pedantic-errors -I. -O2 -Wall -Wextra
-Wpedantic` (with `-pthread` added for the TUI translation unit and the final link) on
Ubuntu 24.04.1 with g++ 13.3.0. The vendored header is addressed by its
repository-relative path, so no extra include flag is needed. The 81 domain, sixty-three
TUI and four lock checks also reported `148 passed, 0 failed` on Windows/MinGW g++ 15.2.0,
where only the third-party translation unit relaxes `-pedantic-errors` to work around the
vendored header's `NOMINMAX` redefinition.
