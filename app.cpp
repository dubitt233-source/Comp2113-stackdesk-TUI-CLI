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
    seedDemoData(state_);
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

}
