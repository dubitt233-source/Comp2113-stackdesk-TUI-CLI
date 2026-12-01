# AI Usage Declaration and Log

## Declaration

Generative AI was used as a design and coding assistant. Every suggestion was checked by
compiling with the Makefile, running `make test`, and (for interaction) driving the TUI or
CLI through a temporary pseudo-terminal. No AI output was accepted without that check.

**Tools/models used:**

- DeepSeek-family conversational assistant in the development workbench, used for
  architecture, code drafting, debugging, FTXUI integration and tests.
- The same assistant for reviewing the earlier browser prototype and planning the
  C++-only terminal replacement.

## How AI was used

1. **Architecture** — separation of domain rules (`desk.h`, domain modules) from both
   presentation layers; a single `State`/`Storage`/`Policies` shared by TUI and CLI.
2. **Non-syllabus C++** — abstract `LoanPolicy`, concrete Student/Faculty policies,
   `std::unique_ptr` ownership.
3. **Persistence** — versioned snapshot, validation, atomic save and `.bak` backup.
4. **TUI** — vendored FTXUI header, sidebar/content layout, declarative components,
   modal forms, focus handling, colours and headless frame rendering.
5. **Tests** — domain assertions, headless frame checks, persistence and lock tests,
   plus boundary inputs such as the 3-day pickup window.
6. **CLI parity** — Help, automatic pickers, Reports, delete/reset/refresh and
   confirmations, using the same domain functions as the TUI.

## Verification and critical reflection

AI output was treated as a draft. The following issues were found only by building and
running:

- **Missing include** — `app.h` used `Role` without including `desk.h`; fixed by adding
  the include.
- **Const correctness** — const APIs called mutating lookups; const overloads were added
  instead of casting away const.
- **Renewal off-by-one** — an early formula multiplied the term by renewal count and gave
  a student a 28-day loan; the test now pins the tier's term.
- **Test setup error** — a reservation test queued a user before creating it.
- **Installed-library temptation** — FTXUI had to be vendored with licence and provenance,
  not installed, so `make` works offline without root.
- **MinGW warning flags** — the vendored header redefines `NOMINMAX`; only that one
  translation unit relaxes `-pedantic-errors` on Windows. Linux stays strict.
- **Piped sessions** — full-screen code cannot run under redirected I/O; the program falls
  back to the CLI, with `--cli` to force it and `--frame` for one frame.
- **Focus routing** — a `Menu` consumes Tab, so `focusSwitch` was added; frame tests cannot
  see keyboard routing, so pty checks were used.
- **Dialog picker bug** — the `CatchEvent` wrapper was installed before a field was marked
  as a picker; it now checks the field kind at event time.
- **Stale lock after a killed process** — lock ownership is now checked by process id and
  stale locks are recovered; four tests cover this.
- **Help modal swallowed keys** — the overlay now has a focusable Close button so Esc,
  Enter and F1 close it.
- **What frames cannot show** — startup/quit, help, role switch, typed forms and piped
  fallback were verified with temporary pty scripts (not committed; the submission is
  C++ and a Makefile only).

The acceptance gate is `make test` plus a warning-free build under `-Wall -Wextra
-Wpedantic -pedantic-errors` (third-party translation unit excepted on Windows).

## Prompt history

- "Rebuild this as a C++-only terminal program and keep the existing features."
- "Keep the loan policy; rename Reader to User; drop ready-for-pickup from the book view and add a brief description; add User and Admin modes chosen at startup."
- "Add CSV reports for one user, all users, and an inventory summary."
- "Design the terminal UI as a TUI with boxes and tables, using only the standard library."
- "Write the tests as C++ so nothing but C++ and make are needed."
- "Branch from `master`, keep the domain code and the line-based CLI, and turn the interface into a real full-screen TUI. The specification allows a header-only library such as FTXUI, provided it is self-contained in the repository with no root installation, no package manager and no network access at build time."
- "Add a way to render a single TUI frame to standard output without a terminal, so the layout can be checked and captured deterministically, and keep `make test` working with C++ and make only."
- "When I run the program it says it is locked. Find out why, fix it so a closed terminal does not leave the desk permanently locked, and keep refusing a real second process."
- "Make the Book and User fields in the Borrow dialog work like search bars that narrow the options as I type, and add a Borrow book button to the Users page next to Return book."
- "Keep the TUI, but make Circulation read like the Web UI version: show the borrowed and due dates and the book title and reader name instead of ids, and sort the register the way the Web UI does."
- "Turn the Active/Recent/Returned words into buttons, make the Overdue and On loan groups foldable, put the later same-day borrow or return on top, reuse the search bars in every dialog that asks for a book or reader, and give the overview a Web-UI-style dashboard layout."
- "In Return and Renew ask for the reader first and show which books that reader has on loan; let Enter on a register row pop up Return/Renew for that loan; hide Return and Renew on the Returned tab; and keep the Overdue/On loan group titles visible with 0."
- "In Circulation make Right move from the records to the filter row and then to the action row, and let Up/Down step back into the records from either row."
- "Change the Circulation walk to a single sequence: Active, Recent, Returned, Borrow, Return, Renew; Left reverses it and finally leaves the panel back to the menu."
- "Add a Search Record box in the same top row as Active/Recent/Returned, at the right, that filters the records of the current tab by book or reader id/name."
- "Add a final confirmation step after the second search in Borrow, Return and Renew (and also Join the queue and Cancel a reservation), showing the book and user details with Confirm and Cancel at the bottom."
- "Apply the Circulation Enter-on-a-record behaviour to every page except Reports and Overview: choosing a book or user row and pressing Enter should offer that page's relevant actions, e.g. Catalog row -> Borrow, exactly like the bottom buttons."
- "In the dialogs with two search boxes, let Left at the first letter go back to the previous box at its last letter, and Right at the last letter go on to Submit."
- "Make the whole dialog a closed loop: Submit -> Cancel -> first box start -> first box end -> second box start -> second box end -> Submit, with Left reversing the loop."
- "Keep the arrows moving the text cursor inside the boxes; only when it reaches the first or last letter should they move to the next part of that cycle."
- "Add the Catalog-style search box to the top of the Reservations page, replacing the hint line (which can go below the two buttons) and filtering by title, author, id or topic."
- "In the Reservations queue table show the full reader name with the id in parentheses, e.g. Alex Chan (S01), and move the Status column right so it cannot crowd the name."
- "On the final confirmation, rename the Reader label to User and append the book id and the user id in parentheses after the book and user names."
- "Explain what the Rnw column means and why the Users loan-history Status shows 'Retur...': widen the Status column so the full Returned date is visible and add a short legend for the two columns."
- "Split the Users loan history into foldable Currently borrowed and Past loans groups, like the Overdue/On loan groups in Circulation."
- "Show the Book/Borrowed/Due/Rnw/Status column labels only once under Loan history, so the foldable groups list only their records."
- "When I press F1 the Help page opens but Esc does not close it; make Esc (or Enter / another F1) leave the help overlay instead of requiring F10."
- "Make Shift+Up jump to the search box on the Catalog, Users, Circulation and Reservations pages, and document the shortcut on the F1 Help page."
- "Show '(Shift + Up)' in each search row, make Shift+Left jump back to the section menu from any page, and add the hint under Quit plus a line on the F1 Help page."
- "Make the (Shift + Up) search hint amber, and let Left/Right walk into the Circulation search box: Active -> Recent -> Returned -> search -> Borrow -> Return -> Renew -> Active, with Left from Active going to the section menu."
- "When a book/user dialog opens, put the cursor on the empty search box, or on Submit when both are prefilled; keep Book first and User second in Circulation's Return/Renew."
- "Split the Users detail into equal halves: Loan history on the left, and a Current reservation box on the right with Book and Current Position columns."
- "Move the Current reservation half left so the separator is centred, and show the reserved book id instead of the long title."
- "Use colour semantically: red for overdue or 0 available, amber for due-soon, green for available/ready, magenta for reservations; keep the status words so it still works without colour."
- "Add a Reset Time button next to Set desk date that returns the desk date to the real date; make sure it stays within C++ and the Makefile only."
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
