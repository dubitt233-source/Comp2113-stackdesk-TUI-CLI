#include "desk.h"
#include <algorithm>
namespace desk {
UserRow userRow(const State& s, const User& u) {
    UserRow row;
    row.id = u.id;
    row.name = u.name;
    row.contact = u.contact;
    row.tier = u.tier;
    row.openLoans = 0;
    row.overdue = 0;
    for (const Loan& l : s.loans) {
        if (l.user != u.id || l.closed) continue;
        ++row.openLoans;
        if (l.due < s.day) ++row.overdue;
    }
    return row;
}

std::vector<UserRow> listUsers(const State& s, const std::string& search) {
    std::string key = lowerAscii(search);
    if (!key.empty()) validText(search);
    std::vector<UserRow> rows;
    for (const auto& item : s.users) {
        const User& u = item.second;
        if (!key.empty()) {
            const bool matched = lowerAscii(u.id).find(key) != std::string::npos ||
                lowerAscii(u.name).find(key) != std::string::npos ||
                lowerAscii(u.contact).find(key) != std::string::npos;
            if (!matched) continue;
        }
        rows.push_back(userRow(s, u));
    }
    return rows;
}

void addUser(State& s, const std::string& id, const std::string& name,
             const std::string& contact, Tier tier) {
    validId(id);
    validText(name); validText(contact);
    require(!s.users.count(id), "user ID already exists");
    s.users.emplace(id, User{id, name, contact, tier});
}

void editUser(State& s, const std::string& id, const std::string& name,
              const std::string& contact, Tier tier) {
    User& u = userById(s, id);
    validText(name); validText(contact);
    u.name = name;
    u.contact = contact;
    u.tier = tier;
}

void deleteUser(State& s, const std::string& id) {
    require(s.users.count(id), "unknown user " + id);
    for (const Loan& loan : s.loans)
        if (loan.user == id && !loan.closed)
            throw std::runtime_error("user has an open loan; return it first");
    for (const auto& item : s.books)
        for (const Hold& hold : item.second.holds)
            if (hold.user == id)
                throw std::runtime_error(
                    "user has a reservation; cancel it first");
    s.users.erase(id);
}
}
