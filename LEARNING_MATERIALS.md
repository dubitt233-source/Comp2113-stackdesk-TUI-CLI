# Learning Materials

StackDesk uses two non-syllabus C++ topics. The **primary self-learned topic** is runtime
polymorphism with smart-pointer ownership, implemented in our team-owned core .cpp files.
The second chapter is a short record of the **optional TUI extension**: FTXUI is a
header-only terminal UI library that our team learned with AI assistance, but only at a
basic level.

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
    virtual int renewalWindowDays() const = 0;
};
```

`policy.cpp` provides two concrete implementations:

```cpp
class StudentPolicy : public LoanPolicy {
public:
    int days() const override { return 14; }
    int maxLoans() const override { return 3; }
    int maxRenewals() const override { return 1; }
    int renewalWindowDays() const override { return 3; }
};

class FacultyPolicy : public LoanPolicy {
public:
    int days() const override { return 28; }
    int maxLoans() const override { return 5; }
    int maxRenewals() const override { return 2; }
    int renewalWindowDays() const override { return 7; }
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

## Where it is used

`borrowBook`, `renewLoan` and the Catalog/Reports code call the same `LoanPolicy`
interface. The loan records the tier at checkout, so a later profile edit does not rewrite
an existing loan's terms. `make test` checks the 14/3/1 and 28/5/2 policies and the
resulting due dates.

---

# 2. Optional TUI extension: FTXUI basics

## Scope and honesty

Our team had no previous terminal-UI experience. AI assisted heavily with the TUI
implementation and taught us only the basic mental model needed to read, run and make
small changes to it. We do **not** claim detailed knowledge of FTXUI's internals; the
core domain code is the part we designed and can explain in depth.

The TUI is an optional second non-syllabus topic and the project’s recommended interface.
It visualises the core functions; the CLI drives the same domain and remains fully usable.

## What a header-only library is

A header-only library ships declarations and definitions in headers. There is no archive
to install or link; the compiler parses the library code as part of the including
translation unit. FTXUI 7.0.3 is committed in its official amalgamated single-header form.

| Requirement | How it is met |
| --- | --- |
| Self-contained | `third_party/ftxui/ftxui_all.hpp` and `LICENSE` are committed |
| No root installation | No `sudo`, package manager or system-wide copy |
| No network | `make` reads the local header only |
| Reproducible | Version `7.0.3`, amalgamated `f921fad`; provenance and checksum in `third_party/ftxui/README.md` |

The implementation is emitted once. `tui_app.cpp` starts with:

```cpp
#define FTXUI_IMPLEMENTATION
#include "third_party/ftxui/ftxui_all.hpp"
```

Defining the macro in two translation units causes duplicate definitions; defining it in
none causes undefined references. The include is repository-relative, so no `-I` flag is
needed. On Windows/MinGW the header redefines `NOMINMAX`; the Makefile relaxes
`-pedantic-errors` only for that translation unit on Windows. Linux keeps full strictness.

## The basic mental model we learned

FTXUI separates **appearance** from **behaviour**:

- **Element tree** — what a frame looks like: `text`, `hbox`, `vbox`, `separator`,
  `border`, `size`, `flex`; styled with `operator|`, e.g.
  `text("StackDesk") | bold | color(Color::Cyan)`.
- **Component tree** — what the UI can do: stateful `Button`, `Menu`, `Input`, and
  containers such as `Container::Vertical`, `Container::Horizontal` and
  `Container::Tab`.

A `Renderer` connects them, rebuilding the element tree each frame from the current desk
state. A small representative example:

```cpp
auto addBook = Maybe(Button("Add book", [&] { openAddBookForm(ui); }), admin);
auto openCatalog = Button("Open catalog", [&] { ui.section = 1; });
auto actions = Container::Horizontal({addBook, openCatalog});
return Renderer(actions, [&] { return overviewBody(ui, actions); });
```

Button callbacks mutate `Ui`; colours, borders and layout stay in the renderer. `Maybe`
hides Admin controls in User mode. We also learned that focus, event routing and modal
layers are explicit component concerns; the team verified those behaviours by running the
real TUI, not by claiming to have written the internals.

## Headless rendering

The same tree can be rendered without a terminal:

```cpp
std::string renderFrame(Ui& ui, int width, int height) {
    prepareComponents(ui);
    Component root = buildRoot(ui);
    Screen screen(width, height);
    Render(screen, root->Render());
    return screen.ToString();
}
```

This became `--frame` and the frame assertions in `make test`. It was useful because
interactive bugs (focus, keys, modals) still required a pseudo-terminal; frame tests
check layout and labels only.

## Where to see it run

1. `make && ./stackdesk` — navigate the TUI, open a form, switch role with F2, open Help.
2. `make demo` — seeded data with queues, overdue loans and a ready pickup.
3. `make frame` — one deterministic frame.
4. `make test` — domain, persistence, lock and TUI-frame checks.
5. `./stackdesk --cli` — the same features through the line-based menu.
