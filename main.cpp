#include "app.h"
#include "tui.h"
#include <iostream>
#include <stdexcept>
#include <string>
using namespace desk;

namespace {
void usage() {
    std::cout << "Usage: ./stackdesk [--db FILE.db] [--date YYYY-MM-DD] [--seed]\n"
                 "                 [--cli] [--frame WIDTHxHEIGHT] [--frame-section NAME]\n"
                 "                 [--help]\n"
                 "  --db             snapshot file to load and save (default stackdesk.db)\n"
                 "  --date           fixed desk date for testing (default: today)\n"
                 "  --seed           fill a new empty database with fictional demo records\n"
                 "  --cli            use the line-based menu even when a terminal is present\n"
                 "  --frame WxH      print one full-screen frame and exit, e.g. --frame 120x40\n"
                 "  --frame-section  section shown by --frame: overview, catalog, users,\n"
                 "                   circulation, reservations or reports (default overview)\n"
                 "The desk opens the full-screen interface on a terminal and falls back to the\n"
                 "line-based menu when input or output is redirected.\n"
                 "The mode can be switched at any time with F2 (TUI) or M (line-based menu).\n";
}

// Parse WIDTHxHEIGHT for --frame. Small frames cannot show the full layout.
bool parseFrameSize(const std::string& text, int& width, int& height) {
    const std::size_t x = text.find('x');
    if (x == std::string::npos) return false;
    try {
        std::size_t used = 0;
        width = std::stoi(text.substr(0, x), &used);
        if (used != x) return false;
        std::size_t rest = 0;
        height = std::stoi(text.substr(x + 1), &rest);
        if (rest != text.size() - x - 1) return false;
    } catch (const std::exception&) {
        return false;
    }
    return width >= 40 && width <= 400 && height >= 12 && height <= 200;
}

int parseSection(const std::string& name) {
    if (name == "overview") return 0;
    if (name == "catalog") return 1;
    if (name == "users") return 2;
    if (name == "circulation") return 3;
    if (name == "reservations") return 4;
    if (name == "reports") return 5;
    throw std::runtime_error("unknown --frame-section " + name);
}
}

int main(int argc, char** argv) {
    try {
        App::Options options;
        bool cli = false;
        int frameWidth = 0;
        int frameHeight = 0;
        int frameSection = 0;
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--help" || arg == "-h") { usage(); return 0; }
            if (arg == "--seed") { options.seed = true; continue; }
            if (arg == "--cli") { cli = true; continue; }
            if (arg == "--db" || arg == "--date" || arg == "--frame" || arg == "--frame-section") {
                if (i + 1 >= argc) throw std::runtime_error("missing value for " + arg);
                const std::string value = argv[++i];
                if (arg == "--db") options.database = value;
                else if (arg == "--date") { options.day = Date::parse(value); options.hasDate = true; }
                else if (arg == "--frame") {
                    if (!parseFrameSize(value, frameWidth, frameHeight))
                        throw std::runtime_error("--frame wants WIDTHxHEIGHT such as 120x40");
                } else {
                    frameSection = parseSection(value);
                }
                continue;
            }
            throw std::runtime_error("unknown option " + arg + "; use --help");
        }
        App app(options);
        if (frameWidth > 0) {
            std::cout << app.renderTuiFrame(frameWidth, frameHeight, frameSection);
            return 0;
        }
        if (cli || !tui::interactive() || !tui::inputInteractive()) {
            if (!cli && !tui::interactive())
                std::cerr << "Output is not a terminal; using the line-based menu "
                             "(pass --help for options).\n";
            return app.run();
        }
        return app.runTui();
    } catch (const std::exception& error) {
        std::cerr << "FATAL: " << error.what() << '\n';
        return 2;
    }
}
