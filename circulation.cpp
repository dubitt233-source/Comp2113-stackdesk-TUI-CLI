#include "desk.h"
#include <algorithm>
namespace desk {
namespace {
bool hasOverdue(const State& s, const std::string& user) {
    // Only this user's own open loans matter; another user's overdue never blocks.
    for (const Loan& l : s.loans)
        if (!l.closed && l.user == user && l.due < s.day) return true;
    return false;
}
std::string statusOf(const State& s, const Loan& l) {
    if (l.closed) return "Returned " + l.returned.str();
    if (l.due < s.day) return "Overdue";
    if (l.due == s.day) return "Due today";
    return "On loan";
}
LoanRow loanRow(const State& s, const Loan& l) {
    LoanRow row;
    row.book = l.book;
    row.user = l.user;
    row.tier = l.tier;
    row.issued = l.issued;
    row.due = l.due;
    row.renewals = l.renewals;
    row.closed = l.closed;
    row.returned = l.returned;
    row.daysLate = l.closed ? 0 : std::max(0, s.day - l.due);
    row.status = statusOf(s, l);
    return row;
}
}
void borrowBook(State& s, const Policies& rules, const std::string& bookId,
                const std::string& userId) {
    Book& b = bookById(s, bookId);
    const User& u = userById(s, userId);
    auto current = std::find_if(s.loans.begin(), s.loans.end(), [&](const Loan& l){
        return !l.closed && l.book == b.id && l.user == u.id;
    });
    require(current == s.loans.end(), "user already has this title");
    require(!hasOverdue(s, u.id), "return overdue loans first");
    const LoanPolicy& p = rules.get(u.tier);
    auto count = std::count_if(s.loans.begin(), s.loans.end(),
                               [&](const Loan& l){return !l.closed && l.user == u.id;});
    require(count < p.maxLoans(), "user loan limit reached");
    auto hold = std::find_if(b.holds.begin(), b.holds.end(), [&](const Hold& h){return h.user == u.id;});
    if (hold == b.holds.end()) {
        require(available(s, b) > 0, "no copy available; join the waiting queue instead");
    } else {
        require(hold->ready, "user is still waiting in the queue");
        b.holds.erase(hold);
    }
    const Date due = s.day.plus(p.days());
    s.loans.push_back(Loan{b.id, u.id, u.tier, s.day, due, 0, false, Date()});
}

void returnBook(State& s, const std::string& bookId, const std::string& userId) {
    Book& b = bookById(s, bookId);
    userById(s, userId);
    auto current = std::find_if(s.loans.begin(), s.loans.end(), [&](const Loan& l){
        return !l.closed && l.book == b.id && l.user == userId;
    });
    require(current != s.loans.end(), "no open loan for this book and user");
    require(!(s.day < current->issued),
            "loan is dated after the desk date; move the date forward or remove the invalid record");
    current->closed = true;
    current->returned = s.day;
    // Move the closed loan to the end so return order stays in the snapshot.
    Loan done = *current;
    s.loans.erase(current);
    s.loans.push_back(std::move(done));
    offerCopies(b, activeCopies(s, b.id), s.day);
}

void renewLoan(State& s, const Policies& rules, const std::string& bookId,
               const std::string& userId) {
    Book& b = bookById(s, bookId);
    userById(s, userId);
    auto current = std::find_if(s.loans.begin(), s.loans.end(), [&](const Loan& l){
        return !l.closed && l.book == b.id && l.user == userId;
    });
    require(current != s.loans.end(), "no open loan for this book and user");
    require(!(s.day < current->issued),
            "loan is dated after the desk date; move the date forward or remove the invalid record");
    require(!hasOverdue(s, userId), "return overdue loans first");
    require(b.holds.empty(), "another user has reserved this title");
    const LoanPolicy& p = rules.get(current->tier);
    require(current->renewals < p.maxRenewals(), "renewal limit reached");
    ++current->renewals;
    // A renewal restarts one full term from the desk date. The span stays fixed
    // to the tier (14 student / 28 faculty), regardless of renewal count.
    current->issued = s.day;
    current->due = s.day.plus(p.days());
}

std::vector<LoanRow> userHistory(const State& s, const std::string& userId) {
    require(s.users.count(userId), "unknown user " + userId);
    std::vector<LoanRow> rows;
    for (std::size_t i = 0; i < s.loans.size(); ++i) {
        if (s.loans[i].user != userId) continue;
        LoanRow row = loanRow(s, s.loans[i]);
        row.seq = static_cast<int>(i);
        rows.push_back(row);
    }
    // Newest activity first: open loans, then most recently returned. The seq
    // tie-breaker keeps same-day entries in a stable, log-based order.
    std::sort(rows.begin(), rows.end(), [](const LoanRow& a, const LoanRow& b) {
        const bool aClosed = a.closed, bClosed = b.closed;
        if (aClosed != bClosed) return !aClosed;
        if (aClosed) {
            if (!(a.returned == b.returned)) return b.returned < a.returned;
            return a.seq > b.seq;
        }
        if (!(a.due == b.due)) return a.due < b.due;
        return a.seq < b.seq;
    });
    return rows;
}

std::vector<LoanRow> allLoans(const State& s) {
    std::vector<LoanRow> rows;
    for (std::size_t i = 0; i < s.loans.size(); ++i) {
        LoanRow row = loanRow(s, s.loans[i]);
        row.seq = static_cast<int>(i);
        rows.push_back(row);
    }
    std::sort(rows.begin(), rows.end(), [](const LoanRow& a, const LoanRow& b) {
        const bool aClosed = a.closed, bClosed = b.closed;
        if (aClosed != bClosed) return !aClosed;
        if (aClosed) {
            if (!(a.returned == b.returned)) return b.returned < a.returned;
            return a.seq > b.seq;
        }
        if (!(a.due == b.due)) return a.due < b.due;
        return a.seq < b.seq;
    });
    return rows;
}

// Permanently remove one entry from the loan log. Deleting an open loan frees
// its copy again, so the next waiting reader can be offered the title.
void deleteLoan(State& s, std::size_t index) {
    require(index < s.loans.size(), "unknown loan record");
    const Loan removed = s.loans[index];
    s.loans.erase(s.loans.begin() + static_cast<std::ptrdiff_t>(index));
    if (!removed.closed) {
        const auto it = s.books.find(removed.book);
        if (it != s.books.end())
            offerCopies(it->second, activeCopies(s, removed.book), s.day);
    }
}

bool loanIsInvalid(const Loan& loan, Date today) {
    if (today < loan.issued) return true;              // borrow/renew in the future
    if (loan.due < loan.issued) return true;           // due before it was issued
    if (!loan.closed) return false;
    if (loan.returned < loan.issued) return true;      // returned before it was issued
    return today < loan.returned;                      // return recorded in the future
}

bool loanIsInvalid(const LoanRow& row, Date today) {
    if (today < row.issued) return true;
    if (row.due < row.issued) return true;
    if (!row.closed) return false;
    if (row.returned < row.issued) return true;
    return today < row.returned;
}

int removeInvalidLoans(State& s) {
    int removed = 0;
    for (std::size_t i = s.loans.size(); i-- > 0;) {
        if (!loanIsInvalid(s.loans[i], s.day)) continue;
        const Loan gone = s.loans[i];
        s.loans.erase(s.loans.begin() + static_cast<std::ptrdiff_t>(i));
        ++removed;
        if (!gone.closed) {
            const auto it = s.books.find(gone.book);
            if (it != s.books.end())
                offerCopies(it->second, activeCopies(s, gone.book), s.day);
        }
    }
    return removed;
}
}
