#include "tui.h"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <sstream>
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif
namespace desk {
namespace tui {
namespace {
// ANSI escape sequences are plain strings; no terminal library is linked.
const char* kReset  = "\x1b[0m";
const char* kBold   = "\x1b[1m";
const char* kDim    = "\x1b[2m";
const char* kGreen  = "\x1b[32m";
const char* kRed    = "\x1b[31m";
const char* kYellow = "\x1b[33m";
const char* kCyan   = "\x1b[36m";
bool tty = false;
bool ttyChecked = false;

std::size_t step(const std::string& text, std::size_t i) {
    // Return the length of one UTF-8 code point starting at i.
    unsigned char c = static_cast<unsigned char>(text[i]);
    std::size_t n = 1;
    if (c >= 0xF0) n = 4;
    else if (c >= 0xE0) n = 3;
    else if (c >= 0xC0) n = 2;
    if (i + n > text.size()) n = 1;
    return n;
}
}
const char* reset = kReset;
const char* bold = kBold;
const char* dim = kDim;
const char* green = kGreen;
const char* red = kRed;
const char* yellow = kYellow;
const char* cyan = kCyan;

bool interactive() {
    if (!ttyChecked) {
#ifdef _WIN32
        tty = _isatty(_fileno(stdout)) != 0;
#else
        tty = isatty(fileno(stdout)) != 0;
#endif
        ttyChecked = true;
    }
    return tty;
}

bool inputInteractive() {
#ifdef _WIN32
    return _isatty(_fileno(stdin)) != 0;
#else
    return isatty(fileno(stdin)) != 0;
#endif
}

std::string paint(const std::string& text, const char* colour) {
    if (!interactive()) return text;
    return std::string(colour) + text + kReset;
}

void clear() {
    if (interactive()) std::cout << "\x1b[2J\x1b[H";
}

void line() { std::cout << '\n'; }

std::string repeat(const std::string& unit, int count) {
    std::string out;
    for (int i = 0; i < count; ++i) out += unit;
    return out;
}

int width(const std::string& text) {
    int count = 0;
    for (std::size_t i = 0; i < text.size();) {
        // Skip ANSI colour codes so painted strings measure their visible width.
        if (text[i] == '\x1b') {
            std::size_t j = i + 1;
            if (j < text.size() && text[j] == '[') {
                ++j;
                while (j < text.size() && !(text[j] >= '@' && text[j] <= '~')) ++j;
                i = (j < text.size()) ? j + 1 : text.size();
                continue;
            }
        }
        const std::size_t n = step(text, i);
        if (n == 1) ++count;
        else if (static_cast<unsigned char>(text[i]) < 0xC0) ++count; // stray byte
        i += n;
    }
    return count;
}

std::string clip(const std::string& text, int columns) {
    if (width(text) <= columns) return text;
    if (columns <= 1) return ".";
    std::string out;
    int used = 0;
    for (std::size_t i = 0; i < text.size();) {
        if (text[i] == '\x1b') { // copy escape sequence untouched
            std::size_t j = i + 1;
            if (j < text.size() && text[j] == '[') {
                ++j;
                while (j < text.size() && !(text[j] >= '@' && text[j] <= '~')) ++j;
                j = (j < text.size()) ? j + 1 : text.size();
            } else j = text.size();
            out += text.substr(i, j - i);
            i = j;
            continue;
        }
        const std::size_t n = step(text, i);
        const bool counts = n > 1 || static_cast<unsigned char>(text[i]) >= 0xC0;
        if (counts && used + 1 > columns - 1) break;
        if (!counts && used + 1 > columns - 1) break;
        out += text.substr(i, n);
        ++used;
        i += n;
    }
    return out + ".";
}

std::string padRight(const std::string& text, int columns) {
    const int w = width(text);
    if (w >= columns) return clip(text, columns);
    return text + repeat(" ", columns - w);
}

std::string padLeft(const std::string& text, int columns) {
    const int w = width(text);
    if (w >= columns) return clip(text, columns);
    return repeat(" ", columns - w) + text;
}

std::string rule(const std::vector<Column>& columns) {
    std::string out = "+";
    for (const Column& c : columns) out += repeat("-", c.width + 2) + "+";
    return out;
}

std::string table(const std::vector<Column>& columns,
                  const std::vector<std::vector<std::string>>& rows) {
    std::ostringstream out;
    out << rule(columns) << '\n' << "|";
    for (const Column& c : columns) out << ' ' << padRight(c.header, c.width) << " |";
    out << '\n' << rule(columns);
    for (const auto& row : rows) {
        out << '\n' << "|";
        for (std::size_t i = 0; i < columns.size(); ++i) {
            const std::string cell = i < row.size() ? row[i] : "";
            out << ' ' << (columns[i].right ? padLeft(cell, columns[i].width)
                                            : padRight(cell, columns[i].width)) << " |";
        }
    }
    out << '\n' << rule(columns);
    return out.str();
}

std::string panel(const std::string& title, const std::vector<std::string>& body) {
    int inner = 0;
    for (const std::string& row : body) inner = std::max(inner, width(row));
    inner = std::max(inner, width(title));
    std::ostringstream out;
    out << "+" << repeat("-", inner + 2) << "+\n";
    out << "| " << padRight(title, inner) << " |\n";
    out << "+" << repeat("-", inner + 2) << "+\n";
    for (const std::string& row : body) out << "| " << padRight(row, inner) << " |\n";
    out << "+" << repeat("-", inner + 2) << "+";
    return out.str();
}

bool readLine(const std::string& prompt, std::string& value) {
    std::cout << prompt << std::flush;
    if (!std::getline(std::cin, value)) return false;
    if (!value.empty() && value.back() == '\r') value.pop_back();
    return true;
}

bool readInt(const std::string& prompt, int low, int high, int& value, bool& badInput) {
    std::string text;
    badInput = false;
    if (!readLine(prompt, text)) return false;
    std::istringstream in(text);
    in >> value;
    if (in.fail() || !(in >> std::ws).eof() || value < low || value > high) {
        badInput = true;
    }
    return true;
}
}
}
