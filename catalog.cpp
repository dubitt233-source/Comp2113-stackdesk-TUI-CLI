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

void addBook(State& s, const std::string& id, const std::string& title,
             const std::string& author, const std::string& brief, int copies) {
    validId(id);
    require(title.size() <= 160, "title must be at most 160 bytes");
    require(author.size() <= 160, "author must be at most 160 bytes");
    require(brief.size() <= 160, "brief must be at most 160 bytes");
    validText(title); validText(author);
    if (!brief.empty()) validText(brief);
    require(copies >= 1 && copies <= 9999, "copy count must be 1-9999");
    require(!s.books.count(id), "book ID already exists");
    s.books.emplace(id, Book{id, title, author, brief, copies, {}, {}});
}

void editBook(State& s, const std::string& id, const std::string& title,
              const std::string& author, const std::string& brief, int copies) {
    Book& b = bookById(s, id);
    validText(title); validText(author);
    require(title.size() <= 160 && author.size() <= 160 && brief.size() <= 160,
            "text field must be at most 160 bytes");
    if (!brief.empty()) validText(brief);
    require(copies >= 1 && copies <= 9999, "copy count must be 1-9999");
    const int out = activeCopies(s, b.id);
    require(copies >= out + readyCount(b), "copy count would break an active loan or pickup promise");
    b.title = title;
    b.author = author;
    b.brief = brief;
    b.copies = copies;
    offerCopies(b, out, s.day);
}

void setTopics(State& s, const std::string& id, const std::string& topics) {
    Book& b = bookById(s, id);
    b.topics = parseTopics(topics);
}
}
