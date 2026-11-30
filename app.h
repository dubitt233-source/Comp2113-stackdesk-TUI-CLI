#ifndef DESK_APP_H
#define DESK_APP_H
#include "desk.h"
#include "storage.h"
#include <string>
namespace desk {
// Interactive terminal desk. Owns the loaded state and the current role, and
// persists after every successful change.
class App {
public:
    struct Options {
        std::string database = "stackdesk.db";
        bool hasDate = false;
        Date day;
        bool seed = false;
    };
    App(const Options& options);
    // Run the line-based menu loop. Returns a process exit status.
    int run();
    // Run the full-screen FTXUI desk. The caller must ensure a terminal is
    // available; run() remains the fallback for pipes and scripted tests.
    int runTui();
    // Render one TUI frame of a section to a string without touching the
    // terminal. A loanFilter >= 0 also selects the Circulation view
    // (0 Active, 1 Recent, 2 Returned) for deterministic filter checks.
    std::string renderTuiFrame(int width, int height, int section,
                               int loanFilter = -1);
private:
    Storage storage_;
    State state_;
    Policies policies_;
    Role role_;
    bool fixedDate_;
    std::string database_;

    // Menu surfaces.
    bool catalog();
    bool users();
    bool circulation();
    bool reservations();
    bool reports();

    // Mutating actions. Each edits a draft, saves it, then adopts it on success.
    void borrowAction();
    void returnAction();
    void renewAction();
    void reserveAction();
    void addBookAction();
    void editBookAction();
    void topicsAction();
    void addUserAction();
    void editUserAction();
    void setDateAction();
    void refreshAction();
    void resetDemoAction();
    void deleteBookAction();
    void deleteUserAction();
    void deleteLoanAction();
    bool chooseBook(std::string& id);
    bool chooseUser(std::string& id);
    void showBookChoices(const std::string& term);
    void showUserChoices(const std::string& term);
    bool confirmAction(const std::string& question);
    void help();

    void switchRole();
    void drawHeader(const std::string& title) const;
    bool isAdmin() const { return role_ == Role::Admin; }
    bool chooseMode();
    // Fill a brand-new database with fictional records for a demo.
    void seedDemo();
};
}
#endif
