#ifndef DESK_POLICY_H
#define DESK_POLICY_H
#include <memory>
#include <string>
namespace desk {
// Two borrowing tiers. Every policy object is owned by a Policies instance.
enum class Tier { Student, Faculty };
Tier parseTier(const std::string& text);
std::string tierName(Tier tier);
// Runtime polymorphism: the desk consults this interface without knowing the tier.
class LoanPolicy {
public:
    virtual ~LoanPolicy() = default;
    virtual int days() const = 0;
    virtual int maxLoans() const = 0;
    virtual int maxRenewals() const = 0;
    // Opening day of the renewal window, counted back from the due date.
    virtual int renewalWindowDays() const = 0;
};
// Owns both concrete policies through unique_ptr so no manual delete is needed.
class Policies {
    std::unique_ptr<LoanPolicy> student_;
    std::unique_ptr<LoanPolicy> faculty_;
public:
    Policies();
    const LoanPolicy& get(Tier tier) const;
};
}
#endif
