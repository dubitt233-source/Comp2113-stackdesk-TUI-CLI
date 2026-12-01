#include "desk.h"
#include <algorithm>
namespace desk {
std::string roleName(Role role) { return role == Role::Admin ? "Admin" : "User"; }

BookRow bookRow(const State& s, const Book& b) {
    const int onLoan = activeCopies(s, b.id);
    const int ready = readyCount(b);
    BookRow row;
    row.id = b.id;
    row.title = b.title;
    row.author = b.author;
    row.brief = b.brief;
    row.copies = b.copies;
    row.onLoan = onLoan;
    row.waiting = static_cast<int>(b.holds.size()) - ready;
    row.available = b.copies - onLoan - ready;
    row.topics = b.topics;
    row.rules = b.rules;
    return row;
}

std::vector<BookRow> listBooks(const State& s, const std::string& search) {
    std::string key = lowerAscii(search);
    if (!key.empty()) validText(search);
    std::vector<BookRow> rows;
    for (const auto& item : s.books) {
        const Book& b = item.second;
        if (!key.empty()) {
            bool matched = lowerAscii(b.id).find(key) != std::string::npos ||
                lowerAscii(b.title).find(key) != std::string::npos ||
                lowerAscii(b.author).find(key) != std::string::npos ||
                lowerAscii(b.brief).find(key) != std::string::npos;
            if (!matched)
                for (const std::string& topic : b.topics)
                    if (lowerAscii(topic).find(key) != std::string::npos) { matched = true; break; }
            if (!matched) continue;
        }
        rows.push_back(bookRow(s, b));
    }
    return rows;
}

namespace {
void validateTitleRules(int longLimit) {
    require(longLimit == 0 || (longLimit >= 14 && longLimit <= 9999),
            "long-loan limit must be 0 (no limit) or 14-9999 days");
}
}  // namespace

std::string titleRulesText(const TitleRules& rules) {
    std::string text = rules.shortLoan ? "Short loan (7 days)" : "Long loan";
    if (!rules.shortLoan && rules.longLimit > 0)
        text += " · limit " + std::to_string(rules.longLimit) + " days";
    text += rules.renewable ? " · renewable" : " · not renewable";
    return text;
}

void addBook(State& s, const std::string& id, const std::string& title,
             const std::string& author, const std::string& brief, int copies,
             int longLimit, bool shortLoan, bool renewable) {
    validId(id);
    require(title.size() <= 160, "title must be at most 160 bytes");
    require(author.size() <= 160, "author must be at most 160 bytes");
    require(brief.size() <= 160, "brief must be at most 160 bytes");
    validText(title); validText(author);
    if (!brief.empty()) validText(brief);
    require(copies >= 1 && copies <= 9999, "copy count must be 1-9999");
    validateTitleRules(longLimit);
    require(!s.books.count(id), "book ID already exists");
    s.books.emplace(id, Book{id, title, author, brief, copies, {}, {},
                             TitleRules{longLimit, shortLoan, renewable}});
}

void editBook(State& s, const std::string& id, const std::string& title,
              const std::string& author, const std::string& brief, int copies,
              int longLimit, bool shortLoan, bool renewable) {
    Book& b = bookById(s, id);
    validText(title); validText(author);
    require(title.size() <= 160 && author.size() <= 160 && brief.size() <= 160,
            "text field must be at most 160 bytes");
    if (!brief.empty()) validText(brief);
    require(copies >= 1 && copies <= 9999, "copy count must be 1-9999");
    validateTitleRules(longLimit);
    const int out = activeCopies(s, b.id);
    require(copies >= out + readyCount(b), "copy count would break an active loan or pickup promise");
    b.title = title;
    b.author = author;
    b.brief = brief;
    b.copies = copies;
    b.rules = TitleRules{longLimit, shortLoan, renewable};
    offerCopies(b, out, s.day);
}

void setTopics(State& s, const std::string& id, const std::string& topics) {
    Book& b = bookById(s, id);
    b.topics = parseTopics(topics);
}

// Update every editable field at once, including the book id. The rename moves
// the map entry, the topics and the hold queue, and rewrites loan references so
// the register, reader history and reports all follow the new id.
void updateBook(State& s, const std::string& oldId, const std::string& newId,
                const std::string& title, const std::string& author,
                const std::string& brief, int copies,
                const std::string& topics, int longLimit, bool shortLoan,
                bool renewable) {
    Book& b = bookById(s, oldId);
    validText(title);
    validText(author);
    require(title.size() <= 160 && author.size() <= 160 && brief.size() <= 160,
            "text field must be at most 160 bytes");
    if (!brief.empty()) validText(brief);
    require(copies >= 1 && copies <= 9999, "copy count must be 1-9999");
    validateTitleRules(longLimit);
    const int out = activeCopies(s, oldId);
    require(copies >= out + readyCount(b),
            "copy count would break an active loan or pickup promise");
    Words parsedTopics = parseTopics(topics);
    const TitleRules parsedRules{longLimit, shortLoan, renewable};
    if (newId == oldId) {
        b.title = title;
        b.author = author;
        b.brief = brief;
        b.copies = copies;
        b.topics = std::move(parsedTopics);
        b.rules = parsedRules;
        offerCopies(b, out, s.day);
        return;
    }
    validId(newId);
    require(!s.books.count(newId), "book ID already exists");
    for (Loan& loan : s.loans)
        if (loan.book == oldId) loan.book = newId;
    Book moved = std::move(b);
    s.books.erase(oldId);
    moved.id = newId;
    moved.title = title;
    moved.author = author;
    moved.brief = brief;
    moved.copies = copies;
    moved.topics = std::move(parsedTopics);
    moved.rules = parsedRules;
    Book& inserted = s.books.emplace(newId, std::move(moved)).first->second;
    offerCopies(inserted, out, s.day);
}

void deleteBook(State& s, const std::string& id) {
    require(s.books.count(id), "unknown book " + id);
    require(activeCopies(s, id) == 0, "book has copies on loan");
    require(s.books.at(id).holds.empty(),
            "book has readers waiting; cancel the reservations first");
    s.books.erase(id);
}
}
