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

The `make test` target is the acceptance gate: a change is kept only when all checks
pass and the build stays warning-free under `-Wall -Wextra -Wpedantic` with
`-pedantic-errors`.

## Prompt history (summary)

- "Rebuild this as a C++-only terminal program and keep the existing features."
- "Keep the loan policy; rename Reader to User; drop ready-for-pickup from the book
  view and add a brief description; add User and Admin modes chosen at startup."
- "Add CSV reports for one user, all users, and an inventory summary."
- "Design the terminal UI as a TUI with boxes and tables, using only the standard
  library."
- "Write the tests as C++ so nothing but C++ and make are needed."
