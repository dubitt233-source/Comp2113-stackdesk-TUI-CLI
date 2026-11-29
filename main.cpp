#include "app.h"
#include <iostream>
#include <string>
using namespace desk;

namespace {
void usage() {
    std::cout << "Usage: ./stackdesk [--db FILE.db] [--date YYYY-MM-DD] [--seed] [--help]\n"
                 "  --db    snapshot file to load and save (default stackdesk.db)\n"
                 "  --date  fixed desk date for testing (default: today)\n"
                 "  --seed  fill a new empty database with fictional demo records\n"
                 "The desk asks for User or Admin mode when it starts.\n";
}
}

int main(int argc, char** argv) {
    try {
        App::Options options;
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (arg == "--help" || arg == "-h") { usage(); return 0; }
            if (arg == "--seed") { options.seed = true; continue; }
            if (arg == "--db" || arg == "--date") {
                if (i + 1 >= argc) throw std::runtime_error("missing value for " + arg);
                const std::string value = argv[++i];
                if (arg == "--db") options.database = value;
                else { options.day = Date::parse(value); options.hasDate = true; }
                continue;
            }
            throw std::runtime_error("unknown option " + arg + "; use --help");
        }
        App app(options);
        return app.run();
    } catch (const std::exception& error) {
        std::cerr << "FATAL: " << error.what() << '\n';
        return 2;
    }
}
