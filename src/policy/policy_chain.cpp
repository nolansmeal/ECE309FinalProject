// src/policy/policy_chain.cpp — YOU IMPLEMENT. Spec §5.3.

#include "policy/policy_chain.h"

#include <utility>

bool PolicyChain::add(std::unique_ptr<Policy> child) {

    // Reject null policies
    if (child == nullptr) {
        return false;
    }

    // Transfer ownership of the policy into the chain
    children_.push_back(std::move(child));

    return true;
}

std::size_t PolicyChain::size() const noexcept { return children_.size(); }

Decision PolicyChain::evaluate(const CommandRequest& req) {

    // Deny by default if the chain is empty
    if (children_.empty()) {
        return Decision::deny("Empty policy chain", name());
    }

    // Track whether an Ask decision has been encountered
    bool foundAsk = false;

    // Store the first Ask decision, if one is encountered
    Decision firstAsk = Decision::allow("All policies allowed", name());

    // Evaluate each policy in the order it was added
    for (const auto& child : children_) {

        Decision decision = child->evaluate(req);

        // Immediately return the first Deny decision
        if (decision.kind == Decision::Kind::Deny) {
            return decision;
        }

        // Only store the first Ask decision
        if (decision.kind == Decision::Kind::Ask && !foundAsk) {
            firstAsk = decision;
            foundAsk = true;
        }
    }

    // Return the first Ask if no policy denied the request
    if (foundAsk) {
        return firstAsk;
    }

    // All policies allowed the request
    return Decision::allow("All policies allowed", name());
}
