# StackDesk — Terminal Library Desk

StackDesk is a C++17 campus-library desk, containing common features of a library system.
There are two versions available for use: TUI and CLI.
The **full-screen TUI is the recommended interface**: it provides an immersive experience
and is comparatively better at exposing the complete workflow, making the backend rules
visible in one screen. The **line-based menu (`--cli`) is a fully usable alternative**
for redirected sessions, limited terminals, or anyone who prefers typed menus. Both
interfaces share the same domain library and the same snapshot.

Data is stored in a versioned text snapshot. There is no web service, database server, or
scripting language in the repository: only C++ sources, a `Makefile`, the vendored FTXUI
header, and documentation.

There are two modes - User and Admin - with different actions available:

- **User** — search, borrow, return, renew, join a waiting queue, and cancel reservations.
- **Admin** — everything above + Reports, add/edit/delete books and users, topics,
  desk-date tools, and **Reset demo data**. Reports are Admin-only.

## Team

| Member | Student ID | Main area |
| --- | --- | --- |
| Chang Sin-Nan | 3036691556 | Programing the First version, providing initial versions of some back-end `.cpp` files & initial display |
| Shi Yuzhen | 3036528292 | Topic brainstorming, features planning, providing useful finalized code relevant to rules and loan policy, testing, video production |
| Ng Man Hei | 3036334251 | Drafting initial code relevant to Registering and modifying users, testing, assisting in different small tasks |
| Hui Hui | 3036220565 | Drafting initial code relevant to adding and modifying books, providing suggestions, voice recording |
| Chen Xuan Tao | 3036472431 | Revising and coding the final version of back-end `.cpp` files, TUI development, test & bug fixing, overall integration, final software |

## Core library and TUI

The project is deliberately split into two layers:

- **Team-owned core** — the domain rules and the original line-based CLI:
  `date.cpp`, `policy.cpp`, `model.cpp`, `storage.cpp`, `catalog.cpp`, `users.cpp`,
  `circulation.cpp`, `reservations.cpp`, `reports.cpp`, `app.cpp` and `app_cli.cpp`.
  These are the foundation that implement the features of borrowing, renewal, queues,
  persistence, reports and both operating modes.
- **TUI presentation layer** — `tui.cpp` and `tui_app.cpp`. Our team had no previous
  terminal-UI experience, so this layer was developed with substantial AI assistance.
  It visualises the same core functions; it does not reimplement the rules.

The TUI is the **intended showcase**: its dashboard, tables, forms, focus flow and
confirmation screens make the backend behaviour much easier to inspect than a line menu.
The CLI is not a lesser feature set — it drives the same core and is fully usable — but
the TUI is the best way to demonstrate the system. The presentation layer sits on top of
the domain API, so in principle it could be replaced without changing the rules; the TUI
is nevertheless the project’s primary interface.

## Build and run on the CS Academy server

Requirements: Linux with `g++` (C++17 or newer) and `make`. FTXUI is vendored, so no
package installation, root access, or network is required.

Clone and compile:

```bash
git clone https://github.com/dubitt233-source/Comp2113-stackdesk-TUI-CLI.git
cd "Comp2113-stackdesk-TUI-CLI"
make
```

### Run the TUI with demo data (recommended)

```bash
make demo
```

`make demo` recreates `demo.db` with the fixed demonstration data and starts the TUI.
After quitting, continue with the same data using:

```bash
./stackdesk --db demo.db
```

Do not run `make demo` again if you want to keep the changes made in the demo.

### Run the TUI with an empty database

```bash
./stackdesk
```

The first launch starts with an empty catalog and an empty reader list. You can click
"Reset demo data" on the Overview Menu in Admin mode to load demo data.

Different launch commands can use different snapshots: `./stackdesk` opens the default
`stackdesk.db`, while `./stackdesk --db demo.db` opens `demo.db`. Each file stores its
own independent records, so changes made in one snapshot are not reflected in the other.
`make demo` only recreates and resets `demo.db`.

### Run without a full-screen terminal

```bash
./stackdesk --cli
```

The CLI exposes the same domain rules through a line-based menu.

## Useful commands

| Command | Purpose |
| --- | --- |
| `make` | Compile `stackdesk` |
| `make demo` | Recreate `demo.db`, seed demo data, and start the TUI |
| `./stackdesk --db demo.db` | Continue with the existing demo database |
| `./stackdesk --cli` | Start the line-based CLI |
| `./stackdesk --db my.db` | Use a custom snapshot file |
| `make test` | Compile and run the C++ test suite |
| `make frame` | Print one deterministic TUI frame |
| `make clean` | Remove the binary, build directory and demo database |

`make` uses `-std=c++17 -pedantic-errors -Wall -Wextra -Wpedantic` (plus `-pthread` for
FTXUI). The Makefile builds every source, including `app_cli.cpp` and `demo.cpp`, and the
vendored header is included by its repository-relative path. On Windows/MinGW only the
FTXUI translation unit relaxes `-pedantic-errors` because that header redefines
`NOMINMAX`; the Linux build used for grading is fully strict.

If the SSH terminal cannot run the TUI, use `./stackdesk --cli`. It exposes the same
features and data, although the full-screen TUI is the intended way to see the system's
dashboard, tables and confirmation flow.

## Core rules and functionality

StackDesk is a campus library inventory and checkout desk. It keeps the catalog and
reader records, tracks every copy, and supports borrowing, returning, renewal,
FIFO reservations with pickup deadlines, overdue handling, CSV reports and versioned
persistence. User mode covers the daily desk workflow; Admin mode adds record management,
desk-date controls (for testing logic) and the Reports section. The TUI and CLI expose
the same functions through two different presentations.

| MENU | What it provides |
| --- | --- |
| Overview | Four static metric cards, searchable/Catalog-glance and paged Pickup queue panels, loan-policy explanation, quick actions, Refresh. Admin also gets **Reset demo data**. |
| Catalog | Search by ID/title/author/topic; copies, available, on loan and queue counts; detail with brief, topics, title lending rules and FIFO queue; borrow/reserve; Admin add/edit/delete and topics. |
| Users | Search readers; tier, open/overdue counts; reservations and loan history grouped into current/borrowed/past; borrow, return, renew; Admin add/edit/delete. |
| Circulation | Active/Recent/Returned register with readable status, search, foldable Overdue/On loan groups, borrow/return/renew, Admin desk-date changes and loan-record deletion. |
| Reservations | FIFO queues with position, ready pickup deadline and waiting state; join/cancel a reservation; joins promote the queue correctly. |
| Reports | (Admin-only) Contain 3 Tabs: Individual user, All users and Inventory Tab; Download CSV files that saves the current records. |
| Line-based menu | Help, Refresh, automatic 20-row book/user lists with `?term` filtering, Reports, Delete/Reset confirmations, and ID validation matching the TUI. |

The default borrowing policy depends on the reader's tier:

| Tier | Loan period | Max open loans | Renewals | Renewal window opens |
| --- | --- | --- | --- | --- |
| Student | 14 days | 3 titles | 1 | 3 days before due |
| Faculty | 28 days | 5 titles | 2 | 7 days before due |

These are the baseline limits. A title's **Short loan** or **long-loan limit** can shorten
the period; the saved loan terms, not the tier default, decide the due date.

IDs are validated in both interfaces: Book IDs are **2 letters + 3 digits** (`BK101`);
reader IDs are **1 letter + 2 digits** (`S01`).

Each title can be set with lending rules: **Short loan** (7-day period and 3-day renewal
window for both tiers), an optional **long-loan limit** of 0 or at least 14 days, and a
**renewable** flag. A checkout records the effective period, renewal window, renewal
limit and renewable flag in the loan, so **later title edits do not change existing loans**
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

The mandatory coding requirements below are satisfied by our team-owned core library
and the CLI. The AI-assisted TUI is the primary presentation but an optional second
non-syllabus topic; It contains presentation-only logic such as selection, colours,
layout and derived status labels; it does not own the authoritative lending, queue
or persistence rules.

| Mandatory requirement | Where and how it is implemented |
| --- | --- |
| Non-syllabus C++ topic (primary) | **Runtime polymorphism + smart-pointer ownership**: `LoanPolicy` is an abstract base class with pure virtual `days()`, `maxLoans()`, `maxRenewals()` and `renewalWindowDays()`; `StudentPolicy`/`FacultyPolicy` override them; `Policies` owns them via `std::unique_ptr` (`policy.h`, `policy.cpp`). |
| Optional second non-syllabus topic | **Header-only FTXUI** 7.0.3, vendored at `third_party/ftxui/ftxui_all.hpp`; `tui_app.cpp` defines `FTXUI_IMPLEMENTATION` in one translation unit and builds declarative component trees. |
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

- [Learning materials](LEARNING_MATERIALS.md) — the primary polymorphism/smart-pointer topic and a short FTXUI extension note.
- [Testing report](TESTING_REPORT.md) — domain, persistence, UI-frame and AI-assisted verification.
- [AI usage declaration and log](AI_USAGE.md) — how AI supported the TUI extension and how our team verified it.
- Video link: https://connecthkuhk-my.sharepoint.com/personal/areo_connect_hku_hk/_layouts/15/stream.aspx?id=%2Fpersonal%2Fareo%5Fconnect%5Fhku%5Fhk%2FDocuments%2FStackDesk%20%2D%20TUI%20%2Emp4&nav=eyJyZWZlcnJhbEluZm8iOnsicmVmZXJyYWxBcHAiOiJPbmVEcml2ZUZvckJ1c2luZXNzIiwicmVmZXJyYWxBcHBQbGF0Zm9ybSI6IldlYiIsInJlZmVycmFsTW9kZSI6InZpZXciLCJyZWZlcnJhbFZpZXciOiJNeUZpbGVzTGlua0NvcHkifX0&ga=1&referrer=StreamWebApp%2EWeb&referrerScenario=AddressBarCopied%2Eview%2E4888f9cc%2D5fb9%2D432f%2Db993%2D91716690ff8e
