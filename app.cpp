#include "app.h"
#include "desk.h"
#include "tui.h"
#include <algorithm>
#include <iostream>
#include <sstream>
namespace desk {
namespace {
const std::string kRule = "--------------------------------------------------------------------------";
std::string trim(const std::string& s) {
    const std::size_t first = s.find_first_not_of(" \t");
    if (first == std::string::npos) return "";
    const std::size_t last = s.find_last_not_of(" \t");
    return s.substr(first, last - first + 1);
}
}

App::App(const Options& options)
    : storage_(options.database),
      state_(storage_.load(options.hasDate ? options.day : Date::today())),
      role_(Role::User), fixedDate_(options.hasDate), database_(options.database) {
    if (fixedDate_) require(!(options.day < state_.day), "--date is earlier than the saved desk date");
    if (options.seed && state_.books.empty() && state_.users.empty()) seedDemo();
}

// Fictional records for the demo, used by --seed on an empty database and by
// `make demo`. Ten titles and eight readers tell a small story: overdue and
// due-soon loans, late and renewed history, waiting queues, and a ready pickup
// that expires tomorrow. Dates are relative to the desk date.
void App::seedDemo() {
    const Date today = state_.day;
    addBook(state_, "BK101", "Practical C++", "Ana Reed",
            "A hands-on introduction to modern C++ for newcomers.", 2);
    addBook(state_, "BK202", "Data Structures", "Jun Wu",
            "Arrays, linked lists, trees and hash tables with exercises.", 2);
    addBook(state_, "BK314", "Computer Systems", "Maya Patel",
            "From bits and memory to processes and the operating system.", 1);
    addBook(state_, "BK410", "Algorithms in Practice", "Lena Torres",
            "Greedy, divide and conquer, and dynamic programming patterns.", 2);
    addBook(state_, "BK532", "Database Design", "Nora Bennett",
            "Relational modelling, normal forms and practical SQL.", 1);
    addBook(state_, "BK645", "Operating Systems", "Ethan Cole",
            "Processes, scheduling, virtual memory and file systems.", 1);
    addBook(state_, "BK708", "Software Engineering", "Priya Nair",
            "Requirements, testing, version control and team delivery.", 2);
    addBook(state_, "BK816", "Discrete Mathematics", "Iris Feng",
            "Sets, logic, proofs, relations and counting for computer science.", 1);
    addBook(state_, "BK903", "Human-Computer Interaction", "Owen Park",
            "Usability, interaction design, accessibility and evaluation.", 2);
    addBook(state_, "BK950", "Compiler Construction", "Ruth Imani",
            "Lexing, parsing, type checking and code generation.", 1);
    setTopics(state_, "BK101", "c++, programming, beginner");
    setTopics(state_, "BK202", "data structures, algorithms, programming");
    setTopics(state_, "BK314", "computer architecture, systems");
    setTopics(state_, "BK410", "algorithms, problem solving, programming");
    setTopics(state_, "BK532", "databases, sql");
    setTopics(state_, "BK645", "operating systems, systems, concurrency");
    setTopics(state_, "BK708", "software engineering, testing, teamwork");
    setTopics(state_, "BK816", "discrete mathematics, mathematics, logic");
    setTopics(state_, "BK903", "hci, design, usability");
    setTopics(state_, "BK950", "compiler construction, programming, systems");
    addUser(state_, "S01", "Alex Chan", "alex@example.invalid", Tier::Student);
    addUser(state_, "S02", "Jamie Ho", "jamie@example.invalid", Tier::Student);
    addUser(state_, "S03", "Morgan Lam", "morgan@example.invalid", Tier::Student);
    addUser(state_, "S04", "Riley Tsang", "riley@example.invalid", Tier::Student);
    addUser(state_, "S05", "Casey Ng", "casey@example.invalid", Tier::Student);
    addUser(state_, "S06", "Priya Shah", "priya@example.invalid", Tier::Student);
    addUser(state_, "F01", "Taylor Lee", "taylor@example.invalid", Tier::Faculty);
    addUser(state_, "F02", "Jordan Wong", "jordan@example.invalid", Tier::Faculty);

    // Relative dates keep the demo consistent whether it starts today or with
    // --date. Active loans cover overdue, due-soon and healthy states.
    const auto seedLoan = [this](const std::string& book, const std::string& user,
                                 Tier tier, Date issued, Date due, int renewals,
                                 bool closed, Date returned) {
        state_.loans.push_back(
            Loan{book, user, tier, issued, due, renewals, closed, returned});
    };
    seedLoan("BK101", "S01", Tier::Student, today.plus(-12), today.plus(2), 0,
             false, Date());
    seedLoan("BK202", "F01", Tier::Faculty, today.plus(-8), today.plus(20), 0,
             false, Date());
    seedLoan("BK314", "S03", Tier::Student, today.plus(-40), today.plus(-26), 0,
             false, Date());
    seedLoan("BK532", "S02", Tier::Student, today, today.plus(14), 0, false,
             Date());
    seedLoan("BK645", "F02", Tier::Faculty, today.plus(-3), today.plus(25), 0,
             false, Date());
    seedLoan("BK708", "S01", Tier::Student, today.plus(-12), today.plus(2), 0,
             false, Date());
    seedLoan("BK903", "F02", Tier::Faculty, today.plus(-1), today.plus(27), 0,
             false, Date());
    // Closed history covers an on-time return, a renewed loan and late returns.
    seedLoan("BK410", "S02", Tier::Student, today.plus(-60), today.plus(-46), 0,
             true, today.plus(-48));
    seedLoan("BK410", "S03", Tier::Student, today.plus(-50), today.plus(-36), 0,
             true, today.plus(-30));
    seedLoan("BK202", "S01", Tier::Student, today.plus(-66), today.plus(-52), 1,
             true, today.plus(-52));
    seedLoan("BK645", "F01", Tier::Faculty, today.plus(-49), today.plus(-21), 0,
             true, today.plus(-18));
    seedLoan("BK101", "F02", Tier::Faculty, today.plus(-104), today.plus(-76), 0,
             true, today.plus(-75));

    // BK532 has two waiting readers; BK816 has one ready pickup that expires
    // tomorrow, so advancing the desk date demonstrates offer promotion.
    Book& database = state_.books.at("BK532");
    database.holds.push_back(Hold{"S04", false, Date()});
    database.holds.push_back(Hold{"S06", false, Date()});
    Book& discrete = state_.books.at("BK816");
    discrete.holds.push_back(Hold{"S05", true, today.plus(-1)});

    storage_.save(state_);
}

void App::drawHeader(const std::string& title) const {
    tui::clear();
    std::cout << tui::paint("StackDesk", tui::bold) << "  "
              << tui::paint(roleName(role_), role_ == Role::Admin ? tui::cyan : tui::green)
              << "  |  " << state_.day.str() << "  |  " << title << '\n';
    std::cout << kRule << '\n';
}

void App::switchRole() {
    role_ = role_ == Role::Admin ? Role::User : Role::Admin;
}

bool App::chooseMode() {
    while (true) {
        tui::clear();
        std::cout << tui::paint("StackDesk", tui::bold) << "  |  choose a mode\n";
        std::cout << kRule << '\n';
        std::cout << "  1  User   (borrow, return, renew, queue, catalog, reports)\n";
        std::cout << "  2  Admin  (everything above plus edit records and set the date)\n";
        std::cout << "  0  Exit\n";
        std::string choice;
        if (!tui::readLine("\nSelect: ", choice)) return false;
        choice = trim(choice);
        if (choice == "0" || choice == "q") return false;
        if (choice == "1") { role_ = Role::User; return true; }
        if (choice == "2") { role_ = Role::Admin; return true; }
        std::cout << tui::paint("Choose 1 for User or 2 for Admin.", tui::yellow) << '\n';
    }
}

// ---------------------------------------------------------------------------
// Catalog
bool App::catalog() {
    while (true) {
        drawHeader("Catalog");
        std::string term;
        if (!tui::readLine("Search (blank lists all): ", term)) return false;
        term = trim(term);
        const std::vector<BookRow> rows = listBooks(state_, term);
        if (rows.empty()) {
            std::cout << tui::paint("No matching books.", tui::yellow) << '\n';
        } else {
            std::vector<std::vector<std::string>> table;
            for (const BookRow& r : rows)
                table.push_back({r.id, r.title, r.author,
                                 std::to_string(r.copies), std::to_string(r.available),
                                 std::to_string(r.onLoan), std::to_string(r.waiting)});
            std::cout << tui::table({
                {"ID", 8, false}, {"Title", 26, false}, {"Author", 18, false},
                {"Copies", 6, true}, {"Left", 5, true}, {"OnLoan", 6, true}, {"Queue", 5, true}
            }, table) << '\n';
        }
        std::cout << "\nEnter a book ID for details/actions, or press Enter to go back.\n";
        std::string id;
        if (!tui::readLine("Book ID: ", id)) return false;
        id = trim(id);
        if (id.empty()) return true;
        if (!state_.books.count(id)) {
            std::cout << tui::paint("Unknown book " + id, tui::red) << '\n';
            std::cout << "Press Enter to continue."; std::string ignored;
            tui::readLine("", ignored);
            continue;
        }
        const Book& b = state_.books.at(id);
        const BookRow r = bookRow(state_, b);
        drawHeader("Book " + r.id);
        std::cout << tui::panel(r.title, {
            "Author   : " + r.author,
            "Brief    : " + (r.brief.empty() ? "(no brief)" : r.brief),
            "Copies   : " + std::to_string(r.copies) + " total, " + std::to_string(r.available) + " available",
            "On loan  : " + std::to_string(r.onLoan),
            "Waiting  : " + std::to_string(r.waiting),
            "Topics   : " + (r.topics.empty() ? "(none)" : topicList(r.topics))
        }) << '\n';
        const std::vector<HoldRow> queue = queueOf(state_, id);
        if (!queue.empty()) {
            std::vector<std::vector<std::string>> table;
            for (const HoldRow& h : queue)
                table.push_back({std::to_string(h.position), h.user,
                                 h.ready ? "ready through " + h.offered.plus(2).str() : "waiting"});
            std::cout << tui::table({{"#", 3, true}, {"User", 10, false}, {"Status", 24, false}}, table) << '\n';
        }
        std::cout << "\n1 Borrow   2 Reserve (queue)   3 View queue";
        if (isAdmin()) std::cout << "   4 Edit book   5 Edit topics";
        std::cout << "   0 Back\n";
        std::cout << "Or type a user ID to act on behalf of that user (blank to go back).\n";
        std::string choice;
        if (!tui::readLine("Choice: ", choice)) return false;
        choice = trim(choice);
        if (choice.empty() || choice == "0") return true;
        if (choice == "3") {
            std::cout << "Queue has " << queue.size() << " entr" << (queue.size() == 1 ? "y" : "ies") << ".\n";
            std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
            continue;
        }
        if (isAdmin() && (choice == "4" || choice == "5")) {
            if (choice == "4") editBookAction();
            else topicsAction();
            continue;
        }
        // Otherwise the choice is a user ID for borrow/reserve.
        std::string userId = choice;
        std::cout << "\n1 Borrow this book   2 Join the waiting queue\n";
        std::string action;
        if (!tui::readLine("Action: ", action)) return false;
        action = trim(action);
        if (action == "1") {
            try { borrowBook(state_, policies_, id, userId); storage_.save(state_);
                  std::cout << tui::paint("Borrowed " + id + " to " + userId, tui::green) << '\n'; }
            catch (const std::exception& e) { std::cout << tui::paint(std::string("Cannot borrow: ") + e.what(), tui::red) << '\n'; }
        } else if (action == "2") {
            try { reserve(state_, id, userId); storage_.save(state_);
                  std::cout << tui::paint("Reserved " + id + " for " + userId, tui::green) << '\n'; }
            catch (const std::exception& e) { std::cout << tui::paint(std::string("Cannot reserve: ") + e.what(), tui::red) << '\n'; }
        }
        std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
    }
}

// ---------------------------------------------------------------------------
// Users
bool App::users() {
    while (true) {
        drawHeader("Users");
        std::string term;
        if (!tui::readLine("Search (blank lists all): ", term)) return false;
        term = trim(term);
        const std::vector<UserRow> rows = listUsers(state_, term);
        if (rows.empty()) {
            std::cout << tui::paint("No matching users.", tui::yellow) << '\n';
        } else {
            std::vector<std::vector<std::string>> table;
            for (const UserRow& r : rows)
                table.push_back({r.id, r.name, tierName(r.tier), r.contact,
                                 std::to_string(r.openLoans), std::to_string(r.overdue)});
            std::cout << tui::table({
                {"ID", 8, false}, {"Name", 18, false}, {"Tier", 8, false},
                {"Contact", 22, false}, {"Open", 5, true}, {"Late", 5, true}
            }, table) << '\n';
        }
        std::cout << "\nEnter a user ID for details, or press Enter to go back.\n";
        std::string id;
        if (!tui::readLine("User ID: ", id)) return false;
        id = trim(id);
        if (id.empty()) return true;
        if (!state_.users.count(id)) {
            std::cout << tui::paint("Unknown user " + id, tui::red) << '\n';
            std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
            continue;
        }
        drawHeader("User " + id);
        const UserRow r = userRow(state_, state_.users.at(id));
        std::cout << tui::panel(r.name, {
            "ID       : " + r.id,
            "Tier     : " + tierName(r.tier),
            "Contact  : " + r.contact,
            "On loan  : " + std::to_string(r.openLoans) + " (overdue " + std::to_string(r.overdue) + ")"
        }) << '\n';
        const std::vector<LoanRow> history = userHistory(state_, id);
        if (!history.empty()) {
            std::vector<std::vector<std::string>> table;
            for (const LoanRow& l : history)
                table.push_back({l.book, l.issued.str(), l.due.str(),
                                 std::to_string(l.renewals), l.status});
            std::cout << tui::table({
                {"Book", 8, false}, {"Borrowed", 11, false}, {"Due", 11, false},
                {"Renew", 6, true}, {"Status", 20, false}
            }, table) << '\n';
        } else {
            std::cout << "No recorded loans.\n";
        }
        std::cout << "\n1 Return a book   2 Renew a book";
        if (isAdmin()) std::cout << "   3 Edit user";
        std::cout << "   0 Back\n";
        std::string choice;
        if (!tui::readLine("Choice: ", choice)) return false;
        choice = trim(choice);
        if (choice.empty() || choice == "0") return true;
        if (choice == "1" || choice == "2") {
            std::string book;
            if (!tui::readLine("Book ID: ", book)) return false;
            try {
                if (choice == "1") returnBook(state_, trim(book), id);
                else renewLoan(state_, policies_, trim(book), id);
                storage_.save(state_);
                std::cout << tui::paint(choice == "1" ? "Returned." : "Renewed.", tui::green) << '\n';
            } catch (const std::exception& e) {
                std::cout << tui::paint(std::string("Cannot complete: ") + e.what(), tui::red) << '\n';
            }
            std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
        } else if (isAdmin() && choice == "3") {
            editUserAction();
        }
    }
}

// ---------------------------------------------------------------------------
// Circulation
bool App::circulation() {
    while (true) {
        drawHeader("Circulation");
        const std::vector<LoanRow> all = allLoans(state_);
        std::vector<std::vector<std::string>> table;
        int active = 0, overdue = 0, returned = 0;
        for (const LoanRow& l : all) {
            if (l.closed) ++returned;
            else if (l.daysLate > 0) ++overdue;
            else ++active;
            table.push_back({l.book, l.user, tierName(l.tier), l.issued.str(), l.due.str(),
                             std::to_string(l.renewals), l.status});
        }
        std::cout << "Active " << active << "   Overdue " << overdue << "   Returned " << returned << "\n\n";
        if (table.empty()) std::cout << "No loans recorded.\n";
        else std::cout << tui::table({
            {"Book", 8, false}, {"User", 8, false}, {"Tier", 8, false},
            {"Borrowed", 11, false}, {"Due", 11, false}, {"Rnw", 4, true}, {"Status", 20, false}
        }, table) << '\n';
        std::cout << "\n1 Borrow   2 Return   3 Renew   "
                  << (isAdmin() ? "4 Set date   5 Reset time   " : "")
                  << "0 Back\n";
        std::string choice;
        if (!tui::readLine("Choice: ", choice)) return false;
        choice = trim(choice);
        if (choice.empty() || choice == "0") return true;
        if (choice == "1") borrowAction();
        else if (choice == "2") returnAction();
        else if (choice == "3") renewAction();
        else if (isAdmin() && choice == "4") setDateAction();
        else if (isAdmin() && choice == "5") {
            try {
                const Date realToday = Date::today();
                const int expired = advanceDay(state_, realToday);
                storage_.save(state_);
                std::string message =
                    "Desk date reset to real time (" + realToday.str() + ")";
                if (expired > 0)
                    message += " (" + std::to_string(expired) +
                               " pickup offer(s) expired)";
                std::cout << tui::paint(message, tui::green) << '\n';
            } catch (const std::exception& error) {
                std::cout << tui::paint(std::string("Cannot reset date: ") +
                                            error.what(),
                                        tui::red)
                          << '\n';
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Reservations
bool App::reservations() {
    while (true) {
        drawHeader("Reservations");
        std::cout << "Enter a book ID to view or manage its queue.\n";
        std::string id;
        if (!tui::readLine("Book ID: ", id)) return false;
        id = trim(id);
        if (id.empty()) return true;
        if (!state_.books.count(id)) {
            std::cout << tui::paint("Unknown book " + id, tui::red) << '\n';
            std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
            continue;
        }
        const BookRow r = bookRow(state_, state_.books.at(id));
        const std::vector<HoldRow> queue = queueOf(state_, id);
        drawHeader("Queue for " + id);
        std::cout << tui::panel(r.title,
            {"Available: " + std::to_string(r.available) + "   On loan: " + std::to_string(r.onLoan)
             + "   Waiting: " + std::to_string(r.waiting)}) << '\n';
        if (queue.empty()) std::cout << "Nobody is waiting for this title.\n";
        else {
            std::vector<std::vector<std::string>> table;
            for (const HoldRow& h : queue)
                table.push_back({std::to_string(h.position), h.user,
                                 h.ready ? "ready through " + h.offered.plus(2).str() : "waiting"});
            std::cout << tui::table({{"#", 3, true}, {"User", 10, false}, {"Status", 24, false}}, table) << '\n';
        }
        std::cout << "\n1 Join queue   2 Cancel a reservation   0 Back\n";
        std::string choice;
        if (!tui::readLine("Choice: ", choice)) return false;
        choice = trim(choice);
        if (choice.empty() || choice == "0") return true;
        if (choice == "1" || choice == "2") {
            std::string userId;
            if (!tui::readLine("User ID: ", userId)) return false;
            try {
                if (choice == "1") reserve(state_, id, trim(userId));
                else cancelHold(state_, id, trim(userId));
                storage_.save(state_);
                std::cout << tui::paint(choice == "1" ? "Joined the queue." : "Reservation cancelled.", tui::green) << '\n';
            } catch (const std::exception& e) {
                std::cout << tui::paint(std::string("Cannot complete: ") + e.what(), tui::red) << '\n';
            }
            std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
        }
    }
}

// ---------------------------------------------------------------------------
// Reports
bool App::reports() {
    while (true) {
        drawHeader("Reports");
        std::cout << "Export a CSV report. The file must be a new path ending in .csv.\n\n";
        std::cout << "1 A single user's loans\n";
        std::cout << "2 All users' loans\n";
        std::cout << "3 Inventory and queue summary\n";
        std::cout << "0 Back\n";
        std::string choice;
        if (!tui::readLine("Choice: ", choice)) return false;
        choice = trim(choice);
        if (choice.empty() || choice == "0") return true;
        std::string path;
        if (!tui::readLine("CSV path: ", path)) return false;
        path = trim(path);
        if (path.empty()) continue;
        try {
            if (choice == "1") {
                std::string userId;
                if (!tui::readLine("User ID: ", userId)) return false;
                writeCsv(path, userCsv(state_, trim(userId)));
            } else if (choice == "2") {
                writeCsv(path, allUsersCsv(state_));
            } else if (choice == "3") {
                writeCsv(path, inventoryCsv(state_));
            } else continue;
            std::cout << tui::paint("Wrote " + path, tui::green) << '\n';
        } catch (const std::exception& e) {
            std::cout << tui::paint(std::string("Cannot write report: ") + e.what(), tui::red) << '\n';
        }
        std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
    }
}

// ---------------------------------------------------------------------------
// Mutating actions
void App::borrowAction() {
    std::string book, user;
    if (!tui::readLine("Book ID: ", book) || !tui::readLine("User ID: ", user)) return;
    try {
        borrowBook(state_, policies_, trim(book), trim(user));
        storage_.save(state_);
        std::cout << tui::paint("Borrowed " + trim(book) + " to " + trim(user), tui::green) << '\n';
    } catch (const std::exception& e) {
        std::cout << tui::paint(std::string("Cannot borrow: ") + e.what(), tui::red) << '\n';
    }
    std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
}

void App::returnAction() {
    std::string book, user;
    if (!tui::readLine("Book ID: ", book) || !tui::readLine("User ID: ", user)) return;
    try {
        returnBook(state_, trim(book), trim(user));
        storage_.save(state_);
        std::cout << tui::paint("Returned " + trim(book), tui::green) << '\n';
    } catch (const std::exception& e) {
        std::cout << tui::paint(std::string("Cannot return: ") + e.what(), tui::red) << '\n';
    }
    std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
}

void App::renewAction() {
    std::string book, user;
    if (!tui::readLine("Book ID: ", book) || !tui::readLine("User ID: ", user)) return;
    try {
        renewLoan(state_, policies_, trim(book), trim(user));
        storage_.save(state_);
        std::cout << tui::paint("Renewed " + trim(book), tui::green) << '\n';
    } catch (const std::exception& e) {
        std::cout << tui::paint(std::string("Cannot renew: ") + e.what(), tui::red) << '\n';
    }
    std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
}

void App::reserveAction() {
    std::string book, user;
    if (!tui::readLine("Book ID: ", book) || !tui::readLine("User ID: ", user)) return;
    try {
        reserve(state_, trim(book), trim(user));
        storage_.save(state_);
        std::cout << tui::paint("Reserved " + trim(book) + " for " + trim(user), tui::green) << '\n';
    } catch (const std::exception& e) {
        std::cout << tui::paint(std::string("Cannot reserve: ") + e.what(), tui::red) << '\n';
    }
    std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
}

void App::addBookAction() {
    std::string id, title, author, brief, copies;
    if (!tui::readLine("Book ID: ", id)) return;
    if (!tui::readLine("Title: ", title)) return;
    if (!tui::readLine("Author: ", author)) return;
    if (!tui::readLine("Brief (short description): ", brief)) return;
    if (!tui::readLine("Copies: ", copies)) return;
    try {
        addBook(state_, trim(id), trim(title), trim(author), brief, number(trim(copies), 1, 9999));
        storage_.save(state_);
        std::cout << tui::paint("Added " + trim(id), tui::green) << '\n';
    } catch (const std::exception& e) {
        std::cout << tui::paint(std::string("Cannot add: ") + e.what(), tui::red) << '\n';
    }
    std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
}

void App::editBookAction() {
    std::string id, title, author, brief, copies;
    if (!tui::readLine("Book ID: ", id)) return;
    if (!tui::readLine("New title: ", title)) return;
    if (!tui::readLine("New author: ", author)) return;
    if (!tui::readLine("New brief: ", brief)) return;
    if (!tui::readLine("New copy count: ", copies)) return;
    try {
        editBook(state_, trim(id), trim(title), trim(author), brief, number(trim(copies), 1, 9999));
        storage_.save(state_);
        std::cout << tui::paint("Updated " + trim(id), tui::green) << '\n';
    } catch (const std::exception& e) {
        std::cout << tui::paint(std::string("Cannot edit: ") + e.what(), tui::red) << '\n';
    }
    std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
}

void App::topicsAction() {
    std::string id, topics;
    if (!tui::readLine("Book ID: ", id)) return;
    if (!tui::readLine("Topics (comma separated, blank clears): ", topics)) return;
    try {
        setTopics(state_, trim(id), topics);
        storage_.save(state_);
        std::cout << tui::paint("Topics updated for " + trim(id), tui::green) << '\n';
    } catch (const std::exception& e) {
        std::cout << tui::paint(std::string("Cannot update topics: ") + e.what(), tui::red) << '\n';
    }
    std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
}

void App::addUserAction() {
    std::string id, name, contact, tier;
    if (!tui::readLine("User ID: ", id)) return;
    if (!tui::readLine("Name: ", name)) return;
    if (!tui::readLine("Contact: ", contact)) return;
    if (!tui::readLine("Tier (STUDENT/FACULTY): ", tier)) return;
    try {
        addUser(state_, trim(id), trim(name), trim(contact), parseTier(trim(tier)));
        storage_.save(state_);
        std::cout << tui::paint("Registered " + trim(id), tui::green) << '\n';
    } catch (const std::exception& e) {
        std::cout << tui::paint(std::string("Cannot register: ") + e.what(), tui::red) << '\n';
    }
    std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
}

void App::editUserAction() {
    std::string id, name, contact, tier;
    if (!tui::readLine("User ID: ", id)) return;
    if (!tui::readLine("New name: ", name)) return;
    if (!tui::readLine("New contact: ", contact)) return;
    if (!tui::readLine("New tier (STUDENT/FACULTY): ", tier)) return;
    try {
        editUser(state_, trim(id), trim(name), trim(contact), parseTier(trim(tier)));
        storage_.save(state_);
        std::cout << tui::paint("Updated " + trim(id), tui::green) << '\n';
    } catch (const std::exception& e) {
        std::cout << tui::paint(std::string("Cannot edit: ") + e.what(), tui::red) << '\n';
    }
    std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
}

void App::setDateAction() {
    std::string text;
    if (!tui::readLine("New desk date (YYYY-MM-DD): ", text)) return;
    text = trim(text);
    if (text.empty()) return;
    try {
        const Date target = Date::parse(text);
        const int expired = advanceDay(state_, target);
        storage_.save(state_);
        std::cout << tui::paint("Desk date " + state_.day.str()
                                + (expired ? " (" + std::to_string(expired) + " pickup offer(s) expired)" : ""),
                                tui::green) << '\n';
    } catch (const std::exception& e) {
        std::cout << tui::paint(std::string("Cannot set date: ") + e.what(), tui::red) << '\n';
    }
    std::cout << "Press Enter to continue."; std::string ignored; tui::readLine("", ignored);
}

// ---------------------------------------------------------------------------
int App::run() {
    if (!chooseMode()) return 0;
    while (true) {
        drawHeader("Overview");
        long long titles = 0, copies = 0, onLoan = 0, overdue = 0, waiting = 0;
        for (const auto& item : state_.books) {
            const BookRow r = bookRow(state_, item.second);
            ++titles; copies += r.copies; onLoan += r.onLoan; waiting += r.waiting;
        }
        for (const Loan& l : state_.loans) if (!l.closed && l.due < state_.day) ++overdue;
        std::cout << tui::panel("Library totals", {
            "Catalog titles   : " + std::to_string(titles),
            "Users registered : " + std::to_string(state_.users.size()),
            "Copies total     : " + std::to_string(copies),
            "On loan          : " + std::to_string(onLoan),
            "Overdue loans    : " + std::to_string(overdue),
            "Waiting in queue : " + std::to_string(waiting)
        }) << '\n';
        std::cout << "\n1 Catalog   2 Users   3 Circulation   4 Reservations   5 Reports\n";
        if (isAdmin()) std::cout << "6 Add book   7 Add user   ";
        std::cout << "M switch to " << (isAdmin() ? "User" : "Admin") << "   0 exit\n";
        std::string choice;
        if (!tui::readLine("\nSelect: ", choice)) break;
        choice = trim(choice);
        if (choice == "0" || choice == "q") break;
        if (choice == "M" || choice == "m") { switchRole(); continue; }
        if (choice == "1") { catalog(); continue; }
        if (choice == "2") { users(); continue; }
        if (choice == "3") { circulation(); continue; }
        if (choice == "4") { reservations(); continue; }
        if (choice == "5") { reports(); continue; }
        if (isAdmin() && choice == "6") { addBookAction(); continue; }
        if (isAdmin() && choice == "7") { addUserAction(); continue; }
    }
    std::cout << "\nDesk closed.\n";
    return 0;
}
}
