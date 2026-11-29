#include "desk.h"
#include <algorithm>
namespace desk {
void offerCopies(Book& b, int onLoan, Date offerDay) {
    // Each free copy promotes the earliest waiting user. An offer is valid for
    // three calendar days (offer day plus the next two).
    int free = b.copies - onLoan - readyCount(b);
    for (Hold& h : b.holds) {
        if (free == 0) break;
        if (h.ready) continue;
        offerDay.plus(3); // ensures the exclusive expiry day is representable
        h.offered = offerDay;
        h.ready = true;
        --free;
    }
}

int advanceDay(State& s, Date target) {
    // Moving backward is allowed so staff can preview another date; it only
    // changes the current day without recomputing history.
    if (target < s.day) { s.day = target; return 0; }
    std::map<std::string,int> active;
    for (const Loan& l : s.loans) if (!l.closed) ++active[l.book];
    int expired = 0;
    for (auto& item : s.books) {
        Book& b = item.second;
        // Ready offers form the head of each queue in offer order.
        while (!b.holds.empty() && b.holds.front().ready) {
            Date expiry = b.holds.front().offered.plus(3);
            if (target < expiry) break;
            do {
                b.holds.pop_front();
                ++expired;
            } while (!b.holds.empty() && b.holds.front().ready && b.holds.front().offered.plus(3) == expiry);
            offerCopies(b, active[b.id], expiry);
        }
    }
    s.day = target;
    return expired;
}

void reserve(State& s, const std::string& bookId, const std::string& userId) {
    Book& b = bookById(s, bookId);
    const User& u = userById(s, userId);
    auto here = std::find_if(b.holds.begin(), b.holds.end(), [&](const Hold& h){return h.user == u.id;});
    require(here == b.holds.end(), "user already in queue");
    for (const Loan& l : s.loans)
        require(l.closed || l.book != b.id || l.user != u.id, "user already has this title");
    require(available(s, b) == 0, "a copy is available; borrow it at the desk");
    b.holds.push_back(Hold{u.id, false, Date()});
}

void cancelHold(State& s, const std::string& bookId, const std::string& userId) {
    Book& b = bookById(s, bookId);
    require(s.users.count(userId), "unknown user " + userId);
    auto here = std::find_if(b.holds.begin(), b.holds.end(), [&](const Hold& h){return h.user == userId;});
    require(here != b.holds.end(), "no reservation for this user");
    b.holds.erase(here);
    offerCopies(b, activeCopies(s, b.id), s.day);
}

std::vector<HoldRow> queueOf(const State& s, const std::string& bookId) {
    require(s.books.count(bookId), "unknown book " + bookId);
    const Book& b = s.books.at(bookId);
    std::vector<HoldRow> rows;
    int position = 0;
    for (const Hold& h : b.holds) {
        HoldRow row;
        row.position = ++position;
        row.user = h.user;
        row.ready = h.ready;
        row.offered = h.offered;
        rows.push_back(row);
    }
    return rows;
}
}
