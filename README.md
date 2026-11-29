# StackDesk — Terminal Library Desk

StackDesk is a C++17 terminal application for a small campus library desk. It runs
entirely in the terminal with a menu-driven, box-drawn interface and saves its data to
a plain text snapshot file. There is no network service, no browser, and no scripting
language: the program is C++ and a `Makefile` only.

Staff and students use the same program in one of two modes chosen at startup:

- **User** — borrow, return, renew, join a waiting queue, search the catalog, and
  export a report.
- **Admin** — everything a user can do, plus adding and editing books and users,
  editing subject topics, and moving the desk date to test overdue behaviour.

The mode can be switched at any time with `M`; no login is required. The mode only
controls which actions are offered.

## Build and run on the CS Academy server

From the repository directory:

~~~bash
make
./stackdesk
~~~

The Makefile compiles every source file with:

~~~bash
g++ -std=c++17 -pedantic-errors -Wall -Wextra -Wpedantic
~~~

No external libraries are used. Only the C++ standard library is required.

Useful options:

~~~bash
./stackdesk --db library.db          # choose the snapshot file
./stackdesk --date 2026-11-01        # fix the desk date for a reproducible test
./stackdesk --seed                   # fill a new empty database with demo records
./stackdesk --help
~~~

`make demo` runs a seeded demonstration database, `make test` builds and runs the
C++ test suite, and `make clean` removes build output.

## What the screens show

| Screen | Contents |
| --- | --- |
| Overview | Catalog titles, users, total copies, copies on loan, overdue loans, readers waiting in queues. |
| Catalog | Searchable book table with copies, copies left, copies on loan and queue length. A detail view shows the brief, topics and the reservation queue, and offers borrow/reserve. |
| Users | Searchable user table with tier and open/overdue counts. A detail view shows the loan history and offers return/renew. |
| Circulation | Every loan with borrowed date, due date, renewal count and status (On loan / Overdue / Returned). Borrow, return, renew, and (admin) set the desk date. |
| Reservations | A title's FIFO queue, position and pickup promise; join or cancel a reservation. |
| Reports | Export a CSV report for one user, for all users, or an inventory/queue summary. |

## How the code meets the technical requirements

| Requirement | Implementation |
| --- | --- |
| Self-learned non-syllabus topic | Runtime polymorphism and smart-pointer ownership: `LoanPolicy` is an abstract base class with `virtual` methods; `StudentPolicy` and `FacultyPolicy` override them, and `Policies` owns both through `std::unique_ptr`. See `policy.h` and `policy.cpp`. |
| Dynamic memory management | `std::unique_ptr<LoanPolicy>` members own heap objects and release them automatically; the base class has a virtual destructor so deletion through the base type is correct. No manual `delete` is written. |
| Structured data organisation | `std::map` indexes books and users by ID; `std::vector` stores the loan log and report rows; `std::deque` keeps each title's FIFO reservation queue with cheap removal. |
| File input/output | `storage.cpp` reads and writes a versioned text snapshot (`STACKDESK 2`), validates every record on load, and replaces the primary file only after a complete validated draft is written. A one-generation backup (`FILE.db.bak`) is kept. |
| Multi-file architecture | Declarations in `date.h`, `policy.h`, `model.h`, `storage.h`, `desk.h`, `tui.h`, `app.h`; implementations in the matching `.cpp` files; `main.cpp` is the entry point. |
| Modular functions and modes | Domain modules (`catalog`, `users`, `circulation`, `reservations`, `reports`) are independent of the presentation layer; the terminal UI (`tui.cpp`, `app.cpp`) drives them. Two operating modes change the available actions. |
| External header-only libraries | None. |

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

## Team roster and work areas

| Team member | Student ID |
| --- | --- |
| Kevin | To fill |
| William Shi | To fill |
| Eunice | To fill |
| Team member 4 | Name and ID to fill |
| Team member 5 | Name and ID to fill |

| Role | Module and integration responsibility |
| --- | --- |
| A | Catalog add, search and edit in `catalog.cpp`. |
| B | User registration, query and editing in `users.cpp`. |
| C | Borrowing, renewals and returns in `circulation.cpp` with `policy.cpp`. |
| D | FIFO reservations and pickup expiry in `reservations.cpp`; reports in `reports.cpp`. |
| E | Persistence in `storage.cpp`, terminal presentation in `tui.cpp`/`app.cpp`, build in `Makefile`. |

## Project evidence

- [Learning materials](LEARNING_MATERIALS.md)
- [Testing report](TESTING_REPORT.md)
- [AI usage declaration and log](AI_USAGE.md)

The course requires an accessible hosted video demonstration link; add it here before
the final submission.
