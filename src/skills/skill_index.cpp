// src/skills/skill_index.cpp — YOU IMPLEMENT. Spec §6.3.

#include "skills/skill_index.h"
#include "util/min_heap.h"
#include "util/text.h"
#include <utility>

void SkillIndex::add(std::size_t doc_id, std::string_view text) {

    // Get each distinct word from the document
    auto words = unique_tokens(text);

    // Add the document ID to each word's posting list
    for (const auto& word : words) {
        postings_[word].push_back(doc_id);
    }
}

const std::vector<std::size_t>* SkillIndex::postings(
    std::string_view word) const {

    // Search for the word in the inverted index
    auto it = postings_.find(std::string(word));

    // Return nullptr if the word does not exist
    if (it == postings_.end()) {
        return nullptr;
    }

    // Return the address of the word's posting list
    return &it->second;
}

std::size_t SkillIndex::word_count() const noexcept {

    // Return the number of distinct indexed words
    return postings_.size();
}

std::vector<std::size_t> SkillIndex::search(
    std::string_view query, std::size_t k) const {

    // Return an empty result if no documents are requested
    if (k == 0) {
        return {};
    }

    // Get each distinct word from the query
    auto words = unique_tokens(query);

    // Store the score of each matching document
    std::unordered_map<std::size_t, std::size_t> score;

    // Visit the posting list of each query word
    for (const auto& word : words) {

        const auto* documents = postings(word);

        // Skip words that are not in the index
        if (documents == nullptr) {
            continue;
        }

        // Increase the score of each matching document
        for (std::size_t doc_id : *documents) {
            score[doc_id]++;
        }
    }

    // Store each matching document as a (score, doc_id) pair
    std::vector<std::pair<std::size_t, std::size_t>> matches;

    for (const auto& entry : score) {
        matches.push_back({entry.second, entry.first});
    }

    // Compare documents from worse to better
    auto worse = [](const std::pair<std::size_t, std::size_t>& a,
                    const std::pair<std::size_t, std::size_t>& b) {

        // A lower score is worse
        if (a.first != b.first) {
            return a.first < b.first;
        }

        // If scores are equal, a larger document ID is worse
        return a.second > b.second;
    };

    // Use the min-heap to find the top k documents
    auto ranked = top_k(matches, k, worse);

    // Extract the document IDs from the ranked pairs
    std::vector<std::size_t> result;

    for (const auto& entry : ranked) {
        result.push_back(entry.second);
    }

    return result;
}