# StackDesk System Testing Report

## 1. Strategy

`tests/run_tests.cpp` links the same domain objects as the program and checks three
layers:

1. **Domain rules** — dates, loan policies, catalog/users, borrowing and returning,
   renewals, reservations, pickup expiry, persistence, reports and demo data.
2. **Headless UI frames** — `App::renderTuiFrame(width, height, section, filter)` renders
   the real TUI component tree to a string without a terminal; assertions check layout,
   labels, hints, buttons, colours and empty states.
3. **Persistence and locking** — snapshot round-trip, backup, invalid-line rejection and
   stale-lock recovery.

The suite is deterministic: tests set the desk date explicitly, seeded runs use fixed
records, and `--date`, `--seed`, `--frame` and `--frame-section` provide the same
repeatability for manual checks. `make test` prints only failures and the final count.

The **domain assertions are the primary evidence** because they exercise the team-owned
rules directly. The TUI frame checks are an additional layer: they catch layout, label and
regression problems in the presentation layer without pretending to test business rules.

## 2. Test cases

| Area | Representative input / action | Expected result | Actual | Result |
| --- | --- | --- | --- | --- |
| Date arithmetic | `2026-01-01 + 14`; leap day; `2026-02-30` | `2026-01-15`; `2028-02-29`; impossible date rejected | Matches | PASS |
| Non-syllabus polymorphism | Student/Faculty policy through the base class | 14/3/1 vs 28/5/2 days/loans/renewals | Matches | PASS |
| Catalog | Add, duplicate ID, edit fields/ID/copies, topics, delete | Valid edits persist; duplicate/invalid stock/active loan refused; rename moves loans and holds | Matches | PASS |
| Users | Add, duplicate ID, edit tier/name, delete | Valid edits persist; duplicate or user with active loan/hold refused | Matches | PASS |
| Borrow/return | Available copy, queued user, overdue user, loan limit | Borrow and return succeed only under the rules; return promotes the queue head | Matches | PASS |
| Renewal and title rules | Within/at limit; short loan; long limit; non-renewable; title with a queue | Window/limit/queue/rules block or allow correctly; saved terms preserve the issue date and are used after restart | Matches | PASS |
| Overdue boundary | Due date before desk date | New borrowing and renewal refused; status correct | Matches | PASS |
| Reservations | FIFO join, duplicate, cancel, pickup expiry | Order preserved; offer expires after three days and moves on | Matches | PASS |
| Persistence | Save/load, `.bak`, corrupted line, missing primary, stale lock | Round-trip and backup work; invalid data refused; stale lock recovered | Matches | PASS |
| Reports | Individual/All users/Inventory CSV | Headers and rows match the data; All users matches its tab | Matches | PASS |
| TUI frames | Overview, Catalog, Users, Circulation, Reservations, Reports | Required headings, panels, hints, buttons and empty states render | Matches | PASS |
| UI/demo/help helpers | Shared ID validators; demo fixture; report file names | `BK101`/`S01` accepted, malformed rejected; 10/8/12/3 demo; tab-specific names | Matches | PASS |

### Boundary and invalid input

- Leap day, impossible dates, date-floor violations and future-dated loans.
- Zero/edge copy counts, duplicate IDs, empty text and over-long fields.
- At/over loan and renewal limits; overdue users; queue head not yet `ready`.
- Short loan (7 days), long-loan limit (>=14), non-renewable titles, renewal window and
  same-day repeat; saved loan terms survive reload.
- Pickup offer exactly at expiry; desk date moving forward and back.
- Malformed snapshot lines, wrong field counts, unknown foreign keys, stock
  contradictions, existing CSV file and a lock owned by a live process.
- Invalid Book/User ID shapes in both interfaces.
- Narrow (`110x34`) and wide (`170x44`) frames, including an empty database.

### File persistence

Temporary databases are saved and reloaded and every field is compared; tests cover the
one-generation `.bak`, refusal to load a missing primary when a backup exists, a corrupted
line with its line number, and recovery from a stale lock. A live second desk is refused
until the first exits.

## 3. AI-assisted testing

AI was allowed as a testing assistant, and it was used in three concrete ways:

1. **Generating boundary ideas** — pickup-expiry dates, renewal-window edges, future or
   inverted loan dates, duplicate records, stale locks and invalid IDs were suggested as
   cases to try.
2. **Drafting assertions and frame checks** — AI proposed test names and expected text for
   headless frames. The team reviewed each assertion against the implemented rule before
   accepting it.
3. **Debugging failures** — when a frame or assertion failed, AI helped compare the
   expected behaviour with the code path; the team then reproduced the case in the real
   TUI/CLI and kept only fixes that could be explained.

AI never decided whether a test passed. The acceptance rule was: run the actual binary,
observe the result, and record it. Temporary pty scripts were used for interaction-only
paths (focus routing, modal keys, confirmation screens); they are development aids, not
committed test dependencies. The committed acceptance gate remains the pure C++ suite.

## 4. Interactive verification

The TUI and CLI were also exercised through temporary pseudo-terminal harnesses: page
navigation, searchable form fields, confirmation pages, Reports downloads, Refresh,
Reset demo data, CLI Help/automatic 20-row pickers, ID validation and delete/reset
confirmations. Those harnesses are development aids only and are not committed; the
submission is C++ and a Makefile. The deterministic frame checks cover the same layouts
and labels.

## 5. Results

```text
$ make test
StackDesk tests
156 passed, 0 failed
```

The suite is warning-free under
`-std=c++17 -pedantic-errors -I. -O2 -Wall -Wextra -Wpedantic` on Ubuntu 24.04 with
g++ 13.3.0. The same 156 assertions pass on Windows/MinGW g++ 15.2.0, where only the
FTXUI translation unit relaxes `-pedantic-errors` for the vendored header's `NOMINMAX`
redefinition.
