# StackDesk System Testing Report

The terminal desk passed **39 of 39** automated checks on Linux with GCC 13 and the
`-std=c++17 -pedantic-errors` flags. The test suite is itself a C++ program
(`tests/run_tests.cpp`) linked against the same library objects as the application, so
it needs no Python, shell, or other runtime. Run it with:

~~~bash
make test
~~~

## Test strategy

The program separates the domain rules (`catalog`, `users`, `circulation`,
`reservations`, `reports`, `storage`) from the terminal presentation (`tui`, `app`).
The test driver therefore calls the domain functions directly on a `State` built in
memory, which makes every check fast and deterministic and avoids depending on screen
layout. A small number of checks write and reload a real snapshot file in a temporary
directory to exercise persistence.

Time is controlled explicitly: the test sets `s.day` to a chosen date instead of
reading the wall clock, so overdue and pickup windows are reproducible.

The menu interface itself was additionally exercised end-to-end by piping a scripted
sequence of keystrokes into `./stackdesk` (mode choice, add book, add user, open the
catalog, borrow, set the date, export a report) and inspecting the printed screens.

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

## Results

All 39 checks passed:

~~~
$ make test
39 passed, 0 failed
~~~

The build is warning-free under `-Wall -Wextra -Wpedantic` with `-pedantic-errors`.
