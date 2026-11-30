#include "model.h"
#include <algorithm>
#include <cctype>
namespace desk {
void require(bool ok, const std::string& message) { if (!ok) throw std::runtime_error(message); }
void validId(const std::string& id) {
    require(!id.empty() && id.size() <= 24, "ID must be 1-24 ASCII letters, digits, hyphens or underscores");
    for (char c : id)
        require((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')
                || c == '-' || c == '_', "invalid character in ID");
}
void validText(const std::string& value) {
    require(value.find_first_not_of(' ') != std::string::npos && value.size() <= 160,
            "text field must contain 1-160 bytes and a non-space character");
    for (unsigned char c : value) require(c >= 32 && c != 127, "control character in text");
}
void requireBookIdFormat(const std::string& id) {
    const auto letter = [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
    };
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    require(id.size() == 5 && letter(id[0]) && letter(id[1]) &&
                digit(id[2]) && digit(id[3]) && digit(id[4]),
            "Book ID must be 2 letters followed by 3 digits (e.g. BK101)");
}
void requireUserIdFormat(const std::string& id) {
    const auto letter = [](char c) {
        return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
    };
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    require(id.size() == 3 && letter(id[0]) && digit(id[1]) && digit(id[2]),
            "User ID must be 1 letter followed by 2 digits (e.g. S01)");
}
int number(const std::string& s, int low, int high) {
    require(!s.empty(), "expected a nonnegative integer");
    int result = 0;
    for (char c : s) {
        require(c >= '0' && c <= '9', "expected a nonnegative integer");
        int digit = c - '0';
        require(result < high / 10 || (result == high / 10 && digit <= high % 10),
                "integer out of range");
        result = result * 10 + digit;
    }
    require(result >= low, "integer out of range");
    return result;
}
std::string lowerAscii(std::string s) {
    for (char& c : s) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    return s;
}
Words parseTopics(const std::string& text) {
    require(text.size() <= 160, "topic list must be at most 160 bytes");
    if (text.find_first_not_of(' ') == std::string::npos) return {};
    Words result;
    std::size_t start = 0;
    while (true) {
        const std::size_t comma = text.find(',', start);
        const std::string raw = lowerAscii(text.substr(start, comma == std::string::npos ? comma : comma - start));
        std::string topic;
        bool hasWord = false;
        bool spaced = false;
        for (char c : raw) {
            if (c == ' ') { spaced = !topic.empty(); continue; }
            const bool alnum = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9');
            require(alnum || c == '+' || c == '#' || c == '-', "invalid character in a topic");
            hasWord = hasWord || alnum;
            if (spaced) topic += ' ';
            spaced = false;
            topic += c;
        }
        require(hasWord && topic.size() <= 24, "each topic needs a letter or digit and must fit in 24 bytes");
        if (std::find(result.begin(), result.end(), topic) == result.end()) result.push_back(topic);
        require(result.size() <= 8, "a book can have at most eight topics");
        if (comma == std::string::npos) break;
        start = comma + 1;
    }
    std::sort(result.begin(), result.end());
    return result;
}
std::string topicList(const Words& topics) {
    std::string list;
    for (const std::string& topic : topics) {
        if (!list.empty()) list += ',';
        list += topic;
    }
    return list;
}
Book& bookById(State& s, const std::string& id) {
    auto it = s.books.find(id); require(it != s.books.end(), "unknown book " + id); return it->second;
}
const Book& bookById(const State& s, const std::string& id) {
    auto it = s.books.find(id); require(it != s.books.end(), "unknown book " + id); return it->second;
}
User& userById(State& s, const std::string& id) {
    auto it = s.users.find(id); require(it != s.users.end(), "unknown user " + id); return it->second;
}
const User& userById(const State& s, const std::string& id) {
    auto it = s.users.find(id); require(it != s.users.end(), "unknown user " + id); return it->second;
}
int activeCopies(const State& s, const std::string& id) {
    int n = 0;
    for (const Loan& l : s.loans) if (!l.closed && l.book == id) ++n;
    return n;
}
int readyCount(const Book& b) {
    return static_cast<int>(std::count_if(b.holds.begin(), b.holds.end(), [](const Hold& h){return h.ready;}));
}
int available(const State& s, const Book& b) { return b.copies - activeCopies(s, b.id) - readyCount(b); }
std::string bookLine(const State& s, const Book& b) {
    return b.id + " | " + b.title + " | " + b.author + " | copies=" + std::to_string(b.copies)
        + " available=" + std::to_string(available(s, b))
        + " onloan=" + std::to_string(activeCopies(s, b.id))
        + " waiting=" + std::to_string(static_cast<int>(b.holds.size()) - readyCount(b))
        + (b.brief.empty() ? "" : " | " + b.brief);
}
std::string userLine(const User& u) {
    return u.id + " | " + u.name + " | " + tierName(u.tier) + " | " + u.contact;
}
namespace { bool space(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; } }
Words split(const std::string& line) {
    Words fields;
    std::size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && space(line[i])) ++i;
        if (i == line.size()) break;
        std::string word;
        if (line[i] == '"') {
            ++i;
            while (i < line.size() && line[i] != '"') {
                if (line[i] == '\\') {
                    ++i; require(i < line.size() && (line[i] == '\\' || line[i] == '"'), "invalid quoted escape");
                }
                word += line[i++];
            }
            require(i < line.size(), "unterminated quoted field"); ++i;
            require(i == line.size() || space(line[i]), "expected space after quote");
        } else {
            while (i < line.size() && !space(line[i])) {
                require(line[i] != '"', "quote the entire field"); word += line[i++];
            }
        }
        fields.push_back(word);
    }
    return fields;
}
std::string quote(const std::string& value) {
    std::string out(1, '"');
    for (char c : value) { if (c == '"' || c == '\\') out += '\\'; out += c; }
    return out + '"';
}
}
