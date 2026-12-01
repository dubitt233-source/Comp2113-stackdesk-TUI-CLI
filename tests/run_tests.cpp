// Pure C++ test driver. It links the desk library objects and checks the domain
// rules and the snapshot round-trip without needing any external runtime.
#include "app.h"
#include "desk.h"
#include "storage.h"
#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

using namespace desk;
namespace fs = std::filesystem;

namespace {
int passed = 0;
int failed = 0;

void check(bool ok, const std::string& what) {
    if (ok) {
        ++passed;
    } else {
        ++failed;
        std::cout << "FAIL " << what << '\n';
    }
}

// Strip ANSI SGR sequences so assertions can check the text of a styled frame.
std::string plainText(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\x1b' && i + 1 < text.size() && text[i + 1] == '[') {
            i += 2;
            while (i < text.size() &&
                   !((text[i] >= '@' && text[i] <= '~')))
                ++i;
            continue;
        }
        out += text[i];
    }
    return out;
}

template <class Fn>
void expectThrow(Fn fn, const std::string& what) {
    try { fn(); ++failed; std::cout << "FAIL " << what << " (no exception)\n"; }
    catch (const std::exception&) { ++passed; }
}

// Build a small desk with two books and two users for the rule tests.
State sample() {
    State s;
    s.day = Date::parse("2026-01-01");
    addBook(s, "B1", "Title One", "Author A", "An introduction.", 1);
    addBook(s, "B2", "Title Two", "Author B", "A follow up.", 3);
    addUser(s, "S1", "Student One", "s1@example.invalid", Tier::Student);
    addUser(s, "F1", "Faculty One", "f1@example.invalid", Tier::Faculty);
    return s;
}

void testDates() {
    check(Date::parse("2026-01-01").plus(14).str() == "2026-01-15", "date plus 14 days");
    check(Date::parse("2028-02-28").plus(1).str() == "2028-02-29", "leap day arithmetic");
    expectThrow([] { Date::parse("2026-02-30"); }, "reject impossible date");
    check((Date::parse("2026-01-15") - Date::parse("2026-01-01")) == 14, "date difference");
}

void testPolicy() {
    Policies p;
    check(p.get(Tier::Student).days() == 14 && p.get(Tier::Student).maxLoans() == 3
          && p.get(Tier::Student).maxRenewals() == 1, "student policy 14/3/1");
    check(p.get(Tier::Faculty).days() == 28 && p.get(Tier::Faculty).maxLoans() == 5
          && p.get(Tier::Faculty).maxRenewals() == 2, "faculty policy 28/5/2");
}

void testCatalog() {
    State s = sample();
    check(listBooks(s, "title one").size() == 1, "search by title");
    check(listBooks(s, "author b").size() == 1, "search by author");
    check(listBooks(s, "introduction").size() == 1, "search by brief text");
    const BookRow row = bookRow(s, s.books.at("B2"));
    check(row.available == 3 && row.onLoan == 0 && row.waiting == 0, "book counts on a fresh title");
    expectThrow([&] { addBook(s, "B1", "Dup", "X", "", 1); }, "reject duplicate book id");
    editBook(s, "B1", "Renamed", "Author A", "New brief.", 2);
    check(s.books.at("B1").title == "Renamed" && s.books.at("B1").brief == "New brief."
          && s.books.at("B1").copies == 2, "edit book keeps brief");
    setTopics(s, "B1", "c++, testing");
    check(topicList(s.books.at("B1").topics) == "c++,testing", "topics normalised");
}

void testBorrowReturn() {
    State s = sample();
    Policies rules;
    borrowBook(s, rules, "B1", "S1");
    check(s.loans.size() == 1 && s.loans[0].due.str() == "2026-01-15", "student borrow due 14 days");
    check(bookRow(s, s.books.at("B1")).available == 0, "no copies left after borrow");
    expectThrow([&] { borrowBook(s, rules, "B1", "S1"); }, "cannot borrow the same title twice");
    borrowBook(s, rules, "B2", "F1");
    check(s.loans.back().due.str() == "2026-01-29", "faculty borrow due 28 days");
    returnBook(s, "B1", "S1");
    check(bookRow(s, s.books.at("B1")).available == 1, "copy free again after return");
    expectThrow([&] { returnBook(s, "B1", "S1"); }, "cannot return a closed loan");
}

// Same-day returns must keep a stable, log-based order: the Show Record jump
// relies on userHistory and allLoans agreeing on the row sequence.
void testSameDayReturnOrder() {
    State s = sample();
    Policies rules;
    borrowBook(s, rules, "B1", "S1");
    borrowBook(s, rules, "B2", "S1");
    returnBook(s, "B1", "S1");
    returnBook(s, "B2", "S1");
    const std::vector<LoanRow> first = userHistory(s, "S1");
    const std::vector<LoanRow> second = userHistory(s, "S1");
    bool same = first.size() == second.size();
    for (std::size_t i = 0; same && i < first.size(); ++i)
        same = first[i].seq == second[i].seq && first[i].book == second[i].book;
    check(same, "userHistory order is deterministic");
    check(first.size() == 2 && first[0].book == "B2" && first[1].book == "B1",
          "same-day returns follow the loan log");
    std::vector<std::string> allClosed;
    for (const LoanRow& row : allLoans(s))
        if (row.closed) allClosed.push_back(row.book);
    check(allClosed == std::vector<std::string>{"B2", "B1"},
          "allLoans agrees with userHistory on same-day returns");
}

// Admin edits: a book id can change and every loan follows it; books and users
// can be deleted only when no active loan or hold depends on them.
void testAdminEdits() {
    State s = sample();
    Policies rules;
    updateBook(s, "B2", "ZZ900", "New Two", "Writer", "Brief", 3,
               "c++, testing");
    check(!s.books.count("B2") && s.books.count("ZZ900"),
          "edit book can change the book id");
    check(s.books.at("ZZ900").title == "New Two" &&
              s.books.at("ZZ900").topics.size() == 2,
          "edit book updates fields and topics together");
    State loan = sample();
    borrowBook(loan, rules, "B1", "S1");
    updateBook(loan, "B1", "AA111", "Title One", "Author A",
               "An introduction.", 1, "");
    check(loan.loans.at(0).book == "AA111" &&
              userHistory(loan, "S1").at(0).book == "AA111",
          "renaming a book rewrites loan references");
    State erased = sample();
    addBook(erased, "ZZ999", "Temporary", "Writer", "", 1);
    deleteBook(erased, "ZZ999");
    check(!erased.books.count("ZZ999"), "delete book removes the title");
    expectThrow([&] {
        State x = sample();
        borrowBook(x, rules, "B1", "S1");
        deleteBook(x, "B1");
    }, "cannot delete a book with an active loan");
    State noUser = sample();
    deleteUser(noUser, "S1");
    check(!noUser.users.count("S1"), "delete user removes the reader");
    expectThrow([&] {
        State x = sample();
        borrowBook(x, rules, "B1", "S1");
        deleteUser(x, "S1");
    }, "cannot delete a user with an open loan");
    expectThrow([&] {
        State x = sample();
        borrowBook(x, rules, "B1", "F1");
        reserve(x, "B1", "S1");
        deleteUser(x, "S1");
    }, "cannot delete a user with a reservation");
}

void testDeleteLoan() {
    State open = sample();
    Policies rules;
    borrowBook(open, rules, "B1", "S1");
    std::vector<LoanRow> rows = allLoans(open);
    deleteLoan(open, static_cast<std::size_t>(rows.front().seq));
    check(open.loans.empty() && bookRow(open, open.books.at("B1")).available == 1,
          "delete loan removes the record and frees the copy");
    State queued = sample();
    borrowBook(queued, rules, "B1", "F1");
    reserve(queued, "B1", "S1");
    rows = allLoans(queued);
    deleteLoan(queued, static_cast<std::size_t>(rows.front().seq));
    check(!queueOf(queued, "B1").empty() && queueOf(queued, "B1").front().ready,
          "deleting an open loan offers the waiting reader");
    State closed = sample();
    borrowBook(closed, rules, "B1", "S1");
    returnBook(closed, "B1", "S1");
    rows = allLoans(closed);
    deleteLoan(closed, static_cast<std::size_t>(rows.front().seq));
    check(closed.loans.empty(), "delete a closed loan record permanently");
}

void testInvalidLoans() {
    State s = sample();
    Policies rules;
    borrowBook(s, rules, "B1", "S1");
    Date floor;
    check(latestActivityDate(s, floor) && floor == s.day,
          "the borrow date becomes the earliest allowed desk date");
    expectThrow([&] { advanceDay(s, Date::parse("2025-12-31")); },
                "cannot move the desk date before recorded activity");
    advanceDay(s, Date::parse("2026-01-05"));
    check(s.day.str() == "2026-01-05", "the desk can move forward");
    advanceDay(s, Date::parse("2026-01-01"));
    check(s.day.str() == "2026-01-01", "the desk can return to the floor date");
    State guard = sample();
    borrowBook(guard, rules, "B1", "S1");
    guard.day = Date::parse("2025-12-31");
    expectThrow([&] { returnBook(guard, "B1", "S1"); },
                "cannot return a loan dated in the future");
    expectThrow([&] { renewLoan(guard, rules, "B1", "S1"); },
                "cannot renew a loan dated in the future");
    const Date today = Date::parse("2026-01-10");
    check(loanIsInvalid(
              Loan{"B1", "S1", Tier::Student, today.plus(1), today.plus(15), 0,
                   false, Date(), LoanTerms{14, 3, 1, true}, Date(), false},
              today),
          "a loan issued in the future is invalid");
    check(loanIsInvalid(
              Loan{"B1", "S1", Tier::Student, today, today.plus(-1), 0, false,
                   Date(), LoanTerms{14, 3, 1, true}, Date(), false},
              today),
          "a due date before the issue date is invalid");
    check(loanIsInvalid(
              Loan{"B1", "S1", Tier::Student, today, today.plus(14), 0, true,
                   today.plus(-1), LoanTerms{14, 3, 1, true}, Date(), false},
              today),
          "a return before the issue date is invalid");
    check(loanIsInvalid(
              Loan{"B1", "S1", Tier::Student, today.plus(-5), today.plus(9), 0,
                   true, today.plus(1), LoanTerms{14, 3, 1, true}, Date(), false},
              today),
          "a return recorded in the future is invalid");
    check(!loanIsInvalid(
              Loan{"B1", "S1", Tier::Student, today.plus(-20), today.plus(-6),
                   0, true, today, LoanTerms{14, 3, 1, true}, Date(), false},
              today),
          "a late but chronological return is valid");
    State removed = sample();
    borrowBook(removed, rules, "B1", "S1");
    removed.day = Date::parse("2025-12-31");
    deleteLoan(removed, 0);
    check(removed.loans.empty() &&
              bookRow(removed, removed.books.at("B1")).available == 1,
          "Delete record removes an invalid loan and frees the copy");
}

// With the date floor in place, arbitrary mixes of accepted actions and date
// moves must never produce a loan whose stored dates are impossible.
void testDateTravelInvariant() {
    State s = sample();
    Policies rules;
    bool valid = true;
    bool floorHeld = true;
    int accepted = 0;
    unsigned state = 12345u;
    for (int step = 0; step < 400 && valid && floorHeld; ++step) {
        state = state * 1103515245u + 12345u;
        const int action = static_cast<int>((state >> 16) % 4u);
        bool did = false;
        try {
            if (action == 0) {
                const char* books[] = {"B1", "B2"};
                const char* users[] = {"S1", "F1"};
                borrowBook(s, rules, books[(state >> 8) % 2u],
                           users[(state >> 12) % 2u]);
            } else if (action == 1) {
                returnBook(s, (state >> 8) % 2u ? "B1" : "B2",
                           (state >> 12) % 2u ? "S1" : "F1");
            } else if (action == 2) {
                renewLoan(s, rules, (state >> 8) % 2u ? "B1" : "B2",
                          (state >> 12) % 2u ? "S1" : "F1");
            } else {
                const int delta = static_cast<int>((state >> 8) % 21u) - 10;
                advanceDay(s, s.day.plus(delta));
            }
            did = true;
        } catch (const std::exception&) {
            // Rejected operations are expected; the state must stay valid.
        }
        if (did) ++accepted;
        for (const Loan& loan : s.loans)
            if (loanIsInvalid(loan, s.day)) valid = false;
        Date floor;
        if (latestActivityDate(s, floor) && s.day < floor) floorHeld = false;
    }
    check(valid && accepted > 20,
          "random date/action sequence never creates an invalid loan");
    check(floorHeld, "the desk date never falls below the activity floor");
}

void testLoanLimit() {
    State s = sample();
    Policies rules;
    addBook(s, "B3", "Third", "Author C", "", 1);
    addBook(s, "B4", "Fourth", "Author D", "", 1);
    borrowBook(s, rules, "B1", "S1");
    borrowBook(s, rules, "B2", "S1");
    borrowBook(s, rules, "B3", "S1");
    expectThrow([&] { borrowBook(s, rules, "B4", "S1"); }, "student capped at three titles");
}

void testRenewal() {
    State s = sample();
    Policies rules;
    borrowBook(s, rules, "B1", "S1");
    s.day = Date::parse("2026-01-12");  // 3-day window opens for a 15 Jan due date
    renewLoan(s, rules, "B1", "S1");
    const Loan& l = s.loans[0];
    check(l.renewals == 1 && l.issued.str() == "2026-01-01" &&
              l.due.str() == "2026-01-26" && l.renewed &&
              l.renewedOn.str() == "2026-01-12",
          "renewal uses the window and preserves the issue date");
    expectThrow([&] { renewLoan(s, rules, "B1", "S1"); },
                "cannot renew twice on the same day");
    s.day = Date::parse("2026-01-13");
    expectThrow([&] { renewLoan(s, rules, "B1", "S1"); },
                "student renewal limit is one");
}

void testTitleRules() {
    State shortLoan = sample();
    Policies rules;
    shortLoan.books.at("B1").rules = TitleRules{0, true, true};
    borrowBook(shortLoan, rules, "B1", "S1");
    check(shortLoan.loans[0].due.str() == "2026-01-08",
          "short loan is seven days for a student");
    shortLoan.day = Date::parse("2026-01-04");
    expectThrow([&] { renewLoan(shortLoan, rules, "B1", "S1"); },
                "short-loan renewal window opens three days before due");
    shortLoan.day = Date::parse("2026-01-05");
    renewLoan(shortLoan, rules, "B1", "S1");
    check(shortLoan.loans[0].due.str() == "2026-01-12",
          "short-loan renewal uses the saved seven-day period");

    State limited = sample();
    limited.books.at("B2").rules = TitleRules{14, false, true};
    borrowBook(limited, rules, "B2", "F1");
    check(limited.loans[0].due.str() == "2026-01-15",
          "title limit shortens a faculty loan to 14 days");

    State frozen = sample();
    frozen.books.at("B1").rules = TitleRules{0, false, false};
    borrowBook(frozen, rules, "B1", "S1");
    frozen.day = Date::parse("2026-01-12");
    expectThrow([&] { renewLoan(frozen, rules, "B1", "S1"); },
                "non-renewable title rejects renewal inside the window");
}

void testOverdue() {
    State s = sample();
    Policies rules;
    borrowBook(s, rules, "B1", "S1");
    s.day = Date::parse("2026-01-20"); // past the 2026-01-15 due date
    expectThrow([&] { borrowBook(s, rules, "B2", "S1"); }, "overdue blocks a new borrow");
    expectThrow([&] { renewLoan(s, rules, "B1", "S1"); }, "overdue blocks a renewal");
    // Another user is unaffected by this user's overdue loan.
    borrowBook(s, rules, "B2", "F1");
    check(true, "one user's overdue never blocks another user");
}

void testReservations() {
    State s = sample();
    Policies rules;
    borrowBook(s, rules, "B1", "F1");   // B1 has one copy, now out
    reserve(s, "B1", "S1");
    check(queueOf(s, "B1").size() == 1, "queue entry added when no copy is free");
    expectThrow([&] { reserve(s, "B1", "S1"); }, "no duplicate queue entry");
    returnBook(s, "B1", "F1");
    const std::vector<HoldRow> queue = queueOf(s, "B1");
    check(queue.size() == 1 && queue[0].ready, "returned copy is offered to the queue head");
    State stale = sample();
    borrowBook(stale, rules, "B1", "F1");
    reserve(stale, "B1", "S1");
    returnBook(stale, "B1", "F1");
    stale.books.at("B1").holds[0].ready = false;
    check(reconcileReservations(stale) == 1 &&
              queueOf(stale, "B1")[0].ready,
          "refresh offers a free copy to a stale waiting queue");
    check(reconcileReservations(stale) == 0,
          "refresh is idempotent when no queue needs an offer");
    // The offer expires after three days and moves to the next waiting user.
    addUser(s, "S2", "Student Two", "s2@example.invalid", Tier::Student);
    reserve(s, "B1", "S2");
    s.day = Date::parse("2026-01-04");
    const int expired = advanceDay(s, s.day);
    check(expired == 1 && queueOf(s, "B1").size() == 1 && queueOf(s, "B1")[0].user == "S2"
          && queueOf(s, "B1")[0].ready, "expired offer moves to the next waiting user");
}

void testStorage(const fs::path& folder) {
    const fs::path db = folder / "roundtrip.db";
    {
        Storage storage(db);
        State s = storage.load(Date::parse("2026-01-01"));
        addBook(s, "B1", "Stored", "Author", "Kept brief.", 2, 14, false, true);
        addUser(s, "S1", "Reader", "r@example.invalid", Tier::Student);
        Policies rules;
        borrowBook(s, rules, "B1", "S1");
        storage.save(s);
    }
    {
        Storage storage(db);
        const State s = storage.load(Date::parse("2026-01-01"));
        check(s.books.count("B1") == 1 && s.books.at("B1").brief == "Kept brief.", "brief round-trips");
        check(s.users.count("S1") == 1 && s.users.at("S1").tier == Tier::Student, "user round-trips");
        check(s.loans.size() == 1 && s.loans[0].user == "S1", "loan round-trips");
        check(s.books.at("B1").rules.longLimit == 14 &&
                  s.loans[0].terms.periodDays == 14 &&
                  s.loans[0].terms.renewalWindowDays == 3,
              "title rules and loan terms round-trip");
        check(s.users.at("S1").name == "Reader", "user name round-trips");
    }
}

// The desk keeps a lock directory next to the snapshot. A process that was
// killed (closing the terminal window is the usual cause) leaves that directory
// behind; it must be recovered instead of blocking every later run, while a
// lock held by a running process must still be refused.
void testLocks(const fs::path& folder) {
    const fs::path db = folder / "locked.db";
    const fs::path lock = fs::path(db.string() + ".lock");

    fs::create_directories(lock);
    {
        Storage storage(db);
        const State s = storage.load(Date::parse("2026-01-01"));
        check(s.books.empty(), "a stale lock directory is recovered");
    }
    check(!fs::exists(lock), "the lock directory is removed when the desk closes");

    {
        Storage first(db);
        expectThrow([&] { Storage second(db); }, "a lock held by a live process is refused");
        check(fs::exists(lock), "a refused attempt leaves the live lock in place");
    }
}

void testReports() {
    State s = sample();
    Policies rules;
    borrowBook(s, rules, "B1", "S1");
    const std::string user = userCsv(s, "S1");
    check(user.find("book_id,user_id,tier") != std::string::npos, "user report has a header");
    check(user.find("\"B1\",\"S1\",STUDENT") != std::string::npos, "user report lists the loan");
    const std::string all = allUsersCsv(s);
    check(all.find("B1") != std::string::npos, "all-users report lists the loan");
    const std::string inventory = inventoryCsv(s);
    check(inventory.find("book_id,title,author") != std::string::npos, "inventory report header");
    check(inventory.find("B2") != std::string::npos, "inventory lists a title");
    State stats = sample();
    borrowBook(stats, rules, "B1", "S1");
    stats.day = Date::parse("2026-01-12");
    renewLoan(stats, rules, "B1", "S1");
    stats.day = Date::parse("2026-01-30");
    returnBook(stats, "B1", "S1");
    const std::vector<UserSummaryRow> rows = userSummaries(stats);
    const UserSummaryRow* s1 = nullptr;
    for (const UserSummaryRow& row : rows)
        if (row.id == "S1") s1 = &row;
    check(s1 != nullptr && s1->borrowed == 1 && s1->renewals == 1 &&
              s1->returned == 1 && s1->lateReturned == 1,
          "all-users summary counts borrows, renewals and late returns");
    const std::string summaryCsv = userSummaryCsv(stats);
    check(summaryCsv.find("user,tier,borrowed,renewals,returned,late_returned") !=
                  std::string::npos &&
              summaryCsv.find("\"Student One (S1)\",STUDENT,1,1,1,1") !=
                  std::string::npos,
          "all-users CSV mirrors the summary tab");
    check(reportFileName(0, "S01") == "report_S01.csv",
          "individual report default path uses the reader id");
    check(reportFileName(1, "") == "report_all_users.csv",
          "All users report default path");
    check(reportFileName(2, "") == "report_inventory.csv",
          "Inventory report default path");
    check(reportFileName(0, "bad/id") == "report_bad_id.csv",
          "report default path sanitizes the reader id");
}

void testIdFormats() {
    bool bookOk = true;
    try { requireBookIdFormat("BK101"); } catch (...) { bookOk = false; }
    bool badBook = false;
    try { requireBookIdFormat("BK10"); } catch (...) { badBook = true; }
    check(bookOk && badBook, "shared book id format accepts BK101 and rejects BK10");
    bool userOk = true;
    try { requireUserIdFormat("S01"); } catch (...) { userOk = false; }
    bool badUser = false;
    try { requireUserIdFormat("S1"); } catch (...) { badUser = true; }
    check(userOk && badUser, "shared user id format accepts S01 and rejects S1");
}

void testDemoSeed() {
    State s;
    s.day = Date::parse("2026-11-01");
    seedDemoData(s);
    check(s.books.size() == 10 && s.users.size() == 8,
          "demo seed has ten books and eight readers");
    check(s.loans.size() == 12, "demo seed has seven open and five closed loans");
    const auto active = std::count_if(
        s.loans.begin(), s.loans.end(), [](const Loan& loan) { return !loan.closed; });
    check(active == 7, "demo seed has seven open loans");
    const int holds = static_cast<int>(queueOf(s, "BK532").size() +
                                       queueOf(s, "BK816").size());
    check(holds == 3 && queueOf(s, "BK816")[0].ready,
          "demo seed has three reservations with one ready pickup");
    check(s.books.at("BK950").holds.empty() &&
              std::none_of(s.loans.begin(), s.loans.end(),
                           [](const Loan& loan) { return loan.book == "BK950"; }),
          "demo seed leaves BK950 as an empty-state title");
}

void testCsvEscaping() {
    const std::string out = inventoryCsv(sample());
    check(out.find("\"Title One\"") != std::string::npos, "csv quotes text fields");
}

// The full-screen interface is rendered headlessly: no terminal, no keyboard,
// just the same component tree the interactive loop draws. These checks catch a
// broken layout, a missing section or a crash in the presentation layer.
void testTuiFrame(const fs::path& folder) {
    App::Options options;
    options.database = (folder / "tui.db").string();
    options.seed = true;
    App app(options);
    const std::string overview = app.renderTuiFrame(110, 34, 0);
    check(overview.find("StackDesk") != std::string::npos, "TUI overview frame has the header");
    check(overview.find("Library overview") != std::string::npos, "TUI overview frame has the dashboard heading");
    check(overview.find("Catalog titles") != std::string::npos, "TUI overview frame has the metric cards");
    check(overview.find("Catalog at a glance") != std::string::npos &&
              overview.find("Pickup queue") != std::string::npos,
          "TUI overview frame has the selectable dashboard panels");
    check(overview.find("Page 1/1 · 2 titles") != std::string::npos,
          "TUI overview pickup queue shows its page indicator");
    const std::string tallOverview = app.renderTuiFrame(170, 44, 0);
    check(tallOverview.find("Loan length and limits depend on the reader's tier") !=
              std::string::npos,
          "TUI overview explains the loan policies for newcomers");
    check(overview.find("(Shift + Left)") != std::string::npos,
          "TUI sidebar shows the Shift+Left hint");
    const std::size_t shiftLeftHint = overview.find("(Shift + Left)");
    const bool ansiColour = overview.find("\x1b[33m") != std::string::npos;
    const std::size_t shiftLeftColour =
        shiftLeftHint == std::string::npos
            ? std::string::npos
            : overview.rfind("\x1b[33m", shiftLeftHint);
    check(shiftLeftHint != std::string::npos &&
              (!ansiColour || (shiftLeftColour != std::string::npos &&
                               shiftLeftHint - shiftLeftColour < 32)),
          "TUI Shift+Left hint is orange");
    check(overview.size() > 1500, "TUI frame is a full screen");
    const std::string catalog = app.renderTuiFrame(110, 34, 1);
    check(catalog.find("Search") != std::string::npos, "TUI catalog frame has the search box");
    check(catalog.find("(Shift + Up)") != std::string::npos,
          "TUI catalog search row shows the Shift+Up hint");
    check(catalog.find("(Shift+Down)") != std::string::npos,
          "TUI catalog action bar shows the Shift+Down hint");
    check(catalog.find("Add book") != std::string::npos,
          "TUI catalog has an Add book button");
    check(catalog.find("Delete book") != std::string::npos,
          "TUI catalog has a Delete book button");
    check(catalog.find("Rules") != std::string::npos &&
              catalog.find("Long loan") != std::string::npos,
          "TUI catalog detail shows title lending rules");
    check(catalog.find("Clear search") == std::string::npos &&
              catalog.find("Edit topics") == std::string::npos,
          "TUI catalog drops Clear search and Edit topics");
    const std::string users = app.renderTuiFrame(160, 34, 2);
    check(users.find("Delete user") != std::string::npos,
          "TUI users page has a Delete user button");
    const std::size_t addUser = users.find("Add user");
    const std::size_t editUser = users.find("Edit user");
    check(addUser != std::string::npos && editUser != std::string::npos &&
              addUser < editUser,
          "Users action bar puts Add user before Edit user");
    const std::string circulation = app.renderTuiFrame(160, 34, 3);
    check(circulation.find("Delete record") != std::string::npos,
          "TUI circulation has a Delete record button");
    check(catalog.find("Reservations") != std::string::npos, "TUI frame has the section menu");
    const std::string reservations = app.renderTuiFrame(110, 34, 4);
    check(reservations.find("search title, author, id or topic") != std::string::npos,
          "TUI reservations frame has the search box");
    check(reservations.find("(Shift + Up)") != std::string::npos,
          "TUI reservations search row shows the Shift+Up hint");
    check(reservations.find("Pick a title to see its FIFO reservation queue.") !=
              std::string::npos,
          "TUI reservations frame keeps the hint below the buttons");
    const std::string reports = app.renderTuiFrame(170, 40, 5);
    check(reports.find("Individual user") != std::string::npos &&
              reports.find("All users") != std::string::npos &&
              reports.find("Inventory") != std::string::npos &&
              reports.find("Download") != std::string::npos,
          "Reports frame has the three tabs and the Download button");
    check(reports.find("Search") != std::string::npos &&
              reports.find("Taylor Lee") != std::string::npos,
          "Reports Individual tab has the user search and list");
    bool refreshEverywhere = true;
    for (int section = 0; section <= 4; ++section)
        if (app.renderTuiFrame(170, 44, section).find("Refresh") ==
            std::string::npos)
            refreshEverywhere = false;
    check(refreshEverywhere,
          "every page except Reports has a Refresh button");
    check(reports.find("Refresh") == std::string::npos,
          "Reports has no Refresh button");
    check(tallOverview.find("Reset demo data") != std::string::npos,
          "Admin Overview has a Reset demo data button");
    check(reports.find("Reset demo data") == std::string::npos,
          "Reports has no Reset demo data button");
}

// The circulation register must show titles, reader names and both dates, and
// must put overdue loans before loans that are merely on time.
void testTuiCirculation(const fs::path& folder) {
    const fs::path db = folder / "circulation.db";
    {
        App::Options options;
        options.database = db.string();
        options.seed = true;
        options.hasDate = true;
        options.day = Date::parse("2026-11-01");
        App app(options);
    }
    {
        Storage storage(db);
        State s = storage.load(Date::parse("2026-11-01"));
        advanceDay(s, Date::parse("2026-11-20"));
        returnBook(s, "BK101", "S01");  // late return on 2026-11-20
        returnBook(s, "BK645", "F02");  // second return on the same day
        storage.save(s);
    }
    App::Options options;
    options.database = db.string();
    App app(options);
    const std::string frame = app.renderTuiFrame(170, 34, 3);
    check(frame.find("Database Design") != std::string::npos,
          "circulation frame shows book titles");
    check(frame.find("Jamie Ho") != std::string::npos,
          "circulation frame shows reader names");
    check(frame.find("5d overdue") != std::string::npos,
          "circulation frame shows how many days a loan is overdue");
    const std::size_t late = frame.find("5d overdue");
    const std::size_t onTime = frame.find("due in 8d");
    check(late != std::string::npos && onTime != std::string::npos && late < onTime,
          "circulation frame sorts overdue before on-time loans");
    check(frame.find("Database Design (BK532)") != std::string::npos &&
              frame.find("Jamie Ho (S02)") != std::string::npos,
          "circulation frame shows book and reader ids after the names");
    check(frame.find("Active") != std::string::npos &&
              frame.find("Recent") != std::string::npos &&
              frame.find("Returned") != std::string::npos,
          "circulation frame has the Active/Recent/Returned buttons");
    check(frame.find("book or reader") != std::string::npos,
          "circulation frame has the record search box");
    check(frame.find("Reset Time") != std::string::npos,
          "circulation frame has the Reset Time button");
    check(frame.find("Overdue · 3") != std::string::npos &&
              frame.find("On loan · 2") != std::string::npos,
          "circulation Active view has foldable Overdue and On loan groups");

    const std::string recent = app.renderTuiFrame(120, 34, 3, 1);
    check(recent.find("Newest borrow first") != std::string::npos,
          "circulation Recent view explains its ordering");
    const std::size_t recentLater = recent.find("Database Design");
    const std::size_t recentEarlier = recent.find("Data Structures");
    check(recentLater != std::string::npos && recentEarlier != std::string::npos &&
              recentLater < recentEarlier,
          "circulation Recent view puts a later same-day checkout on top");

    const std::string returned = app.renderTuiFrame(120, 34, 3, 2);
    check(returned.find("Newest return first") != std::string::npos,
          "circulation Returned view explains its ordering");
    const std::size_t returnedLater = returned.find("Operating Systems");
    const std::size_t returnedEarlier = returned.find("Practical C++");
    check(returnedLater != std::string::npos && returnedEarlier != std::string::npos &&
              returnedLater < returnedEarlier,
          "circulation Returned view puts a later same-day return on top");
}

// The Active view keeps both foldable group titles visible even with no loans.
void testTuiEmptyCirculation(const fs::path& folder) {
    App::Options options;
    options.database = (folder / "empty-circ.db").string();
    App app(options);
    const std::string frame = app.renderTuiFrame(120, 34, 3, 0);
    check(frame.find("Overdue · 0") != std::string::npos,
          "empty Active view still shows the Overdue group");
    check(frame.find("On loan · 0") != std::string::npos,
          "empty Active view still shows the On loan group");
}

// The Users loan history must show the complete status, not "Retur...".
void testTuiUserHistory(const fs::path& folder) {
    const fs::path db = folder / "user-history.db";
    {
        App::Options options;
        options.database = db.string();
        options.seed = true;
        options.hasDate = true;
        options.day = Date::parse("2026-11-01");
        App app(options);
    }
    {
        Storage storage(db);
        State s = storage.load(Date::parse("2026-11-01"));
        advanceDay(s, Date::parse("2026-11-20"));
        returnBook(s, "BK202", "F01");
        reserve(s, "BK532", "F01");
        storage.save(s);
    }
    App::Options options;
    options.database = db.string();
    App app(options);
    const std::string frame = app.renderTuiFrame(170, 40, 2);
    check(plainText(frame).find("Returned 2026-11-20") != std::string::npos,
          "users loan history shows the complete return status");
    check(frame.find("Rnw = renewals taken") != std::string::npos,
          "users loan history explains the Rnw column");
    check(frame.find("Currently borrowed · 0") != std::string::npos,
          "users loan history has a foldable Currently borrowed group");
    check(frame.find("Past loans · 2") != std::string::npos,
          "users loan history has a foldable Past loans group");
    const std::size_t header = frame.find("Borrowed");
    check(header != std::string::npos && frame.find("Borrowed", header + 1) ==
                                            std::string::npos,
          "users loan history prints the column labels only once");
    check(frame.find("Current reservation · 1") != std::string::npos,
          "users detail has a foldable Current reservation group");
    check(frame.find("Current Position") == std::string::npos,
          "the reservation rows use the shared Status column");
    check(frame.find("BK532") != std::string::npos,
          "the reservation group lists the reserved book id");
    check(frame.find("queue position 3") != std::string::npos,
          "the reservation Status column spells out the queue position");
}
}

void testTuiQueueDetail(const fs::path& folder) {
    const fs::path db = folder / "queue-detail.db";
    {
        State s;
        s.day = Date::parse("2026-11-01");
        addBook(s, "BK532", "Database Design", "Nora Bennett", "", 1);
        addUser(s, "S02", "Jamie Ho", "jamie@example.invalid", Tier::Student);
        addUser(s, "S04", "Riley Tsang", "riley@example.invalid", Tier::Student);
        Policies rules;
        borrowBook(s, rules, "BK532", "S02");
        reserve(s, "BK532", "S04");
        Storage storage(db.string());
        storage.save(s);
    }
    App::Options options;
    options.database = db.string();
    options.hasDate = true;
    options.day = Date::parse("2026-11-01");
    App app(options);
    const std::string frame = app.renderTuiFrame(170, 40, 4);
    check(frame.find("Available 0") != std::string::npos,
          "Reservations shows Available 0 in the detail");
    check(frame.find("Copies 1 total") != std::string::npos,
          "Reservations shows the total copy count");
    check(frame.find("Waiting 1") != std::string::npos,
          "Reservations shows the waiting count");
    check(frame.find("# User") != std::string::npos,
          "Reservations queue header separates # and User");
    const bool ansiColour = frame.find("\x1b[33m") != std::string::npos;
    const std::size_t available = frame.find("Available 0");
    const std::size_t waiting = frame.find("Waiting 1");
    const bool red = available != std::string::npos &&
                     frame.rfind("\x1b[31m", available) != std::string::npos &&
                     available - frame.rfind("\x1b[31m", available) < 32;
    const bool magenta = waiting != std::string::npos &&
                         frame.rfind("\x1b[35m", waiting) != std::string::npos &&
                         waiting - frame.rfind("\x1b[35m", waiting) < 32;
    check(!ansiColour || (red && magenta),
          "Reservations tints Available red and Waiting magenta");
}

void testTuiInvalidLoans(const fs::path& folder) {
    const fs::path db = folder / "invalid-loans.db";
    {
        State s;
        s.day = Date::parse("2026-01-01");
        addBook(s, "BK100", "Future Book", "Writer", "", 1);
        addBook(s, "BK200", "Future Return", "Writer", "", 1);
        addUser(s, "S01", "Reader One", "one@example.invalid", Tier::Student);
        addUser(s, "S02", "Reader Two", "two@example.invalid", Tier::Student);
        s.loans.push_back(Loan{"BK100", "S01", Tier::Student,
                               Date::parse("2026-01-05"),
                               Date::parse("2026-01-19"), 0, false, Date(),
                               LoanTerms{14, 3, 1, true}, Date(), false});
        s.loans.push_back(Loan{"BK200", "S02", Tier::Student,
                               Date::parse("2025-12-20"),
                               Date::parse("2026-01-03"), 0, true,
                               Date::parse("2026-01-05"),
                               LoanTerms{14, 3, 1, true}, Date(), false});
        Storage storage(db.string());
        storage.save(s);
    }
    App::Options options;
    options.database = db.string();
    options.hasDate = true;
    options.day = Date::parse("2026-01-01");
    App app(options);
    const std::string active = app.renderTuiFrame(170, 40, 3);
    check(active.find("Invalid (due to set date)") != std::string::npos,
          "Circulation marks a future loan as Invalid");
    check(active.find("Remove Invalid") == std::string::npos,
          "Circulation no longer has a Remove Invalid button");
    const std::string returned = app.renderTuiFrame(170, 40, 3, 2);
    check(plainText(returned).find("Returned 2026-01-05 (invalid)") !=
              std::string::npos,
          "Returned marks a future return as invalid");
    const bool ansiColour = active.find("\x1b[33m") != std::string::npos;
    const bool purple = active.find("\x1b[35m") != std::string::npos &&
                        returned.find("\x1b[35m") != std::string::npos;
    check(!ansiColour || purple,
          "the latest recorded date is purple in Admin mode");
    const std::size_t label = active.find("Invalid (due to set date)");
    const bool red = label != std::string::npos &&
                     active.rfind("\x1b[31m", label) != std::string::npos &&
                     label - active.rfind("\x1b[31m", label) < 40;
    check(!ansiColour || red, "the Invalid status is red");
}

int main() {
    fs::path folder = fs::temp_directory_path() / "stackdesk-tests";
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    fs::create_directories(folder);

    std::cout << "StackDesk tests\n";
    testDates();
    testPolicy();
    testCatalog();
    testBorrowReturn();
    testSameDayReturnOrder();
    testAdminEdits();
    testDeleteLoan();
    testInvalidLoans();
    testDateTravelInvariant();
    testLoanLimit();
    testRenewal();
    testTitleRules();
    testOverdue();
    testReservations();
    testStorage(folder);
    testLocks(folder);
    testReports();
    testDemoSeed();
    testIdFormats();
    testCsvEscaping();
    testTuiFrame(folder);
    testTuiCirculation(folder);
    testTuiEmptyCirculation(folder);
    testTuiUserHistory(folder);
    testTuiQueueDetail(folder);
    testTuiInvalidLoans(folder);

    fs::remove_all(folder, ignored);
    std::cout << passed << " passed, " << failed << " failed\n";
    return failed == 0 ? 0 : 1;
}
