#ifndef DESK_MODEL_H
#define DESK_MODEL_H
#include "date.h"
#include "policy.h"
#include <deque>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
namespace desk {
using Words = std::vector<std::string>;
// A ready offer sits at the front of a title's FIFO queue and carries an offer day.
struct Hold { std::string user; bool ready; Date offered; };
// `brief` is a short description shown in the catalog. `copies` is the total stock.
struct Book {
    std::string id, title, author, brief;
    int copies;
    std::deque<Hold> holds;
    Words topics;
};
// A reader is called a User throughout the terminal desk.
struct User { std::string id, name, contact; Tier tier; };
// The checkout tier is stored with the loan so later profile edits do not change terms.
struct Loan {
    std::string book, user; Tier tier;
    Date issued, due; int renewals; bool closed; Date returned;
};
struct State {
    Date day;
    std::map<std::string, Book> books;
    std::map<std::string, User> users;
    std::vector<Loan> loans;
};
// Throw a human-readable error on failure. The caller discards the draft transaction.
void require(bool condition, const std::string& message);
void validId(const std::string& id);
void validText(const std::string& field);
void requireBookIdFormat(const std::string& id);
void requireUserIdFormat(const std::string& id);
int number(const std::string& digits, int low, int high);
std::string lowerAscii(std::string s);
// Normalize a comma-separated topic list. An empty list clears the book's topics.
Words parseTopics(const std::string& text);
std::string topicList(const Words& topics);
Book& bookById(State& s, const std::string& id);
const Book& bookById(const State& s, const std::string& id);
User& userById(State& s, const std::string& id);
const User& userById(const State& s, const std::string& id);
int activeCopies(const State& s, const std::string& book);
int readyCount(const Book& book);
int available(const State& s, const Book& book);
// Rows shared by the catalog, circulation and report screens.
std::string bookLine(const State& s, const Book& book);
std::string userLine(const User& user);
// Quoted-field grammar shared by the snapshot and any scripted input.
Words split(const std::string& line);
std::string quote(const std::string& field);
}
#endif
