# Runtime Polymorphism and Smart-Pointer Ownership

This document explains the advanced C++ feature the StackDesk team taught itself and
implemented in the project: **runtime polymorphism through an abstract interface,
combined with RAII and smart-pointer ownership**. It is not part of the standard
lecture syllabus but is used directly in the borrowing rules.

## Why the desk needs it

The desk lends to two kinds of users. A student may hold three titles for 14 days with
one renewal; a faculty member may hold five titles for 28 days with up to two renewals.
The borrowing and renewal code needs one uniform answer to three questions — how long
is a loan, how many titles may be open, how many renewals are allowed — without caring
which tier is asking.

## The C++ ideas

### 1. Abstract interface with pure virtual functions

`policy.h` declares the contract. The `= 0` makes each method pure virtual, so
`LoanPolicy` itself cannot be instantiated; a derived class must provide all three.

~~~cpp
class LoanPolicy {
public:
    virtual ~LoanPolicy() = default;   // virtual destructor for correct deletion
    virtual int days() const = 0;
    virtual int maxLoans() const = 0;
    virtual int maxRenewals() const = 0;
};
~~~

### 2. Concrete policies and runtime dispatch

`policy.cpp` supplies the two implementations. The `override` keyword makes the
compiler check each signature against the base class.

~~~cpp
class StudentPolicy : public LoanPolicy {
public:
    int days() const override { return 14; }
    int maxLoans() const override { return 3; }
    int maxRenewals() const override { return 1; }
};
~~~

At the desk the tier stored with the loan selects the policy at run time:

~~~cpp
const LoanPolicy& p = rules.get(current->tier);
current->due = s.day.plus(p.days());   // calls the correct override
~~~

Because the call goes through a base-class reference, adding a third tier later means
adding one class and one factory line, not editing the borrowing rules.

### 3. Smart pointers and RAII

`Policies` owns both concrete objects through `std::unique_ptr`. The objects are
created on the heap in the constructor and released automatically when `Policies`
goes out of scope — there is no `delete` anywhere in the program.

~~~cpp
class Policies {
    std::unique_ptr<LoanPolicy> student_;
    std::unique_ptr<LoanPolicy> faculty_;
public:
    Policies();
    const LoanPolicy& get(Tier tier) const;
};
~~~

~~~cpp
Policies::Policies()
    : student_(new StudentPolicy), faculty_(new FacultyPolicy) {}
~~~

Key properties this gives the project:

- **Exception safety.** If constructing the second policy threw, the first would be
  destroyed automatically during stack unwinding.
- **Single ownership.** Copying a `unique_ptr` is a compile error, so a policy can
  never be accidentally double-owned or double-deleted.
- **Correct destruction through the base.** The virtual destructor in `LoanPolicy`
  ensures `delete` on a `LoanPolicy*` runs the derived destructor.
- **Borrowed access, not ownership.** `get()` returns a `const LoanPolicy&`, which is
  valid while the owning `Policies` lives and cannot outlive it.

## Where to see it work

Run the program and borrow as a student and as a faculty member; open
`Circulation` to compare the due dates (14 versus 28 days). The
`Policies`/`LoanPolicy` code is exercised by the test suite:
`student policy 14/3/1`, `faculty policy 28/5/2`, `student borrow due 14 days`,
`faculty borrow due 28 days`, and `renewal restarts one 14-day term`.

## Practice

1. Add a `VisitorPolicy` that may hold two titles for 7 days with no renewals. Which
   files must change, and which must not?
2. Why is `virtual ~LoanPolicy() = default;` required when `Policies` deletes through
   `LoanPolicy*`?
3. Explain why `Policies` cannot be copied, and what would go wrong if it were.
