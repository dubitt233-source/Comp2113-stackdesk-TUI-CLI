#include "app.h"
#include "desk.h"
#include "tui.h"
#include <algorithm>
#include <cstddef>
#include <iostream>
#include <string>
#include <vector>

namespace desk {
namespace {
constexpr std::size_t kCliRows = 20;

std::string trim(const std::string& text) {
    const std::size_t first = text.find_first_not_of(" \t");
    if (first == std::string::npos) return "";
    const std::size_t last = text.find_last_not_of(" \t");
    return text.substr(first, last - first + 1);
}

bool parseYesNo(const std::string& text) {
    const std::string value = lowerAscii(trim(text));
    if (value == "y" || value == "yes" || value == "1" || value == "true")
        return true;
    if (value == "n" || value == "no" || value == "0" || value == "false")
        return false;
    throw std::runtime_error("enter Y or N");
}

void pressEnter() {
    std::string ignored;
    tui::readLine("Press Enter to continue.", ignored);
}

std::string statusOf(const LoanRow& row) {
    if (row.closed) return "returned " + row.returned.str();
    if (row.daysLate > 0) return std::to_string(row.daysLate) + "d overdue";
    return "on loan";
}
}  // namespace

void App::showBookChoices(const std::string& term) {
    const std::vector<BookRow> rows = listBooks(state_, term);
    if (rows.empty()) {
        std::cout << tui::paint("No matching books.", tui::yellow) << '\n';
        return;
    }
    std::vector<std::vector<std::string>> table;
    const std::size_t shown = std::min(rows.size(), kCliRows);
    for (std::size_t i = 0; i < shown; ++i) {
        const BookRow& row = rows[i];
        table.push_back({row.id, row.title, row.author,
                         std::to_string(row.copies),
                         std::to_string(row.available),
                         std::to_string(row.onLoan),
                         std::to_string(row.waiting)});
    }
    std::cout << tui::table({{"ID", 8, false}, {"Title", 26, false},
                             {"Author", 16, false}, {"Copies", 6, true},
                             {"Left", 5, true}, {"OnLoan", 6, true},
                             {"Queue", 5, true}}, table) << '\n';
    if (rows.size() > shown)
        std::cout << tui::paint("(showing first " + std::to_string(shown) +
                                    " of " + std::to_string(rows.size()) +
                                    "; type ?term to filter)",
                                tui::yellow)
                  << '\n';
}

void App::showUserChoices(const std::string& term) {
    const std::vector<UserRow> rows = listUsers(state_, term);
    if (rows.empty()) {
        std::cout << tui::paint("No matching users.", tui::yellow) << '\n';
        return;
    }
    std::vector<std::vector<std::string>> table;
    const std::size_t shown = std::min(rows.size(), kCliRows);
    for (std::size_t i = 0; i < shown; ++i) {
        const UserRow& row = rows[i];
        table.push_back({row.id, row.name, tierName(row.tier), row.contact,
                         std::to_string(row.openLoans),
                         std::to_string(row.overdue)});
    }
    std::cout << tui::table({{"ID", 8, false}, {"Name", 18, false},
                             {"Tier", 8, false}, {"Contact", 22, false},
                             {"Open", 5, true}, {"Late", 5, true}}, table) << '\n';
    if (rows.size() > shown)
        std::cout << tui::paint("(showing first " + std::to_string(shown) +
                                    " of " + std::to_string(rows.size()) +
                                    "; type ?term to filter)",
                                tui::yellow)
                  << '\n';
}

bool App::chooseBook(std::string& id) {
    std::string term;
    while (true) {
        std::cout << "\nBooks" << (term.empty() ? "" : " matching \"" + term + "\"")
                  << ":\n";
        showBookChoices(term);
        std::cout << "(type ?term to filter, Enter to go back)\n";
        std::string input;
        if (!tui::readLine("Book ID: ", input)) return false;
        input = trim(input);
        if (input.empty()) return false;
        if (input[0] == '?') {
            term = trim(input.substr(1));
            continue;
        }
        if (state_.books.count(input)) {
            id = input;
            return true;
        }
        term = input;
        std::cout << tui::paint("Unknown Book ID; showing matches for \"" + term +
                                    "\".",
                                tui::yellow)
                  << '\n';
    }
}

bool App::chooseUser(std::string& id) {
    std::string term;
    while (true) {
        std::cout << "\nUsers" << (term.empty() ? "" : " matching \"" + term + "\"")
                  << ":\n";
        showUserChoices(term);
        std::cout << "(type ?term to filter, Enter to go back)\n";
        std::string input;
        if (!tui::readLine("User ID: ", input)) return false;
        input = trim(input);
        if (input.empty()) return false;
        if (input[0] == '?') {
            term = trim(input.substr(1));
            continue;
        }
        if (state_.users.count(input)) {
            id = input;
            return true;
        }
        term = input;
        std::cout << tui::paint("Unknown User ID; showing matches for \"" + term +
                                    "\".",
                                tui::yellow)
                  << '\n';
    }
}

bool App::confirmAction(const std::string& question) {
    std::string answer;
    if (!tui::readLine(question + " [y/N]: ", answer)) return false;
    answer = lowerAscii(trim(answer));
    return answer == "y" || answer == "yes";
}

void App::help() {
    drawHeader("Help");
    std::cout << "Mode       : " << roleName(role_) << '\n';
    std::cout << "Database   : " << database_ << '\n';
    std::cout << "Modes      : M switches between User and Admin.\n";
    std::cout << "Menus      : 1 Catalog, 2 Users, 3 Circulation, 4 Reservations.\n";
    std::cout << "             Admin also has Reports, Add/Delete records and Reset demo data.\n";
    std::cout << "Lists      : up to 20 rows are shown; type ?term to filter, Enter to go back.\n";
    std::cout << "IDs        : books look like BK101; readers look like S01.\n";
    std::cout << "Borrowing  : overdue loans block new loans; tier limits apply.\n";
    std::cout << "Queues     : FIFO. A returned copy is offered to the head for 3 days;\n";
    std::cout << "             borrow from the Queue to claim it, otherwise it moves on.\n";
    std::cout << "Reports    : Admin only; CSV output and the All users summary match the TUI.\n";
    std::cout << "Safety     : successful changes save immediately; the previous snapshot is .bak.\n";
    std::cout << "Extras     : R refreshes queues; Admin X resets to the seeded demo data.\n";
    std::cout << "TUI        : the full-screen UI is the default; --cli forces this menu.\n";
    pressEnter();
}

void App::refreshAction() {
    try {
        const int offered = reconcileReservations(state_);
        if (offered > 0) storage_.save(state_);
        std::cout << tui::paint(
                         offered > 0
                             ? "Refreshed: offered " +
                                   std::to_string(offered) + " reservation(s)."
                             : "Refreshed: no changes.",
                         tui::green)
                  << '\n';
    } catch (const std::exception& error) {
        std::cout << tui::paint(std::string("Cannot refresh: ") + error.what(),
                                tui::red)
                  << '\n';
    }
    pressEnter();
}

void App::resetDemoAction() {
    if (!isAdmin()) {
        std::cout << tui::paint("Reset demo data is Admin-only.", tui::red) << '\n';
        pressEnter();
        return;
    }
    if (!confirmAction("Replace every record with the default demo data?")) {
        std::cout << "Reset cancelled.\n";
        return;
    }
    try {
        State fresh;
        fresh.day = state_.day;
        seedDemoData(fresh);
        storage_.save(fresh);
        state_ = std::move(fresh);
        std::cout << tui::paint("Loaded the default demo data.", tui::green) << '\n';
    } catch (const std::exception& error) {
        std::cout << tui::paint(std::string("Cannot reset demo data: ") + error.what(),
                                tui::red)
                  << '\n';
    }
    pressEnter();
}

void App::deleteBookAction() {
    std::string id;
    if (!chooseBook(id)) return;
    std::cout << "Book: " << state_.books.at(id).title << " (" << id << ")\n";
    if (!confirmAction("Delete this book and its history?")) {
        std::cout << "Deletion cancelled.\n";
        return;
    }
    try {
        deleteBook(state_, id);
        storage_.save(state_);
        std::cout << tui::paint("Deleted " + id, tui::green) << '\n';
    } catch (const std::exception& error) {
        std::cout << tui::paint(std::string("Cannot delete: ") + error.what(),
                                tui::red)
                  << '\n';
    }
    pressEnter();
}

void App::deleteUserAction() {
    std::string id;
    if (!chooseUser(id)) return;
    std::cout << "Reader: " << state_.users.at(id).name << " (" << id << ")\n";
    if (!confirmAction("Delete this reader?")) {
        std::cout << "Deletion cancelled.\n";
        return;
    }
    try {
        deleteUser(state_, id);
        storage_.save(state_);
        std::cout << tui::paint("Deleted " + id, tui::green) << '\n';
    } catch (const std::exception& error) {
        std::cout << tui::paint(std::string("Cannot delete: ") + error.what(),
                                tui::red)
                  << '\n';
    }
    pressEnter();
}

void App::deleteLoanAction() {
    if (!isAdmin()) {
        std::cout << tui::paint("Deleting a loan is Admin-only.", tui::red) << '\n';
        pressEnter();
        return;
    }
    const std::vector<LoanRow> rows = allLoans(state_);
    if (rows.empty()) {
        std::cout << "No loan records.\n";
        pressEnter();
        return;
    }
    const std::size_t shown = std::min(rows.size(), kCliRows);
    std::vector<std::vector<std::string>> table;
    for (std::size_t i = 0; i < shown; ++i)
        table.push_back({std::to_string(i + 1), rows[i].book, rows[i].user,
                         tierName(rows[i].tier), statusOf(rows[i])});
    std::cout << tui::table({{"#", 3, true}, {"Book", 8, false},
                             {"User", 8, false}, {"Tier", 8, false},
                             {"Status", 24, false}}, table)
              << '\n';
    std::string input;
    if (!tui::readLine("Record number (Enter = back): ", input)) return;
    input = trim(input);
    if (input.empty()) return;
    try {
        const int index = number(input, 1, static_cast<int>(shown));
        const LoanRow& row = rows[static_cast<std::size_t>(index) - 1];
        if (!confirmAction("Delete this loan record for " + row.user + "?")) {
            std::cout << "Deletion cancelled.\n";
            return;
        }
        deleteLoan(state_, static_cast<std::size_t>(row.seq));
        storage_.save(state_);
        std::cout << tui::paint("Deleted the loan record.", tui::green) << '\n';
    } catch (const std::exception& error) {
        std::cout << tui::paint(std::string("Cannot delete: ") + error.what(),
                                tui::red)
                  << '\n';
    }
    pressEnter();
}

// ---------------------------------------------------------------------------
// Catalog
bool App::catalog() {
    while (true) {
        drawHeader("Catalog");
        std::string id;
        if (!chooseBook(id)) return true;
        const Book& b = state_.books.at(id);
        const BookRow r = bookRow(state_, b);
        drawHeader("Book " + r.id);
        std::cout << tui::panel(r.title, {
            "Author   : " + r.author,
            "Brief    : " + (r.brief.empty() ? "(no brief)" : r.brief),
            "Copies   : " + std::to_string(r.copies) + " total, " +
                std::to_string(r.available) + " available",
            "On loan  : " + std::to_string(r.onLoan),
            "Waiting  : " + std::to_string(r.waiting),
            "Topics   : " + (r.topics.empty() ? "(none)" : topicList(r.topics)),
            "Rules    : " + titleRulesText(r.rules)
        }) << '\n';
        const std::vector<HoldRow> queue = queueOf(state_, id);
        if (!queue.empty()) {
            std::vector<std::vector<std::string>> table;
            for (const HoldRow& h : queue)
                table.push_back({std::to_string(h.position), h.user,
                                 h.ready ? "ready through " + h.offered.plus(2).str()
                                         : "waiting"});
            std::cout << tui::table({{"#", 3, true}, {"User", 10, false},
                                     {"Status", 24, false}}, table) << '\n';
        }
        std::cout << "\n1 Borrow   2 Reserve (queue)   3 View queue";
        if (isAdmin()) std::cout << "   4 Edit book   5 Edit topics   6 Delete book";
        std::cout << "\nR Refresh queues   H Help   0 Back\n";
        std::string choice;
        if (!tui::readLine("Choice: ", choice)) return false;
        choice = trim(choice);
        if (choice.empty() || choice == "0") return true;
        if (choice == "H" || choice == "h") { help(); continue; }
        if (choice == "R" || choice == "r") { refreshAction(); continue; }
        if (choice == "3") {
            std::cout << "Queue has " << queue.size() << " entr"
                      << (queue.size() == 1 ? "y" : "ies") << ".\n";
            pressEnter();
            continue;
        }
        if (isAdmin() && (choice == "4" || choice == "5")) {
            if (choice == "4") editBookAction();
            else topicsAction();
            continue;
        }
        if (isAdmin() && choice == "6") {
            if (!confirmAction("Delete this book and its history?")) {
                std::cout << "Deletion cancelled.\n";
                continue;
            }
            try {
                deleteBook(state_, id);
                storage_.save(state_);
                std::cout << tui::paint("Deleted " + id, tui::green) << '\n';
            } catch (const std::exception& error) {
                std::cout << tui::paint(std::string("Cannot delete: ") +
                                            error.what(),
                                        tui::red)
                          << '\n';
            }
            pressEnter();
            continue;
        }
        if (choice == "1" || choice == "2") {
            std::string userId;
            if (!chooseUser(userId)) continue;
            try {
                if (choice == "1") borrowBook(state_, policies_, id, userId);
                else reserve(state_, id, userId);
                storage_.save(state_);
                std::cout << tui::paint(
                                 choice == "1"
                                     ? "Borrowed " + id + " to " + userId
                                     : "Reserved " + id + " for " + userId,
                                 tui::green)
                          << '\n';
            } catch (const std::exception& error) {
                std::cout << tui::paint(std::string("Cannot complete: ") +
                                            error.what(),
                                        tui::red)
                          << '\n';
            }
            pressEnter();
        }
    }
}

// ---------------------------------------------------------------------------
// Users
bool App::users() {
    while (true) {
        drawHeader("Users");
        std::string id;
        if (!chooseUser(id)) return true;
        drawHeader("User " + id);
        const UserRow r = userRow(state_, state_.users.at(id));
        std::cout << tui::panel(r.name, {
            "ID       : " + r.id,
            "Tier     : " + tierName(r.tier),
            "Contact  : " + r.contact,
            "On loan  : " + std::to_string(r.openLoans) + " (overdue " +
                std::to_string(r.overdue) + ")"
        }) << '\n';
        const std::vector<LoanRow> history = userHistory(state_, id);
        if (!history.empty()) {
            std::vector<std::vector<std::string>> table;
            for (const LoanRow& l : history)
                table.push_back({l.book, l.issued.str(), l.due.str(),
                                 std::to_string(l.renewals), l.status});
            std::cout << tui::table({{"Book", 8, false}, {"Borrowed", 11, false},
                                     {"Due", 11, false}, {"Renew", 6, true},
                                     {"Status", 20, false}}, table) << '\n';
        } else {
            std::cout << "No recorded loans.\n";
        }
        bool hasReservation = false;
        for (const auto& item : state_.books) {
            for (const Hold& hold : item.second.holds) {
                if (hold.user != id) continue;
                if (!hasReservation) {
                    std::cout << "Current reservations:\n";
                    hasReservation = true;
                }
                std::cout << "  " << item.first << "  "
                          << (hold.ready ? "ready through " +
                                               hold.offered.plus(2).str()
                                         : "waiting")
                          << '\n';
            }
        }
        std::cout << "\n1 Borrow a book   2 Return a book   3 Renew a book";
        if (isAdmin()) std::cout << "   4 Edit user   5 Delete user";
        std::cout << "\nR Refresh queues   H Help   0 Back\n";
        std::string choice;
        if (!tui::readLine("Choice: ", choice)) return false;
        choice = trim(choice);
        if (choice.empty() || choice == "0") return true;
        if (choice == "H" || choice == "h") { help(); continue; }
        if (choice == "R" || choice == "r") { refreshAction(); continue; }
        if (choice == "1" || choice == "2" || choice == "3") {
            std::string book;
            if (!chooseBook(book)) continue;
            try {
                if (choice == "1") borrowBook(state_, policies_, book, id);
                else if (choice == "2") returnBook(state_, book, id);
                else renewLoan(state_, policies_, book, id);
                storage_.save(state_);
                std::cout << tui::paint(choice == "1" ? "Borrowed."
                                                      : choice == "2" ? "Returned."
                                                                      : "Renewed.",
                                        tui::green)
                          << '\n';
            } catch (const std::exception& error) {
                std::cout << tui::paint(std::string("Cannot complete: ") +
                                            error.what(),
                                        tui::red)
                          << '\n';
            }
            pressEnter();
            continue;
        }
        if (isAdmin() && choice == "4") { editUserAction(); continue; }
        if (isAdmin() && choice == "5") {
            if (!confirmAction("Delete this reader?")) {
                std::cout << "Deletion cancelled.\n";
                continue;
            }
            try {
                deleteUser(state_, id);
                storage_.save(state_);
                std::cout << tui::paint("Deleted " + id, tui::green) << '\n';
            } catch (const std::exception& error) {
                std::cout << tui::paint(std::string("Cannot delete: ") +
                                            error.what(),
                                        tui::red)
                          << '\n';
            }
            pressEnter();
        }
    }
}

// ---------------------------------------------------------------------------
// Circulation
bool App::circulation() {
    std::string filter;
    while (true) {
        drawHeader("Circulation");
        std::vector<LoanRow> all = allLoans(state_);
        if (!filter.empty()) {
            const std::string term = lowerAscii(filter);
            all.erase(std::remove_if(all.begin(), all.end(),
                                     [&](const LoanRow& row) {
                                         return lowerAscii(row.book).find(term) ==
                                                    std::string::npos &&
                                                lowerAscii(row.user).find(term) ==
                                                    std::string::npos;
                                     }),
                      all.end());
        }
        std::vector<std::vector<std::string>> table;
        int active = 0, overdue = 0, returned = 0;
        for (const LoanRow& l : all) {
            if (l.closed) ++returned;
            else if (l.daysLate > 0) ++overdue;
            else ++active;
            table.push_back({l.book, l.user, tierName(l.tier), l.issued.str(),
                             l.due.str(), std::to_string(l.renewals), l.status});
        }
        if (!filter.empty())
            std::cout << "Filter: " << filter << '\n';
        std::cout << "Active " << active << "   Overdue " << overdue
                  << "   Returned " << returned << "\n\n";
        if (table.empty()) std::cout << "No loans recorded.\n";
        else
            std::cout << tui::table({{"Book", 8, false}, {"User", 8, false},
                                     {"Tier", 8, false}, {"Borrowed", 11, false},
                                     {"Due", 11, false}, {"Rnw", 4, true},
                                     {"Status", 20, false}}, table) << '\n';
        std::cout << "\n1 Borrow   2 Return   3 Renew   F Filter";
        if (isAdmin()) std::cout << "   4 Set date   5 Reset time   6 Delete record";
        std::cout << "\nR Refresh queues   H Help   0 Back\n";
        std::string choice;
        if (!tui::readLine("Choice: ", choice)) return false;
        choice = trim(choice);
        if (choice.empty() || choice == "0") return true;
        if (choice == "H" || choice == "h") { help(); continue; }
        if (choice == "R" || choice == "r") { refreshAction(); continue; }
        if (choice == "F" || choice == "f") {
            if (!tui::readLine("Filter book/reader (blank clears): ", filter))
                return false;
            filter = trim(filter);
            continue;
        }
        if (choice == "1") borrowAction();
        else if (choice == "2") returnAction();
        else if (choice == "3") renewAction();
        else if (isAdmin() && choice == "4") setDateAction();
        else if (isAdmin() && choice == "6") deleteLoanAction();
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
            pressEnter();
        }
    }
}

// ---------------------------------------------------------------------------
// Reservations
bool App::reservations() {
    while (true) {
        drawHeader("Reservations");
        std::string id;
        if (!chooseBook(id)) return true;
        const BookRow r = bookRow(state_, state_.books.at(id));
        const std::vector<HoldRow> queue = queueOf(state_, id);
        drawHeader("Queue for " + id);
        std::cout << tui::panel(r.title,
            {"Available: " + std::to_string(r.available) + "   On loan: " +
             std::to_string(r.onLoan) + "   Waiting: " +
             std::to_string(r.waiting)}) << '\n';
        if (queue.empty()) std::cout << "Nobody is waiting for this title.\n";
        else {
            std::vector<std::vector<std::string>> table;
            for (const HoldRow& h : queue)
                table.push_back({std::to_string(h.position), h.user,
                                 h.ready ? "ready through " + h.offered.plus(2).str()
                                         : "waiting"});
            std::cout << tui::table({{"#", 3, true}, {"User", 10, false},
                                     {"Status", 24, false}}, table) << '\n';
        }
        std::cout << "\n1 Join queue   2 Cancel a reservation";
        std::cout << "\nR Refresh queues   H Help   0 Back\n";
        std::string choice;
        if (!tui::readLine("Choice: ", choice)) return false;
        choice = trim(choice);
        if (choice.empty() || choice == "0") return true;
        if (choice == "H" || choice == "h") { help(); continue; }
        if (choice == "R" || choice == "r") { refreshAction(); continue; }
        if (choice == "1" || choice == "2") {
            std::string userId;
            if (!chooseUser(userId)) continue;
            try {
                if (choice == "1") reserve(state_, id, userId);
                else cancelHold(state_, id, userId);
                storage_.save(state_);
                std::cout << tui::paint(choice == "1" ? "Joined the queue."
                                                      : "Reservation cancelled.",
                                        tui::green)
                          << '\n';
            } catch (const std::exception& error) {
                std::cout << tui::paint(std::string("Cannot complete: ") +
                                            error.what(),
                                        tui::red)
                          << '\n';
            }
            pressEnter();
        }
    }
}

// ---------------------------------------------------------------------------
// Reports
bool App::reports() {
    if (!isAdmin()) {
        std::cout << tui::paint("Reports is Admin-only.", tui::red) << '\n';
        pressEnter();
        return true;
    }
    while (true) {
        drawHeader("Reports");
        std::cout << "Export a CSV report. The file must be a new path ending in .csv.\n\n";
        std::cout << "1 A single user's loans and summary\n";
        std::cout << "2 All users summary (same columns as the TUI tab)\n";
        std::cout << "3 Inventory and queue summary\n";
        std::cout << "0 Back\n";
        std::string choice;
        if (!tui::readLine("Choice: ", choice)) return false;
        choice = trim(choice);
        if (choice.empty() || choice == "0") return true;
        if (choice != "1" && choice != "2" && choice != "3") continue;
        const int tab = choice == "1" ? 0 : choice == "2" ? 1 : 2;
        std::string userId;
        std::string contents;
        std::string defaultName;
        if (tab == 0) {
            if (!chooseUser(userId)) continue;
            const UserRow user = userRow(state_, state_.users.at(userId));
            std::cout << tui::panel(user.name, {
                "ID       : " + user.id,
                "Tier     : " + tierName(user.tier),
                "Contact  : " + user.contact,
                "Open     : " + std::to_string(user.openLoans) + " loan(s), " +
                    std::to_string(user.overdue) + " overdue"
            }) << '\n';
            const std::vector<LoanRow> history = userHistory(state_, userId);
            if (!history.empty()) {
                std::vector<std::vector<std::string>> table;
                for (const LoanRow& l : history)
                    table.push_back({l.book, l.issued.str(), l.due.str(),
                                     std::to_string(l.renewals), l.status});
                std::cout << tui::table({{"Book", 8, false},
                                         {"Borrowed", 11, false},
                                         {"Due", 11, false},
                                         {"Renew", 6, true},
                                         {"Status", 20, false}}, table) << '\n';
            } else {
                std::cout << "No recorded loans.\n";
            }
            contents = userCsv(state_, userId);
            defaultName = reportFileName(0, userId);
        } else if (tab == 1) {
            const std::vector<UserSummaryRow> rows = userSummaries(state_);
            std::vector<std::vector<std::string>> table;
            for (const UserSummaryRow& row : rows)
                table.push_back({row.name + " (" + row.id + ")",
                                 tierName(row.tier),
                                 std::to_string(row.borrowed),
                                 std::to_string(row.renewals),
                                 std::to_string(row.returned),
                                 std::to_string(row.lateReturned)});
            std::cout << tui::table({{"User", 26, false}, {"Tier", 8, false},
                                     {"Borrowed", 8, true}, {"Renewals", 8, true},
                                     {"Returned", 8, true}, {"Late", 5, true}},
                                    table)
                      << '\n';
            contents = userSummaryCsv(state_);
            defaultName = reportFileName(1, "");
        } else {
            showBookChoices("");
            contents = inventoryCsv(state_);
            defaultName = reportFileName(2, "");
        }
        std::string path;
        if (!tui::readLine("CSV path [" + defaultName + "]: ", path)) return false;
        path = trim(path);
        if (path.empty()) path = defaultName;
        try {
            writeCsv(path, contents);
            std::cout << tui::paint("Wrote " + path, tui::green) << '\n';
        } catch (const std::exception& error) {
            std::cout << tui::paint(std::string("Cannot write report: ") +
                                        error.what(),
                                    tui::red)
                      << '\n';
        }
        pressEnter();
    }
}

// ---------------------------------------------------------------------------
// Mutating actions
void App::borrowAction() {
    std::string book, user;
    if (!chooseBook(book) || !chooseUser(user)) return;
    try {
        borrowBook(state_, policies_, book, user);
        storage_.save(state_);
        std::cout << tui::paint("Borrowed " + book + " to " + user, tui::green)
                  << '\n';
    } catch (const std::exception& error) {
        std::cout << tui::paint(std::string("Cannot borrow: ") + error.what(),
                                tui::red)
                  << '\n';
    }
    pressEnter();
}

void App::returnAction() {
    std::string book, user;
    if (!chooseBook(book) || !chooseUser(user)) return;
    try {
        returnBook(state_, book, user);
        storage_.save(state_);
        std::cout << tui::paint("Returned " + book, tui::green) << '\n';
    } catch (const std::exception& error) {
        std::cout << tui::paint(std::string("Cannot return: ") + error.what(),
                                tui::red)
                  << '\n';
    }
    pressEnter();
}

void App::renewAction() {
    std::string book, user;
    if (!chooseBook(book) || !chooseUser(user)) return;
    try {
        renewLoan(state_, policies_, book, user);
        storage_.save(state_);
        std::cout << tui::paint("Renewed " + book, tui::green) << '\n';
    } catch (const std::exception& error) {
        std::cout << tui::paint(std::string("Cannot renew: ") + error.what(),
                                tui::red)
                  << '\n';
    }
    pressEnter();
}

void App::reserveAction() {
    std::string book, user;
    if (!chooseBook(book) || !chooseUser(user)) return;
    try {
        reserve(state_, book, user);
        storage_.save(state_);
        std::cout << tui::paint("Reserved " + book + " for " + user, tui::green)
                  << '\n';
    } catch (const std::exception& error) {
        std::cout << tui::paint(std::string("Cannot reserve: ") + error.what(),
                                tui::red)
                  << '\n';
    }
    pressEnter();
}

void App::addBookAction() {
    std::string id, title, author, brief, copies, shortLoan, renewable, longLimit;
    if (!tui::readLine("Book ID: ", id)) return;
    if (!tui::readLine("Title: ", title)) return;
    if (!tui::readLine("Author: ", author)) return;
    if (!tui::readLine("Brief (short description): ", brief)) return;
    if (!tui::readLine("Copies: ", copies)) return;
    if (!tui::readLine("Short loan (Y/N): ", shortLoan)) return;
    if (!tui::readLine("Renewable (Y/N): ", renewable)) return;
    if (!tui::readLine("Long limit (0 = none, >=14): ", longLimit)) return;
    try {
        requireBookIdFormat(trim(id));
        addBook(state_, trim(id), trim(title), trim(author), brief,
                number(trim(copies), 1, 9999), number(trim(longLimit), 0, 9999),
                parseYesNo(shortLoan), parseYesNo(renewable));
        storage_.save(state_);
        std::cout << tui::paint("Added " + trim(id), tui::green) << '\n';
    } catch (const std::exception& error) {
        std::cout << tui::paint(std::string("Cannot add: ") + error.what(),
                                tui::red)
                  << '\n';
    }
    pressEnter();
}

void App::editBookAction() {
    std::string id;
    if (!chooseBook(id)) return;
    std::string title, author, brief, copies, shortLoan, renewable, longLimit;
    if (!tui::readLine("New title: ", title)) return;
    if (!tui::readLine("New author: ", author)) return;
    if (!tui::readLine("New brief: ", brief)) return;
    if (!tui::readLine("New copy count: ", copies)) return;
    if (!tui::readLine("Short loan (Y/N): ", shortLoan)) return;
    if (!tui::readLine("Renewable (Y/N): ", renewable)) return;
    if (!tui::readLine("Long limit (0 = none, >=14): ", longLimit)) return;
    try {
        requireBookIdFormat(id);
        editBook(state_, id, trim(title), trim(author), brief,
                 number(trim(copies), 1, 9999), number(trim(longLimit), 0, 9999),
                 parseYesNo(shortLoan), parseYesNo(renewable));
        storage_.save(state_);
        std::cout << tui::paint("Updated " + id, tui::green) << '\n';
    } catch (const std::exception& error) {
        std::cout << tui::paint(std::string("Cannot edit: ") + error.what(),
                                tui::red)
                  << '\n';
    }
    pressEnter();
}

void App::topicsAction() {
    std::string id;
    if (!chooseBook(id)) return;
    std::string topics;
    if (!tui::readLine("Topics (comma separated, blank clears): ", topics)) return;
    try {
        setTopics(state_, id, topics);
        storage_.save(state_);
        std::cout << tui::paint("Topics updated for " + id, tui::green) << '\n';
    } catch (const std::exception& error) {
        std::cout << tui::paint(std::string("Cannot update topics: ") +
                                    error.what(),
                                tui::red)
                  << '\n';
    }
    pressEnter();
}

void App::addUserAction() {
    std::string id, name, contact, tier;
    if (!tui::readLine("User ID: ", id)) return;
    if (!tui::readLine("Name: ", name)) return;
    if (!tui::readLine("Contact: ", contact)) return;
    if (!tui::readLine("Tier (STUDENT/FACULTY): ", tier)) return;
    try {
        requireUserIdFormat(trim(id));
        addUser(state_, trim(id), trim(name), trim(contact),
                parseTier(trim(tier)));
        storage_.save(state_);
        std::cout << tui::paint("Registered " + trim(id), tui::green) << '\n';
    } catch (const std::exception& error) {
        std::cout << tui::paint(std::string("Cannot register: ") + error.what(),
                                tui::red)
                  << '\n';
    }
    pressEnter();
}

void App::editUserAction() {
    std::string id;
    if (!chooseUser(id)) return;
    std::string name, contact, tier;
    if (!tui::readLine("New name: ", name)) return;
    if (!tui::readLine("New contact: ", contact)) return;
    if (!tui::readLine("New tier (STUDENT/FACULTY): ", tier)) return;
    try {
        requireUserIdFormat(id);
        editUser(state_, id, trim(name), trim(contact), parseTier(trim(tier)));
        storage_.save(state_);
        std::cout << tui::paint("Updated " + id, tui::green) << '\n';
    } catch (const std::exception& error) {
        std::cout << tui::paint(std::string("Cannot edit: ") + error.what(),
                                tui::red)
                  << '\n';
    }
    pressEnter();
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
        std::cout << tui::paint("Desk date " + state_.day.str() +
                                    (expired ? " (" + std::to_string(expired) +
                                                   " pickup offer(s) expired)"
                                             : ""),
                                tui::green)
                  << '\n';
    } catch (const std::exception& error) {
        std::cout << tui::paint(std::string("Cannot set date: ") + error.what(),
                                tui::red)
                  << '\n';
        pressEnter();
        return;
    }
    pressEnter();
}

// ---------------------------------------------------------------------------
int App::run() {
    if (!chooseMode()) return 0;
    while (true) {
        drawHeader("Overview");
        long long titles = 0, copies = 0, onLoan = 0, overdue = 0, waiting = 0;
        for (const auto& item : state_.books) {
            const BookRow r = bookRow(state_, item.second);
            ++titles;
            copies += r.copies;
            onLoan += r.onLoan;
            waiting += r.waiting;
        }
        for (const Loan& l : state_.loans)
            if (!l.closed && l.due < state_.day) ++overdue;
        std::cout << tui::panel("Library totals", {
            "Catalog titles   : " + std::to_string(titles),
            "Users registered : " + std::to_string(state_.users.size()),
            "Copies total     : " + std::to_string(copies),
            "On loan          : " + std::to_string(onLoan),
            "Overdue loans    : " + std::to_string(overdue),
            "Waiting in queue : " + std::to_string(waiting)
        }) << '\n';
        std::cout << "\n1 Catalog   2 Users   3 Circulation   4 Reservations";
        if (isAdmin()) std::cout << "   5 Reports";
        std::cout << '\n';
        if (isAdmin())
            std::cout << "6 Add book   7 Add user   8 Delete book   9 Delete user\n";
        std::cout << (isAdmin() ? "X Reset demo data   " : "")
                  << "R Refresh queues   H Help   M switch to "
                  << (isAdmin() ? "User" : "Admin") << "   0 exit\n";
        std::string choice;
        if (!tui::readLine("\nSelect: ", choice)) break;
        choice = trim(choice);
        if (choice == "0" || choice == "q") break;
        if (choice == "M" || choice == "m") { switchRole(); continue; }
        if (choice == "H" || choice == "h") { help(); continue; }
        if (choice == "R" || choice == "r") { refreshAction(); continue; }
        if (isAdmin() && (choice == "X" || choice == "x")) {
            resetDemoAction();
            continue;
        }
        if (choice == "1") { catalog(); continue; }
        if (choice == "2") { users(); continue; }
        if (choice == "3") { circulation(); continue; }
        if (choice == "4") { reservations(); continue; }
        if (choice == "5") {
            if (!isAdmin())
                std::cout << tui::paint("Reports is Admin-only.", tui::red) << '\n';
            else
                reports();
            continue;
        }
        if (isAdmin() && choice == "6") { addBookAction(); continue; }
        if (isAdmin() && choice == "7") { addUserAction(); continue; }
        if (isAdmin() && choice == "8") { deleteBookAction(); continue; }
        if (isAdmin() && choice == "9") { deleteUserAction(); continue; }
    }
    std::cout << "\nDesk closed.\n";
    return 0;
}
}  // namespace desk
