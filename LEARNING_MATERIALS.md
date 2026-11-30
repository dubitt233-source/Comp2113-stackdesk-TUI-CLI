# Runtime Polymorphism and Smart-Pointer Ownership

This document explains the advanced C++ feature the StackDesk team taught itself and
implemented in the project: **runtime polymorphism through an abstract interface,
combined with RAII and smart-pointer ownership**. It is not part of the standard
lecture syllabus but is used directly in the borrowing rules.

## Why the desk needs it

The desk lends to two kinds of users. A student may hold three titles for 14 days with
one renewal; a faculty member may hold five titles for 28 days with up to two renewals.
The borrowing and renewal code needs one uniform answer to three questions — how long
is a loan, how many titles may be open, how many renewals are allowed — without caring
which tier is asking.

## The C++ ideas

### 1. Abstract interface with pure virtual functions

`policy.h` declares the contract. The `= 0` makes each method pure virtual, so
`LoanPolicy` itself cannot be instantiated; a derived class must provide all three.

~~~cpp
class LoanPolicy {
public:
    virtual ~LoanPolicy() = default;   // virtual destructor for correct deletion
    virtual int days() const = 0;
    virtual int maxLoans() const = 0;
    virtual int maxRenewals() const = 0;
};
~~~

### 2. Concrete policies and runtime dispatch

`policy.cpp` supplies the two implementations. The `override` keyword makes the
compiler check each signature against the base class.

~~~cpp
class StudentPolicy : public LoanPolicy {
public:
    int days() const override { return 14; }
    int maxLoans() const override { return 3; }
    int maxRenewals() const override { return 1; }
};
~~~

At the desk the tier stored with the loan selects the policy at run time:

~~~cpp
const LoanPolicy& p = rules.get(current->tier);
current->due = s.day.plus(p.days());   // calls the correct override
~~~

Because the call goes through a base-class reference, adding a third tier later means
adding one class and one factory line, not editing the borrowing rules.

### 3. Smart pointers and RAII

`Policies` owns both concrete objects through `std::unique_ptr`. The objects are
created on the heap in the constructor and released automatically when `Policies`
goes out of scope — there is no `delete` anywhere in the program.

~~~cpp
class Policies {
    std::unique_ptr<LoanPolicy> student_;
    std::unique_ptr<LoanPolicy> faculty_;
public:
    Policies();
    const LoanPolicy& get(Tier tier) const;
};
~~~

~~~cpp
Policies::Policies()
    : student_(new StudentPolicy), faculty_(new FacultyPolicy) {}
~~~

Key properties this gives the project:

- **Exception safety.** If constructing the second policy threw, the first would be
  destroyed automatically during stack unwinding.
- **Single ownership.** Copying a `unique_ptr` is a compile error, so a policy can
  never be accidentally double-owned or double-deleted.
- **Correct destruction through the base.** The virtual destructor in `LoanPolicy`
  ensures `delete` on a `LoanPolicy*` runs the derived destructor.
- **Borrowed access, not ownership.** `get()` returns a `const LoanPolicy&`, which is
  valid while the owning `Policies` lives and cannot outlive it.

## Where to see it work

Run the program and borrow as a student and as a faculty member; open
`Circulation` to compare the due dates (14 versus 28 days). The
`Policies`/`LoanPolicy` code is exercised by the test suite:
`student policy 14/3/1`, `faculty policy 28/5/2`, `student borrow due 14 days`,
`faculty borrow due 28 days`, and `renewal restarts one 14-day term`.

## Practice

1. Add a `VisitorPolicy` that may hold two titles for 7 days with no renewals. Which
   files must change, and which must not?
2. Why is `virtual ~LoanPolicy() = default;` required when `Policies` deletes through
   `LoanPolicy*`?
3. Explain why `Policies` cannot be copied, and what would go wrong if it were.

---

# Header-Only Third-Party Libraries and Declarative Terminal UIs

The previous chapter covered the advanced language feature used by the borrowing rules.
This chapter covers the second advanced topic the team taught itself for the full-screen
interface: consuming a header-only third-party library without a package manager, using
the official amalgamated single-header distribution of FTXUI 7.0.3, and describing the
screen as a tree of elements and components. The course specification (section 3.2) lists
FTXUI among the suggested header-only libraries, and the project rule is that such a
library must be self-contained inside the repository and build without root installation,
a package manager, or network access.

## What a header-only library is

A header-only library ships only headers. Declarations and definitions both live in
`.hpp` files; the consumer adds the directory to the include path and the compiler
compiles the library's code as part of the consumer's own translation units. There is no
`.a` or `.so` archive to build or link, and nothing to install system-wide.

This has consequences worth knowing:

- **The compiler is the build system.** There is no separate library step, no version of
  a pre-built binary to match against the compiler's ABI.
- **The version is fixed by the vendored copy.** The header in the repository is the
  version that is compiled, on every machine.
- **Every including translation unit re-parses the code.** A large header slows the
  compile of the files that include it.
- **The one-definition rule matters more, not less.** Any non-inline function or object
  definition in the header must be emitted exactly once across the whole program.

## Vendoring: why the library lives in the repository

"Vendoring" means copying the dependency's source into the project and committing it
together with the project. It is the only integration route that satisfies the grading
rule stated in the specification:

| Requirement | How the repository meets it |
| --- | --- |
| Self-contained in the repository | `third_party/ftxui/ftxui_all.hpp` and `LICENSE` are committed. |
| No root installation | No `apt`, `sudo`, `vcpkg` or manual copy into system directories. |
| No package manager or network | The compiler reads the local header; `make` runs offline. |
| Reproducible build | Version 7.0.3 is fixed, and its SHA-256 is recorded in `third_party/ftxui/README.md`. |
| Licence compliance | The MIT notice is shipped in the same directory; provenance records the upstream URL, release and checksum. |

The vendored file is 665,037 bytes and 19,547 non-blank lines, and it is compiled into a
single object file, `build/tui_app.o`. Only one translation unit pays the compile cost,
which is why this dependency does not slow down the rest of the build. A larger header is
acceptable here because the alternative — an installed dependency — is ruled out by the
course requirements, not because the file is small.

## The single-header and FTXUI_IMPLEMENTATION pattern

Upstream FTXUI normally distributes its implementation as `.cpp` sources. The project
uses the official `ftxui-amalgamated.zip` release instead, which is the distribution FTXUI
documents for header-only use: every header and source file of the library is concatenated
into one file, with all declarations at the top and the implementations guarded behind a
macro. The declarations are always visible; the definitions are compiled only in the
translation unit that defines `FTXUI_IMPLEMENTATION` before including the header. In
`tui_app.cpp` that is exactly two lines:

~~~cpp
#define FTXUI_IMPLEMENTATION
#include "third_party/ftxui/ftxui_all.hpp"
~~~

The include is resolved relative to `tui_app.cpp`, so the build needs no include flag and
a plain `g++ -std=c++17 *.cpp` from the repository root works as well.

The same convention is used by other single-header libraries, for example `stb`
(`#define STB_IMAGE_IMPLEMENTATION`) and `doctest`
(`#define DOCTEST_CONFIG_IMPLEMENT`): declarations everywhere, definitions emitted once.

The rules that follow from this pattern:

- `FTXUI_IMPLEMENTATION` must be defined in exactly one translation unit. `tui_app.cpp`
  is that unit; the Makefile comment marks it and gives it its own compile rule.
- If two units define it, the linker reports duplicate definitions of FTXUI functions.
  If none does, the linker reports undefined references to them.
- The include guard (here `FTXUI_AMALGAMATED_HPP`) only prevents including the header
  twice in the same file; it cannot police two different files defining the
  implementation.

The third-party header also forced one build detail. On Windows/MinGW the amalgamated
header redefines `NOMINMAX`, which MinGW's libstdc++ already predefines, and
`-pedantic-errors` rejects that in code the project does not own. The Makefile therefore
relaxes the pedantic flag for `build/tui_app.o` only, and only on Windows; the Linux build
that is graded keeps the full strict flags. This is handled in the build file rather than
by editing vendored code.

## Declarative screens: two trees

FTXUI keeps two separate trees, and understanding the split is the core of the library.

- **The element tree** is what a frame looks like. An `Element` is a handle to a node
  tree built from helpers such as `text`, `hbox`, `vbox`, `separator`, `paragraph`,
  `border`, `filler`, `size` and `flex`, and styled with decorators applied through
  `operator|`, for example `text("StackDesk") | bold | color(Color::Cyan)`.
- **The component tree** is what the interface can do. A `Component` is a long-lived,
  stateful object that knows whether it is focused and how to react to events. Containers
  (`Container::Vertical`, `Container::Horizontal`, `Container::Tab`) and widgets (`Menu`,
  `Input`, `Button`) are components.

A `Renderer` connects the two: it wraps a component and calls a lambda at render time to
produce the element tree. The components are built once, in `prepareComponents`; the
element tree is rebuilt on every frame from the current desk state. `buildOverview`
shows the pattern, including role gating with `Maybe`:

~~~cpp
Component buildOverview(Ui& ui) {
    Ui* u = &ui;
    const auto admin = [u] { return u->role == Role::Admin; };
    auto addBook = Maybe(Button("Add book", [u] { openAddBookForm(*u); },
                                boxButton()), admin);
    auto addUser = Maybe(Button("Add user", [u] { openAddUserForm(*u); },
                                boxButton()), admin);
    auto openCatalog = Button("Open catalog", [u] { u->section = 1; },
                              boxButton());
    auto actions = Container::Horizontal({addBook, addUser, openCatalog});
    return Renderer(actions, [u, actions] { return overviewBody(*u, actions); });
}
~~~

The button callback only mutates `Ui`; it knows nothing about colours, borders or layout.
The renderer lambda is the only place that decides how the buttons look, and it re-reads
the role each frame. Styling is also a presentation concern: `boxButton()` returns a
`ButtonOption` whose `transform` draws a light border and marks the focused button, so the
same `Button` works unchanged on every screen.

The root of the component tree is assembled in `buildRoot` from the pieces below:

| Element | FTXUI construct | Role in StackDesk |
| --- | --- | --- |
| Sections | `Container::Tab({...}, &ui.section)` | Shows exactly one of the six screens; the section index is the tab selector. |
| Sidebar | `Container::Vertical`, `Menu`, `Button` | Section list plus Switch role, Help and Quit buttons. |
| Root split | `Container::Horizontal({sidebar, content})` | Sidebar and main panel side by side, with Left/Right moving between them. |
| Frame | `Renderer` over `vbox({headerBar, ..., footerBar})` | Header, body and status footer. |
| Focus chain | `focusSwitch` (`CatchEvent` + `TakeFocus`) | Tab/Shift-Tab walk the controls of a section (search field, list, buttons). |
| Dialogs | `Modal(main, modal, &flag)` | Form and help overlays driven by `ui.formOpen` and `ui.helpOpen`. |
| Shortcuts | `CatchEvent(component, handler)` | F1/F2/F10 and Escape handling around the frame and outside the dialogs. |

The six screens are wired into the tab container in `buildContent`:

~~~cpp
    ui.content = Container::Tab({
        buildOverview(ui),
        buildCatalog(ui),
        buildUsers(ui),
        buildCirculation(ui),
        buildReservations(ui),
        buildReports(ui),
    }, &ui.section);
~~~

Two further bindings make the widgets cheap to drive. `Menu(&ui.sections, &ui.section)`
binds a `std::vector<std::string>` of labels and an `int` selection, so moving in the
sidebar writes directly to `ui.section`; `Input(&ui.catalogSearch, "placeholder")` binds a
`std::string`, so typing writes directly to the search text. No copying or getter/setter
layer sits between the widgets and the desk state.

## Layout, focus and event bubbling

Layout is composed from the same values: the sidebar is fixed with
`size(WIDTH, EQUAL, kSidebarWidth)`, the main panel expands with `flex`, and the frame is
a `vbox` of the header bar, a separator, the body and the footer bar. Each screen repeats
this pattern; the catalog, for example, is a `vbox` holding the search row, a `hbox` of the
book list and the detail panel, and the action row.

Focus is the part that makes the key bindings work:

- Exactly one component is focused at a time. A container forwards a key event only when
  it is focused and only to its active child; if that child does not handle the event, the
  container's own handler runs.
- `Up`/`Down` move in the current list or menu because the `Menu` and
  `Container::Vertical` consume the arrow keys, while the root `Container::Horizontal`
  consumes `Left`/`Right` to switch between the sidebar and the main panel.
- `Tab`/`Shift+Tab` needed an explicit chain. A `Menu` consumes `Tab` to move its own
  selection, so the screens wrap lists and action bars in a helper, `focusSwitch`: a
  `CatchEvent` that turns `Tab` and `TabReverse` into `TakeFocus()` calls on the next and
  previous control (search field, list, action bar). The sidebar wraps its menu the same
  way so Tab reaches the switch-role and quit buttons, and the root wraps the frame with
  another `CatchEvent` for F1/F2/F10 and Escape.
- `TakeFocus()` moves focus deliberately elsewhere: the sidebar menu focuses the content
  panel when Enter is pressed on a section, Escape focuses the sidebar again, `openForm`
  focuses the first input, and form inputs use `InputOption::on_enter` to move to the next
  field or submit on the last one.
- Modified keys are matched by their raw escape sequence. FTXUI's CSI parser returns an
  unknown sequence as `Event::Special`, so `Shift+Up` (CSI `1;2A`), `Shift+Left` (CSI
  `1;2D`) and `Shift+Down` (CSI `1;2B`) are recognised by `isShiftUp`/`isShiftLeft`/
  `isShiftDown` and routed to the active page's search box, back to the section menu, or to
  the first component stored in `pageActionStarts[section]`; a plain arrow is still the
  ordinary `Event::ArrowUp`/`Event::ArrowLeft`/`Event::ArrowDown`. `Shift+Enter` cannot be
  used the same way because it is not distinguishable from Enter without terminal
  keyboard-protocol support.
- `CatchEvent` is the escape hatch. Its handler runs before the wrapped child; returning
  `true` consumes the event, returning `false` lets it continue to the focused component.
  The root uses this for F10, which must work even when a dialog owns the keyboard, and
  for F1/F2/Escape; the Escape branch deliberately returns `false` while a dialog is open
  so the dialog's own handler can close it.

The explicit focus chain was added only after the interface was driven for real: a list
that consumes `Tab` for its own selection does not match a key guide that promises to
"move between controls", and the fix belongs in the presentation layer, not in the
vendored library.

A `Modal` is built on a `Container::Tab` whose selector is bound to the `bool` flag. When
the flag is true the dialog is the active child, so it receives keys first, and it is
drawn on top of the main document with `clear_under`. `buildRoot` nests two of them:
`withHelp` wraps `withForm`, so the help overlay is one layer above the form dialog, and
each modal is shown only while its own flag is true. The F1 handler refuses to open help
while a form is open, so the two overlays are never both active.

## Modal forms and inline errors

Every form uses one component, `buildForm`, with six reusable input slots. Each slot is an
`Input` wrapped in a `CatchEvent`; the wrapper is installed once and consults the field
kind when an event arrives:

~~~cpp
for (int i = 0; i < kMaxFields; ++i) {
    InputOption option = InputOption::Spacious();
    option.multiline = false;
    option.cursor_position = &ui.formCursor[static_cast<std::size_t>(i)];
    option.on_change = [u, i] {
        u->pickerSelected[static_cast<std::size_t>(i)] = 0;
    };
    option.on_enter = [u, i] { advanceFormField(*u, i); };
    Component input =
        Input(&ui.formValues[static_cast<std::size_t>(i)], "", option);
    input = CatchEvent(input, [u, i](Event event) {
        const std::size_t index = static_cast<std::size_t>(i);
        if (u->formPickerKind[index] == PickerKind::None) return false;
        if (event == Event::ArrowDown) { bumpPicker(*u, i, +1); return true; }
        if (event == Event::ArrowUp)   { bumpPicker(*u, i, -1); return true; }
        if (event == Event::Return)    { choosePicker(*u, i); return true; }
        return false;
    });
    ui.formInputs[static_cast<std::size_t>(i)] = input;
}
~~~

A form is data: `openForm` stores a title, up to six labels, initial values, a hint, a
submit callback and a per-field `PickerKind` in `Ui`; `formOpen` shows the modal. `Maybe`
hides slots that the current form does not use, which is why one component serves borrow,
reserve, add book, add user, edit book, edit user, topics and set-date dialogs. Enter in a
text field advances to the next field and submits on the last one, so a whole action can
be completed without the mouse or Tab. `submitForm` invokes the callback in a
`try`/`catch`, storing `error.what()` in `ui.formError`; the renderer prints that text in
red inside the dialog and the dialog stays open. On success the action calls
`afterChange`, which saves the snapshot and closes the form. No validation is duplicated
in the UI: the domain functions remain the single source of truth for what is legal.

### Searchable fields inside a dialog

The dialogs that ask for a book or a reader — Borrow, Return, Renew, Join the waiting
queue and Cancel a reservation — are live searches, not plain text boxes. `openForm`
marks the relevant slots as `PickerKind::Books` and/or `PickerKind::Users`; the dialog
renderer then calls `refreshPicker`, which reuses the same `listBooks` / `listUsers`
search as the Catalog and Users screens and rebuilds the label and id vectors for the
focused field. Typing narrows the suggestions, `Up`/`Down` move the highlighted row, and
`Enter` copies the chosen id into the field and advances to the next one. Only the focused
field shows its list, so the dialog stays compact, and the visible window is capped at
`kPickerRows` rows with a note counting the matches that are hidden.

The same `openForm` slot mechanics drive the Circulation register filters: the
`Active`/`Recent`/`Returned` chips are plain `Button`s whose transform reads the current
filter, and the foldable `Overdue` / `On loan` titles are `Button`s bound to a
`std::string` label; `Maybe` hides the corresponding `Menu` when its group is folded or
empty. The Active view keeps the order of the loan log as `seq`, so two loans with the same
date can still be ordered by which one was borrowed or returned later. The Users loan
history reuses exactly the same pattern: three ASCII header buttons owned by the `Ui`, one
open/closed flag each, one shared column row above them, and the rows split into
reservation / open / closed lists before each group is rendered. Each list is a `Menu`
with a custom entry transform, so Enter on a row opens the shared record-action popup:
Cancel reservation for a hold, Return/Renew for an open loan, or Show Record for a closed
loan, which changes the section to Circulation with the Returned filter and selects the
matching loan by its log sequence. The sort tie-breaker (`seq`) makes the Users and
Circulation lists agree for same-day returns, and the returned menu's selected and
focused entries are both set so the marker lands on the matching row. The same page's
arrow `CatchEvent` lets Right enter the foldable area from the user list and Left go back.

Return and Renew use the same dialog as Borrow: Book first, User second. Their `openForm`
call installs a `formNote` callback, so the dialog renderer recomputes a line after every
keystroke: it resolves the entered user and lists that user's open loans, or says there are
none. After `openForm`, `focusFormReadyField` walks the fields and focuses the first one
that is still empty, or Submit when every field already has a default — so Catalog's
Borrow starts in User, Users' Return starts in Book, and Circulation's Return/Renew starts
on Submit while the arrow keys can still reach the prefilled boxes. `Enter` on an Active or
Recent row goes through `MenuOption::on_enter`, which fills a small state block (book,
reader, dates, status) and opens another `Modal`; its `Return` and `Renew` buttons close
that popup and open the matching form with the same values, which is why the two paths
behave identically. The Returned view simply wraps the two bottom buttons in `Maybe`, so
they disappear without any special-case event code.

The register's arrow navigation is one more `CatchEvent`, this time wrapping the focus
container rather than a child. Its handler sees the key before the widgets and builds the
current list of stops: the three filter buttons, then the visible action buttons
(Return/Renew drop out in the Returned view, and Set desk date only exists in Admin mode).
The search box sits between Returned and Borrow in that cycle. `Left`/`Right` move to the
previous/next stop with `TakeFocus()`, wrapping after the last one and leaving to the
sidebar from the first. While the search box itself is focused the handler returns `false`
so the `Input` keeps editing the text; only when the cursor is at position 0 or at the end
of the text does it move to `Returned` or `Borrow`. `Up`/`Down` focus the first or last
record menu after setting its selected index. Returning `false` for everything else leaves
`Tab` and the normal `Menu` arrow handling untouched, which is why the behaviours compose
without special cases inside the widgets.

The record search is a plain `Input` in the same `Container::Horizontal` as the filter
buttons, so `Tab` reaches it after `Returned`. `refreshLoans` reads the search text and
drops rows whose book id/title and reader id/name do not contain it; because every count
and group label is derived from those filtered vectors, the whole register follows the
search without a second code path. The Reservations page does the same with
`listBooks(state, holdSearch)` — the exact search used by Catalog (id, title, author,
topics) — so the reservation list and the catalog cannot drift apart.

The final check is another `Modal`, layered between the form and the help overlay. For
the five loan/hold dialogs, `submitForm` no longer calls the domain function directly:
the submit lambda builds the detail lines and calls `askConfirm`, which stores a title, a
`std::vector<std::string>` of lines and a `std::function<void()>` action. The shared
`bookReaderLines` helper labels the pair as `Book  Title (ID)` and `User  Name (ID)`, so
the last screen before a write is unambiguous even when two records share a title or a
name. Confirm runs that action (which saves the snapshot and closes both dialogs); Cancel
or `Esc` closes the overlay and calls `TakeFocus()` on the form's last field so the values
can be edited. The action is captured at submit time, which lets the confirmation compute
dates such as the policy's loan period without duplicating any domain rules — and if the
action throws, the message is written back into the still-open form.

The record-action popup generalises the Circulation Return/Renew box to every list page.
`openRecordAction` takes a title, detail lines and up to four `(label, callback)` pairs;
`buildRecordAction` creates four fixed `Button` slots, wraps the unused ones in a false
`Maybe`, and handles `Left`/`Right`/`Tab` itself so the hidden slots are skipped. Each page
supplies only its own labels (`openBookActions`, `openUserActions`, `openHoldActions`,
`openLoanAction`) and the callbacks open exactly the same dialogs as the bottom buttons, so
no action logic is duplicated between the two entry points.

Colour is treated as state, not decoration. A tiny set of helpers centralise the rules:
`loanIsLate`/`loanIsDueSoon`/`styledLoanStatus` map a loan to red (overdue or late
return), amber (due today or within two days) or dim (returned on time), and the screens
apply the same idea to 0-available copies, ready/waiting reservations and queue positions.
Only the status word or number is wrapped in a `color()` decorator, so the surrounding row
keeps its normal style and the words still make sense on a monochrome terminal.

Real-world time enters the desk in exactly one place: `Date::today()` uses the standard
C++ `<ctime>`/`std::localtime` to read the machine's local date, and a new database starts
on that date. The domain stays day-based (no time of day is stored), which keeps the text
snapshot deterministic and the acceptance tests stable. Reset Time is not a new domain
rule: it simply calls the existing `advanceDay(state, Date::today())` path, saves, and
clears the "fixed date" footer note, so no dependency beyond the C++ standard library is
introduced.

One FTXUI detail matters for overlays: a `Modal` only receives key events when its content
is focusable. `ContainerBase::OnEvent` returns early when `!Focused()`, and `Focusable()`
walks the child tree, so a help overlay that was just a `Renderer` kept its `CatchEvent`
handler (and its Esc/Enter handling) unreachable — `F10`, caught outside the modal, remained
the only working key. Adding a real `Close (Esc)` button as the overlay's child and calling
`TakeFocus()` on it when the overlay opens makes the modal focusable, after which the
`CatchEvent` sees `Esc`, `Enter` and `F1` normally.

The same `InputOption::cursor_position` pointer that lets the suggestion code place the
cursor after a chosen record is also what makes dialog arrow navigation possible.
`buildForm` wraps its vertical container in a `CatchEvent` that defines one cyclic list of
parts: `Submit`, `Cancel`, then for each field its start and its end. While the cursor is
inside a field the handler returns `false`, so the `Input` keeps moving one letter at a
time; only when the cursor is already at position 0 (`Left`) or at the content length
(`Right`) does it move to the neighbouring part, setting the target field's cursor to 0 or
its length before calling `TakeFocus()`. An empty field contributes a single stop.
`Up`/`Down`, `Enter`, `Tab` and the picker's suggestion handling are left to the widgets,
so only the two horizontal arrows are repurposed.

The wrapper in the snippet above is created for every slot at start-up, and the
`PickerKind` test happens when the event arrives. That detail matters: checking the kind
while `buildForm` runs would always see `None`, because dialogs are opened later, so the
wrapper would never be installed and `Enter` would silently fall through to the plain
`Input`. The bug looked like "the search works but Enter does not select" and was found by
driving the dialog through a pseudo-terminal.

## The event loop and headless rendering

`runUi` builds the component tree once and then hands it to FTXUI's blocking event loop:

- `ftxui::App::Fullscreen()` creates the owner of the terminal in full-screen mode. (In
  older FTXUI releases the same concept was called `ScreenInteractive`; the vendored
  7.0.3 exposes it as `App`, which derives from `Screen`.)
- `screen.ExitLoopClosure()` is stored in `ui.quit`, so a button or the F10 handler can
  stop the loop without knowing about the screen object.
- `screen.Loop(root)` runs until the closure is called, redrawing when state changes and
  dispatching key events into the component tree.

The same tree can be rendered without a terminal and without the loop. `renderFrame`
creates a fixed-size `Screen`, draws the root element into it with `Render`, and returns
the text:

~~~cpp
std::string renderFrame(Ui& ui, int width, int height) {
    prepareComponents(ui);
    Component root = buildRoot(ui);
    ui.quit = [] {};
    Screen screen(width, height);
    Render(screen, root->Render());
    return screen.ToString();
}
~~~

This function is the basis of `--frame` and `--frame-section`, and of the TUI checks in
`tests/run_tests.cpp`: tests can assert that a section title, the totals panel or the
sidebar text appears, at a fixed size, with no pseudo-terminal and no timing. It is a
small amount of code that turns an interactive UI into a deterministic function of the
state.

## Why the presentation layer stays separate

`tui_app.cpp` contains no domain rule. Every action calls the same `desk.h` functions as
the line-based menu and then saves through the same `Storage::save` path; borrowing,
renewal limits, reservation pickup windows and validation all stay in the domain modules.
The `App` object owns the single `State`, `Storage` and `Policies` whether it runs
`run()` or `runTui()`.

That separation pays for itself in testing and maintenance:

- The domain tests call the library functions directly and are unaffected by layout
  changes.
- The TUI frame checks test the presentation layer without network, timing or keyboard.
- The CLI fallback keeps the piped end-to-end checks working, and the two front ends
  cannot drift on the snapshot format.
- The TUI's compile dependency on FTXUI is confined to one translation unit and one
  object file, so the domain objects never include the third-party header.

## Where to see it work

- Build and run `make && ./stackdesk`. The header shows the role and desk date; `F1`
  opens the keyboard guide; `F2` switches role; the footer reports the last action in
  green on success and red on failure. Open Catalog, choose Borrow and submit an invalid
  user ID to see the inline red error without the dialog closing.
- Render a frame without a terminal: `make frame`, or
  `./stackdesk --frame 120x40 --frame-section reservations` after seeding a database.
  `--frame-section` accepts `overview`, `catalog`, `users`, `circulation`,
  `reservations` and `reports`.
- Run `make test`. The suite includes the headless TUI checks, one of which is printed as
  `TUI overview frame has the header`.
- Read the code in this order: the two-line implementation define at the top of
  `tui_app.cpp`; `prepareComponents`/`buildRoot` for the component tree;
  `buildCatalog`/`buildForm` for a screen and a dialog; `renderFrame` for headless
  rendering; `runUi` for the loop. `third_party/ftxui/README.md` records the vendored
  version and checksum.

## Practice

1. Why must `FTXUI_IMPLEMENTATION` be defined in exactly one translation unit, and what
   linker error appears when it is defined in two? What error appears when it is defined
   in none?
2. Trace a `Tab` key press while the Catalog panel is focused. Which component handles it,
   why does `F1` still work while a text input is focused, and why does the frame's Escape
   handler return `false` when a dialog is open?
3. `renderFrame` builds the components and renders them, but never calls the event loop.
   Which parts of the component API does that skip, and what kind of bugs — focus order,
   key handling, quitting — can therefore only be found by running the interactive UI?

Admin edits go through one domain function, updateBook, so a changed Book ID moves the map entry, the hold queue and every loan reference before any field is written; deleting a book or reader is guarded by the same active-loan/hold rules. The Catalog and Users action bars are ordinary Container::Horizontal rows, so adding admin buttons only changes the row and the existing focus chain picks them up automatically. Book IDs are validated in the dialog layer as exactly two letters plus three digits.


The delete flows reuse the modal forms: a one-field searchable picker resolves the record, then the confirmation page names it before anything is removed. Loan records are deleted by their log index (seq), and deleting an open one calls offerCopies so the freed copy is immediately offered to the queue. The record-actions popup grew from four to six button slots because the Users actions can now include Add/Edit/Delete.

The queue under a book detail is a Menu too, with a custom row transform that keeps the #, User and Status columns aligned with the static header. The page-level CatchEvent maps Right from the book list into the queue, Down past the last queue row into the action bar, Up back to the queue and Left back to the list, so the right-hand detail is part of the keyboard focus graph rather than a read-only panel.


Date validity is a domain rule, not a display trick: latestActivityDate turns every loan issue/return and ready offer into an activity floor for dvanceDay, while loanIsInvalid checks issued > today, due < issued, returned < issued and returned > today. Invalid rows are red in both the register and the Users history, Return/Renew refuse them, and emoveInvalidLoans deletes them by log index while offering freed copies to the queue.


The same activity floor is surfaced in the UI: efreshLoans records it in the Ui, and Admin rows colour the matching Borrowed date (and the returned date inside a Returned status, using segmented text so the rest keeps its invalid/late colour) magenta and bold.


The date form keeps a separate ormErrorDate token: when dvanceDay rejects a date, the error renderer splits the message into red prefix, magenta bold date and red suffix, matching the purple activity marker in the register.


With the activity-floor guard, every accepted action keeps the loan log valid: the current version no longer creates invalid records from a clean snapshot, so the bulk Remove Invalid UI was removed. Only legacy or hand-edited snapshots can contain invalid dates; they stay red and can be deleted individually, and a randomized mix of date moves and actions asserts the invariant in the test suite.

Reports is a normal Page rather than a set of one-shot export buttons: three tab buttons drive reportTab, the Individual tab reuses the user search/list composition, All users is driven by userSummaries, Inventory by listBooks, and one Download button opens the standard form as a confirmation page (report explanation plus editable path) before calling writeCsv. This keeps preview and download in sync with the current tab.
The Reports reader list uses its Menu on_enter to open the download confirmation for the highlighted reader. In Circulation, a closed loan in User mode has no row actions, so Enter reports that record deletion is an Admin-only operation instead of the generic invalid-record warning.
Overview uses the same focus primitives as the other pages: card Buttons with custom transforms, two Menu panels, and a page-level CatchEvent that moves between the 2x2 cards, the Catalog list, the paged Pickup queue and the action bar. The queue stores a global title index but renders a four-line page, so Up/Down and PageUp/PageDown can flip pages without a scrolling viewport.
The four Overview metric cards stay static; only Catalog at a glance, the paged Pickup queue and the quick actions are focusable. The page-level CatchEvent therefore starts in the Catalog panel, moves Right to the queue, Down to the action bar and Up back, while PageUp/PageDown only affect the queue page.
User dialogs use a companion validator to the book-ID rule: an ID must be one ASCII letter followed by two digits, so new readers match the F01/S01 style and cannot be created with a shorter or longer key.
Below the two policy rows the Overview adds a dim paragraph explaining that tier controls limits, renewal restarts the term, overdue blocks borrowing/renewals and pickup holds last three days. The wording avoids repeating the numeric table so the panel stays a quick orientation guide.
Picker suggestions keep all matching ids but render only a five-row window. A per-field window start plus a local selected index makes Up/Down a ring: Up at the top shifts to the hidden tail (selecting the last item), Down at the bottom shifts the window down or wraps to the first item. Typing rebuilds the result list and resets the window to row one.
The Reports section is gated by mode: the sidebar is rebuilt from the current role, so User mode has five entries and Admin has six. Switching to User while Reports is active resets the section to Overview. The All users download uses the same userSummaries() rows as the preview, keeping the CSV and tab identical.
Report download defaults come from reportFileName(tab, readerId) instead of a shared mutable path. The reader id is sanitized into a single file name, so each tab opens its own default and a path used in one tab cannot leak into another.
Refresh is not just a redraw: reconcileReservations() walks every book, recomputes open loans and ready holds, and calls offerCopies() so any free copy is offered to the waiting queue head. The TUI saves only when that changed something, redraws every page, and reports the count; Reports keeps only its Download action.
The demo seed uses relative dates around the desk date so the same story works whether it is seeded today or with --date: one overdue loan, two due-soon loans, a renewed return, late returns, two waiting readers and one ready pickup that expires tomorrow.
The demo fixture is now a reusable seedDemoData(State&) shared by --seed, make demo and the in-app Reset demo data action. The action builds a fresh State at the current desk date, saves it (leaving the old snapshot as .bak), replaces the live state, clears searches/selections and refreshes; Reports has no reset button.
The line-based menu now shares the same validation helpers and seed fixture as the TUI, and its book/user prompts render a 20-row table before asking for an ID so users do not have to guess IDs. Destructive operations (Delete and Reset) ask for y/N; Reports is Admin-only and All users exports userSummaryCsv, matching the TUI tab.
