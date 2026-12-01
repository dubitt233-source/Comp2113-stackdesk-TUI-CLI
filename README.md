# StackDesk — Terminal Library Desk

StackDesk is a C++17 campus-library desk. It has a full-screen keyboard TUI (FTXUI) and
a line-based menu (`--cli` or non-interactive sessions). Data is stored in a versioned
text snapshot. There is no web service, database server, or scripting language in the
repository: only C++ sources, a `Makefile`, the vendored FTXUI header, and documentation.

Two modes control the available actions; no login is required:

- **User** — search, borrow, return, renew, join a waiting queue, and cancel reservations.
- **Admin** — everything above plus Reports, add/edit/delete books and users, topics,
  desk-date tools, and **Reset demo data**. Reports are Admin-only.

## Team

| Member | Student ID | Main area |
| --- | --- | --- |
| Kevin | _to fill_ | Base program and initial versions of several `.cpp` files |
| William Shi | _to fill_ | Initial feature brainstorming |
| Eunice | _to fill_ | _to fill_ |
| _to fill_ | _to fill_ | _to fill_ |
| Toddy (Chen Xuan Tao) | 3036472431 | TUI, integration, finalization and testing |

> **Before submission:** replace every `_to fill_` with the correct name and student ID.

## Build and run on the CS Academy server

Requirements: Linux with `g++` (C++17 or newer) and `make`. FTXUI is vendored, so no
package installation, root access, or network is required.

```bash
git clone https://github.com/dubitt233-source/Comp2113-stackdesk-TUI-CLI.git
cd "Comp2113-stackdesk-TUI-CLI"      # the directory containing Makefile
make
./stackdesk                     # the TUI version (Recommended!)
./stackdesk --cli               # the CLI version (Use it if TUI version cannot be opened)
```

Useful commands and options:

```bash
make demo                 # recreate demo.db and start the demo (User mode)
make test                 # compile and run the C++ test suite
make frame                # print one deterministic TUI frame
make clean                # remove build/, binary and demo database
./stackdesk --cli         # force the line-based menu
./stackdesk --db my.db    # choose a snapshot file
./stackdesk --seed        # seed a new empty database
./stackdesk --frame 100x30 --frame-section catalog   # headless frame
./stackdesk --help
```

`make` uses `-std=c++17 -pedantic-errors -Wall -Wextra -Wpedantic` (plus `-pthread` for
FTXUI). The Makefile builds every source, including `app_cli.cpp` and `demo.cpp`, and the
vendored header is included by its repository-relative path. On Windows/MinGW only the
FTXUI translation unit relaxes `-pedantic-errors` because that header redefines
`NOMINMAX`; the Linux build used for grading is fully strict.

If the SSH terminal cannot run the TUI, use `./stackdesk --cli`, which has the same
features and data.

## Main features

| Area | What it provides |
| --- | --- |
| Overview | Four static metric cards, searchable/Catalog-glance and paged Pickup queue panels, loan-policy explanation, quick actions, Refresh. Admin also gets **Reset demo data**. |
| Catalog | Search by ID/title/author/topic; copies, available, on loan and queue counts; detail with brief, topics, title lending rules and FIFO queue; borrow/reserve; Admin add/edit/delete and topics. |
| Users | Search readers; tier, open/overdue counts; reservations and loan history grouped into current/borrowed/past; borrow, return, renew; Admin add/edit/delete. |
| Circulation | Active/Recent/Returned register with readable status, search, foldable Overdue/On loan groups, borrow/return/renew, Admin desk-date changes and loan-record deletion. |
| Reservations | FIFO queues with position, ready pickup deadline and waiting state; join/cancel a reservation; joins promote the queue correctly. |
| Reports | Admin-only Individual user, All users and Inventory tabs; Download confirmation writes a CSV whose default name follows the tab. |
| Line-based menu | Help, Refresh, automatic 20-row book/user lists with `?term` filtering, Reports, Delete/Reset confirmations, and ID validation matching the TUI. |

IDs are validated in both interfaces: Book IDs are **2 letters + 3 digits** (`BK101`);
reader IDs are **1 letter + 2 digits** (`S01`).

Each title has lending rules: **Short loan** (7-day period and 3-day renewal window for
both tiers), an optional **long-loan limit** of 0 or at least 14 days, and a
**renewable** flag. A checkout records the effective period, renewal window, renewal
limit and renewable flag in the loan, so later title edits do not change existing loans.
Renewal opens 3 days before due for Student and 7 days before due for Faculty; the
short-loan window is always 3 days.

### Key bindings (TUI)

| Key | Action |
| --- | --- |
| Up/Down, Left/Right | Move within the current list; Left/Right also move between sidebar and content. |
| Enter | Open the highlighted item or activate the focused button. |
| Tab / Shift+Tab | Move between controls in the current panel. |
| Shift+Up | Focus the page search box. |
| Shift+Down | Focus the first bottom action button. |
| Shift+Left | Return to the sidebar. |
| F1 / F2 / F10 | Help / switch mode / quit. |
| Esc | Close a dialog or return to the sidebar. |

Forms use labelled fields with Submit/Cancel; rejected input is shown inline. Borrow,
return, renew, reserve and cancel end with a confirmation page. Delete and Reset also ask
for confirmation. Every successful change is saved immediately.

## Requirement mapping

| Mandatory requirement | Where and how it is implemented |
| --- | --- |
| Non-syllabus C++ topic | **Runtime polymorphism + smart-pointer ownership**: `LoanPolicy` is an abstract base class with pure virtual `days()`, `maxLoans()`, `maxRenewals()` and `renewalWindowDays()`; `StudentPolicy`/`FacultyPolicy` override them; `Policies` owns them via `std::unique_ptr` (`policy.h`, `policy.cpp`). |
| Second non-syllabus topic | **Header-only FTXUI** 7.0.3, vendored at `third_party/ftxui/ftxui_all.hpp`; `tui_app.cpp` defines `FTXUI_IMPLEMENTATION` in one translation unit and builds declarative component trees. |
| Structured data | `std::map` for book/user lookup, `std::vector` for loans and report rows, `std::deque` for FIFO holds, `std::array` for UI fields. |
| Dynamic memory | `std::unique_ptr<LoanPolicy>` members own heap objects and release them automatically; the base class has a virtual destructor. No manual `delete` is needed. |
| File I/O | `storage.cpp` loads/saves a versioned `STACKDESK 3` text snapshot (v1/v2 snapshots are still readable), validates title rules, loan terms and records, writes through a draft and keeps a one-generation `.bak` backup. |
| Multi-file architecture | Headers `date.h`, `policy.h`, `model.h`, `storage.h`, `desk.h`, `tui.h`, `app.h`; implementations in matching `.cpp` files; `main.cpp` is the entry point. |
| Modular functions and modes | Domain modules (`catalog`, `users`, `circulation`, `reservations`, `reports`) are independent of both UIs; the TUI (`tui_app.cpp`) and CLI (`app.cpp`, `app_cli.cpp`) call the same functions. User/Admin modes gate actions. |
| Testability | Deterministic `--date`, `--seed`, `--frame`, `--frame-section`; pure domain functions and a headless test driver. |

## Third-party library (Header-only)

| Property | Value |
| --- | --- |
| Library | FTXUI (Functional Terminal User Interface) |
| Version | 7.0.3, amalgamated build `f921fad` |
| Licence | MIT, Arthur Sonzogni; `third_party/ftxui/LICENSE` |
| Integration | One self-contained header, `third_party/ftxui/ftxui_all.hpp`, included only by `tui_app.cpp` |

Provenance, upstream URL and checksum are in `third_party/ftxui/README.md`. No other
third-party libraries are used.

## Demo data and reset

`make demo` recreates `demo.db` and loads ten titles, eight readers, seven open loans,
five closed history loans, two waiting reservations and one ready pickup. The data shows
overdue, due-soon, renewed, late-return and ready-pickup states; BK950 is a short-loan
title, BK903 is non-renewable, and BK816 has a 14-day limit. Admin can use **Reset demo
data** on the Overview to replace a damaged snapshot with the same records at the current
desk date; the old snapshot remains as `demo.db.bak`. `make demo` is the file-level
equivalent and always recreates the fixed demo.

## Persistence

```text
STACKDESK 3
DATE 2026-11-01
BOOK "BK101" "Practical C++" "Ana Reed" "A hands-on introduction." 2 0 0 1
USER "S01" "Alex Chan" "alex@example.invalid" STUDENT
LOAN "BK101" "S01" STUDENT 2026-11-01 2026-11-15 0 - 14 3 1 1 -
HOLD "BK532" "S04" WAITING -
END
```

The last three `BOOK` fields are long-limit, short-loan and renewable flags. The five
`LOAN` fields after the return date are the saved period, renewal window, renewal limit,
renewable flag and last renewal date (`-` before the first renewal).

Loading validates field counts, IDs, dates, foreign keys and stock, reporting the failing
line. A missing primary with a backup present is refused. A lock directory prevents two
desks writing the same snapshot; stale locks from killed processes are detected. The TUI
and CLI share the same file format.

## Documentation and links

- [Learning materials](LEARNING_MATERIALS.md) — runtime polymorphism/smart pointers and FTXUI.
- [Testing report](TESTING_REPORT.md) — strategy, cases, boundaries, persistence and results.
- [AI usage declaration and log](AI_USAGE.md).
- **Video demonstration (required, manual):** `TODO: add accessible 2-minute video URL`
- **Moodle submission:** GitHub repository URL + the video URL above.
- **GitHub collaborator (required, manual):** add `engg1340comp2113` with read access.
