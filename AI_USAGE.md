# AI Usage Declaration and Log

## Declaration

Generative AI was used as a **tutor, reviewer and drafting assistant**, not as an
authority. The team chose the architecture, reviewed every proposed change, reproduced
behaviour in the running program, and kept only changes we could explain and test.

**Tools/models used:**

- `DeepSeek-V4.1-Flash-1017` in the development workbench for design discussion, C++
  snippets, FTXUI help and test ideas.
- The same assistant to review the first prototype (initial version by Kevin) and plan
  the move to a full-screen TUI.

No AI output was accepted without at least one of: a successful `make`, a passing
`make test`, a manual TUI/CLI session, or a pseudo-terminal interaction check.

## How we integrated AI into the workflow

| Phase | How AI helped | What the team did |
| --- | --- | --- |
| Learning | Explained runtime polymorphism, `unique_ptr`, header-only libraries and FTXUI concepts | Read the code, wrote small experiments, explained the feature back |
| Design | Proposed module boundaries and screen layouts | Chose the domain/presentation split and reviewed every interface |
| Implementation | Drafted functions and FTXUI component trees | Rewrote or adjusted the draft, checked ownership, validation and style |
| Debugging | Suggested causes for build, focus, lock and date bugs | Reproduced each bug, inspected the code and confirmed the fix |
| Testing | Proposed boundary cases and assertions | Ran them against real state, removed weaker assertions and added missing ones |
| Documentation | Suggested outlines and explanations | Corrected claims against the final code and added the team's reflection |

The important pattern was **ask → verify → understand → keep or change**. We treated an
answer as a hypothesis, not as a finished implementation.

## What went wrong, and what we learned

These are the moments that changed how we worked.

1. **“It compiles, so it works.”** Our first full-screen version built cleanly, but
   keyboard focus did not move as the Help page promised. We initially trusted the build;
   after driving the real TUI we found that a `Menu` consumed `Tab` for its own selection.
   We added an explicit `focusSwitch` chain and learned to verify interaction, not just
   compilation.

2. **The installed-library shortcut.** We first assumed FTXUI could be installed like a
   system package. Re-reading the specification showed that external header-only
   libraries must be self-contained in the repository with no root installation. We
   changed course, vendored the amalgamated header with its licence and provenance, and
   learned the single-translation-unit `FTXUI_IMPLEMENTATION` rule and why defining it
   twice breaks the linker.

3. **A test count is not coverage.** We had many passing assertions but still missed
   keyboard routing, modal focus and lock recovery. We added headless frame checks and
   temporary pty sessions, and made `make test` print only failures plus the final
   summary so genuine failures stand out.

4. **A plausible formula can still be wrong.** An early renewal formula multiplied the
   term by the number of renewals, giving a student a 28-day loan. The boundary test
   caught it; we changed the domain rule and learned to test the smallest numeric edge
   before trusting a readable-looking implementation.

5. **A modal needs a focusable child.** The Help overlay initially opened but Esc did
   nothing; only F10 worked. Reading FTXUI's focus handling showed that a bare
   `Renderer` was not focusable. We added a real Close button, called `TakeFocus()` when
   the overlay opens, and verified Esc/Enter/F1 manually.

6. **The lock survived a killed process.** Closing a terminal window killed the program
   before its destructor ran, leaving a lock directory behind. We added owner-PID
   checking, atomic stale-lock recovery and regression tests, then tested a real dead
   process rather than assuming the destructor always runs.

7. **Navigation choices were not the only requirement.** We initially treated Reports as
   a User feature and used one shared `report.csv`. Comparing the TUI and CLI with the
   specification made us restrict Reports to Admin, align the All users CSV with its
   tab, and give each tab its own default file name.

8. **Demo data must be reproducible.** After a previous demo advanced the desk date,
   `make demo` failed because the fixed 2026-11-01 date was earlier than the saved date.
   We changed the target to recreate `demo.db` and its backup/lock and added an in-app
   Reset demo data action that keeps the current date.

9. **A redraw is not a repair.** The first Refresh button only refreshed the display. We
   realised it had to re-offer free copies to waiting queues; `reconcileReservations()`
   now performs that repair and reports the number of offers.

## How we verified AI-assisted work

- **Compile everywhere:** Linux (g++ 13.3) and Windows/MinGW g++ 15.2 with the strict
  warning flags; no warnings accepted in our own code.
- **Read the diff:** every member could explain the ownership, validation and control
  flow of the module they reviewed before it was kept.
- **Test behaviour:** `make test` covers domain rules, persistence, locks and headless
  frames; interaction-only paths were checked by a temporary pty harness.
- **Break it deliberately:** invalid IDs, duplicate records, future dates, expired
  pickups, missing/corrupt snapshots, stale locks, and both narrow and wide frames.
- **Check the requirement:** submissions were re-read against the PDF, especially the
  private repository, `engg1340comp2113` collaborator, video and AI declaration.

## What we would do differently

- Ask for **tests and reasoning before code** more often; the first answer was rarely the
  best design.
- Keep a small decision log during development, not only at the end.
- Review AI-proposed code in the same way as a teammate's pull request: understand it,
  test it, and reject anything we could not explain.
- Run the pty interaction checks earlier, because several real bugs were invisible to
  frame tests.

## Prompt log (development milestones)

The team kept a working prompt log. Repeated wording iterations are merged below; every
major design, debugging and testing phase is represented.

| Milestone | Main prompt / request | Team follow-up |
| --- | --- | --- |
| Rebuild | “Rebuild this as a C++-only terminal program and keep the existing features.” | Chose C++17, retained domain rules and CLI. |
| Data model | “Keep the loan policy; rename Reader to User; add a brief description; add User and Admin modes.” | Reviewed IDs, tiers and mode gating. |
| Reports | “Add CSV reports for one user, all users, and inventory.” | Later aligned Reports with the TUI Admin-only rule. |
| Terminal UI | “Design a TUI with boxes and tables using only the standard library.” | Built the line-based UI first. |
| Tests | “Write the tests as C++ so nothing but C++ and make are needed.” | Added deterministic domain and frame tests. |
| Full-screen UI | “Turn the interface into a full-screen TUI; FTXUI may be vendored if self-contained.” | Rejected installed library, vendored FTXUI. |
| Headless frames | “Render one TUI frame to stdout without a terminal.” | Added `--frame` and frame assertions. |
| Lock bug | “The program says it is locked after closing the terminal.” | Added PID and stale-lock recovery. |
| Searchable dialogs | “Make Book/User fields narrow as I type; add Borrow to Users.” | Added pickers and verified Enter selection. |
| Register | “Show titles, reader names, dates and status like the Web UI.” | Added readable register and ordering. |
| Navigation | “Add filters, foldable groups, search, confirmations and row actions.” | Verified with pty sessions. |
| Keyboard | “Make dialog arrow navigation cyclic; add Shift+Up/Left/Down shortcuts.” | Implemented focus chains and documented them. |
| Colour/date | “Use semantic colours; add Reset Time and date-floor validation.” | Tested boundaries and invalid records. |
| Reports redesign | “Use Individual/All users/Inventory tabs and a Download confirmation.” | Admin-only, tab-specific CSV names. |
| Overview | “Make Overview navigable; keep metric cards static.” | Added catalog glance, paged pickup queue. |
| Refresh | “Refresh should repair waiting queues, not just redraw.” | Added `reconcileReservations()`. |
| Demo | “Make demo data richer and reproducible; add Reset demo data.” | Seed 10/8/12/3, reset at current date. |
| CLI parity | “Add Help, automatic lists, Reports, delete/reset/refresh confirmations.” | Shared validators and `seedDemoData()`. |
| Final QA | “Check the PDF requirements and make the docs concise.” | Verified build, tests, repository contents and manual submission tasks. |
