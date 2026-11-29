#ifndef DESK_TUI_H
#define DESK_TUI_H
#include <string>
#include <vector>
namespace desk {
namespace tui {
// True when standard output is an interactive terminal. When false (piped or
// captured), colour and full-screen clears are suppressed so logs stay readable.
bool interactive();
// True when standard input is an interactive terminal as well. The full-screen
// desk needs both ends to be a terminal; otherwise the menu fallback is used.
bool inputInteractive();

// --- styling -------------------------------------------------------------
extern const char* reset;
extern const char* bold;
extern const char* dim;
extern const char* green;
extern const char* red;
extern const char* yellow;
extern const char* cyan;
// Wrap text in a colour only when interactive() is true.
std::string paint(const std::string& text, const char* colour);

// --- screen --------------------------------------------------------------
void clear();
void line();
std::string repeat(const std::string& unit, int count);

// Visible width of UTF-8 text (continuation bytes are not counted).
int width(const std::string& text);
std::string padRight(const std::string& text, int columns);
std::string padLeft(const std::string& text, int columns);
// Truncate to a display width, appending an ellipsis when cut.
std::string clip(const std::string& text, int columns);

// --- panels and tables ---------------------------------------------------
// Draw a titled panel around already-formatted body lines.
std::string panel(const std::string& title, const std::vector<std::string>& body);
struct Column { std::string header; int width; bool right; };
// Render a bordered table. Cell text is clipped to its column width.
std::string table(const std::vector<Column>& columns,
                  const std::vector<std::vector<std::string>>& rows);
// A single horizontal rule sized to a table's columns.
std::string rule(const std::vector<Column>& columns);

// --- input ---------------------------------------------------------------
// Read one line; returns false on end of input. Trailing CR is stripped.
bool readLine(const std::string& prompt, std::string& value);
// Read an integer in [low, high]; false on end of input. Sets badInput true
// when the text was not a number in range.
bool readInt(const std::string& prompt, int low, int high, int& value, bool& badInput);
}
}
#endif
