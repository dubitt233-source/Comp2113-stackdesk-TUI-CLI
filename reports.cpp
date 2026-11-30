#include "desk.h"
#include <algorithm>
#include <sstream>
namespace desk {
namespace {
// Escape one CSV cell. A leading = + - or @ is prefixed with a quote so a
// spreadsheet does not treat the text as a formula.
std::string cell(const std::string& value) {
    std::string out(1, '"');
    std::size_t first = value.find_first_not_of(' ');
    if (first != std::string::npos && std::string("=+-@").find(value[first]) != std::string::npos)
        out += '\'';
    for (char c : value) {
        if (c == '"') out += '"';
        out += c;
    }
    return out + '"';
}
const char* statusText(const LoanRow& l) {
    if (l.closed) return "returned";
    if (l.daysLate > 0) return "overdue";
    return "on loan";
}
std::string loanLine(const LoanRow& l) {
    std::ostringstream out;
    out << cell(l.book) << ',' << cell(l.user) << ',' << tierName(l.tier) << ','
        << l.issued.str() << ',' << l.due.str() << ',' << l.renewals << ','
        << (l.closed ? l.returned.str() : "") << ',' << l.daysLate << ','
        << statusText(l);
    return out.str();
}
const char* loanHeader() {
    return "book_id,user_id,tier,issued,due,renewals,returned,days_late,status\r\n";
}
}
std::string userCsv(const State& s, const std::string& userId) {
    userById(s, userId);
    std::string out = loanHeader();
    for (const LoanRow& l : userHistory(s, userId)) out += loanLine(l) + "\r\n";
    return out;
}
std::string allUsersCsv(const State& s) {
    std::string out = loanHeader();
    for (const LoanRow& l : allLoans(s)) out += loanLine(l) + "\r\n";
    return out;
}

std::vector<UserSummaryRow> userSummaries(const State& s) {
    std::vector<UserSummaryRow> rows;
    for (const auto& item : s.users) {
        const User& u = item.second;
        UserSummaryRow row{u.id, u.name, u.tier, 0, 0, 0, 0};
        for (const Loan& loan : s.loans) {
            if (loan.user != u.id) continue;
            ++row.borrowed;
            row.renewals += loan.renewals;
            if (loan.closed) {
                ++row.returned;
                if (loan.due < loan.returned) ++row.lateReturned;
            }
        }
        rows.push_back(std::move(row));
    }
    return rows;
}

// The All users tab's preview and its downloaded CSV use the same summary.
std::string userSummaryCsv(const State& s) {
    std::string out =
        "user,tier,borrowed,renewals,returned,late_returned\r\n";
    for (const UserSummaryRow& row : userSummaries(s)) {
        out += cell(row.name + " (" + row.id + ")") + ',' +
               tierName(row.tier) + ',' + std::to_string(row.borrowed) + ',' +
               std::to_string(row.renewals) + ',' +
               std::to_string(row.returned) + ',' +
               std::to_string(row.lateReturned) + "\r\n";
    }
    return out;
}

// Default download names: one reader's report, the All users summary, or the
// inventory export. The reader id is reduced to file-safe characters.
std::string reportFileName(int tab, const std::string& readerId) {
    if (tab == 1) return "report_all_users.csv";
    if (tab == 2) return "report_inventory.csv";
    std::string safe;
    for (char c : readerId) {
        const bool keep = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                          (c >= '0' && c <= '9') || c == '_' || c == '-';
        safe.push_back(keep ? c : '_');
    }
    if (safe.empty()) safe = "reader";
    return "report_" + safe + ".csv";
}

std::string inventoryCsv(const State& s) {
    std::ostringstream out;
    out << "book_id,title,author,copies,on_loan,available,waiting,topics\r\n";
    long long totalCopies = 0, totalOnLoan = 0, totalWaiting = 0;
    for (const auto& item : s.books) {
        const BookRow r = bookRow(s, item.second);
        totalCopies += r.copies;
        totalOnLoan += r.onLoan;
        totalWaiting += r.waiting;
        out << cell(r.id) << ',' << cell(r.title) << ',' << cell(r.author) << ','
            << r.copies << ',' << r.onLoan << ',' << r.available << ',' << r.waiting << ','
            << cell(topicList(r.topics)) << "\r\n";
    }
    // Summary row so the report also answers "how much is out" at a glance.
    out << "TOTAL," << s.books.size() << " titles," << cell(std::to_string(s.users.size()) + " users") << ','
        << totalCopies << ',' << totalOnLoan << ',' << (totalCopies - totalOnLoan) << ','
        << totalWaiting << ",\r\n";
    return out.str();
}
}
