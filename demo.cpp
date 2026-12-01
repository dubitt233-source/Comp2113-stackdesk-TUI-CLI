#include "desk.h"

namespace desk {
// Fictional records for the demo, used by --seed on an empty database, by
// `make demo` and by the Overview reset action. Dates are relative to
// state.day so the same story works at any desk date.
void seedDemoData(State& state) {
    const Date today = state.day;
    addBook(state, "BK101", "Practical C++", "Ana Reed",
            "A hands-on introduction to modern C++ for newcomers.", 2);
    addBook(state, "BK202", "Data Structures", "Jun Wu",
            "Arrays, linked lists, trees and hash tables with exercises.", 2);
    addBook(state, "BK314", "Computer Systems", "Maya Patel",
            "From bits and memory to processes and the operating system.", 1);
    addBook(state, "BK410", "Algorithms in Practice", "Lena Torres",
            "Greedy, divide and conquer, and dynamic programming patterns.", 2,
            21, false, true);
    addBook(state, "BK532", "Database Design", "Nora Bennett",
            "Relational modelling, normal forms and practical SQL.", 1);
    addBook(state, "BK645", "Operating Systems", "Ethan Cole",
            "Processes, scheduling, virtual memory and file systems.", 1);
    addBook(state, "BK708", "Software Engineering", "Priya Nair",
            "Requirements, testing, version control and team delivery.", 2);
    addBook(state, "BK816", "Discrete Mathematics", "Iris Feng",
            "Sets, logic, proofs, relations and counting for computer science.", 1,
            14, false, true);
    addBook(state, "BK903", "Human-Computer Interaction", "Owen Park",
            "Usability, interaction design, accessibility and evaluation.", 2,
            0, false, false);
    addBook(state, "BK950", "Compiler Construction", "Ruth Imani",
            "Lexing, parsing, type checking and code generation.", 1,
            0, true, true);
    setTopics(state, "BK101", "c++, programming, beginner");
    setTopics(state, "BK202", "data structures, algorithms, programming");
    setTopics(state, "BK314", "computer architecture, systems");
    setTopics(state, "BK410", "algorithms, problem solving, programming");
    setTopics(state, "BK532", "databases, sql");
    setTopics(state, "BK645", "operating systems, systems, concurrency");
    setTopics(state, "BK708", "software engineering, testing, teamwork");
    setTopics(state, "BK816", "discrete mathematics, mathematics, logic");
    setTopics(state, "BK903", "hci, design, usability");
    setTopics(state, "BK950", "compiler construction, programming, systems");
    addUser(state, "S01", "Alex Chan", "alex@example.invalid", Tier::Student);
    addUser(state, "S02", "Jamie Ho", "jamie@example.invalid", Tier::Student);
    addUser(state, "S03", "Morgan Lam", "morgan@example.invalid", Tier::Student);
    addUser(state, "S04", "Riley Tsang", "riley@example.invalid", Tier::Student);
    addUser(state, "S05", "Casey Ng", "casey@example.invalid", Tier::Student);
    addUser(state, "S06", "Priya Shah", "priya@example.invalid", Tier::Student);
    addUser(state, "F01", "Taylor Lee", "taylor@example.invalid", Tier::Faculty);
    addUser(state, "F02", "Jordan Wong", "jordan@example.invalid", Tier::Faculty);

    // Active loans cover overdue, due-soon and healthy states.
    Policies policies;
    const auto seedLoan = [&state, &policies](const std::string& book,
                                              const std::string& user, Tier tier,
                                              Date issued, bool renewed,
                                              Date renewedOn, bool closed,
                                              Date returned) {
        const LoanTerms terms =
            termsAtCheckout(policies, tier, bookById(state, book));
        const Date start = renewed ? renewedOn : issued;
        state.loans.push_back(Loan{book, user, tier, issued,
                                   start.plus(terms.periodDays), renewed ? 1 : 0,
                                   closed, returned, terms, renewedOn, renewed});
    };
    seedLoan("BK101", "S01", Tier::Student, today.plus(-12), false, Date(),
             false, Date());
    seedLoan("BK202", "F01", Tier::Faculty, today.plus(-8), false, Date(),
             false, Date());
    seedLoan("BK314", "S03", Tier::Student, today.plus(-40), false, Date(),
             false, Date());
    seedLoan("BK532", "S02", Tier::Student, today, false, Date(), false,
             Date());
    seedLoan("BK645", "F02", Tier::Faculty, today.plus(-3), false, Date(),
             false, Date());
    seedLoan("BK708", "S01", Tier::Student, today.plus(-12), false, Date(),
             false, Date());
    seedLoan("BK903", "F02", Tier::Faculty, today.plus(-1), false, Date(),
             false, Date());
    // Closed history covers on-time returns, a renewed loan and late returns.
    seedLoan("BK410", "S02", Tier::Student, today.plus(-60), false, Date(),
             true, today.plus(-48));
    seedLoan("BK410", "S03", Tier::Student, today.plus(-50), false, Date(),
             true, today.plus(-30));
    seedLoan("BK202", "S01", Tier::Student, today.plus(-80), true,
             today.plus(-66), true, today.plus(-52));
    seedLoan("BK645", "F01", Tier::Faculty, today.plus(-49), false, Date(),
             true, today.plus(-18));
    seedLoan("BK101", "F02", Tier::Faculty, today.plus(-104), false, Date(),
             true, today.plus(-75));

    // BK532 has two waiting readers; BK816 has one ready pickup that expires
    // tomorrow, so advancing the desk date demonstrates offer promotion.
    Book& database = state.books.at("BK532");
    database.holds.push_back(Hold{"S04", false, Date()});
    database.holds.push_back(Hold{"S06", false, Date()});
    Book& discrete = state.books.at("BK816");
    discrete.holds.push_back(Hold{"S05", true, today.plus(-1)});
}
}  // namespace desk
