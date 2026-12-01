#include "storage.h"
#include <algorithm>
#include <cerrno>
#include <fstream>
#include <set>
#include <utility>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <signal.h>
#include <unistd.h>
#endif
namespace desk {
namespace {
// The lock directory contains the id of the process that owns it. A directory
// left behind by a process that was killed (for example by closing the
// terminal window) must not block every later run, so the owner is checked for
// liveness before a lock is refused.
const char* const kOwnerFile = "owner";

long long currentProcessId() {
#ifdef _WIN32
    return static_cast<long long>(GetCurrentProcessId());
#else
    return static_cast<long long>(::getpid());
#endif
}

bool processIsAlive(long long pid) {
    if (pid <= 0) return false;
#ifdef _WIN32
    HANDLE handle = OpenProcess(PROCESS_QUERY_INFORMATION, FALSE,
                                static_cast<DWORD>(pid));
    if (handle == nullptr) return GetLastError() == ERROR_ACCESS_DENIED;
    DWORD exitCode = 0;
    const bool alive = GetExitCodeProcess(handle, &exitCode) != 0 &&
                       exitCode == STILL_ACTIVE;
    CloseHandle(handle);
    return alive;
#else
    if (::kill(static_cast<pid_t>(pid), 0) == 0) return true;
    return errno == EPERM;  // exists but belongs to another user
#endif
}

long long readOwner(const fs::path& directory) {
    std::ifstream in(directory / kOwnerFile);
    long long pid = 0;
    if (!(in >> pid)) return 0;
    return pid;
}

void writeOwner(const fs::path& directory) {
    std::ofstream out(directory / kOwnerFile, std::ios::trunc);
    if (out) out << currentProcessId() << '\n';
}
fs::path normalPath(const fs::path& p) {
    require(p.has_filename() && p.filename() != "." && p.filename() != "..", "expected a file path");
    return fs::canonical(fs::absolute(p).parent_path()) / p.filename();
}
fs::path databasePath(const fs::path& p) {
    require(p.extension() == ".db", "database filename must end in .db");
    return normalPath(p);
}
bool regularOrMissing(const fs::path& p) {
    fs::file_status status = fs::symlink_status(p);
    require(!fs::exists(status) || fs::is_regular_file(status), "expected a regular file at " + p.string());
    return fs::is_regular_file(status);
}
void writeFile(const fs::path& p, const std::string& contents) {
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    require(static_cast<bool>(out), "cannot open " + p.string());
    out << contents;
    out.close();
    require(static_cast<bool>(out), "could not finish writing " + p.string());
}
void validate(const State& s) {
    using Key = std::pair<std::string,std::string>;
    std::map<Key,std::vector<const Loan*>> byKey;
    std::map<std::string,int> active;
    for (const auto& entry : s.books) {
        const TitleRules& rules = entry.second.rules;
        require(rules.longLimit == 0 ||
                    (rules.longLimit >= 14 && rules.longLimit <= 9999),
                "invalid long-loan limit");
    }
    for (const Loan& l : s.loans) {
        require(s.books.count(l.book) && s.users.count(l.user), "loan references unknown record");
        require(l.terms.periodDays >= 1 && l.terms.periodDays <= 9999 &&
                    l.terms.renewalWindowDays >= 0 &&
                    l.terms.renewalWindowDays <= 9999 &&
                    l.terms.renewalLimit >= 0 && l.terms.renewalLimit <= 99,
                "invalid loan terms");
        require(l.renewals <= l.terms.renewalLimit, "loan renewal count contradicts terms");
        const Date termStart = l.renewed ? l.renewedOn : l.issued;
        require(!(l.due < termStart) && termStart.plus(l.terms.periodDays) == l.due,
                "loan date contradicts its terms");
        if (l.renewed) require(!(l.renewedOn < l.issued) && l.renewals >= 1,
                               "invalid renewal date or count");
        if (l.closed) {
            require(!(l.returned < l.issued), "invalid loan return date");
            if (l.renewed) require(!(l.returned < l.renewedOn), "return predates renewal");
        }
        byKey[Key(l.book,l.user)].push_back(&l);
        if (!l.closed) ++active[l.book];
    }
    // The business day may move, so loans are grouped by user+title and checked
    // for time overlap instead of relying on a global issue order.
    for (const auto& entry : byKey) {
        std::vector<const Loan*> ordered(entry.second);
        std::sort(ordered.begin(), ordered.end(), [](const Loan* a, const Loan* b){return a->issued < b->issued;});
        const Loan* previous = nullptr;
        for (const Loan* l : ordered) {
            if (previous) {
                const Date& prevEnd = previous->closed ? previous->returned : previous->due;
                require(previous->closed && !(l->issued < prevEnd),
                        "overlapping loans for one user and title");
            }
            previous = l;
        }
    }
    for (const auto& entry : s.books) {
        const Book& b = entry.second;
        std::set<std::string> waiting;
        bool waitingSeen = false;
        Date previousOffer;
        int ready = 0;
        for (const Hold& h : b.holds) {
            require(s.users.count(h.user) && waiting.insert(h.user).second,
                    "unknown or duplicate reservation user");
            const auto group = byKey.find(Key(b.id,h.user));
            const bool openLoan = group != byKey.end() &&
                std::any_of(group->second.begin(), group->second.end(),
                            [](const Loan* loan){return !loan->closed;});
            require(!openLoan, "user has a loan and reservation for one title");
            if (h.ready) {
                require(!waitingSeen && !(h.offered < previousOffer), "invalid pickup queue or offer date");
                previousOffer = h.offered;
                ++ready;
            } else waitingSeen = true;
        }
        int free = b.copies - active[b.id] - ready;
        require(free >= 0 && (!waitingSeen || free == 0), "stock contradicts loans or reservations");
    }
}
void readRow(State& s, const Words& w, int version) {
    require(!w.empty(), "empty record");
    const bool hasBrief = version >= 2;
    if (w[0] == "BOOK") {
        require(w.size() == (version >= 3 ? 9u : hasBrief ? 6u : 5u),
                "bad book record length");
        validId(w[1]); validText(w[2]); validText(w[3]);
        const std::string brief = hasBrief ? w[4] : "";
        if (!brief.empty()) validText(brief);
        TitleRules rules;
        if (version >= 3) {
            rules.longLimit = number(w[6], 0, 9999);
            require(w[7] == "0" || w[7] == "1", "invalid short-loan flag");
            require(w[8] == "0" || w[8] == "1", "invalid renewable flag");
            rules.shortLoan = w[7] == "1";
            rules.renewable = w[8] == "1";
        }
        Book b{w[1], w[2], w[3], brief, number(w[hasBrief ? 5 : 4], 1, 9999),
               {}, {}, rules};
        require(s.books.emplace(w[1], std::move(b)).second, "duplicate book");
    } else if (w[0] == "TOPICS") {
        require(w.size() == 3, "invalid book topics record");
        Book& b = bookById(s, w[1]);
        require(b.topics.empty(), "duplicate topics record");
        b.topics = parseTopics(w[2]);
        require(!b.topics.empty(), "empty topics record");
    } else if (w[0] == "USER") {
        require(w.size() == 5, "bad user record length");
        validId(w[1]); validText(w[2]); validText(w[3]);
        User u{w[1], w[2], w[3], parseTier(w[4])};
        require(s.users.emplace(w[1], std::move(u)).second, "duplicate user");
    } else if (w[0] == "LOAN") {
        if (version >= 3) {
            require(w.size() == 13, "bad loan record length");
            const bool closed = w[7] != "-";
            require(w[11] == "0" || w[11] == "1", "invalid renewable flag");
            const bool renewed = w[12] != "-";
            LoanTerms terms{number(w[8], 1, 9999), number(w[9], 0, 9999),
                            number(w[10], 0, 99), w[11] == "1"};
            s.loans.push_back(Loan{w[1], w[2], parseTier(w[3]), Date::parse(w[4]),
                                   Date::parse(w[5]), number(w[6], 0, 99), closed,
                                   closed ? Date::parse(w[7]) : Date(), terms,
                                   renewed ? Date::parse(w[12]) : Date(), renewed});
        } else {
            require(w.size() == 8, "bad loan record length");
            Policies policies;
            const Tier tier = parseTier(w[3]);
            const LoanPolicy& policy = policies.get(tier);
            const bool closed = w[7] != "-";
            const LoanTerms terms{policy.days(), policy.renewalWindowDays(),
                                  policy.maxRenewals(), true};
            s.loans.push_back(Loan{w[1], w[2], tier, Date::parse(w[4]),
                                   Date::parse(w[5]), number(w[6], 0, 99), closed,
                                   closed ? Date::parse(w[7]) : Date(), terms,
                                   Date(), false});
        }
    } else if (w[0] == "HOLD") {
        require(w.size() == 5, "bad reservation record length");
        require(w[3] == "READY" || (w[3] == "WAITING" && w[4] == "-"), "invalid reservation status");
        bool ready = w[3] == "READY";
        bookById(s, w[1]).holds.push_back(Hold{w[2], ready, ready ? Date::parse(w[4]) : Date()});
    } else throw std::runtime_error("unknown record type " + w[0]);
}
std::string serialize(const State& s) {
    // Version 3 stores title lending rules and the terms negotiated at checkout.
    std::string out = "STACKDESK 3\nDATE " + s.day.str() + '\n';
    for (const auto& item : s.books) {
        const Book& b = item.second;
        out += "BOOK " + quote(b.id) + ' ' + quote(b.title) + ' ' + quote(b.author) + ' '
            + quote(b.brief) + ' ' + std::to_string(b.copies) + ' '
            + std::to_string(b.rules.longLimit) + ' '
            + (b.rules.shortLoan ? "1" : "0") + ' '
            + (b.rules.renewable ? "1" : "0") + '\n';
        if (!b.topics.empty())
            out += "TOPICS " + quote(b.id) + ' ' + quote(topicList(b.topics)) + '\n';
    }
    for (const auto& item : s.users) {
        const User& u = item.second;
        out += "USER " + quote(u.id) + ' ' + quote(u.name) + ' ' + quote(u.contact)
            + ' ' + tierName(u.tier) + '\n';
    }
    for (const Loan& l : s.loans) {
        out += "LOAN " + quote(l.book) + ' ' + quote(l.user) + ' ' + tierName(l.tier)
            + ' ' + l.issued.str() + ' ' + l.due.str() + ' ' + std::to_string(l.renewals)
            + ' ' + (l.closed ? l.returned.str() : "-") + ' '
            + std::to_string(l.terms.periodDays) + ' '
            + std::to_string(l.terms.renewalWindowDays) + ' '
            + std::to_string(l.terms.renewalLimit) + ' '
            + (l.terms.renewable ? "1" : "0") + ' '
            + (l.renewed ? l.renewedOn.str() : "-") + '\n';
    }
    for (const auto& item : s.books) {
        const Book& b = item.second;
        for (const Hold& h : b.holds) {
            out += "HOLD " + quote(b.id) + ' ' + quote(h.user)
                + (h.ready ? " READY " + h.offered.str() : " WAITING -") + '\n';
        }
    }
    return out + "END\n";
}
}
PathLock::PathLock(fs::path directory) : directory_(std::move(directory)) {
    std::error_code error;
    if (fs::create_directory(directory_, error)) {
        writeOwner(directory_);
        return;
    }
    if (error)
        throw std::runtime_error("cannot create lock " + directory_.string() + ": " + error.message());
    // The directory exists. If its recorded owner is still running, the desk is
    // genuinely open elsewhere; otherwise the previous process was killed and
    // the lock is stale, so recover it instead of refusing to start.
    const long long owner = readOwner(directory_);
    if (owner > 0 && processIsAlive(owner)) {
        throw std::runtime_error(
            "the desk is already open in another process (pid " +
            std::to_string(owner) + "); close it first, or delete " +
            directory_.string() + " if that process no longer exists");
    }
    // Move the stale directory aside with rename(): it is atomic, so two
    // processes starting together cannot both recover the same lock.
    const fs::path stale = directory_.string() + ".stale." +
                           std::to_string(currentProcessId());
    std::error_code ignored;
    fs::remove_all(stale, ignored);
    fs::rename(directory_, stale, error);
    if (error)
        throw std::runtime_error("path is locked: " + directory_.string() +
                                 " (delete it if no other StackDesk process is running)");
    fs::remove_all(stale, ignored);
    if (!fs::create_directory(directory_, error)) {
        const std::string detail = error ? ": " + error.message() : "";
        throw std::runtime_error("cannot create lock " + directory_.string() + detail);
    }
    writeOwner(directory_);
}
PathLock::~PathLock() {
    std::error_code ignored;
    fs::remove_all(directory_, ignored);
}
Storage::Storage(const fs::path& path)
    : file_(databasePath(path)), backup_(file_.string() + ".bak"), lock_(file_.string() + ".lock") {}
State Storage::load(Date day) const {
    State s;
    s.day = day;
    if (!regularOrMissing(file_)) {
        require(!regularOrMissing(backup_), "database missing but a backup exists; restore it before continuing");
        return s;
    }
    std::ifstream in(file_);
    require(static_cast<bool>(in), "cannot open database " + file_.string());
    std::string line;
    int lineNo = 1;
    try {
        require(static_cast<bool>(std::getline(in, line)), "missing database header");
        const Words header = split(line);
        int version = 0;
        if (header == Words{"STACKDESK","3"}) version = 3;
        else if (header == Words{"STACKDESK","2"}) version = 2;
        else if (header == Words{"STACKDESK","1"}) version = 1;
        require(version != 0, "unrecognised database header");
        ++lineNo;
        require(static_cast<bool>(std::getline(in, line)), "missing database date");
        Words date = split(line);
        require(date.size() == 2 && date[0] == "DATE", "invalid database date record");
        s.day = Date::parse(date[1]);
        bool ended = false;
        while (std::getline(in, line)) {
            ++lineNo;
            Words w = split(line);
            if (w.empty()) continue;
            require(!ended, "unexpected record after END");
            if (w == Words{"END"}) ended = true;
            else readRow(s, w, version);
        }
        require(ended && in.eof() && !in.bad(), "snapshot is incomplete or unreadable");
        validate(s);
    } catch (const std::exception& e) {
        throw std::runtime_error("database " + file_.string() + " line " + std::to_string(lineNo) + ": " + e.what());
    }
    return s;
}
void Storage::save(const State& s) const {
    const fs::path draft = lock_.path() / "draft";
    const fs::path backupDraft = lock_.path() / "backup";
    validate(s);
    writeFile(draft, serialize(s));
    if (regularOrMissing(file_)) {
        regularOrMissing(backup_);
        fs::copy_file(file_, backupDraft, fs::copy_options::overwrite_existing);
        fs::rename(backupDraft, backup_);
    }
    fs::rename(draft, file_);
}
void writeCsv(const fs::path& destination, const std::string& contents) {
    const fs::path file = normalPath(destination);
    require(file.extension() == ".csv", "export filename must end in .csv");
    require(!regularOrMissing(file), "export file already exists");
    PathLock staging(file.string() + ".export");
    const fs::path staged = staging.path() / "report";
    writeFile(staged, contents);
    // A hard link publishes a finished CSV and fails if another file took the name.
    fs::create_hard_link(staged, file);
}
}
