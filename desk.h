#ifndef DESK_ACTIONS_H
#define DESK_ACTIONS_H
#include "model.h"
#include <string>
#include <vector>
namespace desk {
// The desk runs in one of two modes. Admin may edit records and move the date.
enum class Role { User, Admin };
std::string roleName(Role role);

// Read-only row types rendered by the terminal screens and the CSV exports.
struct BookRow {
    std::string id, title, author, brief;
    int copies, available, onLoan, waiting;
    Words topics;
    TitleRules rules;
};
struct UserRow {
    std::string id, name, contact;
    Tier tier;
    int openLoans, overdue;
};
struct LoanRow {
    std::string book, user;
    Tier tier;
    Date issued, due;
    int renewals;
    bool closed;
    Date returned;
    int daysLate;      // >0 when the loan is past due on the desk date
    std::string status; // On loan / Returned / Overdue wording
    int seq = 0;       // position in the loan log, to order same-day loans
    LoanTerms terms;
    Date renewedOn;
    bool renewed = false;
};
struct HoldRow {
    int position;
    std::string user;
    bool ready;
    Date offered;      // valid only when ready
};
struct UserSummaryRow {
    std::string id, name;
    Tier tier;
    int borrowed, renewals, returned, lateReturned;
};

// Catalog. Mutating calls are rejected for non-admin roles by the caller.
std::vector<BookRow> listBooks(const State& s, const std::string& search);
BookRow bookRow(const State& s, const Book& b);
void addBook(State& s, const std::string& id, const std::string& title,
             const std::string& author, const std::string& brief, int copies,
             int longLimit = 0, bool shortLoan = false, bool renewable = true);
void editBook(State& s, const std::string& id, const std::string& title,
              const std::string& author, const std::string& brief, int copies,
              int longLimit = 0, bool shortLoan = false, bool renewable = true);
void setTopics(State& s, const std::string& id, const std::string& topics);
void updateBook(State& s, const std::string& oldId, const std::string& newId,
                const std::string& title, const std::string& author,
                const std::string& brief, int copies,
                const std::string& topics, int longLimit = 0,
                bool shortLoan = false, bool renewable = true);
void deleteBook(State& s, const std::string& id);
std::string titleRulesText(const TitleRules& rules);
// Effective period/window/limit for a new checkout of this title.
LoanTerms termsAtCheckout(const Policies& rules, Tier tier, const Book& book);

// Users.
std::vector<UserRow> listUsers(const State& s, const std::string& search);
UserRow userRow(const State& s, const User& u);
void addUser(State& s, const std::string& id, const std::string& name,
             const std::string& contact, Tier tier);
void editUser(State& s, const std::string& id, const std::string& name,
              const std::string& contact, Tier tier);
void deleteUser(State& s, const std::string& id);

// Circulation.
void borrowBook(State& s, const Policies& rules, const std::string& bookId,
                const std::string& userId);
void returnBook(State& s, const std::string& bookId, const std::string& userId);
void renewLoan(State& s, const Policies& rules, const std::string& bookId,
               const std::string& userId);
std::vector<LoanRow> userHistory(const State& s, const std::string& userId);
std::vector<LoanRow> allLoans(const State& s);
void deleteLoan(State& s, std::size_t index);

// Reservations.
void reserve(State& s, const std::string& bookId, const std::string& userId);
void cancelHold(State& s, const std::string& bookId, const std::string& userId);
std::vector<HoldRow> queueOf(const State& s, const std::string& bookId);
// Frees copies whose pickup window expired, then re-offers the queue.
int advanceDay(State& s, Date target);
// Latest date recorded by a loan, return or ready pickup offer. Used to stop
// the desk date moving before recorded activity.
bool latestActivityDate(const State& s, Date& latest);
// A loan is invalid when one of its dates is impossible on the desk date.
bool loanIsInvalid(const Loan& loan, Date today);
bool loanIsInvalid(const LoanRow& row, Date today);
void offerCopies(Book& b, int onLoan, Date offerDay);
// Re-offers every free copy to the head of that title's waiting queue and
// returns how many waiting readers were newly marked ready.
int reconcileReservations(State& s);

// Reports (CSV text).
std::string userCsv(const State& s, const std::string& userId);
std::string allUsersCsv(const State& s);
std::string inventoryCsv(const State& s);
std::string userSummaryCsv(const State& s);
std::string reportFileName(int tab, const std::string& readerId);
std::vector<UserSummaryRow> userSummaries(const State& s);
// Replaces state with the seeded demonstration records, relative to state.day.
void seedDemoData(State& state);
}
#endif
