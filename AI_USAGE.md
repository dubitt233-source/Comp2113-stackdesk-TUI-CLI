# AI Usage Declaration and Log

## Declaration

AI assistance was used for design discussion, drafting code, and generating test
cases. The group reviewed every change by compiling and running the program and the
test suite on Linux. No AI-generated output was accepted without that check.

Tools used:

- A conversational AI assistant (DeepSeek family model through the workbench) for
  architecture discussion, C++ snippets, terminal rendering, and tests.
- The same assistant for reviewing the earlier browser version of this project and
  proposing how to rebuild it as a pure C++ terminal program.
- The same assistant for the full-screen TUI extension described in this log, including
  the vendoring of FTXUI's amalgamated single-header distribution and the headless frame
  checks.

## What the AI helped with

1. **Architecture review.** Deciding to keep the domain rules independent of the
   presentation layer, so the same `State`/`storage` code serves the terminal screens
   and the test driver.
2. **Non-syllabus topic.** The abstract `LoanPolicy` interface, the two concrete
   policies, and the `std::unique_ptr` ownership model in `policy.h`/`policy.cpp`.
3. **Persistence.** The versioned snapshot format, the write-to-draft-then-rename save
   path, the one-generation backup, and the per-line validation messages in
   `storage.cpp`.
4. **Terminal UI.** ANSI styling, box and table drawing, and the screen layout in
   `tui.cpp` and `app.cpp`.
5. **Tests.** Drafting the assertions in `tests/run_tests.cpp`, including boundary
   cases such as the three-day pickup window and the per-user overdue rule.
6. **Full-screen TUI.** The FTXUI presentation layer in `tui_app.cpp`: the header,
   sidebar and panel layout, the key map, the modal forms and the status footer, all
   driving the same `desk.h` functions as the line-based menu.
7. **Vendoring and build integration.** Committing the amalgamated FTXUI 7.0.3 header
   with its MIT licence and provenance, the `#define FTXUI_IMPLEMENTATION`
   single-translation-unit rule, the repository-relative `#include` that removes the need
   for an include flag, and the `-pthread` Makefile change.
8. **Headless rendering and frame checks.** Rendering the element tree to a string
   without a terminal, exposed as `--frame`/`--frame-section` and re-used by the test
   suite so screen layout can be asserted deterministically.
9. **Searchable dialog fields.** Making the Book and User fields of the Borrow dialog
   live searches over the catalog and the roster, with filtered suggestions and
   keyboard selection, and adding the same Borrow action to the Users screen.
10. **A circulation register like the Web UI.** Showing titles and reader names instead
    of ids, both dates and a human status in one aligned table, ordered overdue first and
    then by due date, with regression checks on the rendered frame.
11. **Register filters and a Web-UI overview.** Active/Recent/Returned buttons, foldable
    overdue and on-loan groups with same-day tie ordering taken from the loan log, live
    search fields on every dialog that asks for a book or reader, and a dashboard
    overview with metric cards, catalog glance, pickup queue and loan policies.
12. **Reader-first returns and row actions.** Reordering Return/Renew to ask for the
    reader first, printing that reader's open loans under the fields, opening a small
    Return/Renew popup from a selected register row, hiding the bottom actions in the
    Returned view, and keeping the empty group titles visible with a zero count.
13. **A final check before every loan/hold action.** Adding a confirmation box after the
    Borrow, Return, Renew, Join the queue and Cancel a reservation forms, restating the
    book, reader and dates/queue position with Confirm and Cancel, and only writing to
    the snapshot when Confirm is chosen.
14. **Enter-on-row actions on every list screen.** A shared record-action popup opened by
    `Enter` on Catalog, Users, Circulation and Reservations rows, with page-specific
    labels (Borrow/Reserve/Edit, Borrow/Return/Renew/Edit, Return/Renew, Join/Cancel) that
    reuse the same dialogs as the buttons below each list.
15. **Cyclic arrow navigation in dialogs.** Treating `Submit`, `Cancel` and each field's
    start/end as parts of one closed cycle: `Left`/`Right` move the text cursor normally,
    and at the first or last position they advance to the neighbouring part of the cycle
    (`Submit` → `Cancel` → field starts and ends → `Submit`).
16. **Semantic colour coding.** A small five-colour language for state (red overdue / 0
    available, amber due within two days, green available/ready, cyan headings, magenta
    reservations) applied only to status words and numbers, with the wording kept so the
    UI still reads in monochrome.
17. **Real-time date reset.** A Reset Time button (and line-based menu option) that calls
    the existing `advanceDay` path with `Date::today()`, so the desk returns to the
    machine's real date without adding any dependency beyond the C++ standard library.
18. **Shift+Down action-bar jump.** Recording the first button of each page's action bar in
    `pageActionStarts[section]`, matching the Shift+Down CSI sequence, and adding the amber
    bottom-right hint on every action bar.

## Critical reflection on verification

AI output was treated as a draft, not as a finished answer. The following problems were
found only by compiling and running:

- **A missing include.** `app.h` used the `Role` enum but included only `storage.h`;
  the compiler rejected it and the include of `desk.h` was added.
- **Const-correctness.** `userHistory`, `queueOf`, `userCsv` took a `const State&` but
  called the mutating `bookById`/`userById`. A `const` overload was added to
  `model.h`/`model.cpp`, which is the correct fix rather than casting away const.
- **An off-by-one in the checkout logic.** The first version of `renew` computed the
  due date as `today + days * (1 + renewals)`, so a renewed student loan spanned 28
  days — the faculty duration. The test `renewal restarts one 14-day term` now pins
  the span to the tier regardless of renewals.
- **A test that referenced a missing user.** The reservation test queued `S2` before
  creating it; the test now creates the user first and asserts the offer expires and
  moves to the next waiter.
- **An installed library was not allowed.** The obvious way to get a full-screen UI is
  to install FTXUI through a package manager; the project rule is that any external
  header-only library must be self-contained in the repository and build without root
  installation. The fix was to vendor the amalgamated single header under
  `third_party/ftxui/` with its licence and a provenance README, so `make` alone builds
  everything.
- **Third-party code versus the project's warning flags.** On Windows/MinGW the
  amalgamated header redefines `NOMINMAX`, which MinGW's libstdc++ predefines, and
  `-pedantic-errors` rejected the header. This could not be fixed by editing vendored
  code, so the Makefile relaxes `-pedantic-errors` for the single third-party
  translation unit on Windows only; the Linux build used for grading stays fully
  strict. The problem was only visible by compiling on both systems.
- **A full-screen program breaks piped tests.** The end-to-end checks feed keystrokes
  through a pipe, where a full-screen application waits for a terminal that is not
  there. Startup therefore detects whether both standard input and standard output are
  terminals and falls back to the line-based menu otherwise; `--cli` forces the menu
  and `--frame` exits after printing one frame. The existing checks kept passing
  without changes because the domain modules were not modified.
- **Screens are hard to assert.** Comparing captured terminal bytes is brittle. The
  frame path renders the same element tree into a plain string at a fixed size, so the
  tests can search for section titles, role text and totals and the output is also
  usable as a screenshot aid.
- **Focus did not match the key guide.** A `Menu` consumes `Tab` to move its own
  selection, so `Tab` stopped inside a list instead of moving to the action bar. The
  screens now wrap lists and button bars in a small `focusSwitch` helper
  (`CatchEvent` + `TakeFocus`) that links the controls of a section (search field, list,
  action bar) in an explicit cycle, and form inputs advance on Enter. This was found only
  by driving the real TUI through a pseudo-terminal; the headless frame checks cannot see
  keyboard routing.
- **A dialog wrapper built too early did nothing.** The searchable Book/User fields first
  looked correct but Enter just moved to the next field without selecting a suggestion.
  The `CatchEvent` that intercepts `Up`/`Down`/`Return` was added inside `buildForm`,
  which runs once at start-up, before any dialog marked a field as a picker, so the
  wrapper was never installed. The fix is to wrap every field once and let the handler
  consult the field kind at event time; typing, the suggestion list, arrow selection and
  submission were then checked end-to-end through a pty.
- **A killed process looked like a locked program.** Running the built program outside the
  test harness exposed a persistence bug that the tests could not: closing the terminal
  window kills the process before its destructors run, so the lock directory next to the
  snapshot survived and every later start printed `path is locked`. The lock directory now
  stores the owner process id; on start the id is checked for liveness, a stale directory
  is moved aside atomically and recovered, and only a lock owned by a running process is
  refused. Four regression checks in `tests/run_tests.cpp` cover both halves.
- **A modal without a focusable child swallowed keys.** The Help overlay was a bare
  `Renderer` wrapped only in `CatchEvent`, so FTXUI treated the modal as non-focusable and
  never routed `Esc`, `Enter` or `F1` to it: the guide opened, but only `F10` worked, which
  quit the whole desk. The fix gives the overlay a real `Close (Esc)` button as its child
  and calls `TakeFocus()` on it when the guide opens; `Esc`, `Enter` and another `F1` now
  all close it. Found by driving a pseudo-terminal with `F1` followed by `Esc`, which the
  headless frame checks cannot exercise.
- **What a frame cannot show.** The paths that need the actual event loop — startup and
  F10 quit, the help overlay, the F2 role switch, a borrow typed entirely through the
  modal form and saved to the snapshot, and the piped fallback to the line-based menu —
  were driven through a temporary pseudo-terminal harness during development. The harness
  is not committed: the submitted project is C++ and a `Makefile` only, so the committed
  acceptance test remains the pure C++ suite in `tests/run_tests.cpp`.

The `make test` target is the acceptance gate: a change is kept only when all checks
pass and the build stays warning-free under `-Wall -Wextra -Wpedantic` with
`-pedantic-errors` (the vendored header excepted on Windows, as described above).

## Prompt history (summary)

- "Rebuild this as a C++-only terminal program and keep the existing features."
- "Keep the loan policy; rename Reader to User; drop ready-for-pickup from the book
  view and add a brief description; add User and Admin modes chosen at startup."
- "Add CSV reports for one user, all users, and an inventory summary."
- "Design the terminal UI as a TUI with boxes and tables, using only the standard
  library."
- "Write the tests as C++ so nothing but C++ and make are needed."
- "Branch from `master`, keep the domain code and the line-based CLI, and turn the
  interface into a real full-screen TUI. The specification allows a header-only library
  such as FTXUI, provided it is self-contained in the repository with no root
  installation, no package manager and no network access at build time."
- "Add a way to render a single TUI frame to standard output without a terminal, so the
  layout can be checked and captured deterministically, and keep `make test` working
  with C++ and make only."
- "When I run the program it says it is locked. Find out why, fix it so a closed terminal
  does not leave the desk permanently locked, and keep refusing a real second process."
- "Make the Book and User fields in the Borrow dialog work like search bars that narrow
  the options as I type, and add a Borrow book button to the Users page next to Return
  book."
- "Keep the TUI, but make Circulation read like the Web UI version: show the borrowed and
  due dates and the book title and reader name instead of ids, and sort the register the
  way the Web UI does."
- "Turn the Active/Recent/Returned words into buttons, make the Overdue and On loan
  groups foldable, put the later same-day borrow or return on top, reuse the search bars
  in every dialog that asks for a book or reader, and give the overview a Web-UI-style
  dashboard layout."
- "In Return and Renew ask for the reader first and show which books that reader has on
  loan; let Enter on a register row pop up Return/Renew for that loan; hide Return and
  Renew on the Returned tab; and keep the Overdue/On loan group titles visible with 0."
- "In Circulation make Right move from the records to the filter row and then to the
  action row, and let Up/Down step back into the records from either row."
- "Change the Circulation walk to a single sequence: Active, Recent, Returned, Borrow,
  Return, Renew; Left reverses it and finally leaves the panel back to the menu."
- "Add a Search Record box in the same top row as Active/Recent/Returned, at the right,
  that filters the records of the current tab by book or reader id/name."
- "Add a final confirmation step after the second search in Borrow, Return and Renew (and
  also Join the queue and Cancel a reservation), showing the book and user details with
  Confirm and Cancel at the bottom."
- "Apply the Circulation Enter-on-a-record behaviour to every page except Reports and
  Overview: choosing a book or user row and pressing Enter should offer that page's
  relevant actions, e.g. Catalog row -> Borrow, exactly like the bottom buttons."
- "In the dialogs with two search boxes, let Left at the first letter go back to the
  previous box at its last letter, and Right at the last letter go on to Submit."
- "Make the whole dialog a closed loop: Submit -> Cancel -> first box start -> first box
  end -> second box start -> second box end -> Submit, with Left reversing the loop."
- "Keep the arrows moving the text cursor inside the boxes; only when it reaches the first
  or last letter should they move to the next part of that cycle."
- "Add the Catalog-style search box to the top of the Reservations page, replacing the
  hint line (which can go below the two buttons) and filtering by title, author, id or
  topic."
- "In the Reservations queue table show the full reader name with the id in parentheses,
  e.g. Alex Chan (S01), and move the Status column right so it cannot crowd the name."
- "On the final confirmation, rename the Reader label to User and append the book id and
  the user id in parentheses after the book and user names."
- "Explain what the Rnw column means and why the Users loan-history Status shows
  'Retur...': widen the Status column so the full Returned date is visible and add a short
  legend for the two columns."
- "Split the Users loan history into foldable Currently borrowed and Past loans groups,
  like the Overdue/On loan groups in Circulation."
- "Show the Book/Borrowed/Due/Rnw/Status column labels only once under Loan history, so
  the foldable groups list only their records."
- "When I press F1 the Help page opens but Esc does not close it; make Esc (or Enter /
  another F1) leave the help overlay instead of requiring F10."
- "Make Shift+Up jump to the search box on the Catalog, Users, Circulation and
  Reservations pages, and document the shortcut on the F1 Help page."
- "Show '(Shift + Up)' in each search row, make Shift+Left jump back to the section menu
  from any page, and add the hint under Quit plus a line on the F1 Help page."
- "Make the (Shift + Up) search hint amber, and let Left/Right walk into the Circulation
  search box: Active -> Recent -> Returned -> search -> Borrow -> Return -> Renew ->
  Active, with Left from Active going to the section menu."
- "When a book/user dialog opens, put the cursor on the empty search box, or on Submit
  when both are prefilled; keep Book first and User second in Circulation's Return/Renew."
- "Split the Users detail into equal halves: Loan history on the left, and a Current reservation box on the right with Book and Current Position columns."
- "Move the Current reservation half left so the separator is centred, and show the reserved book id instead of the long title."
- "Use colour semantically: red for overdue or 0 available, amber for due-soon, green for
  available/ready, magenta for reservations; keep the status words so it still works
  without colour."
- "Add a Reset Time button next to Set desk date that returns the desk date to the real
  date; make sure it stays within C++ and the Makefile only."
- "Add Shift+Down to jump to the first button of the bottom action bar on every page, and show an orange (Shift + Down) hint in its bottom-right corner."
- "Move Current reservation and its table below the two foldable loan groups, and remove the vertical separator that split the Users detail into two halves."
- "Put a line above Current reservation in the Users detail so it is clearly separate from the foldable loan groups."
- "Turn Current reservation into a third foldable group above Currently borrowed, with its rows using only Book and Status (the old position), ignoring Borrowed/Due/Rnw."
- "In the Current reservation group of the Users detail, spell the Status as 'queue position N' instead of a bare number."
- "Make the three Loan history groups' rows selectable in the Users page: Enter gives Cancel reservation / Return book + Renew book / Show Record, Show Record jumps to the matching Circulation Returned row, and Right/Left move between the user list and the foldable area."
- "Fix Show Record selecting the wrong Returned row: make userHistory/allLoans ordering deterministic with a seq tie-breaker, stop refreshing the Users rows before reading the selected one, clear the Circulation search on the jump, and draw the selection marker from the menu's selected entry."
- "Make a Circulation row stay selected after a left click (sync the clicked row's group so Return/Renew use it), and replace the sidebar's '(Shift+Left: menu)' with an orange '(Shift + Left)' pinned to the bottom-left."
- "Admin mode: add Add book/Delete book to Catalog and Delete user to Users, allow Edit book to change the 5-character Book ID (2 letters + 3 digits) and carry loans/holds to the new id, fold Edit topics into Edit book, and remove Clear search from Catalog."
- "Swap Add user/Edit user order, make Delete book/user open a one-field search page first, add Delete user to the Users record-actions popup, and add an Admin Delete record button plus record-actions option on all Circulation tabs with a confirmation page."
- "Tint Available/Waiting on Reservations, add the missing space between the queue # and User headers, and make the right-hand queue selectable in Catalog/Reservations: Right enters the first waiting reader, Up/Down walks the queue and action bar, Left goes back, and Enter offers Cancel a reservation."
- "Time-travel validity: limit Set desk date/Reset Time to the latest recorded loan/renewal/return/ready-offer date, label future or inverted loan dates as Invalid (red), block Return/Renew on invalid records, and add an Admin Remove Invalid bulk action with confirmation."
- "In Circulation Admin mode, colour the latest recorded activity date (the date floor blocking Set desk date) purple in the register and in returned status text."
- "In Circulation, append each book id and reader id in parentheses after the displayed title and name."
- "When Set desk date is refused, render the blocking latest-recorded date in purple inside the red Cannot complete message."
- "Remove the Remove Invalid button after proving date travel cannot create invalid records; keep the red Invalid labels, Return/Renew refusal and single Delete record, and add a randomized invariant test."
- "Show the total copy count in the Reservations detail alongside Available/On loan/Waiting."
- "Redesign Reports into Individual user / All users / Inventory preview tabs with a single Download confirmation form that explains the CSV and edits its path; add per-reader borrowed/renewals/returned/late-returned summaries."
- "Make Enter on a Reports Individual user row open that reader download confirmation, and change the User-mode Returned record message to say deletion is Admin-only."
- "Make Overview navigable: focusable metric cards, selectable Catalog at a glance, paged Pickup queue with PageUp/PageDown, arrow traversal to the action bar, and Enter drill-downs."
- "Remove keyboard focus from the Overview metric cards; keep Catalog at a glance, the paged Pickup queue and the action bar focusable."
- "Validate Add/Edit user IDs as exactly one letter plus two digits (e.g. S01)."
- "Add a short loan-policy explanation below the faculty policy row on the Overview dashboard."
- "Make dialog picker suggestions a five-row circular window: Up at the top pulls the hidden tail into view and Down at the bottom wraps to the first page."
- "Make Reports Admin-only, hide it from the User sidebar, return to Overview when switching role in Reports, and export the All users summary exactly as the tab shows it."
- "Give the Reports download confirmation a tab-specific default path: report_<reader-id>.csv, report_all_users.csv and report_inventory.csv, instead of a shared report.csv."
- "Rename the Reports download confirmation field from File path to File name and adjust the explanation wording."
- "Add a Refresh button to every page except Reports; it re-offers free copies to waiting queues, repairs stale ready flags, saves when it changes the queue, and reports the offer count."
- "Expand the seeded demo to ten books, eight readers, seven open loans, five closed history loans and three reservations, including overdue, due-soon, renewed, late-return and ready-pickup stories."
- "Make demo data reproducible: the Makefile demo/frame targets delete demo.db, its backup and stale lock before seeding the fixed 2026-11-01 demonstration."
- "Move the demo fixture into seedDemoData(), add an Admin-only Reset demo data button on Overview with a confirmation page, replace the snapshot at the current desk date, and keep the previous snapshot as the .bak backup."
- "Bring the line-based menu to feature parity with the TUI: Help page, automatic 20-row book/user pickers with ?term filters, shared ID validation, Admin-only Reports with the summary CSV, Delete book/user/loan, Reset demo data and Refresh, plus y/N confirmations for destructive actions."
