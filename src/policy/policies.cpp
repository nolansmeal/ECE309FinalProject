// src/policy/policies.cpp — YOU IMPLEMENT. Spec §5.2.
#include "policy/policies.h"

#include <utility>

// AllowlistPolicy

// Initialize the unordered set with the allowed program names
AllowlistPolicy::AllowlistPolicy(
    const std::vector<std::string>& programs)
    : programs_(programs.begin(), programs.end()) {}

// Allow only programs that appear in the allowlist
Decision AllowlistPolicy::evaluate(const CommandRequest& req) {

    // Check whether the requested program is in the set
    if (programs_.count(req.program) > 0) {
        return Decision::allow(
            "'" + req.program + "' is on the allowlist", name());
    }

    // Deny programs that are not on the allowlist
    return Decision::deny(
        "'" + req.program + "' is not on the allowlist", name());
}


// ArgumentPatternPolicy

// Move the provided patterns into the member vector
ArgumentPatternPolicy::ArgumentPatternPolicy(
    std::vector<std::string> patterns)
    : patterns_(std::move(patterns)) {}

// Deny commands containing a prohibited pattern
Decision ArgumentPatternPolicy::evaluate(const CommandRequest& req) {

    // Retrieve the complete command line
    std::string line = req.command_line();

    // Check every prohibited pattern
    for (const std::string& pattern : patterns_) {

        // Skip empty patterns because every string contains ""
        if (pattern.empty()) {
            continue;
        }

        // Deny the command if a prohibited pattern is found
        if (line.find(pattern) != std::string::npos) {
            return Decision::deny(
                "Command contains prohibited pattern: " + pattern,
                name());
        }
    }

    // Allow the command if no prohibited patterns were found
    return Decision::allow(
        "No prohibited argument patterns found", name());
}


// ConfirmPolicy

// Initialize the set of programs requiring confirmation
ConfirmPolicy::ConfirmPolicy(
    const std::vector<std::string>& programs)
    : programs_(programs.begin(), programs.end()) {}

// Determine whether the command requires user confirmation
Decision ConfirmPolicy::evaluate(const CommandRequest& req) {

    // Ask for confirmation if the program is in the set
    if (programs_.count(req.program) > 0) {
        return Decision::ask(
            "'" + req.program + "' requires confirmation", name());
    }

    // Otherwise, allow the command without confirmation
    return Decision::allow(
        "'" + req.program + "' does not require confirmation", name());
}


// RateLimitPolicy

// Initialize the command limit, time window, and clock
RateLimitPolicy::RateLimitPolicy(std::size_t max_commands,
                                 double window_seconds,
                                 const Clock& clock)
    : max_(max_commands),
      window_(window_seconds),
      clock_(clock) {}

// Limit the number of allowed commands within a sliding window
Decision RateLimitPolicy::evaluate(const CommandRequest& req) {

    // This policy does not depend on the command itself
    (void)req;

    // Retrieve the current time
    double now = clock_.now_seconds();

    // Remove timestamps that are outside the current time window
    while (!times_.empty() &&
           now - times_.front() >= window_) {

        times_.pop();
    }

    // Deny the request if the maximum command count is reached
    // Denied requests are not added to the queue
    if (times_.size() >= max_) {
        return Decision::deny(
            "Command rate limit exceeded", name());
    }

    // Record the timestamp of the allowed request
    times_.push(now);

    // Allow the request
    return Decision::allow(
        "Command is within the rate limit", name());
}

// Return the number of currently stored timestamps
std::size_t RateLimitPolicy::tracked() const noexcept {
    return times_.size();
}