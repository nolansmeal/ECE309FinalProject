// src/memory/context_builder.cpp — YOU IMPLEMENT. Spec §4.4.

#include "memory/context_builder.h"
#include "util/min_heap.h"
#include <utility>

ContextPlan select_context(const std::vector<ContextItem>& items,
                           std::size_t budget, std::size_t keep_recent) {

    ContextPlan plan{};

    // Initially mark every item as kept
    std::vector<bool> keep(items.size(), true);

    // Calculate the total number of tokens
    std::size_t total_tokens = 0;

    for (std::size_t i = 0; i < items.size(); i++) {
        total_tokens += items[i].tokens;
    }

    // Only drop items if the total exceeds the budget
    if (total_tokens > budget) {

        // Determine where the protected recent items begin
        // Prevent unsigned subtraction from wrapping around
        std::size_t recent_start = 0;

        if (keep_recent < items.size()) {
            recent_start = items.size() - keep_recent;
        }

        // Store removable items by drop rank and index
        MinHeap<std::pair<int, std::size_t>> heap;

        // Add all unprotected items to the heap
        for (std::size_t i = 0; i < items.size(); i++) {

            // System messages are always protected
            if (items[i].role == Role::System) {
                continue;
            }

            // Pinned messages are always protected
            if (items[i].pinned) {
                continue;
            }

            // Recent messages are always protected
            if (i >= recent_start) {
                continue;
            }

            // Lower ranks are dropped first
            // Equal ranks are ordered by oldest index first
            heap.push({drop_rank(items[i].role), i});
        }

        // Drop items until the budget is met or the heap is empty
        while (total_tokens > budget && !heap.empty()) {

            // Retrieve the next item to drop
            std::size_t index = heap.top().second;

            // Remove the item from the heap
            heap.pop();

            // Mark the item as dropped
            keep[index] = false;

            // Subtract the dropped item's tokens
            total_tokens -= items[index].tokens;
        }
    }

    // Collect the remaining indices in ascending order
    for (std::size_t i = 0; i < items.size(); i++) {
        if (keep[i]) {
            plan.keep.push_back(i);
        }
    }

    // Store the total number of remaining tokens
    plan.total_tokens = total_tokens;

    // Determine whether the remaining items exceed the budget
    plan.over_budget = (total_tokens > budget);

    return plan;
