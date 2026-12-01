// Full-screen terminal interface for StackDesk, built on the vendored,
// header-only FTXUI library (see third_party/ftxui/README.md).
//
// This is the only translation unit that defines FTXUI_IMPLEMENTATION. Every
// screen is a declarative tree of FTXUI Components whose Renderer lambdas read
// the desk state; actions call the same domain functions in desk.h as the
// line-based menu in app.cpp. No domain rule lives in this file.
#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

// The header is addressed by its repository-relative path, so it is found by
// the Makefile and by a plain `g++ -std=c++17 *.cpp` run from the repository
// root; no -I flag is required.
#define FTXUI_IMPLEMENTATION
#include "third_party/ftxui/ftxui_all.hpp"

#include "app.h"
#include "desk.h"
#include "storage.h"
#include "tui.h"

namespace desk {
namespace {
using namespace ftxui;

constexpr int kMaxFields = 10;
constexpr int kSidebarWidth = 24;
constexpr int kListWidth = 36;
// How many rows a searchable field in a dialog shows at once. The full data set
// can be narrowed by typing, so a compact window is enough.
constexpr int kPickerRows = 5;

// Column widths of the loan register. Together with the two-space separators
// this fits the panel on an 80-column terminal and expands with the window.
constexpr int kLoanBookWidth = 30;
constexpr int kLoanReaderWidth = 19;
constexpr int kLoanStatusWidth = 30;
constexpr int kOverviewQueuePageSize = 4;

// A field that is a live search instead of plain text: the value is the id, and
// the label list under the field is rebuilt from the current search text.
enum class PickerKind { None, Books, Users };

// Which part of the loan register the Circulation screen shows. Active is split
// into an overdue group and an on-loan group; the other two are single lists.
enum class LoanFilter { Active, Recent, Returned };

std::string trimText(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    const std::size_t last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

bool parseYesNo(const std::string& text) {
    const std::string value = lowerAscii(trimText(text));
    if (value == "y" || value == "yes" || value == "1" || value == "true")
        return true;
    if (value == "n" || value == "no" || value == "0" || value == "false")
        return false;
    throw std::runtime_error("enter Y or N");
}

int clampTo(int value, int low, int high) {
    return std::max(low, std::min(high, value));
}

// "1 copy" / "3 copies" for the small dashboard and dialog notes.
std::string counted(long long n, const std::string& one, const std::string& many) {
    return std::to_string(n) + " " + (n == 1 ? one : many);
}

// Terminals that report modifiers send Shift+Up as CSI 1;2A. FTXUI keeps the
// unknown sequence as a Special event, so it can be told apart from a plain Up.
bool isShiftUp(const Event& event) {
    static const Event shiftUp = Event::Special("\x1b[1;2A");
    return event == shiftUp;
}

// Same idea for Shift+Left (CSI 1;2D): jump back to the section menu.
bool isShiftLeft(const Event& event) {
    static const Event shiftLeft = Event::Special("\x1b[1;2D");
    return event == shiftLeft;
}

// Shift+Down (CSI 1;2B) jumps to the first button of the page's action bar.
bool isShiftDown(const Event& event) {
    static const Event shiftDown = Event::Special("\x1b[1;2B");
    return event == shiftDown;
}

// Shorten a cell to fit a fixed column without breaking the table layout.
std::string shortText(const std::string& text, std::size_t limit) {
    if (text.size() <= limit) return text;
    if (limit <= 3) return text.substr(0, limit);
    return text.substr(0, limit - 3) + "...";
}

// All mutable UI state. The five references point at the App the desk was
// started with; the components in the second half are built once by runUi().
struct Ui {
    Ui(State& deskState, Storage& store, Policies& policyRules, Role& currentRole,
       bool& dateIsFixed)
        : state(deskState),
          storage(store),
          rules(policyRules),
          role(currentRole),
          fixedDate(dateIsFixed) {}

    State& state;
    Storage& storage;
    Policies& rules;
    Role& role;
    bool& fixedDate;
    std::string database;

    int section = 0;
    std::vector<std::string> sidebarSections;
    std::vector<int> sidebarSectionIds;
    int sidebarSelected = 0;

    std::string catalogSearch;
    std::vector<std::string> catalogLabels;
    std::vector<std::string> catalogIds;
    std::vector<BookRow> catalogRows;
    int catalogSelected = 0;
    std::vector<HoldRow> catalogQueueRows;
    std::vector<std::string> catalogQueueLabels;
    int catalogQueueSelected = 0;
    std::vector<BookRow> overviewCatalogBooks;
    std::vector<std::string> overviewCatalogLabels;
    int overviewCatalogSelected = 0;
    std::vector<std::string> overviewQueueIds;
    std::vector<std::string> overviewQueueTitles;
    std::vector<int> overviewQueueWaiting;
    std::vector<int> overviewQueueReady;
    std::vector<std::string> overviewQueueLabels;
    int overviewQueuePageStart = 0;
    int overviewQueueSelected = 0;

    std::string userSearch;
    std::vector<std::string> userLabels;
    std::vector<std::string> userIds;
    std::vector<UserRow> userRows;
    int userSelected = 0;
    bool userOpenLoansOpen = true;
    bool userPastLoansOpen = true;
    bool userReservationsOpen = true;
    std::string userOpenHeaderLabel;
    std::string userPastHeaderLabel;
    std::string userReservationHeaderLabel;
    // Selectable rows shown under the three foldable groups of the Users detail.
    std::vector<std::string> userReservationBookIds;
    std::vector<int> userReservationPositions;
    std::vector<LoanRow> userOpenHistoryRows;
    std::vector<LoanRow> userPastHistoryRows;
    std::vector<std::string> userReservationLabels;
    std::vector<std::string> userOpenHistoryLabels;
    std::vector<std::string> userPastHistoryLabels;
    int userReservationSelected = 0;
    int userOpenHistorySelected = 0;
    int userPastHistorySelected = 0;

    LoanFilter loanFilter = LoanFilter::Active;
    Date activityFloor;          // latest recorded activity date
    bool hasActivityFloor = false;
    std::string circulationSearch;
    int recordSearchCursor = 0;  // cursor position inside the record search box
    bool overdueOpen = true;
    bool onLoanOpen = true;
    int loanGroup = 0;  // last focused Active group: 0 overdue, 1 on loan
    std::vector<LoanRow> overdueRows;
    std::vector<LoanRow> onLoanRows;
    std::vector<LoanRow> recentRows;
    std::vector<LoanRow> returnedRows;
    std::vector<std::string> overdueLabels;
    std::vector<std::string> onLoanLabels;
    std::vector<std::string> recentLabels;
    std::vector<std::string> returnedLabels;
    int overdueSelected = 0;
    int onLoanSelected = 0;
    int recentSelected = 0;
    int returnedSelected = 0;
    int returnedFocusedEntry = 0;
    std::string overdueHeaderLabel;
    std::string onLoanHeaderLabel;

    std::vector<std::string> holdLabels;
    std::vector<std::string> holdIds;
    std::vector<BookRow> holdRows;
    std::string holdSearch;
    Component holdSearchInput;
    int holdSelected = 0;
    std::vector<HoldRow> holdQueueRows;
    std::vector<std::string> holdQueueLabels;
    int holdQueueSelected = 0;

    int reportTab = 0;  // 0 Individual user, 1 All users, 2 Inventory
    std::string reportMessage;
    bool reportError = false;
    std::string reportUserSearch;
    std::vector<std::string> reportUserLabels;
    std::vector<std::string> reportUserIds;
    std::vector<UserRow> reportUserRows;
    int reportUserSelected = 0;

    std::string status;
    bool statusError = false;

    bool formOpen = false;
    std::string formTitle;
    std::array<std::string, kMaxFields> formLabels;
    std::array<std::string, kMaxFields> formValues;
    int formFields = 0;
    std::string formHint;
    std::string formError;
    std::string formErrorDate;  // date token to tint purple inside formError
    std::function<void()> formSubmit;
    // Optional dynamic line under the fields (used by Return/Renew to report
    // whether the entered reader has an open loan).
    std::function<std::string()> formNote;
    std::array<PickerKind, kMaxFields> formPickerKind{};
    std::array<std::vector<std::string>, kMaxFields> pickerLabels;
    std::array<std::vector<std::string>, kMaxFields> pickerIds;
    std::array<std::string, kMaxFields> pickerNote;
    std::array<int, kMaxFields> pickerSelected{};
    std::array<int, kMaxFields> pickerStart{};
    // Cursor of each dialog field, so a prefilled value is edited from its end
    // instead of from the first character.
    std::array<int, kMaxFields> formCursor{};

    bool helpOpen = false;

    Component bookSearchInput;
    Component bookMenu;
    Component userSearchInput;
    Component userMenu;
    Component userReservationHeaderButton;
    Component userOpenHeaderButton;
    Component userPastHeaderButton;
    Component userReservationMenu;
    Component userOpenHistoryMenu;
    Component userPastHistoryMenu;
    Component overdueMenu;
    Component onLoanMenu;
    Component recentMenu;
    Component returnedMenu;
    Component overdueHeaderButton;
    Component onLoanHeaderButton;
    Component recordSearchInput;
    Component holdMenu;
    Component catalogQueueMenu;
    Component holdQueueMenu;
    Component overviewCatalogMenu;
    Component overviewPickupMenu;
    Component reportUserSearchInput;
    Component reportUserMenu;
    Component sidebarMenu;

    std::array<Component, kMaxFields> formInputs;
    Component formFocus;
    Component formSubmitButton;
    Component formCancelButton;
    Component formView;
    Component confirmView;
    Component confirmFirst;
    Component helpView;
    Component helpClose;
    Component sidebar;
    Component content;

    // First button of the action bar on each section, used by Shift+Down.
    std::array<Component, 6> pageActionStarts;

    // Final check shown after a borrow/return/renew/reserve/cancel form is
    // submitted, before the action is actually applied.
    bool confirmOpen = false;
    std::string confirmTitle;
    std::vector<std::string> confirmLines;
    std::function<void()> confirmAction;

    // Small per-record action popup opened by Enter on a list row. Up to four
    // actions are stored with their labels; the popup renders the visible ones.
    bool recordActionOpen = false;
    std::string recordActionTitle;
    std::vector<std::string> recordActionDetail;
    std::array<std::string, 6> recordActionLabels;
    std::array<std::function<void()>, 6> recordActionCallbacks;
    int recordActionCount = 0;
    std::array<Component, 6> recordActionButtons;
    Component recordActionView;
    Component recordActionFirst;

    std::function<void()> quit;
};

void setStatus(Ui& ui, const std::string& text, bool error) {
    ui.status = text;
    ui.statusError = error;
}

void closeForm(Ui& ui) {
    ui.formOpen = false;
    ui.formError.clear();
    ui.formErrorDate.clear();
}

// --- final confirmation ---------------------------------------------------
void closeConfirm(Ui& ui) { ui.confirmOpen = false; }

void askConfirm(Ui& ui, std::string title, std::vector<std::string> lines,
                std::function<void()> action) {
    ui.confirmTitle = std::move(title);
    ui.confirmLines = std::move(lines);
    ui.confirmAction = std::move(action);
    ui.confirmOpen = true;
    if (ui.confirmFirst) ui.confirmFirst->TakeFocus();
}

void submitForm(Ui& ui) {
    if (!ui.formOpen) return;
    ui.formError.clear();
    try {
        if (ui.formSubmit) ui.formSubmit();
    } catch (const std::exception& error) {
        ui.formError = error.what();
    } catch (...) {
        ui.formError = "Unexpected error.";
    }
}

// Open a modal dialog with labelled text fields. The submit callback reads
// ui.formValues[0..formFields), performs the action and calls closeForm() when
// it succeeds; throwing instead leaves the dialog open with a red message.
// A field whose entry in `pickers` is not PickerKind::None becomes a live
// search: typing narrows the records listed under the field, Up/Down chooses and
// Enter copies the chosen id into the field and moves on.
void openForm(Ui& ui, std::string title, std::vector<std::string> labels,
              std::vector<std::string> values, std::string hint,
              std::function<void()> submit,
              std::vector<PickerKind> pickers = {}) {
    ui.formTitle = std::move(title);
    ui.formFields = std::min<int>(static_cast<int>(labels.size()), kMaxFields);
    const int fields = static_cast<int>(labels.size());
    for (int i = 0; i < kMaxFields; ++i) {
        ui.formLabels[i] = i < fields ? labels[static_cast<std::size_t>(i)] : "";
        ui.formValues[i] = i < static_cast<int>(values.size()) ? values[static_cast<std::size_t>(i)] : "";
        ui.formPickerKind[i] = i < static_cast<int>(pickers.size())
                                   ? pickers[static_cast<std::size_t>(i)]
                                   : PickerKind::None;
        ui.pickerSelected[i] = 0;
        ui.pickerStart[i] = 0;
        ui.pickerLabels[i].clear();
        ui.pickerIds[i].clear();
        ui.pickerNote[i].clear();
        ui.formCursor[i] = static_cast<int>(ui.formValues[i].size());
    }
    ui.formHint = std::move(hint);
    ui.formError.clear();
    ui.formErrorDate.clear();
    ui.formSubmit = std::move(submit);
    ui.formNote = nullptr;
    ui.formOpen = true;
    if (ui.formInputs[0]) ui.formInputs[0]->TakeFocus();
}

// After a book/user dialog opens, put the cursor where input is still needed:
// the first empty field, or Submit when both defaults are already filled.
// The normal arrow/Tab navigation still lets the reader change a default.
void focusFormReadyField(Ui& ui) {
    for (int i = 0; i < ui.formFields; ++i) {
        const std::size_t at = static_cast<std::size_t>(i);
        if (trimText(ui.formValues[at]).empty()) {
            ui.formCursor[at] = 0;
            ui.formInputs[at]->TakeFocus();
            return;
        }
    }
    if (ui.formSubmitButton) ui.formSubmitButton->TakeFocus();
}

// --- data refresh ---------------------------------------------------------
// Build the selectable queue shown in the detail pane for the chosen book.
void refreshQueueChoice(Ui& ui, const std::string& bookId,
                        std::vector<HoldRow>& rows,
                        std::vector<std::string>& labels, int& selected) {
    rows.clear();
    labels.clear();
    if (!bookId.empty()) rows = queueOf(ui.state, bookId);
    for (const HoldRow& hold : rows)
        labels.push_back(std::to_string(hold.position) + "  " + hold.user);
    selected = clampTo(selected, 0, static_cast<int>(rows.size()) - 1);
}

void refreshCatalog(Ui& ui) {
    ui.catalogRows = listBooks(ui.state, ui.catalogSearch);
    ui.catalogLabels.clear();
    ui.catalogIds.clear();
    for (const BookRow& row : ui.catalogRows) {
        ui.catalogLabels.push_back(row.id + "  " + shortText(row.title, 22));
        ui.catalogIds.push_back(row.id);
    }
    if (ui.catalogIds.empty()) {
        ui.catalogLabels.push_back("(no matching books)");
        ui.catalogIds.emplace_back();
    }
    ui.catalogSelected = clampTo(ui.catalogSelected, 0,
                                 static_cast<int>(ui.catalogIds.size()) - 1);
    std::string bookId;
    if (!ui.catalogRows.empty()) {
        const int index = clampTo(ui.catalogSelected, 0,
                                  static_cast<int>(ui.catalogRows.size()) - 1);
        bookId = ui.catalogRows[static_cast<std::size_t>(index)].id;
    }
    refreshQueueChoice(ui, bookId, ui.catalogQueueRows,
                       ui.catalogQueueLabels, ui.catalogQueueSelected);
}

void refreshUsers(Ui& ui) {
    ui.userRows = listUsers(ui.state, ui.userSearch);
    ui.userLabels.clear();
    ui.userIds.clear();
    for (const UserRow& row : ui.userRows) {
        ui.userLabels.push_back(row.id + "  " + shortText(row.name, 20));
        ui.userIds.push_back(row.id);
    }
    if (ui.userIds.empty()) {
        ui.userLabels.push_back("(no matching users)");
        ui.userIds.emplace_back();
    }
    ui.userSelected = clampTo(ui.userSelected, 0,
                              static_cast<int>(ui.userIds.size()) - 1);
}

// --- loan register --------------------------------------------------------
// The circulation screen shows titles, reader names and dates rather than the
// ids kept in the snapshot, like the Web UI version of the desk.
std::string bookTitleOf(const Ui& ui, const std::string& id) {
    const auto found = ui.state.books.find(id);
    return found == ui.state.books.end() ? id : found->second.title;
}

std::string readerNameOf(const Ui& ui, const std::string& id) {
    const auto found = ui.state.users.find(id);
    return found == ui.state.users.end() ? id : found->second.name;
}

// A loan is invalid when one of its stored dates is impossible on the desk
// date, e.g. it was borrowed or renewed after the date the desk moved back to.
bool loanRecordInvalid(const Ui& ui, const LoanRow& row) {
    return loanIsInvalid(row, ui.state.day);
}

// One-line status, close to the wording of the Web UI: "5d overdue",
// "due today", "due in 9d", "returned 2026-11-20" or "late ret 2026-11-20".
std::string loanStatusText(const Ui& ui, const LoanRow& row) {
    if (loanRecordInvalid(ui, row)) {
        if (row.closed)
            return "returned " + row.returned.str() + " (invalid)";
        return "Invalid (due to set date)";
    }
    if (row.closed) {
        if (row.due < row.returned) return "late ret " + row.returned.str();
        return "returned " + row.returned.str();
    }
    if (row.daysLate > 0) return std::to_string(row.daysLate) + "d overdue";
    const int daysLeft = row.due - ui.state.day;
    if (daysLeft == 0) return "due today";
    return "due in " + std::to_string(daysLeft) + "d";
}

// Semantic colour rules shared by the register, the Users history and the
// confirmation screens: red for late/overdue, amber for due today or within
// two days, dim for loans already returned on time.
bool loanIsLate(const LoanRow& row) {
    if (row.closed) return row.due < row.returned;
    return row.daysLate > 0;
}

bool loanIsDueSoon(const Ui& ui, const LoanRow& row) {
    if (row.closed) return false;
    const int daysLeft = row.due - ui.state.day;
    return daysLeft >= 0 && daysLeft <= 2;
}

Element styledLoanStatus(const Ui& ui, const LoanRow& row, int width) {
    std::string label = loanStatusText(ui, row);
    if (row.closed && !label.empty() && label[0] >= 'a' && label[0] <= 'z')
        label[0] = static_cast<char>(label[0] - 'a' + 'A');
    const auto applyBase = [&ui, &row](Element element) {
        if (loanRecordInvalid(ui, row) || loanIsLate(row)) {
            element |= color(Color::Red);
            element |= bold;
        } else if (loanIsDueSoon(ui, row)) {
            element |= color(Color::Yellow);
        } else if (row.closed) {
            element |= dim;
        }
        return element;
    };
    // In Admin mode the returned date that blocks moving the desk date is
    // purple, while the rest of the status keeps its normal colour.
    if (ui.role == Role::Admin && ui.hasActivityFloor && row.closed &&
        row.returned == ui.activityFloor) {
        const std::string date = row.returned.str();
        const std::size_t dateAt = label.find(date);
        if (dateAt != std::string::npos) {
            Elements parts;
            const std::string prefix = label.substr(0, dateAt);
            const std::string suffix = label.substr(dateAt + date.size());
            if (!prefix.empty()) parts.push_back(applyBase(text(prefix)));
            parts.push_back(text(date) | color(Color::Magenta) | bold);
            if (!suffix.empty()) parts.push_back(applyBase(text(suffix)));
            const std::size_t used = label.size();
            if (used < static_cast<std::size_t>(width))
                parts.push_back(
                    text(std::string(static_cast<std::size_t>(width) - used, ' ')));
            return hbox(std::move(parts));
        }
    }
    Element status = text(tui::padRight(
        shortText(label, static_cast<std::size_t>(width)), width));
    return applyBase(std::move(status));
}


// Line shown under the Return/Renew fields: after the reader is entered, list
// the books this reader currently has on loan so the next step is obvious.
std::string readerLoanNote(const Ui& ui, const std::string& userId) {
    const std::string id = trimText(userId);
    if (id.empty()) return "Enter the reader first; their open loans are listed here.";
    const auto found = ui.state.users.find(id);
    if (found == ui.state.users.end()) return "No reader with id \"" + id + "\".";
    std::vector<LoanRow> rows = allLoans(ui.state);
    std::string list;
    int count = 0;
    for (const LoanRow& row : rows) {
        if (row.closed || row.user != id) continue;
        ++count;
        if (count <= 3) {
            if (count > 1) list += ", ";
            list += bookTitleOf(ui, row.book) + " (due " + row.due.str();
            if (row.daysLate > 0) list += ", " + std::to_string(row.daysLate) + "d overdue";
            list += ")";
        }
    }
    if (count == 0) return readerNameOf(ui, id) + " has no open loans.";
    if (count > 3) list += ", ...";
    return readerNameOf(ui, id) + " has " +
           counted(count, "open loan", "open loans") + ": " + list;
}

// Shared detail lines for the final check of every loan/hold action.
std::vector<std::string> bookReaderLines(const Ui& ui, const std::string& bookId,
                                         const std::string& userId) {
    std::vector<std::string> lines;
    lines.push_back("Book      " + bookTitleOf(ui, bookId) + " (" + bookId + ")");
    const auto book = ui.state.books.find(bookId);
    if (book != ui.state.books.end())
        lines.push_back("Author    " + book->second.author);
    lines.push_back("User      " + readerNameOf(ui, userId) + " (" + userId + ")");
    const auto user = ui.state.users.find(userId);
    if (user != ui.state.users.end())
        lines.push_back("Tier      " + tierName(user->second.tier));
    return lines;
}

const Loan* openLoanOf(const Ui& ui, const std::string& bookId,
                       const std::string& userId) {
    for (const Loan& loan : ui.state.loans)
        if (!loan.closed && loan.book == bookId && loan.user == userId)
            return &loan;
    return nullptr;
}

int holdPositionOf(const Ui& ui, const std::string& bookId,
                   const std::string& userId) {
    const auto book = ui.state.books.find(bookId);
    if (book == ui.state.books.end()) return 0;
    for (std::size_t i = 0; i < book->second.holds.size(); ++i)
        if (book->second.holds[i].user == userId)
            return static_cast<int>(i) + 1;
    return 0;
}

std::string loanCell(const std::string& text, int width) {
    return tui::padRight(shortText(text, static_cast<std::size_t>(width)), width);
}

// One register row. The same widths are used by the header so the table lines
// up; the menu adds the two-character selection prefix to every row.
// Pad a title/name and append the record id in parentheses, keeping the id
// visible even when the name itself has to be shortened.
std::string loanNameCell(const std::string& name, const std::string& id, int width) {
    const std::string suffix = " (" + id + ")";
    const int room = std::max(1, width - static_cast<int>(suffix.size()));
    return loanCell(shortText(name, static_cast<std::size_t>(room)) + suffix, width);
}

std::string loanRowLine(const Ui& ui, const LoanRow& row) {
    return loanNameCell(bookTitleOf(ui, row.book), row.book, kLoanBookWidth) + "  " +
           loanNameCell(readerNameOf(ui, row.user), row.user, kLoanReaderWidth) + "  " +
           row.issued.str() + "  " + row.due.str() + "  " +
           loanCell(loanStatusText(ui, row), kLoanStatusWidth);
}

std::string loanHeaderLine() {
    return loanCell("Book", kLoanBookWidth) + "  " +
           loanCell("Reader", kLoanReaderWidth) + "  " +
           loanCell("Borrowed", 10) + "  " + loanCell("Due", 10) + "  " +
           loanCell("Status", kLoanStatusWidth);
}

// One coloured register row, used as the Menu entry transform so only the
// status token is tinted (the rest of the row keeps the normal style).
// The date that currently blocks moving the desk date earlier is purple in
// Admin mode, so it stands out in the register.
Element activityDateText(const Ui& ui, const Date& date) {
    Element element = text(date.str());
    if (ui.role == Role::Admin && ui.hasActivityFloor &&
        date == ui.activityFloor) {
        element |= color(Color::Magenta);
        element |= bold;
    }
    return element;
}

Element loanMenuRow(const Ui& ui, const std::vector<LoanRow>& rows,
                    const EntryState& state) {
    if (state.index < 0 || static_cast<std::size_t>(state.index) >= rows.size())
        return text(state.label);
    const LoanRow& row = rows[static_cast<std::size_t>(state.index)];
    Element line = hbox({
        text(state.active ? "> " : "  "),
        text(loanNameCell(bookTitleOf(ui, row.book), row.book, kLoanBookWidth)),
        text("  "),
        text(loanNameCell(readerNameOf(ui, row.user), row.user, kLoanReaderWidth)),
        text("  "),
        activityDateText(ui, row.issued),
        text("  "),
        text(row.due.str()),
        text("  "),
        styledLoanStatus(ui, row, kLoanStatusWidth),
    });
    if (state.focused) line |= inverted;
    return line;
}


// The register search matches the book id/title and the reader id/name.
bool loanMatchesSearch(const Ui& ui, const LoanRow& row, const std::string& term) {
    if (term.empty()) return true;
    const std::string hay = lowerAscii(row.book) + " " +
                            lowerAscii(bookTitleOf(ui, row.book)) + " " +
                            lowerAscii(row.user) + " " +
                            lowerAscii(readerNameOf(ui, row.user));
    return hay.find(lowerAscii(term)) != std::string::npos;
}

void refreshLoans(Ui& ui) {
    const std::vector<LoanRow> rows = allLoans(ui.state);
    ui.hasActivityFloor = latestActivityDate(ui.state, ui.activityFloor);
    const std::string term = trimText(ui.circulationSearch);
    ui.overdueRows.clear();
    ui.onLoanRows.clear();
    ui.recentRows.clear();
    ui.returnedRows.clear();
    for (const LoanRow& row : rows) {
        if (!loanMatchesSearch(ui, row, term)) continue;
        if (row.closed) {
            ui.returnedRows.push_back(row);
        } else {
            ui.recentRows.push_back(row);
            if (row.daysLate > 0) ui.overdueRows.push_back(row);
            else ui.onLoanRows.push_back(row);
        }
    }
    // Active: most overdue first (oldest due date), then on-loan due soonest.
    std::sort(ui.overdueRows.begin(), ui.overdueRows.end(),
              [](const LoanRow& a, const LoanRow& b) {
        if (!(a.due == b.due)) return a.due < b.due;
        return a.seq < b.seq;
    });
    std::sort(ui.onLoanRows.begin(), ui.onLoanRows.end(),
              [](const LoanRow& a, const LoanRow& b) {
        if (!(a.due == b.due)) return a.due < b.due;
        return a.seq < b.seq;
    });
    // Recent: newest checkout first. Same-day checkouts are ordered by the loan
    // log, so the one borrowed later comes first.
    std::sort(ui.recentRows.begin(), ui.recentRows.end(),
              [](const LoanRow& a, const LoanRow& b) {
        if (!(a.issued == b.issued)) return b.issued < a.issued;
        return b.seq < a.seq;
    });
    // Returned: newest return first; same-day returns by later return first.
    std::sort(ui.returnedRows.begin(), ui.returnedRows.end(),
              [](const LoanRow& a, const LoanRow& b) {
        if (!(a.returned == b.returned)) return b.returned < a.returned;
        return b.seq < a.seq;
    });
    const auto fill = [&ui](const std::vector<LoanRow>& rows2,
                            std::vector<std::string>& labels) {
        labels.clear();
        for (const LoanRow& row : rows2) labels.push_back(loanRowLine(ui, row));
        if (labels.empty()) labels.push_back("(none)");
    };
    fill(ui.overdueRows, ui.overdueLabels);
    fill(ui.onLoanRows, ui.onLoanLabels);
    fill(ui.recentRows, ui.recentLabels);
    fill(ui.returnedRows, ui.returnedLabels);
    ui.overdueSelected = clampTo(ui.overdueSelected, 0,
                                 static_cast<int>(ui.overdueRows.size()) - 1);
    ui.onLoanSelected = clampTo(ui.onLoanSelected, 0,
                                static_cast<int>(ui.onLoanRows.size()) - 1);
    ui.recentSelected = clampTo(ui.recentSelected, 0,
                                static_cast<int>(ui.recentRows.size()) - 1);
    ui.returnedSelected = clampTo(ui.returnedSelected, 0,
                                  static_cast<int>(ui.returnedRows.size()) - 1);
    ui.overdueHeaderLabel =
        (ui.overdueOpen ? "[-] " : "[+] ") + std::string("Overdue · ") +
        std::to_string(ui.overdueRows.size());
    ui.onLoanHeaderLabel =
        (ui.onLoanOpen ? "[-] " : "[+] ") + std::string("On loan · ") +
        std::to_string(ui.onLoanRows.size());
}

void refreshHolds(Ui& ui) {
    ui.holdRows = listBooks(ui.state, ui.holdSearch);
    ui.holdLabels.clear();
    ui.holdIds.clear();
    for (const BookRow& row : ui.holdRows) {
        ui.holdLabels.push_back(row.id + "  " + shortText(row.title, 22));
        ui.holdIds.push_back(row.id);
    }
    if (ui.holdIds.empty()) {
        ui.holdLabels.push_back(trimText(ui.holdSearch).empty()
                                    ? "(no books in the catalog)"
                                    : "(no matching books)");
        ui.holdIds.emplace_back();
    }
    ui.holdSelected = clampTo(ui.holdSelected, 0,
                              static_cast<int>(ui.holdIds.size()) - 1);
    std::string bookId;
    if (!ui.holdRows.empty()) {
        const int index = clampTo(ui.holdSelected, 0,
                                  static_cast<int>(ui.holdRows.size()) - 1);
        bookId = ui.holdRows[static_cast<std::size_t>(index)].id;
    }
    refreshQueueChoice(ui, bookId, ui.holdQueueRows,
                       ui.holdQueueLabels, ui.holdQueueSelected);
}

void refreshReportUsers(Ui& ui) {
    ui.reportUserRows = listUsers(ui.state, ui.reportUserSearch);
    ui.reportUserLabels.clear();
    ui.reportUserIds.clear();
    for (const UserRow& row : ui.reportUserRows) {
        ui.reportUserLabels.push_back(row.id + "  " + shortText(row.name, 20));
        ui.reportUserIds.push_back(row.id);
    }
    if (ui.reportUserIds.empty()) {
        ui.reportUserLabels.push_back("(no matching users)");
        ui.reportUserIds.emplace_back();
    }
    ui.reportUserSelected = clampTo(ui.reportUserSelected, 0,
                                    static_cast<int>(ui.reportUserIds.size()) - 1);
}

void refreshOverview(Ui& ui) {
    ui.overviewCatalogBooks.clear();
    ui.overviewCatalogLabels.clear();
    for (const auto& item : ui.state.books) {
        if (ui.overviewCatalogBooks.size() >= 5) break;
        const BookRow row = bookRow(ui.state, item.second);
        ui.overviewCatalogBooks.push_back(row);
        ui.overviewCatalogLabels.push_back(row.title + " (" + row.id + ")");
    }
    if (ui.overviewCatalogLabels.empty())
        ui.overviewCatalogLabels.push_back("(no books yet)");
    ui.overviewCatalogSelected =
        clampTo(ui.overviewCatalogSelected, 0,
                static_cast<int>(ui.overviewCatalogBooks.size()) - 1);
    ui.overviewQueueIds.clear();
    ui.overviewQueueTitles.clear();
    ui.overviewQueueWaiting.clear();
    ui.overviewQueueReady.clear();
    for (const auto& item : ui.state.books) {
        if (item.second.holds.empty()) continue;
        ui.overviewQueueIds.push_back(item.second.id);
        ui.overviewQueueTitles.push_back(item.second.title);
        const int ready = readyCount(item.second);
        ui.overviewQueueReady.push_back(ready);
        ui.overviewQueueWaiting.push_back(
            static_cast<int>(item.second.holds.size()) - ready);
    }
    const int total = static_cast<int>(ui.overviewQueueIds.size());
    const int maxStart = total == 0 ? 0
        : ((total - 1) / kOverviewQueuePageSize) * kOverviewQueuePageSize;
    ui.overviewQueuePageStart =
        clampTo(ui.overviewQueuePageStart, 0, maxStart);
    ui.overviewQueueLabels.clear();
    if (total == 0) {
        ui.overviewQueueLabels.push_back("(no waiting queues)");
        ui.overviewQueueSelected = 0;
    } else {
        const int end = std::min(total, ui.overviewQueuePageStart +
                                            kOverviewQueuePageSize);
        for (int i = ui.overviewQueuePageStart; i < end; ++i) {
            const int ready = ui.overviewQueueReady[static_cast<std::size_t>(i)];
            const int waiting =
                ui.overviewQueueWaiting[static_cast<std::size_t>(i)];
            std::string status;
            if (ready > 0 && waiting > 0)
                status = std::to_string(ready) + " ready · " +
                         std::to_string(waiting) + " waiting";
            else if (ready > 0)
                status = std::to_string(ready) + " ready";
            else
                status = std::to_string(waiting) + " waiting";
            ui.overviewQueueLabels.push_back(
                shortText(ui.overviewQueueTitles[static_cast<std::size_t>(i)], 26) +
                " (" + ui.overviewQueueIds[static_cast<std::size_t>(i)] + ")  " +
                status);
        }
        ui.overviewQueueSelected =
            clampTo(ui.overviewQueueSelected, 0,
                    static_cast<int>(ui.overviewQueueLabels.size()) - 1);
    }
}

void refreshAll(Ui& ui) {
    refreshCatalog(ui);
    refreshUsers(ui);
    refreshLoans(ui);
    refreshHolds(ui);
    refreshReportUsers(ui);
    refreshOverview(ui);
}

// --- searchable dialog fields --------------------------------------------
// Rebuild the suggestion list for one field from its current text. The dialog
// renderer calls this every frame, so the list follows what is typed.
void refreshPicker(Ui& ui, int field) {
    const std::size_t index = static_cast<std::size_t>(field);
    std::vector<std::string>& labels = ui.pickerLabels[index];
    std::vector<std::string>& ids = ui.pickerIds[index];
    const std::string term = trimText(ui.formValues[index]);
    std::vector<std::string> allLabels;
    std::vector<std::string> allIds;
    const PickerKind kind = ui.formPickerKind[index];
    if (kind == PickerKind::Books) {
        for (const BookRow& row : listBooks(ui.state, term)) {
            allLabels.push_back(row.id + "  " + shortText(row.title, 26));
            allIds.push_back(row.id);
        }
    } else if (kind == PickerKind::Users) {
        for (const UserRow& row : listUsers(ui.state, term)) {
            allLabels.push_back(row.id + "  " + shortText(row.name, 20) + "  (" +
                                tierName(row.tier) + ")");
            allIds.push_back(row.id);
        }
    } else {
        return;
    }
    if (allIds.empty()) {
        allLabels.push_back("(no matching record)");
        allIds.emplace_back();
    }
    // A changed search result starts a fresh window; ordinary redraws keep the
    // circular scroll position.
    if (allIds != ids) {
        ui.pickerStart[index] = 0;
        ui.pickerSelected[index] = 0;
    }
    ids = allIds;
    const int total = static_cast<int>(ids.size());
    const int visible = std::min(kPickerRows, total);
    const int maxStart = total > visible ? total - visible : 0;
    const int start = clampTo(ui.pickerStart[index], 0, maxStart);
    ui.pickerStart[index] = start;
    ui.pickerSelected[index] = clampTo(ui.pickerSelected[index], 0, visible - 1);
    labels.clear();
    for (int k = 0; k < visible; ++k)
        labels.push_back(allLabels[static_cast<std::size_t>(start + k)]);
    ui.pickerNote[index].clear();
    if (total > visible)
        ui.pickerNote[index] = "showing " + std::to_string(start + 1) + "-" +
                               std::to_string(start + visible) + " of " +
                               std::to_string(total) + " (↑/↓ cycles)";
}

void bumpPicker(Ui& ui, int field, int delta) {
    const std::size_t index = static_cast<std::size_t>(field);
    const int total = static_cast<int>(ui.pickerIds[index].size());
    if (total <= 1) return;
    const int visible = std::min(kPickerRows, total);
    int start = clampTo(ui.pickerStart[index], 0,
                        total > visible ? total - visible : 0);
    int selected = clampTo(ui.pickerSelected[index], 0, visible - 1);
    if (delta < 0) {
        if (selected > 0) {
            --selected;
        } else if (total <= visible) {
            selected = visible - 1;
        } else if (start == 0) {
            start = total - visible;
            selected = visible - 1;
        } else {
            --start;
            selected = 0;
        }
    } else {
        if (selected + 1 < visible) {
            ++selected;
        } else if (total <= visible) {
            selected = 0;
        } else if (start + visible < total) {
            ++start;
            selected = visible - 1;
        } else {
            start = 0;
            selected = 0;
        }
    }
    ui.pickerStart[index] = start;
    ui.pickerSelected[index] = selected;
}

void advanceFormField(Ui& ui, int field) {
    if (field + 1 < ui.formFields) {
        ui.formInputs[static_cast<std::size_t>(field) + 1]->TakeFocus();
    } else {
        submitForm(ui);
    }
}

// Copy the highlighted suggestion into the field, then move to the next field
// (or submit on the last one), like Enter on an ordinary form field.
void choosePicker(Ui& ui, int field) {
    const std::size_t index = static_cast<std::size_t>(field);
    std::vector<std::string>& ids = ui.pickerIds[index];
    if (!ids.empty()) {
        const int visible = std::min(kPickerRows, static_cast<int>(ids.size()));
        const int selected = clampTo(ui.pickerSelected[index], 0, visible - 1);
        const int global = clampTo(ui.pickerStart[index], 0,
                                   static_cast<int>(ids.size()) - visible) +
                           selected;
        if (global >= 0 && global < static_cast<int>(ids.size())) {
            const std::string& id = ids[static_cast<std::size_t>(global)];
            if (!id.empty()) {
                ui.formValues[index] = id;
                ui.formCursor[index] = static_cast<int>(id.size());
            }
        }
        ui.pickerSelected[index] = 0;
        ui.pickerStart[index] = 0;
    }
    advanceFormField(ui, field);
}

// --- current selections ---------------------------------------------------
std::string catalogBookId(const Ui& ui) {
    if (ui.catalogRows.empty()) return "";
    const std::size_t index = static_cast<std::size_t>(
        clampTo(ui.catalogSelected, 0, static_cast<int>(ui.catalogRows.size()) - 1));
    return ui.catalogRows[index].id;
}

std::string holdBookId(const Ui& ui) {
    if (ui.holdRows.empty()) return "";
    const std::size_t index = static_cast<std::size_t>(
        clampTo(ui.holdSelected, 0, static_cast<int>(ui.holdRows.size()) - 1));
    return ui.holdRows[index].id;
}

std::string selectedUserId(const Ui& ui) {
    if (ui.userRows.empty()) return "";
    const std::size_t index = static_cast<std::size_t>(
        clampTo(ui.userSelected, 0, static_cast<int>(ui.userRows.size()) - 1));
    return ui.userRows[index].id;
}

const LoanRow* selectedLoan(const Ui& ui) {
    const auto pick = [](const std::vector<LoanRow>& rows, int selected)
        -> const LoanRow* {
        if (rows.empty()) return nullptr;
        const std::size_t index = static_cast<std::size_t>(
            clampTo(selected, 0, static_cast<int>(rows.size()) - 1));
        return &rows[index];
    };
    if (ui.loanFilter == LoanFilter::Active) {
        if (ui.loanGroup == 0) {
            if (const LoanRow* row = pick(ui.overdueRows, ui.overdueSelected)) return row;
            return pick(ui.onLoanRows, ui.onLoanSelected);
        }
        if (const LoanRow* row = pick(ui.onLoanRows, ui.onLoanSelected)) return row;
        return pick(ui.overdueRows, ui.overdueSelected);
    }
    if (ui.loanFilter == LoanFilter::Recent)
        return pick(ui.recentRows, ui.recentSelected);
    return pick(ui.returnedRows, ui.returnedSelected);
}

const BookRow* selectedCatalogBook(const Ui& ui) {
    if (ui.catalogRows.empty()) return nullptr;
    const std::size_t index = static_cast<std::size_t>(
        clampTo(ui.catalogSelected, 0, static_cast<int>(ui.catalogRows.size()) - 1));
    return &ui.catalogRows[index];
}

const BookRow* selectedHoldBook(const Ui& ui) {
    if (ui.holdRows.empty()) return nullptr;
    const std::size_t index = static_cast<std::size_t>(
        clampTo(ui.holdSelected, 0, static_cast<int>(ui.holdRows.size()) - 1));
    return &ui.holdRows[index];
}

const UserRow* selectedUser(const Ui& ui) {
    if (ui.userRows.empty()) return nullptr;
    const std::size_t index = static_cast<std::size_t>(
        clampTo(ui.userSelected, 0, static_cast<int>(ui.userRows.size()) - 1));
    return &ui.userRows[index];
}

// Rebuild the three selectable lists under Loan history for the selected user.
void refreshUserDetail(Ui& ui) {
    ui.userReservationBookIds.clear();
    ui.userReservationPositions.clear();
    ui.userOpenHistoryRows.clear();
    ui.userPastHistoryRows.clear();
    ui.userReservationLabels.clear();
    ui.userOpenHistoryLabels.clear();
    ui.userPastHistoryLabels.clear();
    const UserRow* user = selectedUser(ui);
    if (!user) {
        ui.userReservationHeaderLabel = "[+] Current reservation · 0";
        ui.userOpenHeaderLabel = "[+] Currently borrowed · 0";
        ui.userPastHeaderLabel = "[+] Past loans · 0";
        return;
    }
    for (const LoanRow& loan : userHistory(ui.state, user->id)) {
        if (loan.closed)
            ui.userPastHistoryRows.push_back(loan);
        else
            ui.userOpenHistoryRows.push_back(loan);
    }
    for (const auto& item : ui.state.books) {
        const Book& book = item.second;
        for (std::size_t i = 0; i < book.holds.size(); ++i) {
            if (book.holds[i].user != user->id) continue;
            ui.userReservationBookIds.push_back(book.id);
            ui.userReservationPositions.push_back(static_cast<int>(i + 1));
            ui.userReservationLabels.push_back(
                book.id + "  queue position " + std::to_string(i + 1));
        }
    }
    for (const LoanRow& loan : ui.userOpenHistoryRows)
        ui.userOpenHistoryLabels.push_back(loanRowLine(ui, loan));
    for (const LoanRow& loan : ui.userPastHistoryRows)
        ui.userPastHistoryLabels.push_back(loanRowLine(ui, loan));
    ui.userReservationSelected = clampTo(
        ui.userReservationSelected, 0,
        static_cast<int>(ui.userReservationLabels.size()) - 1);
    ui.userOpenHistorySelected = clampTo(
        ui.userOpenHistorySelected, 0,
        static_cast<int>(ui.userOpenHistoryLabels.size()) - 1);
    ui.userPastHistorySelected = clampTo(
        ui.userPastHistorySelected, 0,
        static_cast<int>(ui.userPastHistoryLabels.size()) - 1);
    ui.userReservationHeaderLabel =
        (ui.userReservationsOpen ? "[-] " : "[+] ") +
        std::string("Current reservation · ") +
        std::to_string(ui.userReservationBookIds.size());
    ui.userOpenHeaderLabel =
        (ui.userOpenLoansOpen ? "[-] " : "[+] ") +
        std::string("Currently borrowed · ") +
        std::to_string(ui.userOpenHistoryRows.size());
    ui.userPastHeaderLabel =
        (ui.userPastLoansOpen ? "[-] " : "[+] ") +
        std::string("Past loans · ") +
        std::to_string(ui.userPastHistoryRows.size());
}

// Persist after every successful change, exactly like the line-based menu.
void afterChange(Ui& ui, const std::string& message) {
    ui.storage.save(ui.state);
    setStatus(ui, message, false);
    refreshAll(ui);
    closeForm(ui);
}

// Re-offers any free copies, then rebuilds every page. Unlike a plain redraw,
// this repairs queues whose ready flags are stale (for example after an
// imported snapshot or an older record edit).
void refreshPage(Ui& ui) {
    try {
        const int offered = reconcileReservations(ui.state);
        if (offered > 0) ui.storage.save(ui.state);
        refreshAll(ui);
        if (offered > 0)
            setStatus(ui, "Refreshed · offered " +
                              counted(offered, "reservation", "reservations"),
                      false);
        else
            setStatus(ui, "Refreshed · no changes", false);
    } catch (const std::exception& error) {
        setStatus(ui, error.what(), true);
    }
}

// The sidebar omits Reports for User mode and maps the remaining rows back to
// the fixed section numbers used by the content tab.
void refreshSidebar(Ui& ui) {
    static const char* names[] = {"Overview", "Catalog", "Users", "Circulation",
                                  "Reservations", "Reports"};
    ui.sidebarSections.clear();
    ui.sidebarSectionIds.clear();
    for (int id = 0; id < 6; ++id) {
        if (id == 5 && ui.role == Role::User) continue;
        ui.sidebarSections.emplace_back(names[id]);
        ui.sidebarSectionIds.push_back(id);
    }
    if (ui.role == Role::User && ui.section == 5) ui.section = 0;
    ui.sidebarSelected = 0;
    for (std::size_t i = 0; i < ui.sidebarSectionIds.size(); ++i)
        if (ui.sidebarSectionIds[i] == ui.section) {
            ui.sidebarSelected = static_cast<int>(i);
            break;
        }
}

void toggleRole(Ui& ui) {
    const bool leavingReports = ui.role == Role::Admin && ui.section == 5;
    ui.role = ui.role == Role::Admin ? Role::User : Role::Admin;
    refreshSidebar(ui);
    if (leavingReports && ui.content) ui.content->TakeFocus();
    setStatus(ui, std::string("Mode: ") + roleName(ui.role), false);
}

// --- actions and modal dialogs -------------------------------------------
void openBorrowForm(Ui& ui, const std::string& book,
                    const std::string& user = "") {
    Ui* u = &ui;
    openForm(ui, "Borrow a title",
             {"Book (id or title)", "User (id or name)"}, {book, user},
             "Type part of an ID or name: Up/Down selects a match, Enter takes it and moves on.",
             [u] {
                 const std::string bookId = trimText(u->formValues[0]);
                 const std::string userId = trimText(u->formValues[1]);
                 std::vector<std::string> lines = bookReaderLines(*u, bookId, userId);
                 const auto reader = u->state.users.find(userId);
                 const auto title = u->state.books.find(bookId);
                 if (reader != u->state.users.end() &&
                     title != u->state.books.end()) {
                     const LoanTerms terms =
                         termsAtCheckout(u->rules, reader->second.tier,
                                         title->second);
                     lines.push_back("Borrowed  " + u->state.day.str());
                     lines.push_back("Due       " +
                                     u->state.day.plus(terms.periodDays).str() +
                                     "  (" +
                                     counted(terms.periodDays, "day", "days") +
                                     ")");
                 } else {
                     lines.push_back("Confirm will report any unknown book or reader.");
                 }
                 askConfirm(*u, "Confirm borrow", std::move(lines), [u, bookId, userId] {
                     try {
                         borrowBook(u->state, u->rules, bookId, userId);
                         afterChange(*u, "Borrowed " + bookId + " to " + userId);
                         closeConfirm(*u);
                     } catch (const std::exception& error) {
                         u->formError = error.what();
                         closeConfirm(*u);
                     }
                 });
             },
             {PickerKind::Books, PickerKind::Users});
    focusFormReadyField(ui);
}
void openReturnForm(Ui& ui, const std::string& book, const std::string& user) {
    Ui* u = &ui;
    openForm(ui, "Return a book",
             {"Book (id or title)", "User (id or name)"}, {book, user},
             "The book is filled when opened from a title; the reader's open loans appear under the fields. Type part of an ID or name: Up/Down selects, Enter takes it.",
             [u] {
                 const std::string bookId = trimText(u->formValues[0]);
                 const std::string userId = trimText(u->formValues[1]);
                 std::vector<std::string> lines = bookReaderLines(*u, bookId, userId);
                 if (const Loan* loan = openLoanOf(*u, bookId, userId)) {
                     lines.push_back("Borrowed  " + loan->issued.str());
                     lines.push_back("Due       " + loan->due.str());
                     lines.push_back(loan->due < u->state.day
                                         ? "Status    overdue"
                                         : "Status    on time");
                 }
                 lines.push_back("Returned  " + u->state.day.str());
                 askConfirm(*u, "Confirm return", std::move(lines), [u, bookId, userId] {
                     try {
                         returnBook(u->state, bookId, userId);
                         afterChange(*u, "Returned " + bookId);
                         closeConfirm(*u);
                     } catch (const std::exception& error) {
                         u->formError = error.what();
                         closeConfirm(*u);
                     }
                 });
             },
             {PickerKind::Books, PickerKind::Users});
    ui.formNote = [u] { return readerLoanNote(*u, u->formValues[1]); };
    focusFormReadyField(ui);
}

void openRenewForm(Ui& ui, const std::string& book, const std::string& user) {
    Ui* u = &ui;
    openForm(ui, "Renew a loan",
             {"Book (id or title)", "User (id or name)"}, {book, user},
             "The book is filled when opened from a title; the reader's open loans appear under the fields. A renewal restarts one loan term.",
             [u] {
                 const std::string bookId = trimText(u->formValues[0]);
                 const std::string userId = trimText(u->formValues[1]);
                 std::vector<std::string> lines = bookReaderLines(*u, bookId, userId);
                 if (const Loan* loan = openLoanOf(*u, bookId, userId)) {
                     const auto reader = u->state.users.find(userId);
                     lines.push_back("Current   due " + loan->due.str());
                     if (reader != u->state.users.end()) {
                         lines.push_back("New due   " +
                                         u->state.day.plus(loan->terms.periodDays).str() +
                                         "  (" +
                                         counted(loan->terms.periodDays, "day", "days") +
                                         ")");
                         lines.push_back("Renewal   " +
                                         std::to_string(loan->renewals + 1) + " of " +
                                         std::to_string(loan->terms.renewalLimit));
                     }
                 }
                 askConfirm(*u, "Confirm renewal", std::move(lines), [u, bookId, userId] {
                     try {
                         renewLoan(u->state, u->rules, bookId, userId);
                         afterChange(*u, "Renewed " + bookId);
                         closeConfirm(*u);
                     } catch (const std::exception& error) {
                         u->formError = error.what();
                         closeConfirm(*u);
                     }
                 });
             },
             {PickerKind::Books, PickerKind::Users});
    ui.formNote = [u] { return readerLoanNote(*u, u->formValues[1]); };
    focusFormReadyField(ui);
}

void openReserveForm(Ui& ui, const std::string& book) {
    Ui* u = &ui;
    openForm(ui, "Join the waiting queue",
             {"Book (id or title)", "User (id or name)"}, {book, ""},
             "A reservation is only accepted while every copy of the title is on loan. Type part of an ID or name: Up/Down selects, Enter takes it.",
             [u] {
                 const std::string bookId = trimText(u->formValues[0]);
                 const std::string userId = trimText(u->formValues[1]);
                 std::vector<std::string> lines = bookReaderLines(*u, bookId, userId);
                 const auto bookEntry = u->state.books.find(bookId);
                 if (bookEntry != u->state.books.end()) {
                     int onLoan = 0;
                     for (const Loan& loan : u->state.loans)
                         if (!loan.closed && loan.book == bookId) ++onLoan;
                     lines.push_back("Copies    " + std::to_string(onLoan) + " of " +
                                     std::to_string(bookEntry->second.copies) +
                                     " on loan");
                     lines.push_back("Queue     position " +
                                     std::to_string(bookEntry->second.holds.size() + 1));
                 }
                 askConfirm(*u, "Confirm reservation", std::move(lines), [u, bookId, userId] {
                     try {
                         reserve(u->state, bookId, userId);
                         afterChange(*u, "Reserved " + bookId + " for " + userId);
                         closeConfirm(*u);
                     } catch (const std::exception& error) {
                         u->formError = error.what();
                         closeConfirm(*u);
                     }
                 });
             },
             {PickerKind::Books, PickerKind::Users});
    focusFormReadyField(ui);
}

void openCancelHoldForm(Ui& ui, const std::string& book,
                        const std::string& user = "") {
    Ui* u = &ui;
    openForm(ui, "Cancel a reservation",
             {"Book (id or title)", "User (id or name)"}, {book, user},
             "The reader leaves the queue for that title. Type part of an ID or name: Up/Down selects, Enter takes it.",
             [u] {
                 const std::string bookId = trimText(u->formValues[0]);
                 const std::string userId = trimText(u->formValues[1]);
                 std::vector<std::string> lines = bookReaderLines(*u, bookId, userId);
                 const int position = holdPositionOf(*u, bookId, userId);
                 if (position > 0)
                     lines.push_back("Queue     position " + std::to_string(position));
                 lines.push_back("This removes the reservation.");
                 askConfirm(*u, "Confirm cancellation", std::move(lines), [u, bookId, userId] {
                     try {
                         cancelHold(u->state, bookId, userId);
                         afterChange(*u, "Cancelled the reservation for " + userId);
                         closeConfirm(*u);
                     } catch (const std::exception& error) {
                         u->formError = error.what();
                         closeConfirm(*u);
                     }
                 });
             },
             {PickerKind::Books, PickerKind::Users});
    focusFormReadyField(ui);
}

// --- per-record action popup ---------------------------------------------
// Enter on a list row opens this small dialog with the actions that make sense
// for that record; each page supplies its own title, details and callbacks.
void closeRecordAction(Ui& ui) { ui.recordActionOpen = false; }

void openRecordAction(Ui& ui, std::string title, std::vector<std::string> detail,
                      std::vector<std::pair<std::string, std::function<void()>>> actions) {
    ui.recordActionTitle = std::move(title);
    ui.recordActionDetail = std::move(detail);
    const int count = std::min(static_cast<int>(actions.size()), 6);
    ui.recordActionCount = count;
    for (int i = 0; i < count; ++i) {
        ui.recordActionLabels[static_cast<std::size_t>(i)] = actions[static_cast<std::size_t>(i)].first;
        ui.recordActionCallbacks[static_cast<std::size_t>(i)] = actions[static_cast<std::size_t>(i)].second;
    }
    for (int i = count; i < 6; ++i) {
        ui.recordActionLabels[static_cast<std::size_t>(i)].clear();
        ui.recordActionCallbacks[static_cast<std::size_t>(i)] = nullptr;
    }
    ui.recordActionOpen = true;
    if (ui.recordActionFirst) ui.recordActionFirst->TakeFocus();
}

// Deleting a loan record is irreversible, so this is always the second page
// after the button/record-actions choice.
void openDeleteLoanConfirm(Ui& ui, int seq) {
    Ui* u = &ui;
    if (seq < 0 || static_cast<std::size_t>(seq) >= ui.state.loans.size()) return;
    const Loan& loan = ui.state.loans[static_cast<std::size_t>(seq)];
    const std::string status =
        loan.closed ? "Returned " + loan.returned.str()
                    : (loan.due < ui.state.day ? "Overdue" : "On loan");
    std::vector<std::string> lines{
        "Book      " + bookTitleOf(ui, loan.book) + " (" + loan.book + ")",
        "Reader    " + readerNameOf(ui, loan.user) + " (" + loan.user + ")",
        "Borrowed  " + loan.issued.str() + "   due " + loan.due.str(),
        "Status    " + status,
        "This permanently removes the loan record.",
    };
    askConfirm(*u, "Confirm deletion", std::move(lines), [u, seq] {
        try {
            deleteLoan(u->state, static_cast<std::size_t>(seq));
            afterChange(*u, "Deleted loan record");
            closeConfirm(*u);
        } catch (const std::exception& error) {
            closeConfirm(*u);
            setStatus(*u, error.what(), true);
        }
    });
}

void openLoanAction(Ui& ui, const LoanRow* loan) {
    if (loan == nullptr) return;
    Ui* u = &ui;
    const std::string book = loan->book;
    const std::string user = loan->user;
    const int seq = loan->seq;
    std::vector<std::pair<std::string, std::function<void()>>> actions;
    const bool invalid = loanRecordInvalid(ui, *loan);
    if (!loan->closed && !invalid) {
        actions.push_back({"Return", [u, book, user] { openReturnForm(*u, book, user); }});
        actions.push_back({"Renew", [u, book, user] { openRenewForm(*u, book, user); }});
    }
    if (ui.role == Role::Admin)
        actions.push_back({"Delete record", [u, seq] { openDeleteLoanConfirm(*u, seq); }});
    if (actions.empty()) {
        if (loan->closed)
            setStatus(ui, "Record deletion only available in Admin mode.", true);
        else
            setStatus(ui, "This loan record is invalid; remove it from Circulation.", true);
        return;
    }
    openRecordAction(ui, bookTitleOf(ui, book),
                     {readerNameOf(ui, user) + " (" + tierName(loan->tier) + ")",
                      "borrowed " + loan->issued.str() + "   due " + loan->due.str() +
                          "   " + loanStatusText(ui, *loan)},
                     std::move(actions));
}

// Defined with the other drawing helpers further down; the popup needs it here.
ButtonOption boxButton();

Component buildRecordAction(Ui& ui) {
    Ui* u = &ui;
    for (int i = 0; i < 6; ++i) {
        const std::size_t slot = static_cast<std::size_t>(i);
        u->recordActionButtons[slot] =
            Button(&u->recordActionLabels[slot], [u, slot] {
                std::function<void()> action = u->recordActionCallbacks[slot];
                closeRecordAction(*u);
                if (action) action();
            }, boxButton());
        if (i == 0) u->recordActionFirst = u->recordActionButtons[slot];
    }
    auto cancel = Button("Cancel", [u] { closeRecordAction(*u); }, boxButton());
    Components children;
    for (int i = 0; i < 6; ++i) {
        const std::size_t slot = static_cast<std::size_t>(i);
        children.push_back(Maybe(u->recordActionButtons[slot],
                                 [u, i] { return i < u->recordActionCount; }));
    }
    children.push_back(cancel);
    auto focus = Container::Horizontal(std::move(children));
    // Move only between visible actions and Cancel, so unused slots are never
    // selected even though their components exist.
    const auto moveFocus = [u, cancel](int direction) {
        const int total = u->recordActionCount + 1;
        int current = u->recordActionCount;
        for (int i = 0; i < u->recordActionCount; ++i) {
            if (u->recordActionButtons[static_cast<std::size_t>(i)]->Focused()) current = i;
        }
        if (!cancel->Focused() && current == u->recordActionCount) current = 0;
        const int next = (current + direction + total) % total;
        if (next == u->recordActionCount) {
            cancel->TakeFocus();
        } else {
            u->recordActionButtons[static_cast<std::size_t>(next)]->TakeFocus();
        }
    };
    auto view = Renderer(focus, [u, cancel] {
        Elements body;
        body.push_back(text("Record actions") | bold | color(Color::Cyan));
        body.push_back(separator());
        body.push_back(text(u->recordActionTitle) | bold);
        for (const std::string& line : u->recordActionDetail)
            body.push_back(paragraph(" " + line) | dim);
        body.push_back(separator());
        Elements buttons;
        for (int i = 0; i < u->recordActionCount; ++i) {
            if (!buttons.empty()) buttons.push_back(text("  "));
            buttons.push_back(u->recordActionButtons[static_cast<std::size_t>(i)]->Render());
        }
        if (!buttons.empty()) buttons.push_back(text("  "));
        buttons.push_back(cancel->Render());
        body.push_back(hbox(std::move(buttons)));
        body.push_back(text(" Enter chooses; Esc closes") | dim);
        return vbox(std::move(body)) | border |
               size(WIDTH, GREATER_THAN, 48) | size(WIDTH, LESS_THAN, 108);
    });
    view |= CatchEvent([u, moveFocus](Event event) {
        if (event == Event::ArrowRight || event == Event::ArrowDown ||
            event == Event::Tab) {
            moveFocus(1);
            return true;
        }
        if (event == Event::ArrowLeft || event == Event::ArrowUp ||
            event == Event::TabReverse) {
            moveFocus(-1);
            return true;
        }
        if (event == Event::Escape) {
            closeRecordAction(*u);
            return true;
        }
        return false;
    });
    return view;
}

// Final check shown above the form; Confirm applies the action, Cancel/Esc
// returns to the form so its values can still be changed.
Component buildConfirm(Ui& ui) {
    Ui* u = &ui;
    auto restoreFormFocus = [u] {
        closeConfirm(*u);
        if (u->formFields > 0 && u->formInputs[u->formFields - 1])
            u->formInputs[u->formFields - 1]->TakeFocus();
    };
    auto confirm = Button("Confirm", [u] {
        std::function<void()> action = u->confirmAction;
        if (!action) {
            closeConfirm(*u);
            return;
        }
        try {
            action();
        } catch (const std::exception& error) {
            u->formError = error.what();
            closeConfirm(*u);
        } catch (...) {
            u->formError = "Unexpected error.";
            closeConfirm(*u);
        }
    }, boxButton());
    auto cancel = Button("Cancel", [u, restoreFormFocus] { restoreFormFocus(); },
                         boxButton());
    ui.confirmFirst = confirm;
    auto focus = Container::Horizontal({confirm, cancel});
    auto view = Renderer(focus, [u, confirm, cancel] {
        Elements body;
        body.push_back(text(" " + u->confirmTitle) | bold | color(Color::Cyan));
        body.push_back(separator());
        Elements details;
        for (const std::string& line : u->confirmLines)
            details.push_back(text(" " + line));
        body.push_back(vbox(std::move(details)));
        body.push_back(separator());
        body.push_back(hbox({confirm->Render(), text("  "), cancel->Render()}));
        body.push_back(text(" Enter confirms; Esc returns to the form") | dim);
        return vbox(std::move(body)) | border |
               size(WIDTH, GREATER_THAN, 52) | size(WIDTH, LESS_THAN, 96);
    });
    view |= CatchEvent([u, restoreFormFocus](Event event) {
        if (event == Event::Escape) {
            restoreFormFocus();
            return true;
        }
        return false;
    });
    return view;
}

void openAddBookForm(Ui& ui) {
    Ui* u = &ui;
    openForm(ui, "Add a book",
             {"Book ID", "Title", "Author", "Brief", "Copies",
              "Short loan (Y/N)", "Renewable (Y/N)", "Long limit (0=none)"},
             {"", "", "", "", "1", "N", "Y", "0"},
             "ID = 2 letters + 3 digits. Long limit is 0 or >=14 days; short loan is always 7 days.",
             [u] {
                 const std::string id = trimText(u->formValues[0]);
                 try {
                     requireBookIdFormat(id);
                     addBook(u->state, id, trimText(u->formValues[1]),
                             trimText(u->formValues[2]), trimText(u->formValues[3]),
                             number(trimText(u->formValues[4]), 1, 9999),
                             number(trimText(u->formValues[7]), 0, 9999),
                             parseYesNo(u->formValues[5]),
                             parseYesNo(u->formValues[6]));
                     afterChange(*u, "Added " + id);
                 } catch (const std::exception& error) {
                     u->formError = error.what();
                 }
             });
}

void openEditBookForm(Ui& ui, const std::string& book) {
    Ui* u = &ui;
    std::string title;
    std::string author;
    std::string brief;
    std::string topics;
    std::string copies = "1";
    std::string shortLoan = "N";
    std::string renewable = "Y";
    std::string longLimit = "0";
    const auto found = ui.state.books.find(book);
    if (found != ui.state.books.end()) {
        title = found->second.title;
        author = found->second.author;
        brief = found->second.brief;
        topics = topicList(found->second.topics);
        copies = std::to_string(found->second.copies);
        shortLoan = found->second.rules.shortLoan ? "Y" : "N";
        renewable = found->second.rules.renewable ? "Y" : "N";
        longLimit = std::to_string(found->second.rules.longLimit);
    }
    openForm(ui, "Edit a book",
             {"Book ID", "Title", "Author", "Brief", "Topics", "Copies",
              "Short loan (Y/N)", "Renewable (Y/N)", "Long limit (0=none)"},
             {book, title, author, brief, topics, copies, shortLoan, renewable,
              longLimit},
             "Changing the ID moves loan references. Long limit is 0 or >=14 days.",
             [u, book] {
                 const std::string newId = trimText(u->formValues[0]);
                 try {
                     requireBookIdFormat(newId);
                     updateBook(u->state, book, newId,
                                trimText(u->formValues[1]),
                                trimText(u->formValues[2]),
                                trimText(u->formValues[3]),
                                number(trimText(u->formValues[5]), 1, 9999),
                                u->formValues[4],
                                number(trimText(u->formValues[8]), 0, 9999),
                                parseYesNo(u->formValues[6]),
                                parseYesNo(u->formValues[7]));
                     afterChange(*u, "Updated " + newId);
                 } catch (const std::exception& error) {
                     u->formError = error.what();
                 }
             });
}

void openDeleteBookConfirm(Ui& ui, const std::string& book) {
    Ui* u = &ui;
    const auto found = ui.state.books.find(book);
    if (found == ui.state.books.end()) return;
    const Book& target = found->second;
    std::vector<std::string> lines{
        "Book      " + target.title + " (" + target.id + ")",
        "Author    " + target.author,
        "Copies    " + std::to_string(target.copies),
        "This removes the title from the catalog.",
    };
    askConfirm(*u, "Confirm deletion", std::move(lines), [u, book] {
        try {
            deleteBook(u->state, book);
            afterChange(*u, "Deleted book " + book);
            closeConfirm(*u);
        } catch (const std::exception& error) {
            closeConfirm(*u);
            setStatus(*u, error.what(), true);
        }
    });
}

void openAddUserForm(Ui& ui) {
    Ui* u = &ui;
    openForm(ui, "Register a user", {"User ID", "Name", "Contact", "Tier"},
             {"", "", "", "STUDENT"},
             "User ID = 1 letter + 2 digits (e.g. S01). Tier is STUDENT or FACULTY.",
             [u] {
                 const std::string id = trimText(u->formValues[0]);
                 try {
                     requireUserIdFormat(id);
                     addUser(u->state, id, trimText(u->formValues[1]),
                             trimText(u->formValues[2]),
                             parseTier(trimText(u->formValues[3])));
                     afterChange(*u, "Registered " + id);
                 } catch (const std::exception& error) {
                     u->formError = error.what();
                 }
             });
}

void openEditUserForm(Ui& ui, const std::string& user) {
    Ui* u = &ui;
    std::string name;
    std::string contact;
    std::string tier = "STUDENT";
    const auto found = ui.state.users.find(user);
    if (found != ui.state.users.end()) {
        name = found->second.name;
        contact = found->second.contact;
        tier = tierName(found->second.tier);
    }
    openForm(ui, "Edit a user", {"User ID", "Name", "Contact", "Tier"},
             {user, name, contact, tier},
             "User ID = 1 letter + 2 digits (e.g. S01). Existing loans keep their tier.",
             [u] {
                 const std::string id = trimText(u->formValues[0]);
                 try {
                     requireUserIdFormat(id);
                     editUser(u->state, id, trimText(u->formValues[1]),
                              trimText(u->formValues[2]),
                              parseTier(trimText(u->formValues[3])));
                     afterChange(*u, "Updated " + id);
                 } catch (const std::exception& error) {
                     u->formError = error.what();
                 }
             });
}

void openDeleteUserConfirm(Ui& ui, const std::string& user) {
    Ui* u = &ui;
    const auto found = ui.state.users.find(user);
    if (found == ui.state.users.end()) return;
    const User& target = found->second;
    std::vector<std::string> lines{
        "User      " + target.name + " (" + target.id + ")",
        "Tier      " + tierName(target.tier),
        "Contact   " + target.contact,
        "This removes the reader from the system.",
    };
    askConfirm(*u, "Confirm deletion", std::move(lines), [u, user] {
        try {
            deleteUser(u->state, user);
            afterChange(*u, "Deleted user " + user);
            closeConfirm(*u);
        } catch (const std::exception& error) {
            closeConfirm(*u);
            setStatus(*u, error.what(), true);
        }
    });
}

// Resolve the single search box of a delete dialog to exactly one record.
std::string resolveBookChoice(const Ui& ui, const std::string& text) {
    const std::string term = trimText(text);
    if (ui.state.books.count(term)) return term;
    const std::vector<BookRow> rows = listBooks(ui.state, term);
    if (rows.size() == 1) return rows.front().id;
    if (rows.empty()) throw std::runtime_error("no book matches that id or title");
    throw std::runtime_error("several books match; type more or pick from the list");
}

std::string resolveUserChoice(const Ui& ui, const std::string& text) {
    const std::string term = trimText(text);
    if (ui.state.users.count(term)) return term;
    const std::vector<UserRow> rows = listUsers(ui.state, term);
    if (rows.size() == 1) return rows.front().id;
    if (rows.empty()) throw std::runtime_error("no user matches that id or name");
    throw std::runtime_error("several users match; type more or pick from the list");
}

void openDeleteBookForm(Ui& ui) {
    Ui* u = &ui;
    openForm(ui, "Delete a book", {"Book (id or title)"}, {""},
             "Search for the title to delete. The next page asks for confirmation.",
             [u] {
                 try {
                     openDeleteBookConfirm(*u, resolveBookChoice(*u, u->formValues[0]));
                 } catch (const std::exception& error) {
                     u->formError = error.what();
                 }
             },
             {PickerKind::Books});
}

void openDeleteUserForm(Ui& ui) {
    Ui* u = &ui;
    openForm(ui, "Delete a user", {"User (id or name)"}, {""},
             "Search for the reader to delete. The next page asks for confirmation.",
             [u] {
                 try {
                     openDeleteUserConfirm(*u, resolveUserChoice(*u, u->formValues[0]));
                 } catch (const std::exception& error) {
                     u->formError = error.what();
                 }
             },
             {PickerKind::Users});
}

void openDateForm(Ui& ui) {
    Ui* u = &ui;
    std::string note = "Moving the date forward expires pickup offers.";
    Date floor;
    if (latestActivityDate(ui.state, floor))
        note += " Earliest allowed: " + floor.str() + " (latest recorded activity).";
    else
        note += " No recorded activity yet, so any date is allowed.";
    openForm(ui, "Set the desk date", {"New desk date (YYYY-MM-DD)"}, {ui.state.day.str()},
             note,
             [u] {
                 u->formErrorDate.clear();
                 try {
                     const Date target = Date::parse(trimText(u->formValues[0]));
                     const int expired = advanceDay(u->state, target);
                     std::string message = "Desk date " + u->state.day.str();
                     if (expired > 0)
                         message += " (" + std::to_string(expired) + " pickup offer(s) expired)";
                     afterChange(*u, message);
                 } catch (const std::exception& error) {
                     u->formError = error.what();
                     Date floorNow;
                     if (latestActivityDate(u->state, floorNow) &&
                         std::string(error.what()).find(floorNow.str()) !=
                             std::string::npos)
                         u->formErrorDate = floorNow.str();
                 }
             });
}

// Reset the desk date to the machine's real date. The desk itself only tracks
// dates (a loan is due on a day, not at a time), so "real time" means today.
void resetDeskDate(Ui& ui) {
    const Date realToday = Date::today();
    try {
        if (realToday == ui.state.day) {
            ui.fixedDate = false;
            setStatus(ui, "Desk date already matches real time (" +
                              realToday.str() + ")", false);
            refreshAll(ui);
            return;
        }
        const int expired = advanceDay(ui.state, realToday);
        ui.storage.save(ui.state);
        ui.fixedDate = false;
        std::string message = "Desk date reset to real time (" + realToday.str() + ")";
        if (expired > 0)
            message += " (" + std::to_string(expired) + " pickup offer(s) expired)";
        setStatus(ui, message, false);
        refreshAll(ui);
    } catch (const std::exception& error) {
        setStatus(ui, error.what(), true);
    }
}

// Jump from a Users past loan to the matching row in the Circulation register.
void showReturnedRecord(Ui& ui, const LoanRow& loan) {
    ui.section = 3;
    ui.loanFilter = LoanFilter::Returned;
    ui.circulationSearch.clear();
    ui.returnedSelected = 0;
    refreshLoans(ui);
    for (std::size_t i = 0; i < ui.returnedRows.size(); ++i) {
        if (ui.returnedRows[i].seq == loan.seq) {
            ui.returnedSelected = static_cast<int>(i);
            ui.returnedFocusedEntry = static_cast<int>(i);
            break;
        }
    }
    if (ui.content) ui.content->TakeFocus();
    if (ui.returnedMenu) ui.returnedMenu->TakeFocus();
    setStatus(ui, "Showing returned loan for " + bookTitleOf(ui, loan.book), false);
}

// Dashboard jumps: keep the selected record/focus in the destination page.
void openCatalogAt(Ui& ui, const std::string& bookId) {
    ui.section = 1;
    ui.catalogSearch.clear();
    refreshCatalog(ui);
    for (std::size_t i = 0; i < ui.catalogRows.size(); ++i) {
        if (ui.catalogRows[i].id == bookId) {
            ui.catalogSelected = static_cast<int>(i);
            break;
        }
    }
    if (ui.content) ui.content->TakeFocus();
    if (ui.bookMenu) ui.bookMenu->TakeFocus();
    setStatus(ui, "Showing " + bookTitleOf(ui, bookId) + " in Catalog", false);
}

void openReservationsAt(Ui& ui, const std::string& bookId) {
    ui.section = 4;
    ui.holdSearch.clear();
    refreshHolds(ui);
    for (std::size_t i = 0; i < ui.holdRows.size(); ++i) {
        if (ui.holdRows[i].id == bookId) {
            ui.holdSelected = static_cast<int>(i);
            break;
        }
    }
    if (ui.content) ui.content->TakeFocus();
    if (ui.holdMenu) ui.holdMenu->TakeFocus();
    setStatus(ui, "Showing " + bookTitleOf(ui, bookId) + " in Reservations", false);
}

void openCatalogPage(Ui& ui) {
    ui.section = 1;
    ui.catalogSearch.clear();
    refreshCatalog(ui);
    if (ui.content) ui.content->TakeFocus();
    if (ui.bookMenu) ui.bookMenu->TakeFocus();
}

void openCirculationPage(Ui& ui) {
    ui.section = 3;
    ui.loanFilter = LoanFilter::Active;
    ui.circulationSearch.clear();
    refreshLoans(ui);
    if (ui.content) ui.content->TakeFocus();
}

// Enter on a Catalog row: the same actions as the Catalog buttons, for that book.
void openBookActions(Ui& ui, const std::string& bookId) {
    Ui* u = &ui;
    const std::string id = trimText(bookId);
    if (id.empty()) return;
    const auto it = ui.state.books.find(id);
    if (it == ui.state.books.end()) return;
    const Book& book = it->second;
    int onLoan = 0;
    for (const Loan& loan : ui.state.loans)
        if (!loan.closed && loan.book == id) ++onLoan;
    std::vector<std::pair<std::string, std::function<void()>>> actions{
        {"Borrow", [u, id] { openBorrowForm(*u, id); }},
        {"Reserve", [u, id] { openReserveForm(*u, id); }}};
    if (ui.role == Role::Admin) {
        actions.push_back({"Edit book", [u, id] { openEditBookForm(*u, id); }});
        actions.push_back({"Delete book", [u, id] { openDeleteBookConfirm(*u, id); }});
    }
    openRecordAction(ui, book.title,
                     {"Author    " + book.author,
                      "Copies    " + std::to_string(book.copies) + "   on loan " +
                          std::to_string(onLoan) + "   waiting " +
                          std::to_string(static_cast<int>(book.holds.size()))},
                     std::move(actions));
}

// Enter on a Users row: borrow/return/renew for that reader (plus editing).
void openUserActions(Ui& ui, const std::string& userId) {
    Ui* u = &ui;
    const std::string id = trimText(userId);
    if (id.empty()) return;
    const auto it = ui.state.users.find(id);
    if (it == ui.state.users.end()) return;
    const User& user = it->second;
    int open = 0;
    int overdue = 0;
    for (const Loan& loan : ui.state.loans) {
        if (loan.closed || loan.user != id) continue;
        ++open;
        if (loan.due < ui.state.day) ++overdue;
    }
    std::vector<std::pair<std::string, std::function<void()>>> actions{
        {"Borrow book", [u, id] { openBorrowForm(*u, "", id); }},
        {"Return book", [u, id] { openReturnForm(*u, "", id); }},
        {"Renew book", [u, id] { openRenewForm(*u, "", id); }}};
    if (ui.role == Role::Admin) {
        actions.push_back({"Edit user", [u, id] { openEditUserForm(*u, id); }});
        actions.push_back({"Delete user", [u, id] { openDeleteUserConfirm(*u, id); }});
    }
    openRecordAction(ui, user.name,
                     {"ID        " + user.id,
                      "Tier      " + tierName(user.tier),
                      "Open      " + counted(open, "loan", "loans") + ", " +
                          std::to_string(overdue) + " overdue"},
                     std::move(actions));
}

// Enter on a Reservations row: join or cancel a reservation for that title.
void openHoldActions(Ui& ui, const std::string& bookId) {
    Ui* u = &ui;
    const std::string id = trimText(bookId);
    if (id.empty()) return;
    const auto it = ui.state.books.find(id);
    if (it == ui.state.books.end()) return;
    const Book& book = it->second;
    int onLoan = 0;
    for (const Loan& loan : ui.state.loans)
        if (!loan.closed && loan.book == id) ++onLoan;
    openRecordAction(ui, book.title,
                     {"Author    " + book.author,
                      "Copies    " + std::to_string(book.copies) + "   on loan " +
                          std::to_string(onLoan) + "   waiting " +
                          std::to_string(static_cast<int>(book.holds.size()))},
                     {{"Join the queue", [u, id] { openReserveForm(*u, id); }},
                      {"Cancel a reservation", [u, id] { openCancelHoldForm(*u, id); }}});
}

void setReportStatus(Ui& ui, const std::string& text, bool error) {
    ui.reportMessage = text;
    ui.reportError = error;
}

const UserRow* selectedReportUser(const Ui& ui) {
    if (ui.reportUserRows.empty()) return nullptr;
    const std::size_t index = static_cast<std::size_t>(
        clampTo(ui.reportUserSelected, 0,
                static_cast<int>(ui.reportUserRows.size()) - 1));
    return &ui.reportUserRows[index];
}

std::string reportCsvForTab(const Ui& ui) {
    if (ui.reportTab == 0) {
        const UserRow* user = selectedReportUser(ui);
        if (user == nullptr)
            throw std::runtime_error("select a reader in the Individual user tab first");
        return userCsv(ui.state, user->id);
    }
    if (ui.reportTab == 1) return userSummaryCsv(ui.state);
    return inventoryCsv(ui.state);
}

std::string reportDefaultPath(const Ui& ui) {
    if (ui.reportTab == 0) {
        const UserRow* user = selectedReportUser(ui);
        return reportFileName(0, user == nullptr ? "" : user->id);
    }
    return reportFileName(ui.reportTab, "");
}

// The download confirmation page: it explains what the CSV contains, lets the
// admin change the destination path, and only then writes the file.
void openReportDownload(Ui& ui) {
    Ui* u = &ui;
    const UserRow* user = selectedReportUser(ui);
    if (ui.reportTab == 0 && user == nullptr) {
        setStatus(ui, "Select a reader in the list before downloading.", true);
        return;
    }
    std::string explanation;
    if (ui.reportTab == 0)
        explanation = "Download the loan history of " + user->name + " (" +
                      user->id + ") as CSV. The file is written with this name; " +
                      "an existing file is refused.";
    else if (ui.reportTab == 1)
        explanation = "Download every loan record in the library as CSV. The file is " +
                      std::string("written with this name; an existing file is refused.");
    else
        explanation =
            "Download every catalog title with its copies, loans and waiting queue "
            "as CSV. The file is written with this name; an existing file is refused.";
    openForm(ui, "Confirm download", {"File name"}, {reportDefaultPath(ui)},
             explanation,
             [u] {
                 const std::string path = trimText(u->formValues[0]);
                 try {
                     const std::string contents = reportCsvForTab(*u);
                     writeCsv(path, contents);
                     setReportStatus(*u, "Wrote " + path, false);
                     setStatus(*u, "Wrote " + path, false);
                     closeForm(*u);
                 } catch (const std::exception& error) {
                     u->formError = error.what();
                 }
             });
}

// --- drawing helpers ------------------------------------------------------
// Menus consume Tab/Shift-Tab to move their own selection. Wrap a list or a
// row of buttons so those keys move the focus between the section's controls
// instead, which is what a form-style interface expects.
Component focusSwitch(Component child, std::function<void()> on_tab,
                      std::function<void()> on_tab_reverse) {
    return CatchEvent(child, [on_tab, on_tab_reverse](Event event) {
        if (event == Event::Tab) {
            on_tab();
            return true;
        }
        if (event == Event::TabReverse) {
            on_tab_reverse();
            return true;
        }
        return false;
    });
}

Element cellText(const std::string& value, int width, bool right) {
    Element cell = text(shortText(value, static_cast<std::size_t>(width)));
    cell = std::move(cell) | size(WIDTH, EQUAL, width);
    if (right) cell = std::move(cell) | align_right;
    return cell;
}

struct Column {
    const char* header;
    int width;
    bool right;
};

// Action buttons use a light one-character border with a little padding so
// they read as buttons rather than plain text.
ButtonOption boxButton() {
    ButtonOption option;
    option.transform = [](const EntryState& state) {
        Element element = text(" " + state.label + " ") | borderLight;
        if (state.active) element |= bold;
        if (state.focused) element |= inverted;
        return element;
    };
    return option;
}

Element tableRow(const std::vector<Column>& columns,
                 const std::vector<std::string>& values) {
    Elements cells;
    for (std::size_t i = 0; i < columns.size(); ++i)
        cells.push_back(cellText(i < values.size() ? values[i] : "",
                                 columns[i].width, columns[i].right));
    return hbox(std::move(cells));
}

// A compact fixed-width table with a header, a rule and an overflow note.
Element headerBar(const Ui& ui) {
    return hbox({
        text(" StackDesk ") | bold | color(Color::Cyan),
        text(" "),
        text(roleName(ui.role)) | bold |
            color(ui.role == Role::Admin ? Color::Yellow : Color::Green),
        text("   " + ui.state.day.str() + "   ") | dim,
        filler(),
        text("F1 help   F2 role   F10 quit") | dim,
    });
}

Element footerBar(const Ui& ui) {
    Elements line;
    if (ui.status.empty())
        line.push_back(text(" Ready: every change is saved to the snapshot.") | dim);
    else
        line.push_back(text(" " + ui.status) |
                       color(ui.statusError ? Color::Red : Color::Green));
    line.push_back(filler());
    std::string right = ui.database;
    if (ui.fixedDate) right = "fixed date  " + right;
    line.push_back(text(right + " ") | dim);
    return hbox(std::move(line));
}

Element queueTable(const Ui& ui, const std::string& bookId,
                   const Component& menu = nullptr) {
    const std::vector<HoldRow> queue = queueOf(ui.state, bookId);
    if (queue.empty()) return text("Nobody is waiting for this title.") | dim;
    // Status colours: green for a ready pickup, amber for a reader still
    // waiting. Only the status token is tinted, the rest stays plain.
    const auto cell = [](const std::string& value, int width, bool right) {
        return right
                   ? text(tui::padLeft(shortText(value, static_cast<std::size_t>(width)), width))
                   : text(tui::padRight(shortText(value, static_cast<std::size_t>(width)), width));
    };
    Elements lines;
    lines.push_back(hbox({text("  "), cell("#", 3, true), text(" "),
                          cell("User", 22, false),
                          cell("Status", 24, false)}) | bold);
    lines.push_back(separator());
    if (menu) {
        lines.push_back(menu->Render());
        return vbox(std::move(lines));
    }
    const std::size_t shown = std::min<std::size_t>(queue.size(), 6);
    for (std::size_t i = 0; i < shown; ++i) {
        const HoldRow& hold = queue[i];
        const std::string status =
            hold.ready ? "ready until " + hold.offered.plus(2).str()
                       : std::string("waiting");
        Element statusElement = text(tui::padRight(shortText(status, 24), 24));
        statusElement |= color(hold.ready ? Color::Green : Color::Yellow);
        lines.push_back(hbox({
            text("  "),
            cell(std::to_string(hold.position), 3, true), text(" "),
            cell(readerNameOf(ui, hold.user) + " (" + hold.user + ")", 22, false),
            statusElement,
        }));
    }
    if (queue.size() > shown)
        lines.push_back(text("... " + std::to_string(queue.size() - shown) + " more") | dim);
    return vbox(std::move(lines));
}

Element queueMenuRow(const Ui& ui, const std::vector<HoldRow>& rows,
                     const EntryState& state) {
    if (state.index < 0 || static_cast<std::size_t>(state.index) >= rows.size())
        return text(state.label);
    const HoldRow& hold = rows[static_cast<std::size_t>(state.index)];
    const auto cell = [](const std::string& value, int width, bool right) {
        return right
                   ? text(tui::padLeft(shortText(value, static_cast<std::size_t>(width)), width))
                   : text(tui::padRight(shortText(value, static_cast<std::size_t>(width)), width));
    };
    const std::string status =
        hold.ready ? "ready until " + hold.offered.plus(2).str() : "waiting";
    Element statusElement = cell(status, 24, false);
    statusElement |= color(hold.ready ? Color::Green : Color::Yellow);
    Element line = hbox({
        text(state.active ? "> " : "  "),
        cell(std::to_string(hold.position), 3, true), text(" "),
        cell(readerNameOf(ui, hold.user) + " (" + hold.user + ")", 22, false),
        statusElement,
    });
    if (state.focused) line |= inverted;
    return line;
}

Element catalogDetail(const Ui& ui, const BookRow* book) {
    if (!book) return text("No book matches the search.") | dim;
    Elements body;
    body.push_back(text(book->title) | bold | color(Color::Cyan));
    body.push_back(separator());
    body.push_back(text("ID        " + book->id));
    body.push_back(text("Author    " + book->author));
    body.push_back(hbox({
        text("Copies    " + std::to_string(book->copies) + " total, "),
        text(std::to_string(book->available) + " available") |
            color(book->available == 0 ? Color::Red : Color::Green),
    }));
    body.push_back(text("On loan   " + std::to_string(book->onLoan)));
    Element waiting = text("Waiting   " + std::to_string(book->waiting));
    if (book->waiting > 0) waiting |= color(Color::Magenta);
    else waiting |= dim;
    body.push_back(waiting);
    body.push_back(text("Topics    " +
                        (book->topics.empty() ? std::string("(none)") : topicList(book->topics))));
    body.push_back(text("Rules     " + titleRulesText(book->rules)));
    body.push_back(separator());
    body.push_back(text("Brief") | bold);
    body.push_back(paragraph(book->brief.empty() ? std::string("(no brief)") : book->brief) | dim);
    body.push_back(separator());
    body.push_back(text("Reservation queue") | bold);
    body.push_back(queueTable(ui, book->id, ui.catalogQueueMenu));
    return vbox(std::move(body));
}

// Rows inside the Users loan-history menus: same shared header widths, with the
// status token coloured and the selected row highlighted.
Element userLoanRowElement(const Ui& ui, const LoanRow& loan,
                           const EntryState& state) {
    Element line = hbox({
        text(state.active ? "> " : "  "),
        text(tui::padRight(shortText(loan.book, 8), 8)),
        text(tui::padRight(shortText(loan.issued.str(), 11), 11)),
        text(tui::padRight(shortText(loan.due.str(), 11), 11)),
        text(tui::padRight(shortText(std::to_string(loan.renewals), 4), 4)),
        styledLoanStatus(ui, loan, 30),
    });
    if (state.focused) line |= inverted;
    return line;
}

Element userReservationRowElement(const Ui& ui, const EntryState& state) {
    if (state.index < 0 ||
        static_cast<std::size_t>(state.index) >= ui.userReservationBookIds.size())
        return text(state.label);
    const std::size_t index = static_cast<std::size_t>(state.index);
    Element line = hbox({
        text(state.active ? "> " : "  "),
        text(tui::padRight(shortText(ui.userReservationBookIds[index], 8), 8)),
        text(tui::padRight("", 11)),
        text(tui::padRight("", 11)),
        text(tui::padRight("", 4)),
        text(tui::padRight("queue position " +
                               std::to_string(ui.userReservationPositions[index]),
                           19)) |
            color(Color::Magenta),
    });
    if (state.focused) line |= inverted;
    return line;
}

Element userLoanMenuRow(const Ui& ui, const std::vector<LoanRow>& rows,
                        const EntryState& state) {
    if (state.index < 0 || static_cast<std::size_t>(state.index) >= rows.size())
        return text(state.label);
    return userLoanRowElement(ui, rows[static_cast<std::size_t>(state.index)],
                              state);
}

Element userDetail(const Ui& ui, const UserRow* user) {
    if (!user) return text("No user matches the search.") | dim;
    Elements body;
    body.push_back(text(user->name) | bold | color(Color::Cyan));
    body.push_back(separator());
    body.push_back(text("ID        " + user->id));
    body.push_back(text("Tier      " + tierName(user->tier)));
    body.push_back(text("Contact   " + user->contact));
    Element overdueText =
        text(std::to_string(user->overdue) + " overdue");
    if (user->overdue > 0) {
        overdueText |= color(Color::Red);
        overdueText |= bold;
    } else {
        overdueText |= dim;
    }
    body.push_back(hbox({
        text("Open      " + std::to_string(user->openLoans) + " loan(s), "),
        overdueText,
    }));
    body.push_back(separator());
    body.push_back(text("Loan history") | bold);
    const std::vector<Column> columns{{"Book", 8, false}, {"Borrowed", 11, false},
                                      {"Due", 11, false}, {"Rnw", 4, true},
                                      {"Status", 30, false}};
    body.push_back(tableRow(columns, {"Book", "Borrowed", "Due", "Rnw", "Status"}) | bold);
    body.push_back(separator());
    const auto group = [&body](const Component& header, bool open,
                               const std::vector<std::string>& labels,
                               const Component& menu) {
        body.push_back(header->Render());
        if (!open) return;
        if (labels.empty())
            body.push_back(text("   (none)") | dim);
        else
            body.push_back(menu->Render());
    };
    group(ui.userReservationHeaderButton, ui.userReservationsOpen,
          ui.userReservationLabels, ui.userReservationMenu);
    body.push_back(text(""));
    group(ui.userOpenHeaderButton, ui.userOpenLoansOpen,
          ui.userOpenHistoryLabels, ui.userOpenHistoryMenu);
    body.push_back(text(""));
    group(ui.userPastHeaderButton, ui.userPastLoansOpen,
          ui.userPastHistoryLabels, ui.userPastHistoryMenu);
    if (!ui.userReservationLabels.empty() || !ui.userOpenHistoryLabels.empty() ||
        !ui.userPastHistoryLabels.empty())
        body.push_back(text("Rnw = renewals taken; Status = loan state.") | dim);
    return vbox(std::move(body));
}

Element holdDetail(const Ui& ui, const BookRow* book) {
    if (!book) return text("No book in the catalog.") | dim;
    Elements body;
    body.push_back(text(book->title) | bold | color(Color::Cyan));
    body.push_back(text("ID: " + book->id) | dim);
    body.push_back(separator());
    Element available = text("Available " + std::to_string(book->available));
    available |= color(book->available > 0 ? Color::Green : Color::Red);
    Element waiting = text("   Waiting " + std::to_string(book->waiting));
    if (book->waiting > 0) waiting |= color(Color::Magenta);
    else waiting |= dim;
    body.push_back(hbox({
        text("Copies " + std::to_string(book->copies) + " total"),
        text("   "),
        available,
        text("   On loan " + std::to_string(book->onLoan)),
        waiting,
    }));
    body.push_back(separator());
    body.push_back(text("Queue") | bold);
    body.push_back(queueTable(ui, book->id, ui.holdQueueMenu));
    return vbox(std::move(body));
}

// --- section screens ------------------------------------------------------
// The overview mirrors the Web UI dashboard: four metric cards, a catalog at a
// glance, the pickup queue and the loan policies, with the quick actions below.
Element metricCard(const std::string& label, const std::string& value,
                   const std::string& note,
                   Color valueColor = Color::Cyan,
                   Color noteColor = Color::Default) {
    Element noteElement = text(shortText(note, 30));
    if (noteColor == Color::Default) noteElement |= dim;
    else noteElement |= color(noteColor);
    Element card = vbox({
                        text(label) | dim,
                        text(value) | bold | color(valueColor),
                        noteElement,
                    }) | size(WIDTH, EQUAL, 30);
    return card | border | flex;
}

struct OverviewStats {
    long long copies = 0;
    long long available = 0;
    long long ready = 0;
    long long waiting = 0;
    long long openLoans = 0;
    long long overdue = 0;
};

OverviewStats overviewStats(const Ui& ui) {
    OverviewStats stats;
    for (const auto& item : ui.state.books) {
        const BookRow row = bookRow(ui.state, item.second);
        stats.copies += row.copies;
        stats.available += row.available;
        const int held = readyCount(item.second);
        stats.ready += held;
        stats.waiting += static_cast<long long>(item.second.holds.size()) - held;
    }
    for (const Loan& loan : ui.state.loans) {
        if (loan.closed) continue;
        ++stats.openLoans;
        if (loan.due < ui.state.day) ++stats.overdue;
    }
    return stats;
}

Element overviewMetricCard(const Ui& ui, int which) {
    const OverviewStats stats = overviewStats(ui);
    const std::string overdueNote =
        stats.overdue > 0 ? counted(stats.overdue, "overdue loan", "overdue loans")
                          : "no overdue loans";
    Element card;
    if (which == 0)
        card = metricCard("Catalog titles", std::to_string(ui.state.books.size()),
                          counted(stats.copies, "copy", "copies") + " in the collection");
    else if (which == 1)
        card = metricCard("Available copies", std::to_string(stats.available),
                          "on the shelf now",
                          stats.available == 0 ? Color::Red : Color::Green);
    else if (which == 2) {
        Color overdueColor = Color::Default;
        if (stats.overdue > 0) overdueColor = Color::Red;
        card = metricCard("Active loans", std::to_string(stats.openLoans),
                          overdueNote, Color::Cyan, overdueColor);
    } else {
        Color waitingColor = Color::Default;
        if (stats.waiting > 0) waitingColor = Color::Magenta;
        card = metricCard("Ready for pickup", std::to_string(stats.ready),
                          counted(stats.waiting, "reader", "readers") + " waiting",
                          stats.ready > 0 ? Color::Green : Color::Cyan,
                          waitingColor);
    }
    return card;
}

Element overviewCatalogRowElement(const Ui& ui, const EntryState& state) {
    if (state.index < 0 ||
        static_cast<std::size_t>(state.index) >= ui.overviewCatalogBooks.size())
        return text(state.label);
    const BookRow& row =
        ui.overviewCatalogBooks[static_cast<std::size_t>(state.index)];
    std::string status = "All copies out";
    if (row.available > 0) status = "Available";
    else if (row.waiting > 0) status = "Held for pickup";
    const auto cell = [](const std::string& value, int width, bool right) {
        return right
                   ? text(tui::padLeft(shortText(value, static_cast<std::size_t>(width)), width))
                   : text(tui::padRight(shortText(value, static_cast<std::size_t>(width)), width));
    };
    Element line = hbox({
        text(state.active ? "> " : "  "),
        cell(row.title, 21, false),
        text("  "),
        cell(std::to_string(row.available) + " / " + std::to_string(row.copies),
             8, true),
        text("  "),
        cell(status, 14, false),
    });
    if (state.focused) line |= inverted;
    return line;
}

Element overviewQueueRowElement(const Ui& ui, const EntryState& state) {
    if (ui.overviewQueueLabels.empty()) return text(state.label);
    Element line = hbox({
        text(state.active ? "> " : "  "),
        text(tui::padRight(shortText(state.label, 46), 46)),
    });
    if (state.focused) line |= inverted;
    return line;
}

Element overviewPolicies(const Ui& ui) {
    const LoanPolicy& student = ui.rules.get(Tier::Student);
    const LoanPolicy& faculty = ui.rules.get(Tier::Faculty);
    const auto row = [](const std::string& tier, const LoanPolicy& policy) {
        return hbox({
            text(tier) | size(WIDTH, EQUAL, 9),
            text(std::to_string(policy.days()) + " days · " +
                 std::to_string(policy.maxLoans()) + " titles · " +
                 std::to_string(policy.maxRenewals()) + " renewal(s)") | dim,
        });
    };
    return vbox({
        row("STUDENT", student),
        row("FACULTY", faculty),
        text(""),
        paragraph("Loan length and limits depend on the reader's tier; each renewal "
                  "starts a fresh loan period. Overdue loans block new borrowing and "
                  "renewals, and reserved books are held for pickup for three days.") |
            dim,
    });
}

// Bottom action bar with the Shift+Down hint pushed to the bottom-right corner.
Element actionBar(const Component& actions) {
    return hbox({actions->Render(), filler(),
                 text("(Shift+Down)") | color(Color::Yellow)});
}

Element overviewBody(Ui& ui, const Component& actions) {
    Elements body;
    body.push_back(hbox({
        text("Library overview") | bold | color(Color::Cyan),
        text("   check stock, manage loans and see who is next in line") | dim,
    }));
    body.push_back(separator());
    body.push_back(hbox({
        overviewMetricCard(ui, 0),
        overviewMetricCard(ui, 1),
    }));
    body.push_back(hbox({
        overviewMetricCard(ui, 2),
        overviewMetricCard(ui, 3),
    }));
    body.push_back(separator());
    const int totalQueues = static_cast<int>(ui.overviewQueueIds.size());
    const int pages = totalQueues == 0 ? 0
        : (totalQueues + kOverviewQueuePageSize - 1) / kOverviewQueuePageSize;
    const int page = totalQueues == 0 ? 0
        : ui.overviewQueuePageStart / kOverviewQueuePageSize + 1;
    body.push_back(hbox({
        vbox({
            text("Catalog at a glance") | bold,
            text("Enter opens the title in Catalog") | dim,
            separator(),
            text("  " + tui::padRight("Title", 21) + "  " +
                 tui::padLeft("Copies", 8) + "  " + tui::padRight("Status", 14)) |
                bold,
            ui.overviewCatalogMenu->Render(),
        }) | border | flex_grow_factor(3),
        vbox({
            text("Pickup queue") | bold,
            text("Page " + std::to_string(page) + "/" + std::to_string(pages) +
                 " · " + std::to_string(totalQueues) + " titles with queues") | dim,
            separator(),
            ui.overviewPickupMenu->Render(),
            text("PageUp/PageDown flips pages; Enter opens the title") | dim,
            separator(),
            text("Loan policies") | bold,
            separator(),
            overviewPolicies(ui),
        }) | border | flex_grow_factor(2),
    }) | flex);
    body.push_back(separator());
    body.push_back(actionBar(actions));
    body.push_back(text("←/→: panels    ↑/↓: rows    PageUp/PageDown: queue pages    "
                        "Enter: open") | dim);
    return vbox(std::move(body)) | flex;
}

// Replace the whole snapshot with the default demo records while keeping the
// current desk date. The old snapshot becomes the storage backup.
void resetDemoData(Ui& ui) {
    State fresh;
    fresh.day = ui.state.day;
    seedDemoData(fresh);
    ui.storage.save(fresh);
    ui.state = std::move(fresh);
    ui.catalogSearch.clear();
    ui.userSearch.clear();
    ui.circulationSearch.clear();
    ui.holdSearch.clear();
    ui.reportUserSearch.clear();
    ui.reportMessage.clear();
    ui.reportError = false;
    ui.reportTab = 0;
    ui.loanFilter = LoanFilter::Active;
    ui.catalogSelected = 0;
    ui.catalogQueueSelected = 0;
    ui.userSelected = 0;
    ui.userReservationSelected = 0;
    ui.userOpenHistorySelected = 0;
    ui.userPastHistorySelected = 0;
    ui.overdueSelected = 0;
    ui.onLoanSelected = 0;
    ui.recentSelected = 0;
    ui.returnedSelected = 0;
    ui.holdSelected = 0;
    ui.holdQueueSelected = 0;
    ui.reportUserSelected = 0;
    ui.overviewCatalogSelected = 0;
    ui.overviewQueuePageStart = 0;
    ui.overviewQueueSelected = 0;
    refreshAll(ui);
    setStatus(ui, "Loaded the default demo data.", false);
}

void openResetDemoConfirm(Ui& ui) {
    Ui* u = &ui;
    askConfirm(ui, "Reset demo data",
               {"Replace every book, reader, loan and reservation with the default demo set?",
                "The current snapshot is replaced; the previous snapshot remains as the .bak backup."},
               [u] {
                   try {
                       resetDemoData(*u);
                       closeConfirm(*u);
                   } catch (const std::exception& error) {
                       closeConfirm(*u);
                       setStatus(*u, error.what(), true);
                   }
               });
}

Component buildOverview(Ui& ui) {
    Ui* u = &ui;
    const auto admin = [u] { return u->role == Role::Admin; };
    auto newLoan = Button("New loan", [u] { openBorrowForm(*u, "", ""); },
                          boxButton());
    auto addBook = Maybe(Button("Add book", [u] { openAddBookForm(*u); },
                                boxButton()), admin);
    auto addUser = Maybe(Button("Add user", [u] { openAddUserForm(*u); },
                                boxButton()), admin);
    auto openCatalog = Button("Open catalog", [u] { openCatalogPage(*u); },
                              boxButton());
    auto openCirculation = Button("Open circulation", [u] { openCirculationPage(*u); },
                                  boxButton());
    auto refresh = Button("Refresh", [u] { refreshPage(*u); }, boxButton());
    auto resetDemo = Maybe(Button("Reset demo data", [u] { openResetDemoConfirm(*u); },
                                  boxButton()), admin);
    auto actions = Container::Horizontal({newLoan, addBook, addUser,
                                          openCatalog, openCirculation, refresh,
                                          resetDemo});
    ui.pageActionStarts[0] = newLoan;

    MenuOption catalogOption = MenuOption::Vertical();
    catalogOption.entries_option.transform = [u](const EntryState& state) {
        return overviewCatalogRowElement(*u, state);
    };
    catalogOption.on_enter = [u] {
        refreshOverview(*u);
        if (u->overviewCatalogBooks.empty()) return;
        const std::size_t index = static_cast<std::size_t>(clampTo(
            u->overviewCatalogSelected, 0,
            static_cast<int>(u->overviewCatalogBooks.size()) - 1));
        openCatalogAt(*u, u->overviewCatalogBooks[index].id);
    };
    MenuOption queueOption = MenuOption::Vertical();
    queueOption.entries_option.transform = [u](const EntryState& state) {
        return overviewQueueRowElement(*u, state);
    };
    queueOption.on_enter = [u] {
        refreshOverview(*u);
        const int total = static_cast<int>(u->overviewQueueIds.size());
        if (total == 0) return;
        const int index = u->overviewQueuePageStart + u->overviewQueueSelected;
        if (index < 0 || index >= total) return;
        openReservationsAt(*u,
                           u->overviewQueueIds[static_cast<std::size_t>(index)]);
    };
    Component catalogRaw =
        Menu(&ui.overviewCatalogLabels, &ui.overviewCatalogSelected,
             catalogOption);
    Component queueRaw =
        Menu(&ui.overviewQueueLabels, &ui.overviewQueueSelected, queueOption);
    Component catalogMenu =
        focusSwitch(catalogRaw,
                    [queueRaw] { queueRaw->TakeFocus(); },
                    [actions] { actions->TakeFocus(); });
    Component queueMenu =
        focusSwitch(queueRaw, [actions] { actions->TakeFocus(); },
                    [catalogRaw] { catalogRaw->TakeFocus(); });
    ui.overviewCatalogMenu = catalogMenu;
    ui.overviewPickupMenu = queueMenu;
    Component panelRow = Container::Horizontal({catalogMenu, queueMenu});
    Component bar = focusSwitch(actions, [catalogRaw] { catalogRaw->TakeFocus(); },
                                [queueMenu] { queueMenu->TakeFocus(); });
    auto focus = Container::Vertical({panelRow, bar});

    const auto queuePageCount = [u]() {
        const int total = static_cast<int>(u->overviewQueueIds.size());
        return (total + kOverviewQueuePageSize - 1) / kOverviewQueuePageSize;
    };
    auto navigation = CatchEvent(focus, [u, actions, catalogRaw, queueRaw,
                                         queuePageCount](Event event) {
        const bool actionFocused = [&] {
            const int count = actions->ChildCount();
            for (int i = 0; i < count; ++i)
                if (actions->ChildAt(i)->Focused()) return true;
            return false;
        }();
        if (event == Event::ArrowRight && catalogRaw->Focused()) {
            queueRaw->TakeFocus();
            return true;
        }
        if (event == Event::ArrowLeft && queueRaw->Focused()) {
            catalogRaw->TakeFocus();
            return true;
        }
        if (event == Event::ArrowDown && catalogRaw->Focused()) {
            if (u->overviewCatalogSelected + 1 >=
                static_cast<int>(u->overviewCatalogBooks.size())) {
                actions->TakeFocus();
                return true;
            }
            return false;
        }
        if (event == Event::ArrowDown && queueRaw->Focused()) {
            const int shown = static_cast<int>(u->overviewQueueLabels.size());
            if (u->overviewQueueSelected + 1 < shown) return false;
            const int total = static_cast<int>(u->overviewQueueIds.size());
            if (u->overviewQueuePageStart + shown < total) {
                u->overviewQueuePageStart += kOverviewQueuePageSize;
                u->overviewQueueSelected = 0;
                return true;
            }
            actions->TakeFocus();
            return true;
        }
        if (event == Event::ArrowUp) {
            if (actionFocused) {
                refreshOverview(*u);
                const int total = static_cast<int>(u->overviewQueueIds.size());
                if (total > 0) {
                    const int lastPage =
                        ((total - 1) / kOverviewQueuePageSize) *
                        kOverviewQueuePageSize;
                    u->overviewQueuePageStart = lastPage;
                    u->overviewQueueSelected =
                        std::min(kOverviewQueuePageSize, total - lastPage) - 1;
                    queueRaw->TakeFocus();
                } else {
                    catalogRaw->TakeFocus();
                }
                return true;
            }
            if (queueRaw->Focused()) {
                if (u->overviewQueueSelected > 0) return false;
                if (u->overviewQueuePageStart > 0) {
                    u->overviewQueuePageStart =
                        std::max(0, u->overviewQueuePageStart -
                                        kOverviewQueuePageSize);
                    u->overviewQueueSelected = kOverviewQueuePageSize - 1;
                    return true;
                }
                catalogRaw->TakeFocus();
                return true;
            }
            return false;
        }
        if (event == Event::PageDown && queueRaw->Focused()) {
            const int pages = queuePageCount();
            const int page = u->overviewQueuePageStart /
                             kOverviewQueuePageSize;
            if (page + 1 < pages) {
                u->overviewQueuePageStart += kOverviewQueuePageSize;
                u->overviewQueueSelected = 0;
                return true;
            }
            return false;
        }
        if (event == Event::PageUp && queueRaw->Focused()) {
            if (u->overviewQueuePageStart > 0) {
                u->overviewQueuePageStart =
                    std::max(0, u->overviewQueuePageStart -
                                    kOverviewQueuePageSize);
                u->overviewQueueSelected = 0;
                return true;
            }
            return false;
        }
        return false;
    });
    return Renderer(navigation,
                    [u, actions] { refreshOverview(*u);
                                   return overviewBody(*u, actions); });
}

Component buildCatalog(Ui& ui) {
    Ui* u = &ui;
    const auto admin = [u] { return u->role == Role::Admin; };
    InputOption searchOption = InputOption::Default();
    searchOption.multiline = false;
    searchOption.on_change = [u] { u->catalogSelected = 0; };
    ui.bookSearchInput = Input(&ui.catalogSearch,
                               "search title, author, id or topic", searchOption);
    auto borrow = Button("Borrow", [u] {
        refreshCatalog(*u);
        openBorrowForm(*u, catalogBookId(*u));
    }, boxButton());
    auto reserve = Button("Reserve", [u] {
        refreshCatalog(*u);
        openReserveForm(*u, catalogBookId(*u));
    }, boxButton());
    auto addBook = Maybe(Button("Add book", [u] { openAddBookForm(*u); },
                                boxButton()), admin);
    auto editBook = Maybe(Button("Edit book", [u] {
        refreshCatalog(*u);
        openEditBookForm(*u, catalogBookId(*u));
    }, boxButton()), admin);
    auto deleteBook = Maybe(Button("Delete book", [u] {
        refreshCatalog(*u);
        openDeleteBookForm(*u);
    }, boxButton()), admin);
    auto refresh = Button("Refresh", [u] { refreshPage(*u); }, boxButton());
    auto actions = Container::Horizontal({borrow, reserve, addBook, editBook,
                                          deleteBook, refresh});
    ui.pageActionStarts[1] = borrow;
    MenuOption catalogOption = MenuOption::Vertical();
    catalogOption.on_enter = [u] {
        refreshCatalog(*u);
        if (const BookRow* book = selectedCatalogBook(*u))
            openBookActions(*u, book->id);
    };
    MenuOption queueOption = MenuOption::Vertical();
    queueOption.entries_option.transform = [u](const EntryState& state) {
        return queueMenuRow(*u, u->catalogQueueRows, state);
    };
    queueOption.on_enter = [u] {
        refreshCatalog(*u);
        if (u->catalogQueueRows.empty()) return;
        const std::size_t index = static_cast<std::size_t>(clampTo(
            u->catalogQueueSelected, 0,
            static_cast<int>(u->catalogQueueRows.size()) - 1));
        const HoldRow& hold = u->catalogQueueRows[index];
        const BookRow* book = selectedCatalogBook(*u);
        if (book == nullptr) return;
        const std::string bookId = book->id;
        const std::string userId = hold.user;
        openRecordAction(*u, readerNameOf(*u, userId),
                         {"Book      " + bookTitleOf(*u, bookId) + " (" + bookId + ")",
                          "Queue position " + std::to_string(hold.position)},
                         {{"Cancel a reservation", [u, bookId, userId] {
                               openCancelHoldForm(*u, bookId, userId);
                           }}});
    };
    Component queue =
        focusSwitch(Menu(&ui.catalogQueueLabels, &ui.catalogQueueSelected,
                         queueOption),
                    [actions] { actions->TakeFocus(); },
                    [u] { u->bookMenu->TakeFocus(); });
    Component list = focusSwitch(Menu(&ui.catalogLabels, &ui.catalogSelected,
                                     catalogOption),
                                 [u, actions] {
                                     if (!u->catalogQueueRows.empty())
                                         u->catalogQueueMenu->TakeFocus();
                                     else
                                         actions->TakeFocus();
                                 },
                                 [u] { u->bookSearchInput->TakeFocus(); });
    Component bar = focusSwitch(actions, [u] { u->bookSearchInput->TakeFocus(); },
                                [u, list] {
                                    if (!u->catalogQueueRows.empty())
                                        u->catalogQueueMenu->TakeFocus();
                                    else
                                        list->TakeFocus();
                                });
    ui.bookMenu = list;
    ui.catalogQueueMenu = queue;
    auto focus = Container::Vertical({
        ui.bookSearchInput, list,
        Maybe(queue, [u] { return !u->catalogQueueRows.empty(); }), bar,
    });
    auto navigation = CatchEvent(focus, [u, list, actions](Event event) {
        const bool queueEmpty = u->catalogQueueRows.empty();
        if (event == Event::ArrowRight) {
            if (list->Focused() && !queueEmpty) {
                u->catalogQueueSelected = 0;
                u->catalogQueueMenu->TakeFocus();
                return true;
            }
            return false;
        }
        if (event == Event::ArrowLeft) {
            if (u->catalogQueueMenu && u->catalogQueueMenu->Focused()) {
                list->TakeFocus();
                return true;
            }
            return false;
        }
        if (event == Event::ArrowDown && u->catalogQueueMenu &&
            u->catalogQueueMenu->Focused() && !queueEmpty) {
            if (u->catalogQueueSelected + 1 >=
                static_cast<int>(u->catalogQueueRows.size())) {
                actions->TakeFocus();
                return true;
            }
            return false;
        }
        if (event == Event::ArrowUp) {
            if (actions->Focused() && !queueEmpty) {
                u->catalogQueueSelected =
                    static_cast<int>(u->catalogQueueRows.size()) - 1;
                u->catalogQueueMenu->TakeFocus();
                return true;
            }
            if (u->catalogQueueMenu && u->catalogQueueMenu->Focused() &&
                u->catalogQueueSelected == 0) {
                list->TakeFocus();
                return true;
            }
            return false;
        }
        return false;
    });
    return Renderer(navigation, [u, actions] {
        refreshCatalog(*u);
        const BookRow* book = selectedCatalogBook(*u);
        return vbox({
                   hbox({text("Search  "), u->bookSearchInput->Render() | flex,
                         text(" (Shift + Up)") | color(Color::Yellow)}),
                   separator(),
                   hbox({u->bookMenu->Render() | border | size(WIDTH, EQUAL, kListWidth),
                         catalogDetail(*u, book) | border | flex}) | flex,
                   separator(),
                   actionBar(actions),
               }) | flex;
    });
}

Component buildUsers(Ui& ui) {
    Ui* u = &ui;
    const auto admin = [u] { return u->role == Role::Admin; };
    InputOption searchOption = InputOption::Default();
    searchOption.multiline = false;
    searchOption.on_change = [u] { u->userSelected = 0; };
    ui.userSearchInput = Input(&ui.userSearch,
                               "search id, name, tier or contact", searchOption);
    auto add = Maybe(Button("Add user", [u] { openAddUserForm(*u); },
                            boxButton()), admin);
    // Same action as the Catalog Borrow button, with the selected reader filled
    // in and the title chosen through the searchable dialog below.
    auto borrowBook = Button("Borrow book", [u] {
        refreshUsers(*u);
        openBorrowForm(*u, "", selectedUserId(*u));
    }, boxButton());
    auto giveBack = Button("Return book", [u] {
        refreshUsers(*u);
        openReturnForm(*u, "", selectedUserId(*u));
    }, boxButton());
    auto renew = Button("Renew book", [u] {
        refreshUsers(*u);
        openRenewForm(*u, "", selectedUserId(*u));
    }, boxButton());
    auto edit = Maybe(Button("Edit user", [u] {
        refreshUsers(*u);
        openEditUserForm(*u, selectedUserId(*u));
    }, boxButton()), admin);
    auto remove = Maybe(Button("Delete user", [u] {
        refreshUsers(*u);
        openDeleteUserForm(*u);
    }, boxButton()), admin);
    auto refresh = Button("Refresh", [u] { refreshPage(*u); }, boxButton());
    auto actions = Container::Horizontal({borrowBook, giveBack, renew, add,
                                          edit, remove, refresh});
    ui.pageActionStarts[2] = borrowBook;
    MenuOption userOption = MenuOption::Vertical();
    userOption.on_enter = [u] {
        refreshUsers(*u);
        if (const UserRow* row = selectedUser(*u))
            openUserActions(*u, row->id);
    };
    ui.userReservationHeaderButton =
        Button(&ui.userReservationHeaderLabel,
               [u] { u->userReservationsOpen = !u->userReservationsOpen; },
               ButtonOption::Ascii());
    ui.userOpenHeaderButton =
        Button(&ui.userOpenHeaderLabel,
               [u] { u->userOpenLoansOpen = !u->userOpenLoansOpen; },
               ButtonOption::Ascii());
    ui.userPastHeaderButton =
        Button(&ui.userPastHeaderLabel,
               [u] { u->userPastLoansOpen = !u->userPastLoansOpen; },
               ButtonOption::Ascii());

    MenuOption reservationOption = MenuOption::Vertical();
    reservationOption.entries_option.transform = [u](const EntryState& state) {
        return userReservationRowElement(*u, state);
    };
    reservationOption.on_enter = [u] {
        if (u->userReservationLabels.empty()) return;
        const std::size_t index = static_cast<std::size_t>(clampTo(
            u->userReservationSelected, 0,
            static_cast<int>(u->userReservationLabels.size()) - 1));
        const std::string bookId = u->userReservationBookIds[index];
        const std::string userId = selectedUserId(*u);
        openRecordAction(*u, bookTitleOf(*u, bookId),
                         {"Reader    " + readerNameOf(*u, userId),
                          "Reserved  " + bookTitleOf(*u, bookId),
                          "Queue position " +
                              std::to_string(u->userReservationPositions[index])},
                         {{"Cancel reservation", [u, bookId, userId] {
                               openCancelHoldForm(*u, bookId, userId);
                           }}});
    };
    MenuOption openHistoryOption = MenuOption::Vertical();
    openHistoryOption.entries_option.transform = [u](const EntryState& state) {
        return userLoanMenuRow(*u, u->userOpenHistoryRows, state);
    };
    openHistoryOption.on_enter = [u] {
        if (u->userOpenHistoryRows.empty()) return;
        const std::size_t index = static_cast<std::size_t>(clampTo(
            u->userOpenHistorySelected, 0,
            static_cast<int>(u->userOpenHistoryRows.size()) - 1));
        const LoanRow& loan = u->userOpenHistoryRows[index];
        if (loanRecordInvalid(*u, loan)) {
            setStatus(*u, "This loan record is invalid; remove it in Circulation.", true);
            return;
        }
        openRecordAction(*u, bookTitleOf(*u, loan.book),
                         {"Reader    " + readerNameOf(*u, loan.user),
                          "Borrowed  " + loan.issued.str(),
                          "Due       " + loan.due.str()},
                         {{"Return book", [u, book = loan.book, user = loan.user] {
                               openReturnForm(*u, book, user);
                           }},
                          {"Renew book", [u, book = loan.book, user = loan.user] {
                               openRenewForm(*u, book, user);
                           }}});
    };
    MenuOption pastHistoryOption = MenuOption::Vertical();
    pastHistoryOption.entries_option.transform = [u](const EntryState& state) {
        return userLoanMenuRow(*u, u->userPastHistoryRows, state);
    };
    pastHistoryOption.on_enter = [u] {
        if (u->userPastHistoryRows.empty()) return;
        const std::size_t index = static_cast<std::size_t>(clampTo(
            u->userPastHistorySelected, 0,
            static_cast<int>(u->userPastHistoryRows.size()) - 1));
        const LoanRow loan = u->userPastHistoryRows[index];
        openRecordAction(*u, bookTitleOf(*u, loan.book),
                         {"Reader    " + readerNameOf(*u, loan.user),
                          "Returned  " + loan.returned.str()},
                         {{"Show Record", [u, loan] { showReturnedRecord(*u, loan); }}});
    };
    Component list = focusSwitch(Menu(&ui.userLabels, &ui.userSelected, userOption),
                                 [u, actions] {
                                     if (!u->userRows.empty())
                                         u->userReservationHeaderButton->TakeFocus();
                                     else
                                         actions->TakeFocus();
                                 },
                                 [u] { u->userSearchInput->TakeFocus(); });
    Component reservationMenu =
        focusSwitch(Menu(&ui.userReservationLabels, &ui.userReservationSelected,
                         reservationOption),
                    [u] { u->userOpenHeaderButton->TakeFocus(); },
                    [u] { u->userReservationHeaderButton->TakeFocus(); });
    Component openHistoryMenu =
        focusSwitch(Menu(&ui.userOpenHistoryLabels, &ui.userOpenHistorySelected,
                         openHistoryOption),
                    [u] { u->userPastHeaderButton->TakeFocus(); },
                    [u] { u->userOpenHeaderButton->TakeFocus(); });
    Component pastHistoryMenu =
        focusSwitch(Menu(&ui.userPastHistoryLabels, &ui.userPastHistorySelected,
                         pastHistoryOption),
                    [actions] { actions->TakeFocus(); },
                    [u] { u->userPastHeaderButton->TakeFocus(); });
    Component reservationHeader =
        focusSwitch(ui.userReservationHeaderButton,
                    [u] {
                        if (u->userReservationsOpen &&
                            !u->userReservationLabels.empty())
                            u->userReservationMenu->TakeFocus();
                        else
                            u->userOpenHeaderButton->TakeFocus();
                    },
                    [list] { list->TakeFocus(); });
    Component openHeader = focusSwitch(ui.userOpenHeaderButton,
                                       [u] {
                                           if (u->userOpenLoansOpen &&
                                               !u->userOpenHistoryLabels.empty())
                                               u->userOpenHistoryMenu->TakeFocus();
                                           else
                                               u->userPastHeaderButton->TakeFocus();
                                       },
                                       [u] {
                                           if (u->userReservationsOpen &&
                                               !u->userReservationLabels.empty())
                                               u->userReservationMenu->TakeFocus();
                                           else
                                               u->userReservationHeaderButton->TakeFocus();
                                       });
    Component pastHeader = focusSwitch(ui.userPastHeaderButton,
                                       [u, actions] {
                                           if (u->userPastLoansOpen &&
                                               !u->userPastHistoryLabels.empty())
                                               u->userPastHistoryMenu->TakeFocus();
                                           else
                                               actions->TakeFocus();
                                       },
                                       [u] {
                                           if (u->userOpenLoansOpen &&
                                               !u->userOpenHistoryLabels.empty())
                                               u->userOpenHistoryMenu->TakeFocus();
                                           else
                                               u->userOpenHeaderButton->TakeFocus();
                                       });
    Component bar = focusSwitch(actions, [u] { u->userSearchInput->TakeFocus(); },
                                [u] {
                                    if (!u->userRows.empty()) {
                                        if (u->userPastLoansOpen &&
                                            !u->userPastHistoryLabels.empty())
                                            u->userPastHistoryMenu->TakeFocus();
                                        else
                                            u->userPastHeaderButton->TakeFocus();
                                    } else {
                                        u->userMenu->TakeFocus();
                                    }
                                });
    ui.userMenu = list;
    ui.userReservationMenu = reservationMenu;
    ui.userOpenHistoryMenu = openHistoryMenu;
    ui.userPastHistoryMenu = pastHistoryMenu;
    auto focus = Container::Vertical({
        ui.userSearchInput, list,
        Maybe(reservationHeader, [u] { return !u->userRows.empty(); }),
        Maybe(reservationMenu, [u] {
            return !u->userRows.empty() && u->userReservationsOpen &&
                   !u->userReservationLabels.empty();
        }),
        Maybe(openHeader, [u] { return !u->userRows.empty(); }),
        Maybe(openHistoryMenu, [u] {
            return !u->userRows.empty() && u->userOpenLoansOpen &&
                   !u->userOpenHistoryLabels.empty();
        }),
        Maybe(pastHeader, [u] { return !u->userRows.empty(); }),
        Maybe(pastHistoryMenu, [u] {
            return !u->userRows.empty() && u->userPastLoansOpen &&
                   !u->userPastHistoryLabels.empty();
        }),
        bar,
    });
    // Arrow keys enter the foldable area from the user list and go back.
    auto navigation = CatchEvent(focus, [u](Event event) {
        if (event == Event::ArrowRight) {
            if (u->userMenu && u->userMenu->Focused() && !u->userRows.empty()) {
                u->userReservationHeaderButton->TakeFocus();
                return true;
            }
            return false;
        }
        if (event == Event::ArrowLeft) {
            const bool inDetail =
                (u->userReservationHeaderButton &&
                 u->userReservationHeaderButton->Focused()) ||
                (u->userReservationMenu && u->userReservationMenu->Focused()) ||
                (u->userOpenHeaderButton && u->userOpenHeaderButton->Focused()) ||
                (u->userOpenHistoryMenu && u->userOpenHistoryMenu->Focused()) ||
                (u->userPastHeaderButton && u->userPastHeaderButton->Focused()) ||
                (u->userPastHistoryMenu && u->userPastHistoryMenu->Focused());
            if (inDetail && u->userMenu) {
                u->userMenu->TakeFocus();
                return true;
            }
            return false;
        }
        return false;
    });
    return Renderer(navigation, [u, actions] {
        refreshUsers(*u);
        refreshUserDetail(*u);
        const UserRow* user = selectedUser(*u);
        return vbox({
                   hbox({text("Search  "), u->userSearchInput->Render() | flex,
                         text(" (Shift + Up)") | color(Color::Yellow)}),
                   separator(),
                   hbox({u->userMenu->Render() | border | size(WIDTH, EQUAL, kListWidth),
                         userDetail(*u, user) | border | flex}) | flex,
                   separator(),
                   actionBar(actions),
               }) | flex;
    });
}

ButtonOption filterButton(Ui* u, LoanFilter filter) {
    ButtonOption option;
    option.transform = [u, filter](const EntryState& state) {
        Element chip = text(" " + state.label + " ") | borderLight;
        if (u->loanFilter == filter) chip |= bold;
        if (state.focused) chip |= inverted;
        return chip;
    };
    return option;
}

Component buildCirculation(Ui& ui) {
    Ui* u = &ui;
    const auto admin = [u] { return u->role == Role::Admin; };
    auto activeTab = Button("Active", [u] { u->loanFilter = LoanFilter::Active; },
                            filterButton(u, LoanFilter::Active));
    auto recentTab = Button("Recent", [u] { u->loanFilter = LoanFilter::Recent; },
                            filterButton(u, LoanFilter::Recent));
    auto returnedTab =
        Button("Returned", [u] { u->loanFilter = LoanFilter::Returned; },
               filterButton(u, LoanFilter::Returned));
    // The three filter buttons and the record search share the top row.
    InputOption searchOption = InputOption::Default();
    searchOption.multiline = false;
    searchOption.cursor_position = &ui.recordSearchCursor;
    searchOption.on_change = [u] {
        u->overdueSelected = 0;
        u->onLoanSelected = 0;
        u->recentSelected = 0;
        u->returnedSelected = 0;
    };
    ui.recordSearchInput = Input(&ui.circulationSearch, "book or reader", searchOption);
    auto topRow = Container::Horizontal({activeTab, recentTab, returnedTab,
                                         ui.recordSearchInput});
    auto borrow = Button("Borrow", [u] { openBorrowForm(*u, ""); },
                         boxButton());
    auto giveBackButton = Button("Return", [u] {
        refreshLoans(*u);
        const LoanRow* loan = selectedLoan(*u);
        if (loan && loanRecordInvalid(*u, *loan)) {
            setStatus(*u, "This loan record is invalid; remove it or adjust the date.", true);
            return;
        }
        openReturnForm(*u, loan ? loan->book : "", loan ? loan->user : "");
    }, boxButton());
    auto renewButton = Button("Renew", [u] {
        refreshLoans(*u);
        const LoanRow* loan = selectedLoan(*u);
        if (loan && loanRecordInvalid(*u, *loan)) {
            setStatus(*u, "This loan record is invalid; remove it or adjust the date.", true);
            return;
        }
        openRenewForm(*u, loan ? loan->book : "", loan ? loan->user : "");
    }, boxButton());
    // Return and Renew only make sense while a loan is open, so the Returned
    // view hides them; Active and Recent keep them.
    auto giveBack = Maybe(giveBackButton, [u] {
        return u->loanFilter != LoanFilter::Returned;
    });
    auto renew = Maybe(renewButton, [u] {
        return u->loanFilter != LoanFilter::Returned;
    });
    auto setDateButton = Button("Set desk date", [u] { openDateForm(*u); },
                                boxButton());
    auto resetTimeButton = Button("Reset Time", [u] { resetDeskDate(*u); },
                                  boxButton());
    auto deleteRecordButton = Button("Delete record", [u] {
        refreshLoans(*u);
        if (const LoanRow* row = selectedLoan(*u))
            openDeleteLoanConfirm(*u, row->seq);
    }, boxButton());
    auto setDate = Maybe(setDateButton, admin);
    auto resetTime = Maybe(resetTimeButton, admin);
    auto deleteRecord = Maybe(deleteRecordButton, admin);
    auto refresh = Button("Refresh", [u] { refreshPage(*u); }, boxButton());
    auto actions = Container::Horizontal({borrow, giveBack, renew, setDate,
                                          resetTime, deleteRecord, refresh});
    ui.pageActionStarts[3] = borrow;

    // Group titles of the Active view are foldable buttons, like the collapsible
    // groups of the Web UI register.
    ui.overdueHeaderButton =
        Button(&ui.overdueHeaderLabel, [u] { u->overdueOpen = !u->overdueOpen; },
               ButtonOption::Ascii());
    ui.onLoanHeaderButton =
        Button(&ui.onLoanHeaderLabel, [u] { u->onLoanOpen = !u->onLoanOpen; },
               ButtonOption::Ascii());

    const auto enterOverdue = [u] {
        if (u->overdueRows.empty()) return;
        const std::size_t index = static_cast<std::size_t>(
            clampTo(u->overdueSelected, 0, static_cast<int>(u->overdueRows.size()) - 1));
        openLoanAction(*u, &u->overdueRows[index]);
    };
    const auto enterOnLoan = [u] {
        if (u->onLoanRows.empty()) return;
        const std::size_t index = static_cast<std::size_t>(
            clampTo(u->onLoanSelected, 0, static_cast<int>(u->onLoanRows.size()) - 1));
        openLoanAction(*u, &u->onLoanRows[index]);
    };
    const auto enterRecent = [u] {
        if (u->recentRows.empty()) return;
        const std::size_t index = static_cast<std::size_t>(
            clampTo(u->recentSelected, 0, static_cast<int>(u->recentRows.size()) - 1));
        openLoanAction(*u, &u->recentRows[index]);
    };
    const auto enterReturned = [u] {
        if (u->returnedRows.empty()) return;
        const std::size_t index = static_cast<std::size_t>(
            clampTo(u->returnedSelected, 0, static_cast<int>(u->returnedRows.size()) - 1));
        openLoanAction(*u, &u->returnedRows[index]);
    };
    MenuOption overdueOption = MenuOption::Vertical();
    overdueOption.on_enter = enterOverdue;
    overdueOption.on_change = [u] { u->loanGroup = 0; };
    overdueOption.entries_option.transform = [u](const EntryState& state) {
        return loanMenuRow(*u, u->overdueRows, state);
    };
    MenuOption onLoanOption = MenuOption::Vertical();
    onLoanOption.on_enter = enterOnLoan;
    onLoanOption.on_change = [u] { u->loanGroup = 1; };
    onLoanOption.entries_option.transform = [u](const EntryState& state) {
        return loanMenuRow(*u, u->onLoanRows, state);
    };
    MenuOption recentOption = MenuOption::Vertical();
    recentOption.on_enter = enterRecent;
    recentOption.entries_option.transform = [u](const EntryState& state) {
        return loanMenuRow(*u, u->recentRows, state);
    };
    MenuOption returnedOption = MenuOption::Vertical();
    returnedOption.focused_entry = &ui.returnedFocusedEntry;
    returnedOption.on_enter = enterReturned;
    returnedOption.entries_option.transform = [u](const EntryState& state) {
        return loanMenuRow(*u, u->returnedRows, state);
    };

    ui.overdueMenu = focusSwitch(Menu(&ui.overdueLabels, &ui.overdueSelected, overdueOption),
                                 [actions] { actions->TakeFocus(); },
                                 [activeTab] { activeTab->TakeFocus(); });
    ui.onLoanMenu = focusSwitch(Menu(&ui.onLoanLabels, &ui.onLoanSelected, onLoanOption),
                                [actions] { actions->TakeFocus(); },
                                [activeTab] { activeTab->TakeFocus(); });
    ui.recentMenu = focusSwitch(Menu(&ui.recentLabels, &ui.recentSelected, recentOption),
                                [actions] { actions->TakeFocus(); },
                                [activeTab] { activeTab->TakeFocus(); });
    ui.returnedMenu = focusSwitch(Menu(&ui.returnedLabels, &ui.returnedSelected, returnedOption),
                                  [actions] { actions->TakeFocus(); },
                                  [activeTab] { activeTab->TakeFocus(); });

    auto focus = Container::Vertical({
        topRow,
        // The two group titles stay visible (with a count of 0) even when empty.
        Maybe(ui.overdueHeaderButton, [u] {
            return u->loanFilter == LoanFilter::Active;
        }),
        Maybe(ui.overdueMenu, [u] {
            return u->loanFilter == LoanFilter::Active && u->overdueOpen &&
                   !u->overdueRows.empty();
        }),
        Maybe(ui.onLoanHeaderButton, [u] {
            return u->loanFilter == LoanFilter::Active;
        }),
        Maybe(ui.onLoanMenu, [u] {
            return u->loanFilter == LoanFilter::Active && u->onLoanOpen &&
                   !u->onLoanRows.empty();
        }),
        Maybe(ui.recentMenu, [u] { return u->loanFilter == LoanFilter::Recent; }),
        Maybe(ui.returnedMenu, [u] { return u->loanFilter == LoanFilter::Returned; }),
        actions,
    });
    // Arrow navigation between the three visual boxes: Left/Right alternate
    // between the filter row and the action row; Up/Down step into the records
    // from whichever of the two boxes is focused.
    const auto firstRecord = [u]() -> Component {
        if (u->loanFilter == LoanFilter::Active) {
            if (!u->overdueRows.empty() && u->overdueOpen) {
                u->overdueSelected = 0;
                return u->overdueMenu;
            }
            if (!u->onLoanRows.empty() && u->onLoanOpen) {
                u->onLoanSelected = 0;
                return u->onLoanMenu;
            }
            return u->overdueHeaderButton;  // the group titles are always shown
        }
        if (u->loanFilter == LoanFilter::Recent && !u->recentRows.empty()) {
            u->recentSelected = 0;
            return u->recentMenu;
        }
        if (u->loanFilter == LoanFilter::Returned && !u->returnedRows.empty()) {
            u->returnedSelected = 0;
            return u->returnedMenu;
        }
        return nullptr;
    };
    const auto lastRecord = [u]() -> Component {
        if (u->loanFilter == LoanFilter::Active) {
            if (!u->onLoanRows.empty() && u->onLoanOpen) {
                u->onLoanSelected = static_cast<int>(u->onLoanRows.size()) - 1;
                return u->onLoanMenu;
            }
            if (!u->overdueRows.empty() && u->overdueOpen) {
                u->overdueSelected = static_cast<int>(u->overdueRows.size()) - 1;
                return u->overdueMenu;
            }
            return u->onLoanHeaderButton;
        }
        if (u->loanFilter == LoanFilter::Recent)
            return u->recentRows.empty() ? nullptr : u->recentMenu;
        return u->returnedRows.empty() ? nullptr : u->returnedMenu;
    };
    // A linear focus walk: Active -> Recent -> Returned -> search box ->
    // Borrow -> Return -> Renew -> Active, and Left from Active returns to the
    // sidebar. Inside the search box the arrows move the text cursor first and
    // step to the neighbouring stop only at the text edges.
    auto navigation = CatchEvent(
        focus,
        [u, activeTab, recentTab, returnedTab, borrow, giveBackButton,
         renewButton, setDateButton, resetTimeButton, deleteRecordButton,
         firstRecord, lastRecord](Event event) {
            const auto focusSearch = [u] {
                u->recordSearchCursor =
                    static_cast<int>(u->circulationSearch.size());
                u->recordSearchInput->TakeFocus();
            };
            if (event == Event::ArrowRight || event == Event::ArrowLeft) {
                const bool forward = event == Event::ArrowRight;
                if (u->recordSearchInput->Focused()) {
                    const int length =
                        static_cast<int>(u->circulationSearch.size());
                    if (forward) {
                        if (u->recordSearchCursor < length) return false;
                        borrow->TakeFocus();
                    } else {
                        if (u->recordSearchCursor > 0) return false;
                        returnedTab->TakeFocus();
                    }
                    return true;
                }
                std::vector<Component> stops{activeTab, recentTab, returnedTab,
                                             borrow};
                if (u->loanFilter != LoanFilter::Returned) {
                    stops.push_back(giveBackButton);
                    stops.push_back(renewButton);
                }
                if (u->role == Role::Admin) {
                    stops.push_back(setDateButton);
                    stops.push_back(resetTimeButton);
                    stops.push_back(deleteRecordButton);
                }
                int current = -1;
                for (std::size_t i = 0; i < stops.size(); ++i) {
                    if (stops[i]->Focused()) {
                        current = static_cast<int>(i);
                        break;
                    }
                }
                if (current < 0) {
                    // In the records or on a group title: start from the filters.
                    stops.front()->TakeFocus();
                    return true;
                }
                if (forward) {
                    if (current == 2) {  // Returned -> search box
                        focusSearch();
                        return true;
                    }
                    const std::size_t next =
                        (static_cast<std::size_t>(current) + 1) % stops.size();
                    stops[next]->TakeFocus();
                } else if (current == 3) {  // Borrow -> search box
                    focusSearch();
                } else if (current == 0) {
                    refreshSidebar(*u);
                    if (u->sidebarMenu) u->sidebarMenu->TakeFocus();
                } else {
                    stops[static_cast<std::size_t>(current) - 1]->TakeFocus();
                }
                return true;
            }
            const bool onTabs = activeTab->Focused() || recentTab->Focused() ||
                                returnedTab->Focused();
            const bool onActions = borrow->Focused() || giveBackButton->Focused() ||
                                   renewButton->Focused() || setDateButton->Focused() ||
                                   resetTimeButton->Focused() ||
                                   deleteRecordButton->Focused();
            if (event == Event::ArrowDown && onTabs) {
                if (Component target = firstRecord()) target->TakeFocus();
                else borrow->TakeFocus();
                return true;
            }
            if (event == Event::ArrowUp && onActions) {
                if (Component target = lastRecord()) target->TakeFocus();
                else activeTab->TakeFocus();
                return true;
            }
            return false;
        });
    return Renderer(navigation, [u, actions, activeTab, recentTab, returnedTab,
                                 borrow, giveBackButton, renewButton, setDateButton,
                                 resetTimeButton, deleteRecordButton, refresh] {
        refreshLoans(*u);
        const bool searching = !trimText(u->circulationSearch).empty();
        // Remember which Active group the keyboard was last in, so the Return
        // and Renew buttons act on the row the reader was looking at.
        if (u->overdueMenu->Focused()) u->loanGroup = 0;
        else if (u->onLoanMenu->Focused()) u->loanGroup = 1;

        const int activeCount =
            static_cast<int>(u->overdueRows.size() + u->onLoanRows.size());
        const int overdueCount = static_cast<int>(u->overdueRows.size());
        const int onLoanCount = static_cast<int>(u->onLoanRows.size());
        const int returnedCount = static_cast<int>(u->returnedRows.size());
        Elements body;
        body.push_back(hbox({
            text("Show  "),
            activeTab->Render(), text(" "), recentTab->Render(), text(" "),
            returnedTab->Render(),
            text("   Search "), u->recordSearchInput->Render() | flex,
            text(" (Shift + Up)") | color(Color::Yellow),
        }));
        body.push_back(hbox({
            text("Active " + std::to_string(activeCount)) | bold,
            text("   Overdue " + std::to_string(overdueCount)) |
                color(overdueCount > 0 ? Color::Red : Color::Green),
            text("   On loan " + std::to_string(onLoanCount)) | dim,
            text("   Returned " + std::to_string(returnedCount)) | dim,
        }));
        body.push_back(separator());

        Elements table;
        table.push_back(text("  " + loanHeaderLine()) | bold);
        table.push_back(separator());
        std::string orderNote;
        if (u->loanFilter == LoanFilter::Active) {
            orderNote = "Overdue first (oldest due), then on loan by due date. "
                        "Enter on a row opens Return/Renew; activate a group "
                        "title to fold it.";
            table.push_back(u->overdueHeaderButton->Render());
            if (u->overdueOpen) {
                if (u->overdueRows.empty())
                    table.push_back(text("   (none)") | dim);
                else
                    table.push_back(u->overdueMenu->Render());
            }
            table.push_back(text(""));
            table.push_back(u->onLoanHeaderButton->Render());
            if (u->onLoanOpen) {
                if (u->onLoanRows.empty())
                    table.push_back(text("   (none)") | dim);
                else
                    table.push_back(u->onLoanMenu->Render());
            }
            if (u->overdueRows.empty() && u->onLoanRows.empty())
                table.push_back(text(searching
                                         ? "No active loans match the search."
                                         : "No active loans. Use Borrow to check a title out.") | dim);
        } else if (u->loanFilter == LoanFilter::Recent) {
            orderNote = "Newest borrow first; same-day loans with the later "
                        "checkout on top. Enter on a row opens Return/Renew.";
            if (u->recentRows.empty())
                table.push_back(text(searching ? "No recent loans match the search."
                                               : "No loans are currently on loan.") | dim);
            else
                table.push_back(u->recentMenu->Render());
        } else {
            orderNote = "Newest return first; same-day returns with the later "
                        "return on top.";
            if (u->returnedRows.empty())
                table.push_back(text(searching ? "No returned loans match the search."
                                               : "No loans have been returned yet.") | dim);
            else
                table.push_back(u->returnedMenu->Render());
        }
        body.push_back(vbox(std::move(table)) | border | flex);
        body.push_back(separator());
        Elements buttonRow;
        const auto addButton = [&buttonRow](Component button) {
            if (!buttonRow.empty()) buttonRow.push_back(text("  "));
            buttonRow.push_back(button->Render());
        };
        addButton(borrow);
        if (u->loanFilter != LoanFilter::Returned) {
            addButton(giveBackButton);
            addButton(renewButton);
        }
        if (u->role == Role::Admin) {
            addButton(setDateButton);
            addButton(resetTimeButton);
            addButton(deleteRecordButton);
        }
        addButton(refresh);
        body.push_back(hflow(std::move(buttonRow)));
        body.push_back(hbox({filler(),
                             text(" (Shift + Down)") | color(Color::Yellow)}));
        body.push_back(text(orderNote) | dim);
        body.push_back(text("←/→: filter/action buttons (← from Active returns to the menu)    ↑/↓: records    Tab: buttons/search") | dim);
        return vbox(std::move(body)) | flex;
    });
}

Component buildReservations(Ui& ui) {
    Ui* u = &ui;
    InputOption searchOption = InputOption::Default();
    searchOption.multiline = false;
    searchOption.on_change = [u] { u->holdSelected = 0; };
    ui.holdSearchInput = Input(&ui.holdSearch,
                               "search title, author, id or topic", searchOption);
    auto join = Button("Join the queue", [u] {
        refreshHolds(*u);
        openReserveForm(*u, holdBookId(*u));
    }, boxButton());
    auto cancel = Button("Cancel a reservation", [u] {
        refreshHolds(*u);
        openCancelHoldForm(*u, holdBookId(*u));
    }, boxButton());
    auto refresh = Button("Refresh", [u] { refreshPage(*u); }, boxButton());
    auto actions = Container::Horizontal({join, cancel, refresh});
    ui.pageActionStarts[4] = join;
    MenuOption holdOption = MenuOption::Vertical();
    holdOption.on_enter = [u] {
        refreshHolds(*u);
        openHoldActions(*u, holdBookId(*u));
    };
    MenuOption queueOption = MenuOption::Vertical();
    queueOption.entries_option.transform = [u](const EntryState& state) {
        return queueMenuRow(*u, u->holdQueueRows, state);
    };
    queueOption.on_enter = [u] {
        refreshHolds(*u);
        if (u->holdQueueRows.empty()) return;
        const std::size_t index = static_cast<std::size_t>(clampTo(
            u->holdQueueSelected, 0,
            static_cast<int>(u->holdQueueRows.size()) - 1));
        const HoldRow& hold = u->holdQueueRows[index];
        const BookRow* book = selectedHoldBook(*u);
        if (book == nullptr) return;
        const std::string bookId = book->id;
        const std::string userId = hold.user;
        openRecordAction(*u, readerNameOf(*u, userId),
                         {"Book      " + bookTitleOf(*u, bookId) + " (" + bookId + ")",
                          "Queue position " + std::to_string(hold.position)},
                         {{"Cancel a reservation", [u, bookId, userId] {
                               openCancelHoldForm(*u, bookId, userId);
                           }}});
    };
    Component queue =
        focusSwitch(Menu(&ui.holdQueueLabels, &ui.holdQueueSelected, queueOption),
                    [actions] { actions->TakeFocus(); },
                    [u] { u->holdMenu->TakeFocus(); });
    Component list = focusSwitch(Menu(&ui.holdLabels, &ui.holdSelected, holdOption),
                                 [u, actions] {
                                     if (!u->holdQueueRows.empty())
                                         u->holdQueueMenu->TakeFocus();
                                     else
                                         actions->TakeFocus();
                                 },
                                 [u] { u->holdSearchInput->TakeFocus(); });
    Component bar = focusSwitch(actions, [u] { u->holdSearchInput->TakeFocus(); },
                                [u, list] {
                                    if (!u->holdQueueRows.empty())
                                        u->holdQueueMenu->TakeFocus();
                                    else
                                        list->TakeFocus();
                                });
    ui.holdMenu = list;
    ui.holdQueueMenu = queue;
    auto focus = Container::Vertical({
        ui.holdSearchInput, list,
        Maybe(queue, [u] { return !u->holdQueueRows.empty(); }), bar,
    });
    auto navigation = CatchEvent(focus, [u, list, actions](Event event) {
        const bool queueEmpty = u->holdQueueRows.empty();
        if (event == Event::ArrowRight) {
            if (list->Focused() && !queueEmpty) {
                u->holdQueueSelected = 0;
                u->holdQueueMenu->TakeFocus();
                return true;
            }
            return false;
        }
        if (event == Event::ArrowLeft) {
            if (u->holdQueueMenu && u->holdQueueMenu->Focused()) {
                list->TakeFocus();
                return true;
            }
            return false;
        }
        if (event == Event::ArrowDown && u->holdQueueMenu &&
            u->holdQueueMenu->Focused() && !queueEmpty) {
            if (u->holdQueueSelected + 1 >=
                static_cast<int>(u->holdQueueRows.size())) {
                actions->TakeFocus();
                return true;
            }
            return false;
        }
        if (event == Event::ArrowUp) {
            if (actions->Focused() && !queueEmpty) {
                u->holdQueueSelected =
                    static_cast<int>(u->holdQueueRows.size()) - 1;
                u->holdQueueMenu->TakeFocus();
                return true;
            }
            if (u->holdQueueMenu && u->holdQueueMenu->Focused() &&
                u->holdQueueSelected == 0) {
                list->TakeFocus();
                return true;
            }
            return false;
        }
        return false;
    });
    return Renderer(navigation, [u, actions] {
        refreshHolds(*u);
        const BookRow* book = selectedHoldBook(*u);
        Elements body;
        body.push_back(hbox({text("Search  "),
                             u->holdSearchInput->Render() | flex,
                             text(" (Shift + Up)") | color(Color::Yellow)}));
        body.push_back(separator());
        body.push_back(hbox({u->holdMenu->Render() | border |
                                 size(WIDTH, EQUAL, kListWidth),
                             holdDetail(*u, book) | border | flex}) | flex);
        body.push_back(separator());
        body.push_back(actionBar(actions));
        body.push_back(text("Pick a title to see its FIFO reservation queue.") | dim);
        return vbox(std::move(body)) | flex;
    });
}

ButtonOption reportTabButton(Ui* u, int tab) {
    ButtonOption option;
    option.transform = [u, tab](const EntryState& state) {
        Element chip = text(" " + state.label + " ") | borderLight;
        if (u->reportTab == tab) chip |= bold;
        if (state.focused) chip |= inverted;
        return chip;
    };
    return option;
}

Element reportUserDetail(const Ui& ui, const UserRow* user) {
    if (!user) return text("No user matches the search.") | dim;
    Elements body;
    body.push_back(text(user->name) | bold | color(Color::Cyan));
    body.push_back(text("ID        " + user->id));
    body.push_back(text("Tier      " + tierName(user->tier)));
    body.push_back(text("Contact   " + user->contact));
    Element overdue = text(std::to_string(user->overdue) + " overdue");
    if (user->overdue > 0) {
        overdue |= color(Color::Red);
        overdue |= bold;
    } else {
        overdue |= dim;
    }
    body.push_back(hbox({text("Open      " +
                              std::to_string(user->openLoans) + " loan(s), "),
                         overdue}));
    body.push_back(separator());
    body.push_back(text("Loan history") | bold);
    const std::vector<Column> columns{{"Book", 8, false}, {"Borrowed", 11, false},
                                      {"Due", 11, false}, {"Rnw", 4, true},
                                      {"Status", 30, false}};
    body.push_back(tableRow(columns, {"Book", "Borrowed", "Due", "Rnw", "Status"}) | bold);
    body.push_back(separator());
    const std::vector<LoanRow> history = userHistory(ui.state, user->id);
    if (history.empty()) {
        body.push_back(text("   (none)") | dim);
    } else {
        const std::size_t shown = std::min<std::size_t>(history.size(), 8);
        for (std::size_t i = 0; i < shown; ++i) {
            const LoanRow& loan = history[i];
            body.push_back(hbox({
                text(tui::padRight(shortText(loan.book, 8), 8)),
                text(tui::padRight(shortText(loan.issued.str(), 11), 11)),
                text(tui::padRight(shortText(loan.due.str(), 11), 11)),
                text(tui::padRight(shortText(std::to_string(loan.renewals), 4), 4)),
                styledLoanStatus(ui, loan, 30),
            }));
        }
        if (history.size() > shown)
            body.push_back(text("... " + std::to_string(history.size() - shown) +
                                " more") | dim);
    }
    body.push_back(separator());
    body.push_back(text("Current reservation") | bold);
    const std::vector<Column> resColumns{{"Book", 8, false},
                                         {"Status", 24, false}};
    body.push_back(tableRow(resColumns, {"Book", "Status"}) | bold);
    body.push_back(separator());
    bool anyHold = false;
    for (const auto& item : ui.state.books) {
        const Book& book = item.second;
        for (std::size_t i = 0; i < book.holds.size(); ++i) {
            if (book.holds[i].user != user->id) continue;
            anyHold = true;
            body.push_back(hbox({
                text(tui::padRight(shortText(book.id, 8), 8)),
                text(tui::padRight("queue position " + std::to_string(i + 1), 24)) |
                    color(Color::Magenta),
            }));
        }
    }
    if (!anyHold) body.push_back(text("   (none)") | dim);
    return vbox(std::move(body));
}

Element reportAllUsers(const Ui& ui) {
    const std::vector<UserSummaryRow> rows = userSummaries(ui.state);
    const std::vector<Column> columns{{"User", 30, false}, {"Tier", 10, false},
                                      {"Borrowed", 10, true}, {"Renewals", 10, true},
                                      {"Returned", 10, true},
                                      {"Late Returned", 15, true}};
    Elements body;
    body.push_back(text("All users") | bold);
    body.push_back(text("Loan activity for every registered reader.") | dim);
    body.push_back(separator());
    body.push_back(tableRow(columns, {"User", "Tier", "Borrowed", "Renewals",
                                     "Returned", "Late Returned"}) | bold);
    body.push_back(separator());
    if (rows.empty()) {
        body.push_back(text("No users registered.") | dim);
    } else {
        for (const UserSummaryRow& row : rows) {
            body.push_back(tableRow(columns, {
                row.name + " (" + row.id + ")", tierName(row.tier),
                std::to_string(row.borrowed), std::to_string(row.renewals),
                std::to_string(row.returned), std::to_string(row.lateReturned)}));
        }
    }
    return vbox(std::move(body)) | flex;
}

Element reportInventory(const Ui& ui) {
    const std::vector<BookRow> rows = listBooks(ui.state, "");
    const std::vector<Column> columns{{"Book", 8, false}, {"Title", 26, false},
                                      {"Author", 18, false}, {"Copies", 7, true},
                                      {"On loan", 8, true}, {"Available", 9, true},
                                      {"Waiting", 8, true}, {"Topics", 24, false}};
    Elements body;
    body.push_back(text("Inventory") | bold);
    body.push_back(text("Catalog stock and reservation queues.") | dim);
    body.push_back(separator());
    body.push_back(tableRow(columns, {"Book", "Title", "Author", "Copies",
                                     "On loan", "Available", "Waiting", "Topics"}) |
                   bold);
    body.push_back(separator());
    long long copies = 0;
    long long onLoan = 0;
    long long waiting = 0;
    for (const BookRow& row : rows) {
        copies += row.copies;
        onLoan += row.onLoan;
        waiting += row.waiting;
        body.push_back(tableRow(columns, {
            row.id, row.title, row.author, std::to_string(row.copies),
            std::to_string(row.onLoan), std::to_string(row.available),
            std::to_string(row.waiting), topicList(row.topics)}));
    }
    body.push_back(separator());
    body.push_back(text("TOTAL  " + std::to_string(rows.size()) + " titles, " +
                        std::to_string(ui.state.users.size()) + " users, " +
                        std::to_string(copies) + " copies, " +
                        std::to_string(onLoan) + " on loan, " +
                        std::to_string(waiting) + " waiting") |
                   bold);
    return vbox(std::move(body)) | flex;
}

Component buildReports(Ui& ui) {
    Ui* u = &ui;
    InputOption searchOption = InputOption::Default();
    searchOption.multiline = false;
    searchOption.on_change = [u] { u->reportUserSelected = 0; };
    ui.reportUserSearchInput =
        Input(&ui.reportUserSearch, "search id, name, tier or contact", searchOption);
    auto individualTab = Button("Individual user",
                                [u] { u->reportTab = 0; },
                                reportTabButton(u, 0));
    auto allUsersTab = Button("All users", [u] { u->reportTab = 1; },
                              reportTabButton(u, 1));
    auto inventoryTab = Button("Inventory", [u] { u->reportTab = 2; },
                               reportTabButton(u, 2));
    auto tabRow = Container::Horizontal({individualTab, allUsersTab, inventoryTab});
    auto downloadButton = Button("Download", [u] { openReportDownload(*u); },
                                 boxButton());
    auto actions = Container::Horizontal({downloadButton});
    ui.pageActionStarts[5] = downloadButton;
    MenuOption userOption = MenuOption::Vertical();
    userOption.on_enter = [u] {
        if (!u->reportUserRows.empty()) openReportDownload(*u);
    };
    Component list = focusSwitch(Menu(&ui.reportUserLabels, &ui.reportUserSelected,
                                      userOption),
                                 [downloadButton] { downloadButton->TakeFocus(); },
                                 [u] { u->reportUserSearchInput->TakeFocus(); });
    ui.reportUserMenu = list;
    Component tabs = focusSwitch(tabRow, [u] {
        if (u->reportTab == 0)
            u->reportUserSearchInput->TakeFocus();
        else
            u->pageActionStarts[5]->TakeFocus();
    }, [downloadButton] { downloadButton->TakeFocus(); });
    Component search = focusSwitch(ui.reportUserSearchInput,
                                   [list] { list->TakeFocus(); },
                                   [tabRow] { tabRow->TakeFocus(); });
    Component bar = focusSwitch(actions, [u, tabRow] {
        if (u->reportTab == 0)
            u->reportUserSearchInput->TakeFocus();
        else
            tabRow->TakeFocus();
    }, [u, list, tabRow] {
        if (u->reportTab == 0)
            list->TakeFocus();
        else
            tabRow->TakeFocus();
    });
    auto focus = Container::Vertical({
        tabs,
        Maybe(search, [u] { return u->reportTab == 0; }),
        Maybe(list, [u] { return u->reportTab == 0; }),
        bar,
    });
    return Renderer(focus, [u, individualTab, allUsersTab, inventoryTab, actions] {
        refreshReportUsers(*u);
        Elements body;
        body.push_back(hbox({
            text("Reports  "),
            individualTab->Render(), text(" "), allUsersTab->Render(),
            text(" "), inventoryTab->Render(),
        }));
        body.push_back(separator());
        if (u->reportTab == 0) {
            const UserRow* user = selectedReportUser(*u);
            body.push_back(hbox({
                text("Search  "), u->reportUserSearchInput->Render() | flex,
            }));
            body.push_back(hbox({
                u->reportUserMenu->Render() | border |
                    size(WIDTH, EQUAL, kListWidth),
                reportUserDetail(*u, user) | border | flex,
            }) | flex);
        } else if (u->reportTab == 1) {
            body.push_back(reportAllUsers(*u));
        } else {
            body.push_back(reportInventory(*u));
        }
        body.push_back(separator());
        body.push_back(actionBar(actions));
        if (u->reportMessage.empty())
            body.push_back(text("Download writes a new CSV; an existing file is refused.") |
                           dim);
        else
            body.push_back(text(u->reportMessage) |
                           color(u->reportError ? Color::Red : Color::Green));
        return vbox(std::move(body)) | flex;
    });
}

// --- dialogs, sidebar and root -------------------------------------------
Component buildForm(Ui& ui) {
    Ui* u = &ui;
    for (int i = 0; i < kMaxFields; ++i) {
        InputOption option = InputOption::Spacious();
        option.multiline = false;
        option.cursor_position = &ui.formCursor[static_cast<std::size_t>(i)];
        option.on_change = [u, i] {
            u->pickerSelected[static_cast<std::size_t>(i)] = 0;
            u->pickerStart[static_cast<std::size_t>(i)] = 0;
        };
        option.on_enter = [u, i] { advanceFormField(*u, i); };
        Component input =
            Input(&ui.formValues[static_cast<std::size_t>(i)], "", option);
        // The wrapper is created once for every slot; whether a slot behaves as
        // a searchable picker is decided by openForm at runtime (a form opened
        // later can mark any field as PickerKind::Books/Users).
        input = CatchEvent(input, [u, i](Event event) {
            const std::size_t index = static_cast<std::size_t>(i);
            if (u->formPickerKind[index] == PickerKind::None) return false;
            if (event == Event::ArrowDown) {
                bumpPicker(*u, i, +1);
                return true;
            }
            if (event == Event::ArrowUp) {
                bumpPicker(*u, i, -1);
                return true;
            }
            if (event == Event::Return) {
                choosePicker(*u, i);
                return true;
            }
            return false;
        });
        ui.formInputs[static_cast<std::size_t>(i)] = input;
    }
    auto submit = Button("Submit", [u] { submitForm(*u); }, boxButton());
    ui.formSubmitButton = submit;
    auto cancel = Button("Cancel", [u] { closeForm(*u); }, boxButton());
    ui.formCancelButton = cancel;
    Components fields;
    for (int i = 0; i < kMaxFields; ++i) {
        fields.push_back(Maybe(ui.formInputs[static_cast<std::size_t>(i)],
                               [u, i] { return u->formOpen && i < u->formFields; }));
    }
    fields.push_back(submit);
    fields.push_back(cancel);
    ui.formFocus = Container::Vertical(std::move(fields));
    // Left/Right move the text cursor as usual inside a field. When the cursor
    // is already at the first or last position, the key advances a closed cycle
    // instead: Submit -> Cancel -> field0 start -> ... -> fieldN end -> Submit.
    auto navigation = CatchEvent(ui.formFocus, [u](Event event) {
        if (event != Event::ArrowLeft && event != Event::ArrowRight) return false;
        const bool forward = event == Event::ArrowRight;
        int field = -1;
        for (int i = 0; i < u->formFields; ++i) {
            if (u->formInputs[static_cast<std::size_t>(i)]->Focused()) {
                field = i;
                break;
            }
        }
        const auto focusField = [u](int index, int cursor) {
            const std::size_t at = static_cast<std::size_t>(index);
            u->formCursor[at] = cursor;
            u->formInputs[at]->TakeFocus();
        };
        const auto lastCursor = [u](int index) {
            return static_cast<int>(u->formValues[static_cast<std::size_t>(index)].size());
        };
        if (field >= 0) {
            const int length = lastCursor(field);
            const int cursor = u->formCursor[static_cast<std::size_t>(field)];
            if (forward) {
                if (cursor < length) return false;  // let the Input move one letter
                if (field + 1 < u->formFields) {
                    focusField(field + 1, 0);
                } else if (u->formSubmitButton) {
                    u->formSubmitButton->TakeFocus();
                }
            } else {
                if (cursor > 0) return false;  // let the Input move one letter
                if (field > 0) {
                    focusField(field - 1, lastCursor(field - 1));
                } else if (u->formCancelButton) {
                    u->formCancelButton->TakeFocus();
                }
            }
            return true;
        }
        if (u->formSubmitButton && u->formSubmitButton->Focused()) {
            if (forward) {
                if (u->formCancelButton) u->formCancelButton->TakeFocus();
            } else if (u->formFields > 0) {
                focusField(u->formFields - 1, lastCursor(u->formFields - 1));
            }
            return true;
        }
        if (u->formCancelButton && u->formCancelButton->Focused()) {
            if (forward && u->formFields > 0) {
                focusField(0, 0);
            } else if (!forward && u->formSubmitButton) {
                u->formSubmitButton->TakeFocus();
            }
            return true;
        }
        return false;
    });
    auto view = Renderer(navigation, [u, submit, cancel] {
        Elements rows;
        for (int i = 0; i < u->formFields; ++i) {
            const std::size_t index = static_cast<std::size_t>(i);
            rows.push_back(hbox({
                text(u->formLabels[index]) | size(WIDTH, EQUAL, 22),
                u->formInputs[index]->Render() | flex,
            }));
            if (u->formPickerKind[index] == PickerKind::None) continue;
            // Show the live suggestions only while the field is being edited,
            // which keeps the dialog compact and leaves the other field visible.
            if (!u->formInputs[index]->Focused()) continue;
            refreshPicker(*u, i);
            const std::vector<std::string>& ids = u->pickerIds[index];
            if (ids.empty() || ids.front().empty()) {
                rows.push_back(hbox({text(""), text("   no matching record") | dim}));
                continue;
            }
            const std::vector<std::string>& visible =
                u->pickerLabels[index];
            Elements matches;
            matches.reserve(visible.size());
            for (std::size_t k = 0; k < visible.size(); ++k) {
                Element row = text(visible[k]);
                if (static_cast<int>(k) == u->pickerSelected[index]) row |= inverted;
                matches.push_back(row);
            }
            rows.push_back(hbox({text(""),
                                 vbox(std::move(matches)) | border |
                                     size(WIDTH, LESS_THAN, 64)}));
            if (!u->pickerNote[index].empty())
                rows.push_back(hbox({text(""), text("   " + u->pickerNote[index]) | dim}));
        }
        Elements body;
        body.push_back(text(" " + u->formTitle) | bold | color(Color::Cyan));
        body.push_back(separator());
        body.push_back(vbox(std::move(rows)));
        if (u->formNote) {
            body.push_back(separator());
            body.push_back(paragraph(" " + u->formNote()) | color(Color::Yellow));
        }
        if (!u->formHint.empty()) {
            body.push_back(separator());
            body.push_back(paragraph(u->formHint) | dim);
        }
        if (!u->formError.empty()) {
            body.push_back(separator());
            body.push_back(text("Cannot complete: ") | bold | color(Color::Red));
            const std::size_t dateAt =
                u->formErrorDate.empty()
                    ? std::string::npos
                    : u->formError.find(u->formErrorDate);
            if (dateAt != std::string::npos) {
                Elements errorLine;
                const std::string prefix = u->formError.substr(0, dateAt);
                const std::string suffix =
                    u->formError.substr(dateAt + u->formErrorDate.size());
                if (!prefix.empty())
                    errorLine.push_back(text(prefix) | color(Color::Red));
                errorLine.push_back(text(u->formErrorDate) |
                                    color(Color::Magenta) | bold);
                if (!suffix.empty())
                    errorLine.push_back(text(suffix) | color(Color::Red));
                body.push_back(hbox(std::move(errorLine)));
            } else {
                body.push_back(paragraph(u->formError) | color(Color::Red));
            }
        }
        body.push_back(separator());
        body.push_back(hbox({submit->Render(), text("   "), cancel->Render()}));
        return vbox(std::move(body)) | border |
               size(WIDTH, GREATER_THAN, 48) | size(WIDTH, LESS_THAN, 88);
    });
    view |= CatchEvent([u](Event event) {
        if (event == Event::Escape) {
            closeForm(*u);
            return true;
        }
        return false;
    });
    return view;
}

Component buildHelp(Ui& ui) {
    Ui* u = &ui;
    ui.helpClose = Button("Close (Esc)", [u] { u->helpOpen = false; },
                          boxButton());
    auto view = Renderer(ui.helpClose, [u] {
        Elements body;
        body.push_back(text(" StackDesk keyboard guide ") | bold | color(Color::Cyan));
        body.push_back(separator());
        body.push_back(text("Up / Down        move in the current list or menu"));
        body.push_back(text("Shift+Up         focus the page search box on list pages"));
        body.push_back(text("Shift+Left       jump back to the section menu"));
        body.push_back(text("Shift+Down       jump to the page action bar"));
        body.push_back(text("Overview         ←/→ panels, ↑/↓ rows, PgUp/PgDn queue pages"));
        body.push_back(text("Tab / Shift-Tab  move between controls in the current panel"));
        body.push_back(text("Left / Right     move between the section menu and the panel"));
        body.push_back(text("Enter            open the highlighted section or press a button"));
        body.push_back(text("Esc              return to the section menu / close a dialog"));
        body.push_back(text("F1               show this help (F1, Esc or Enter closes it)"));
        body.push_back(text("F2               switch between User and Admin mode"));
        body.push_back(text("F10              quit (every change is already saved)"));
        body.push_back(separator());
        body.push_back(text("Admin mode adds book and user editing, topic editing and the desk date.") | dim);
        body.push_back(text("Reset Time puts the desk date back to today's real date.") | dim);
        body.push_back(text("The line-based menu is still available with --cli.") | dim);
        body.push_back(separator());
        body.push_back(hbox({u->helpClose->Render(),
                             text("   or press Esc / Enter") | dim}));
        return vbox(std::move(body)) | border | size(WIDTH, LESS_THAN, 84);
    });
    // A focusable child (the Close button) is required: FTXUI only routes key
    // events to a modal whose content has something focusable.
    view |= CatchEvent([u](Event event) {
        if (event == Event::Escape || event == Event::Return ||
            event == Event::F1) {
            u->helpOpen = false;
            return true;
        }
        return false;
    });
    return view;
}

Component buildSidebar(Ui& ui) {
    Ui* u = &ui;
    refreshSidebar(ui);
    MenuOption option = MenuOption::Vertical();
    const auto selectSection = [u] {
        const std::size_t index = static_cast<std::size_t>(
            clampTo(u->sidebarSelected, 0,
                    static_cast<int>(u->sidebarSectionIds.size()) - 1));
        u->section = u->sidebarSectionIds[index];
    };
    option.on_change = selectSection;
    option.on_enter = [u, selectSection] {
        selectSection();
        if (u->content) u->content->TakeFocus();
    };
    auto roleButton = Button("Switch role (F2)", [u] { toggleRole(*u); },
                             ButtonOption::Ascii());
    auto helpButton = Button("Help (F1)", [u] {
        u->helpOpen = true;
        if (u->helpClose) u->helpClose->TakeFocus();
    }, ButtonOption::Ascii());
    auto quitButton = Button("Quit (F10)", [u] { u->quit(); },
                             ButtonOption::Ascii());
    auto menuHint = Renderer([] {
        return text("(Shift + Left)") | color(Color::Yellow);
    });
    ui.sidebarMenu =
        focusSwitch(Menu(&ui.sidebarSections, &ui.sidebarSelected, option),
                    [roleButton] { roleButton->TakeFocus(); },
                    [quitButton] { quitButton->TakeFocus(); });
    ui.sidebar = Container::Vertical({
        ui.sidebarMenu,
        roleButton,
        helpButton,
        quitButton,
        Renderer([] { return filler(); }),
        menuHint,
    });
    return ui.sidebar;
}

Component buildContent(Ui& ui) {
    ui.content = Container::Tab({
        buildOverview(ui),
        buildCatalog(ui),
        buildUsers(ui),
        buildCirculation(ui),
        buildReservations(ui),
        buildReports(ui),
    }, &ui.section);
    return ui.content;
}

Component buildRoot(Ui& ui) {
    Ui* u = &ui;
    auto body = Container::Horizontal({ui.sidebar, ui.content});
    auto bodyView = Renderer(body, [u] {
        return hbox({
                   u->sidebar->Render() | border |
                       size(WIDTH, EQUAL, kSidebarWidth),
                   u->content->Render() | border | flex,
               }) | flex;
    });
    auto frame = Renderer(bodyView, [u, bodyView] {
        return vbox({
                   headerBar(*u),
                   separator(),
                   bodyView->Render() | flex,
                   separator(),
                   footerBar(*u),
               }) | flex;
    });
    auto main = CatchEvent(frame, [u](Event event) {
        // Shift+Left returns to the section menu from anywhere in the pages.
        if (isShiftLeft(event)) {
            if (u->formOpen || u->confirmOpen || u->helpOpen ||
                u->recordActionOpen) {
                return false;
            }
            if (u->sidebarMenu) {
                refreshSidebar(*u);
                u->sidebarMenu->TakeFocus();
                return true;
            }
            return false;
        }
        // Shift+Down jumps to the first button of the current action bar.
        if (isShiftDown(event)) {
            if (u->formOpen || u->confirmOpen || u->helpOpen ||
                u->recordActionOpen) {
                return false;
            }
            Component first = u->pageActionStarts[static_cast<std::size_t>(
                clampTo(u->section, 0, 5))];
            if (first) {
                first->TakeFocus();
                return true;
            }
            return false;
        }
        // Shift+Up jumps to the search box of the four list pages.
        if (isShiftUp(event)) {
            Component search;
            if (u->section == 1) search = u->bookSearchInput;
            else if (u->section == 2) search = u->userSearchInput;
            else if (u->section == 3) search = u->recordSearchInput;
            else if (u->section == 4) search = u->holdSearchInput;
            if (search) {
                if (u->section == 3)
                    u->recordSearchCursor =
                        static_cast<int>(u->circulationSearch.size());
                search->TakeFocus();
                return true;
            }
            return false;
        }
        if (event == Event::F10) {
            u->quit();
            return true;
        }
        if (event == Event::F1) {
            if (!u->formOpen) {
                u->helpOpen = !u->helpOpen;
                // The help overlay needs a focusable child (its Close button)
                // for FTXUI to route later key events to it.
                if (u->helpOpen && u->helpClose) u->helpClose->TakeFocus();
            }
            return true;
        }
        if (event == Event::F2) {
            if (!u->formOpen && !u->helpOpen) toggleRole(*u);
            return true;
        }
        if (event == Event::Escape) {
            if (u->formOpen || u->helpOpen) return false;  // dialogs close themselves
            if (u->content && u->content->Focused()) {
                refreshSidebar(*u);
                u->sidebar->TakeFocus();
                return true;
            }
            return true;
        }
        return false;
    });
    auto withForm = Modal(main, u->formView, &u->formOpen);
    auto withConfirm = Modal(withForm, u->confirmView, &u->confirmOpen);
    auto withHelp = Modal(withConfirm, u->helpView, &u->helpOpen);
    auto withRecordAction = Modal(withHelp, u->recordActionView, &u->recordActionOpen);
    // F10 stays available even while a dialog owns the keyboard.
    return CatchEvent(withRecordAction, [u](Event event) {
        if (event == Event::F10) {
            u->quit();
            return true;
        }
        return false;
    });
}

void prepareComponents(Ui& ui) {
    ui.formView = buildForm(ui);
    ui.confirmView = buildConfirm(ui);
    ui.helpView = buildHelp(ui);
    ui.recordActionView = buildRecordAction(ui);
    ui.sidebar = buildSidebar(ui);
    ui.content = buildContent(ui);
    refreshAll(ui);
}

int runUi(Ui& ui) {
    prepareComponents(ui);
    Component root = buildRoot(ui);
    ui.quit = [] {};
    auto screen = ftxui::App::Fullscreen();
    ui.quit = screen.ExitLoopClosure();
    screen.Loop(root);
    std::cout << "Desk closed.\n";
    return 0;
}

// Render one frame without a terminal so tests can assert on the UI.
std::string renderFrame(Ui& ui, int width, int height) {
    prepareComponents(ui);
    Component root = buildRoot(ui);
    ui.quit = [] {};
    Screen screen(width, height);
    Render(screen, root->Render());
    return screen.ToString();
}

}

int App::runTui() {
    Ui ui{state_, storage_, policies_, role_, fixedDate_};
    ui.database = database_;
    return runUi(ui);
}

std::string App::renderTuiFrame(int width, int height, int section,
                               int loanFilter) {
    Ui ui{state_, storage_, policies_, role_, fixedDate_};
    ui.database = database_;
    // The preview is rendered in Admin mode so every action is visible.
    ui.role = Role::Admin;
    ui.section = clampTo(section, 0, 5);
    if (loanFilter >= 0) {
        const int clamped = clampTo(loanFilter, 0, 2);
        ui.loanFilter = clamped == 0 ? LoanFilter::Active
                        : clamped == 1 ? LoanFilter::Recent
                                       : LoanFilter::Returned;
    }
    return renderFrame(ui, width, height);
}
}
