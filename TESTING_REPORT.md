# StackDesk System Testing Report

The terminal desk passed **48 of 48** automated checks on Linux with GCC 13 and the
`-std=c++17 -pedantic-errors` flags. The 39 existing domain checks are unchanged; five
new headless TUI checks exercise the full-screen interface, and four lock-lifecycle
checks cover the database lock. The test suite is itself a
C++ program (`tests/run_tests.cpp`) linked against the same library objects as the
application, so it needs no Python, shell, or other runtime. Run it with:

~~~bash
make test
~~~

The counts were confirmed on Ubuntu 24.04.1 (WSL2) with g++ 13.3.0 and re-run on
Windows/MinGW with g++ 15.2.0; both builds reported `48 passed, 0 failed`.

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

Two additional levels of checking cover what a frame cannot. First, the menu interface
was exercised end-to-end by piping a scripted sequence of keystrokes into
`./stackdesk` (mode choice, add book, add user, open the catalog, borrow, set the date,
export a report) and inspecting the printed screens; a separate scripted parity run
(`--cli`, choose Admin, add a book, exit) created the `BOOK` record in the snapshot,
confirming that the menu path still writes the same format. Second, `tests/tui_smoke.sh`
drives the real TUI through a pseudo-terminal (`util-linux script`) and checks the
interactive paths that frames skip: startup and F10 quit, the help overlay, the role
switch, a borrow typed through the modal form, an admin add-book, a CSV export, and the
piped fallback to the line-based menu. It is optional and Linux-only, is not part of
`make test`, and runs with `make smoke`:

~~~bash
make smoke    # bash + util-linux script + coreutils timeout; prints 15 check lines
~~~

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
| csv quotes text fields | Text cells are quoted so commas and quotes are safe. |

### TUI frame checks (headless, part of `make test`)

These five checks render `App::renderTuiFrame(110, 34, section)` from a seeded temporary
database. Nothing is displayed and no key is pressed.

| Check | Expected behaviour |
| --- | --- |
| TUI overview frame has the header | The overview frame contains `StackDesk`. |
| TUI overview frame has the totals panel | The overview frame contains `Library totals`. |
| TUI frame is a full screen | The rendered frame is longer than 1,500 characters, so the layout filled the 110x34 screen. |
| TUI catalog frame has the search box | The catalog frame contains `Search`. |
| TUI frame has the section menu | The frame contains `Reservations`, proving the sidebar is drawn. |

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

### Interactive smoke checks (optional, Linux only)

`tests/tui_smoke.sh` drives the real event loop through a pseudo-terminal. The 15 checks
are grouped by scenario below; each line is printed by the script as `PASS`/`FAIL`.

| Check | Expected behaviour |
| --- | --- |
| TUI starts and quits with F10 (exit 0) | The process starts on a pty, draws a frame, and F10 exits cleanly. |
| TUI draws the StackDesk header | The captured screen contains `StackDesk`. |
| TUI draws the overview totals | The captured screen contains `Library totals`. |
| help overlay opens and closes (exit 0) | F1 opens the overlay, Escape closes it, and the process still exits cleanly. |
| help overlay shows the key guide | The captured screen contains `keyboard guide`. |
| F2 switches the header to Admin mode | The header shows `Admin` after F2. |
| borrow form saves a new loan (exit 0) | The catalog is navigated to the borrow form; `LOAN "BK410" "S03"` is written to the snapshot. |
| borrow form reports success in the footer | The footer contains `Borrowed BK410 to S03`. |
| admin adds a book through the overview form (exit 0) | F2, then the overview form creates `BOOK "BK900"` in the snapshot. |
| add-book form reports success in the footer | The footer contains `Added BK900`. |
| reports screen exports all users to CSV (exit 0) | The Reports screen writes `report.csv` starting with `book_id,user_id,tier`. |
| report export reports success in the footer | The footer contains `Wrote report.csv`. |
| piped input falls back to the line menu (exit 0) | With stdin piped, the program uses the line-based menu and exits cleanly. |
| piped fallback prints the closing message | The captured output contains `Desk closed`. |
| piped fallback explains the fallback | The captured error stream contains `line-based menu`. |

On Ubuntu the script printed:

~~~
TUI smoke tests: 15 of 15 passed
~~~

## Results

All 48 checks passed:

~~~
$ make test
48 passed, 0 failed
~~~

The build is warning-free under `-std=c++17 -pedantic-errors -I. -O2 -Wall -Wextra
-Wpedantic` (with `-pthread` added for the TUI translation unit and the final link) on
Ubuntu 24.04.1 with g++ 13.3.0. The vendored header is addressed by its
repository-relative path, so no extra include flag is needed. The 39 domain, five TUI and
four lock checks also reported `48 passed, 0 failed` on Windows/MinGW g++ 15.2.0, where
only the third-party translation unit relaxes `-pedantic-errors` to work around the
vendored header's `NOMINMAX` redefinition.
