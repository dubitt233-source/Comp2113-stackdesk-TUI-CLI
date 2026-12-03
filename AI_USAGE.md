# AI Usage Declaration and Log

## Declaration

Generative AI and AI agent were used in the project, as teaching assistants and
implementation accelerators, not as unreviewed authors that lead all concepts and
features. Our team discussed and chose the project, designed the data model and wrote
core domain library and initial CLI without heavily relying on AI. Aiming for an
intuitive and convenient display, AI was essentially used for the **TUI presentation layer**
since none of us had relevant experience. We always compiled, ran and inspected the
output it produced; no AI output was accepted without `make`, `make test`, or a manual
TUI/CLI check.

**Tools/models used:**

- `DeepSeek-V4.1-Flash-1017` in the development workbench, as a tutor, code reviewer,
  FTXUI main developers and testing assistant.
- The same assistant for simple revisement on the back-end we created and conversion
  to the full-screen TUI.

## How the work was divided

| Layer | Team contribution | AI contribution |
| --- | --- | --- |
| Domain rules | Designed the library model, lending rules, queues, persistence and tests; wrote the core `.cpp` files | Rare: syntax questions, debugging suggestions, review of edge cases |
| Initial CLI | Built and fine-tuned the line-based menus and actions | Rare: snippets and troubleshooting |
| TUI | Chose the screens and behaviour, tested every workflow, edited and fixed issues | Major: FTXUI component structure, layout, focus handling, forms, dialogs and frame rendering |
| Testing | Chose acceptance criteria, ran the suite, confirmed every result | Suggested boundary cases, assertions and frame-check ideas |
| CLI/TUI parity | Decided which TUI features should reach the CLI | Rewrote parts of the CLI presentation so both interfaces share the same actions |

The important pattern was "We proposes thoughts → AI explained codes → We understand
and run → keep, edit or reject". The TUI is the extra layer that makes the project
pleasant to demonstrate; our team contributed to the parts that implement these
mandatory library rules and the logic behind.

## What AI taught us

The AI did not simply produce files. It explained the minimum TUI knowledge we needed to
read and modify the result:

- How FTXUI separates an **Element tree** (appearance) from a **Component tree** (state
  and events), and how `Renderer` rebuilds the former from `Ui` state.
- How focus moves through `Container`, `Menu`, `Button` and `Input`, and why explicit
  `CatchEvent`/`focusSwitch` handling was needed for Tab and the Shift shortcuts.
- How a modal is a layered component with its own focus, and why a help overlay needs a
  focusable child before it can receive Esc/Enter.
- How the single-header `FTXUI_IMPLEMENTATION` rule works and why defining it in two
  translation units breaks the linker.
- How to render the component tree without a terminal (`Screen` + `Render`), which became
  `--frame` and the deterministic frame tests.
- How to test interaction-only behaviour with a temporary pseudo-terminal, because frame
  snapshots cannot prove that a key actually reaches the right control.

The team can explain this mental model and make small changes, but we do not claim
deep knowledge of FTXUI internals. The TUI is deliberately presented as an AI-assisted
extension; the core C++ rules remain the part we own in depth.

## Critical Reflection

With the following incidents, we learned and improved our verification process gradually.

1. **Constraints are not implicit.** When we first come to the idea of TUI as
   demonstration, our intuitive treated FTXUI as an installable package and asked AI
   to design around it. However, a group member re-read the specification and realized
   the self-contained header-only requirement. Such a switch to the vendored header
   also forced us to learn the single-translation-unit `FTXUI_IMPLEMENTATION` rule. We
   verified this change by re-cloning and cleaning up the `make` process until then, 
   and only then did we accept the local build method.

2. **Plausible code is not correct code.** An early renewal formula multiplied the term
   by the number of renewals, silently turning a 14-day student loan into 28 days. It
   looked reasonable on a quick read, but fortunately a boundary test involving
   smallest number of renewals caught it; we corrected the domain rule and added the
   edge case to `make test`. Since then, before accepting a rule, we always require
   testing and checking the minimum numerical boundary; otherwise, we will not retain
   the formula.

3. **A correct core can produce a unmatched UI.** During development, we also came
   across with some situations where the domain rules being right but the diplay did
   not match. For example, the help pop-up swallowed the Esc key, and the borrowing
   confirmation page still showed 28 days even after a 21-day title limit was added. 
   The frame snapshot showed the layout, but did not reflect the key routing; we
   reproduced these paths through a pseudo-terminal. For the confirmation page, we
   compared the preview with the saved loan, found the mismatch, and made the preview
   call the same `termsAtCheckout()` helper as the real checkout. We learned that AI
   can generate a convincing and seemingly corrected layout, but authentic UI still
   requires specific interaction testings and absolute code logic.

4. **The date control exposed a bug in our own test harness.** We also delibrately made
   a desk date contrl in the Admin mode to move desk date freely as a testing control:
   by moving time forward and backward, we could evaluate correctness of maximum loans,
   overdue status, renewal windows and pickup expiry without waiting days. It became
   our main way to probe AI-generated TUI changes. After repeated use, however, the
   control itself turned out to be buggy. Because the date could also be moved backwards
   past an existing recorded activity, where the Circulation record began to contradict
   the catalog. For instance, a book with only two copies could show three simultaneous
   borrow records, and a book borrowed or returned in December could still exist in
   record while the desk date was earlier. We first treated these as separate circulation
   bugs; only by reproducing each one while changing the date did we isolate the common
   cause — moving time had broken the relationship between the desk date and recorded
   history.

   We then changed the verification process: the backend refuses a date before the latest
   recorded activity, the **Set desk date** form shows the earliest allowed date, and the
   blocking date is tinted purple in the Admin Circulation line and error message. We
   added a randomized date-travel invariant test that checks no sequence of moves can
   create an invalid loan. We had initially added a **Remove Invalid** workaround; once
   the invariant test showed that date travel could no longer create invalid records, we
   removed it. The date control is now a regression harness: for every AI-generated
   change that touches loans or queues, we can move across time and verify the records
   still reconcile with the catalog, becoming our best testing gadget.

## Development prompt log

Complete prompt:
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