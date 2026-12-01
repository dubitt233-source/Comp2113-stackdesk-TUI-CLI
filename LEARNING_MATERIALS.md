# Learning Materials

For the non-syllabus C++ topic we used two advanced topics in StackDesk: **runtime polymorphism with smart-pointer
ownership**, and **a vendored header-only terminal UI library (FTXUI)**. Both are
integrated in the working program, not isolated examples.

---

# 1. Runtime polymorphism and smart-pointer ownership

## Why the desk needs it

Students may hold 3 titles for 14 days with 1 renewal; faculty may hold 5 titles for 28
days with 2 renewals. The circulation code should ask one uniform question — “what are
this tier’s limits?” — without branching on the tier.

## Abstract interface

`policy.h` declares the contract. Pure virtual functions make `LoanPolicy` abstract; the
virtual destructor is required because `Policies` deletes through the base type.

```cpp
class LoanPolicy {
public:
    virtual ~LoanPolicy() = default;
    virtual int days() const = 0;
    virtual int maxLoans() const = 0;
    virtual int maxRenewals() const = 0;
};
```

`policy.cpp` provides two concrete implementations:

```cpp
class StudentPolicy : public LoanPolicy {
public:
    int days() const override { return 14; }
    int maxLoans() const override { return 3; }
    int maxRenewals() const override { return 1; }
};

class FacultyPolicy : public LoanPolicy {
public:
    int days() const override { return 28; }
    int maxLoans() const override { return 5; }
    int maxRenewals() const override { return 2; }
};
```

The caller uses a base reference, so virtual dispatch chooses the right policy at run time:

```cpp
const LoanPolicy& p = rules.get(current->tier);
current->due = s.day.plus(p.days());
```

Adding a new tier means adding one class and one factory entry; the borrowing rules do
not change.

## `std::unique_ptr` and RAII

`Policies` owns both heap objects. It uses `new` only in the constructor and never writes
a matching `delete`: `unique_ptr` destroys the objects automatically.

```cpp
class Policies {
    std::unique_ptr<LoanPolicy> student_;
    std::unique_ptr<LoanPolicy> faculty_;
public:
    Policies();
    const LoanPolicy& get(Tier tier) const;
};

Policies::Policies()
    : student_(new StudentPolicy), faculty_(new FacultyPolicy) {}
```

Properties demonstrated:

- **Exception safety / RAII** — if the second allocation throws, the first object is
  released during stack unwinding.
- **Single ownership** — copying a `unique_ptr` is a compile error, so no double delete.
- **Correct deletion** — the virtual destructor runs the derived destructor when the
  base pointer is destroyed.
- **Borrowed access** — `get()` returns `const LoanPolicy&`; it cannot outlive `Policies`.

## Verification

Borrow as a student and as faculty and compare the Circulation due dates (14 vs 28 days).
`make test` checks the 14/3/1 and 28/5/2 policies and the resulting loan dates.

## Practice

1. Add a `VisitorPolicy` (2 titles, 7 days, no renewals). Which files change?
2. Why is the virtual destructor required? What breaks without it?
3. Why can `Policies` not be copied safely?

---

# 2. Header-only libraries and FTXUI

## What a header-only library is

A header-only library ships declarations and definitions in headers. There is no archive
to install or link; the compiler parses the library code as part of each including
translation unit. FTXUI 7.0.3 is used here in its official amalgamated single-header form.

## Vendoring in this repository

| Requirement | How it is met |
| --- | --- |
| Self-contained | `third_party/ftxui/ftxui_all.hpp` and `LICENSE` are committed |
| No root installation | No `sudo`, package manager or system-wide copy |
| No network | `make` reads the local header only |
| Reproducible | Version `7.0.3`, amalgamated `f921fad`; provenance and checksum in `third_party/ftxui/README.md` |
| Licence | MIT notice in `third_party/ftxui/LICENSE` |

The implementation is emitted exactly once. `tui_app.cpp` starts with:

```cpp
#define FTXUI_IMPLEMENTATION
#include "third_party/ftxui/ftxui_all.hpp"
```

Defining the macro in two translation units causes duplicate definitions; defining it in
none causes undefined references. The include is repository-relative, so no `-I` flag is
needed.

On Windows/MinGW the vendored header redefines `NOMINMAX`, which conflicts with MinGW's
libstdc++ under `-pedantic-errors`; the Makefile relaxes that flag only for
`build/tui_app.o` on Windows. Linux keeps the fully strict flags.

## Two trees: elements and components

FTXUI separates appearance from behaviour:

- **Element tree** — what a frame looks like: `text`, `hbox`, `vbox`, `separator`,
  `border`, `paragraph`, `size`, `flex`; styled with `operator|`:
  `text("StackDesk") | bold | color(Color::Cyan)`.
- **Component tree** — what the UI can do: stateful `Button`, `Menu`, `Input`, and
  containers such as `Container::Vertical`, `Container::Horizontal` and `Container::Tab`.

A `Renderer` connects them, rebuilding the element tree each frame from desk state:

```cpp
Component buildOverview(Ui& ui) {
    Ui* u = &ui;
    const auto admin = [u] { return u->role == Role::Admin; };
    auto addBook = Maybe(Button("Add book", [u] { openAddBookForm(*u); },
                                boxButton()), admin);
    auto openCatalog = Button("Open catalog", [u] { u->section = 1; },
                              boxButton());
    auto actions = Container::Horizontal({addBook, openCatalog});
    return Renderer(actions, [u, actions] {
        return overviewBody(*u, actions);
    });
}
```

Button callbacks only mutate `Ui`; colours and borders stay in the renderer. `Maybe` hides
Admin controls in User mode.

## Layout, focus and events

The root is assembled from a `Container::Horizontal` sidebar/content split and a
`Container::Tab` content selector bound to `ui.section`. Focus is explicit: exactly one
component is focused; `Tab`/`Shift+Tab` move through a `focusSwitch` chain, while
`CatchEvent` handlers implement F1/F2/F10, Escape and the Shift+arrow shortcuts. `Modal`
layers forms, record actions, help and confirmations over the main document.

The main screens are built once; their renderers reread the current `State` and `Ui`
values each frame. This keeps the event-driven UI fast and makes every screen a pure
function of state.

## Headless rendering and testing

The same component tree can be rendered without a terminal:

```cpp
std::string renderFrame(Ui& ui, int width, int height) {
    prepareComponents(ui);
    Component root = buildRoot(ui);
    Screen screen(width, height);
    Render(screen, root->Render());
    return screen.ToString();
}
```

`App::renderTuiFrame` exposes this through `--frame` and `--frame-section`, and
`tests/run_tests.cpp` uses it to assert layout deterministically. This is the testability
feature required by the project: UI behavior is checked without timing, a terminal or a
keyboard.

## Where to see it run

1. `make && ./stackdesk` — navigate the TUI, open a form, switch role with F2, open Help.
2. `make demo` — seeded data including queues, overdue loans and a ready pickup.
3. `make frame` — one deterministic frame; `./stackdesk --frame 120x40 --frame-section catalog`.
4. `make test` — domain, headless UI, persistence and lock checks.
5. Read `tui_app.cpp` in this order: implementation define, `prepareComponents`,
   `buildRoot`, one page builder, one form builder, `renderFrame`, `runUi`.

## Practice

1. Why must `FTXUI_IMPLEMENTATION` appear in exactly one translation unit?
2. Trace `Tab` while the Catalog panel is focused: which component handles it, and why
   does F1 still work when an input is focused?
3. What can `renderFrame` not test, and which bugs therefore require interactive pty checks?
