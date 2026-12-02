// tests/final/test_final.cpp — YOUR TEST SUITE (spec §8).
//
// You need at least 20 tests. The 8 examples below are given and count:
//   Memory  (4): heap, lru, bst, ctx
//   Policy  (2): pol x2
//   Skills  (2): graph, index
// Write at least 12 more of your own, covering the list in spec §8.
// Name tests <area>_<what> with the areas heap, lru, bst, ctx, pol, graph,
// index, so the summary groups them.
//
//   ./build/test_final              run everything
//   ./build/test_final lru_         only tests whose names start with lru_
//   ./build/test_final =lru_evicts_least_recently_used    one test, exactly
//   ./build/test_final --list       list test names
//
// If a sanitizer error (ASan/UBSan) aborts the run, the tests after it do
// not run: rerun the failing test alone with =its_name and read the FIRST
// stack frame that is in your own file.
//
// CHECK_EQ(a, b) prints both values when it fails (vectors too), so prefer
// it over CHECK(a == b).
//
// Helpers you can use (tests/test_helpers.h): TempDir, write_text,
// write_skill, FixedPolicy, ScriptedConfirmer, LinesInput, StringOutput,
// parse_ok, args1. ManualClock is in policy/policy.h.

#include "../mini_test.h"
#include "../test_helpers.h"

#include "memory/context_builder.h"
#include "memory/memory_index.h"
#include "memory/memory_store.h"
#include "policy/policies.h"
#include "policy/policy_chain.h"
#include "skills/dep_graph.h"
#include "skills/skill_catalog.h"
#include "skills/skill_index.h"
#include "util/lru_cache.h"
#include "util/min_heap.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <exception>
#include <functional>
#include <iostream>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// =========================================================================
// Memory — 4 examples
// =========================================================================

// Example 1 (heap): items come back smallest first, duplicates included.
TEST(heap_pops_in_order) {
    MinHeap<int> h;
    for (int x : {5, 1, 4, 1, 3}) h.push(x);
    CHECK_EQ(h.size(), std::size_t{5});
    CHECK_EQ(h.top(), 1);
    std::vector<int> got;
    while (!h.empty()) got.push_back(h.pop());
    CHECK_EQ(got, (std::vector<int>{1, 1, 3, 4, 5}));
}

// Example 2 (lru): the least recently USED entry is evicted, and get()
// counts as a use.
TEST(lru_evicts_least_recently_used) {
    LruCache<std::string, int> c(2);
    c.put("a", 1);
    c.put("b", 2);
    REQUIRE(c.get("a") != nullptr);   // "a" is now the most recent
    c.put("c", 3);                    // full: "b" must go
    CHECK(c.contains("a"));
    CHECK(!c.contains("b"));
    CHECK_EQ(c.keys_mru_to_lru(), (std::vector<std::string>{"c", "a"}));
    CHECK_EQ(c.stats().evictions, std::size_t{1});
}

// Example 3 (bst): removing a node with two children keeps the tree sorted,
// keeps every other record, and lowers size() by exactly one.
TEST(bst_remove_two_children) {
    MemoryIndex t;
    for (std::uint64_t id : {50, 30, 70, 60, 80}) REQUIRE(t.insert(MemoryRecord{id, "m" + std::to_string(id)}));
    REQUIRE(t.remove(70));
    std::vector<std::uint64_t> ids;
    t.for_each_in_order([&](const MemoryRecord& r) { ids.push_back(r.id); });
    CHECK_EQ(ids, (std::vector<std::uint64_t>{30, 50, 60, 80}));
    CHECK(t.find(70) == nullptr);
    REQUIRE(t.find(80) != nullptr);
    CHECK_EQ(t.find(80)->text, std::string("m80"));
    CHECK_EQ(t.size(), std::size_t{4});
}

// Example 4 (ctx): the worked example in spec §4.4.
TEST(ctx_spec_example) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},     // 0  protected
        {Role::User, 10, false},       // 1
        {Role::Assistant, 10, false},  // 2  dropped 3rd (oldest assistant)
        {Role::Tool, 10, false},       // 3  dropped 1st
        {Role::Assistant, 10, false},  // 4
        {Role::Tool, 10, false},       // 5  dropped 2nd
        {Role::User, 10, false},       // 6  recent: protected
        {Role::Assistant, 10, false}}; // 7  recent: protected
    ContextPlan p = select_context(items, 50, 2);
    CHECK_EQ(p.keep, (std::vector<std::size_t>{0, 1, 4, 6, 7}));
    CHECK_EQ(p.total_tokens, std::size_t{50});
    CHECK(!p.over_budget);
}

// =========================================================================
// Policy — 2 examples
// =========================================================================

// Example 5 (pol): the sliding window. A request exactly `window` seconds
// after an allowed one no longer counts it.
TEST(pol_rate_limit_window_boundary) {
    ManualClock clock(100);
    RateLimitPolicy p(2, 10.0, clock);   // at most 2 per 10 s
    CommandRequest req;
    req.program = "ls";
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 100
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 101
    clock.advance(1);
    CHECK(p.evaluate(req).kind == Decision::Kind::Deny);    // t = 102: two in the window
    clock.advance(8);
    CHECK(p.evaluate(req).kind == Decision::Kind::Allow);   // t = 110: 100 has left (110 - 100 = 10)
    CHECK(p.tracked() <= 2u);
}

// Example 6 (pol): first Deny wins and later policies are not asked; with no
// Deny, the FIRST Ask is returned unchanged.
TEST(pol_chain_first_deny_stops_first_ask_wins) {
    auto ask1 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask1");
    auto ask2 = std::make_unique<FixedPolicy>(Decision::Kind::Ask, "ask2");
    PolicyChain chain;
    REQUIRE(chain.add(std::make_unique<FixedPolicy>(Decision::Kind::Allow, "ok")));
    REQUIRE(chain.add(std::move(ask1)));
    REQUIRE(chain.add(std::move(ask2)));
    CommandRequest req;
    req.program = "git";
    Decision d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Ask);
    CHECK_EQ(d.policy, std::string("ask1"));

    auto deny = std::make_unique<FixedPolicy>(Decision::Kind::Deny, "no");
    auto after = std::make_unique<FixedPolicy>(Decision::Kind::Allow, "after");
    FixedPolicy* after_ptr = after.get();   // still valid: the chain owns it now
    REQUIRE(chain.add(std::move(deny)));
    REQUIRE(chain.add(std::move(after)));
    d = chain.evaluate(req);
    CHECK(d.kind == Decision::Kind::Deny);
    CHECK_EQ(d.policy, std::string("no"));
    CHECK_EQ(after_ptr->calls, 0);     // never evaluated: the chain stopped at the Deny
}

// =========================================================================
// Skills — 2 examples
// =========================================================================

// Example 7 (graph): post-order load order, and a cycle message that lists
// only the nodes still on the DFS path (b is already finished).
TEST(graph_order_and_cycle_message) {
    DepGraph g;
    for (const char* n : {"a", "b", "c", "d"}) g.add_node(n);
    g.add_edge("a", "b");   // a requires b
    g.add_edge("a", "c");
    g.add_edge("b", "d");
    g.add_edge("c", "d");   // diamond: d is reached twice, but it is not a cycle
    std::vector<std::string> order;
    std::string error;
    REQUIRE(g.order_from("a", &order, &error));
    CHECK_EQ(order, (std::vector<std::string>{"d", "b", "c", "a"}));

    g.add_edge("c", "a");   // now a -> c -> a is a cycle
    CHECK(!g.order_from("a", &order, &error));
    CHECK_EQ(error, std::string("cycle: a -> c -> a"));
}

// Example 8 (index): rank by number of distinct query words; ties go to the
// smaller doc id.
TEST(index_ranking_and_ties) {
    SkillIndex ix;
    ix.add(0, "format numbers");
    ix.add(1, "csv report with table and numbers");
    ix.add(2, "table format");
    ix.add(3, "unrelated");
    CHECK_EQ(ix.search("csv table numbers", 10), (std::vector<std::size_t>{1, 0, 2}));
    CHECK_EQ(ix.search("format table", 1), (std::vector<std::size_t>{2}));
    REQUIRE(ix.postings("numbers") != nullptr);
    CHECK_EQ(*ix.postings("numbers"), (std::vector<std::size_t>{0, 1}));
}

// =========================================================================
// Your tests (at least 12 more). Spec §8 lists what they must cover.
// =========================================================================

// Test 9: Cache capacities of zero and one.
TEST(lru_zero_and_one_capacity) {
    LruCache<std::string, int> zeroCache(0);

    // A zero-capacity cache cannot store entries
    zeroCache.put("a", 1);

    CHECK(!zeroCache.contains("a"));
    CHECK(zeroCache.get("a") == nullptr);
    CHECK(zeroCache.keys_mru_to_lru().empty());

    // A one-capacity cache can store only one entry
    LruCache<std::string, int> oneCache(1);

    oneCache.put("a", 1);
    CHECK(oneCache.contains("a"));

    oneCache.put("b", 2);

    CHECK(!oneCache.contains("a"));
    CHECK(oneCache.contains("b"));

    CHECK_EQ(oneCache.keys_mru_to_lru(),
             (std::vector<std::string>{"b"}));

    CHECK_EQ(oneCache.stats().evictions, std::size_t{1});
}

// Test 10: Empty heap exceptions and top_k edge cases.
TEST(heap_edge_cases) {
    MinHeap<int> h;

    CHECK(h.empty());
    CHECK_EQ(h.size(), std::size_t{0});

    // Verify top() throws when the heap is empty
    bool topThrew = false;

    try {
        h.top();
    } catch (const std::exception&) {
        topThrew = true;
    }

    CHECK(topThrew);

    // Verify pop() throws when the heap is empty
    bool popThrew = false;

    try {
        h.pop();
    } catch (const std::exception&) {
        popThrew = true;
    }

    CHECK(popThrew);

    // Test k = 0 and k greater than the number of elements
    std::vector<int> numbers{5, 2, 8, 1, 4};

    CHECK(top_k(numbers, 0, std::less<int>{}).empty());

    CHECK_EQ(top_k(numbers, 10, std::less<int>{}),
             (std::vector<int>{8, 5, 4, 2, 1}));
}

// Test 11: Removing leaves, one-child nodes and the root.
TEST(bst_remove_cases_and_duplicates) {
    MemoryIndex t;

    for (std::uint64_t id : {50, 30, 70, 20, 40, 60}) {
        REQUIRE(t.insert(
            MemoryRecord{id, "m" + std::to_string(id)}));
    }

    // Duplicate insertion should be rejected
    CHECK(!t.insert(MemoryRecord{50, "duplicate"}));
    CHECK_EQ(t.size(), std::size_t{6});

    // Verify the original record was not overwritten
    REQUIRE(t.find(50) != nullptr);
    CHECK_EQ(t.find(50)->text, std::string("m50"));

    // Remove a leaf node
    REQUIRE(t.remove(20));
    CHECK(t.find(20) == nullptr);

    // Remove a node with one child
    REQUIRE(t.remove(70));
    CHECK(t.find(70) == nullptr);
    CHECK(t.find(60) != nullptr);

    // Remove the root, which has two children
    REQUIRE(t.remove(50));
    CHECK(t.find(50) == nullptr);

    // Verify the remaining records are sorted
    std::vector<std::uint64_t> ids;

    t.for_each_in_order([&](const MemoryRecord& record) {
        ids.push_back(record.id);
    });

    CHECK_EQ(ids, (std::vector<std::uint64_t>{30, 40, 60}));
    CHECK_EQ(t.size(), std::size_t{3});
}

// Test 12: System, pinned and recent items must survive.
TEST(ctx_protected_items) {
    std::vector<ContextItem> items{
        {Role::System, 10, false},     // 0: system
        {Role::User, 10, true},        // 1: pinned
        {Role::Assistant, 10, false},  // 2: removable
        {Role::Tool, 10, false},       // 3: removable
        {Role::Tool, 10, true},        // 4: pinned
        {Role::User, 10, false}        // 5: recent
    };

    // Remove unprotected items to reach the budget
    ContextPlan p = select_context(items, 40, 1);

    CHECK_EQ(p.keep,
             (std::vector<std::size_t>{0, 1, 4, 5}));

    CHECK_EQ(p.total_tokens, std::size_t{40});
    CHECK(!p.over_budget);
}

// Test 13: Duplicate words and empty search cases.
TEST(index_duplicate_words) {
    SkillIndex ix;

    ix.add(0, "table table table");
    ix.add(1, "table format format");
    ix.add(2, "format");

    // Each document should appear only once in a posting list
    REQUIRE(ix.postings("table") != nullptr);

    CHECK_EQ(*ix.postings("table"),
             (std::vector<std::size_t>{0, 1}));

    REQUIRE(ix.postings("format") != nullptr);

    CHECK_EQ(*ix.postings("format"),
             (std::vector<std::size_t>{1, 2}));

    // Only two distinct words were indexed
    CHECK_EQ(ix.word_count(), std::size_t{2});

    // Repeated query words should not increase the score
    CHECK_EQ(ix.search("table table format", 10),
             (std::vector<std::size_t>{1, 0, 2}));

    // Verify empty and unmatched searches
    CHECK(ix.search("", 10).empty());
    CHECK(ix.search("missing", 10).empty());
    CHECK(ix.search("table", 0).empty());

    CHECK(ix.postings("missing") == nullptr);
}

// Test 14: Verify the decisions of each individual policy.
TEST(pol_individual_decisions) {
    CommandRequest req;

    // Allowlist policy
    AllowlistPolicy allowlist({"ls", "git"});

    req.program = "ls";
    CHECK(allowlist.evaluate(req).kind == Decision::Kind::Allow);

    req.program = "unknown";
    CHECK(allowlist.evaluate(req).kind == Decision::Kind::Deny);

    // Program names must match exactly
    req.program = "ls_extra";
    CHECK(allowlist.evaluate(req).kind == Decision::Kind::Deny);

    // Argument pattern policy
    ArgumentPatternPolicy patterns({";", "rm -rf", ""});

    req.program = "ls";
    req.args = {"-l"};

    CHECK(patterns.evaluate(req).kind == Decision::Kind::Allow);

    req.program = "cat";
    req.args = {"file.txt; echo test"};

    CHECK(patterns.evaluate(req).kind == Decision::Kind::Deny);

    req.program = "rm";
    req.args = {"-rf", "/"};

    CHECK(patterns.evaluate(req).kind == Decision::Kind::Deny);

    // Confirmation policy
    ConfirmPolicy confirm({"git"});

    req.program = "git";
    req.args = {"status"};

    CHECK(confirm.evaluate(req).kind == Decision::Kind::Ask);

    req.program = "ls";
    req.args.clear();

    CHECK(confirm.evaluate(req).kind == Decision::Kind::Allow);

    // Rate limit policy with zero allowed requests
    ManualClock clock(100);
    RateLimitPolicy rateLimit(0, 10.0, clock);

    CHECK(rateLimit.evaluate(req).kind == Decision::Kind::Deny);
    CHECK_EQ(rateLimit.tracked(), std::size_t{0});
}

// Test 15: Dependency chains, self-loops and three-node cycles.
TEST(graph_chain_and_cycles) {
    DepGraph g;

    g.add_node("a");
    g.add_node("b");
    g.add_node("c");

    g.add_edge("a", "b");
    g.add_edge("b", "c");

    std::vector<std::string> order;
    std::string error;

    // Dependencies must appear before the skills requiring them
    REQUIRE(g.order_from("a", &order, &error));

    CHECK_EQ(order,
             (std::vector<std::string>{"c", "b", "a"}));

    // Create a three-node cycle
    g.add_edge("c", "a");

    CHECK(!g.order_from("a", &order, &error));

    CHECK_EQ(error,
             std::string("cycle: a -> b -> c -> a"));

    // Create a separate graph containing a self-loop
    DepGraph selfLoop;

    selfLoop.add_node("x");
    selfLoop.add_edge("x", "x");

    CHECK(!selfLoop.order_from("x", &order, &error));

    CHECK_EQ(error, std::string("cycle: x -> x"));
}

// Test 16: Updating an existing key and checking statistics.
TEST(lru_update_and_statistics) {
    LruCache<std::string, int> c(2);

    c.put("a", 1);
    c.put("b", 2);

    // Update an existing key without evicting another entry
    c.put("a", 10);

    CHECK_EQ(c.keys_mru_to_lru(),
             (std::vector<std::string>{"a", "b"}));

    CHECK_EQ(c.stats().evictions, std::size_t{0});

    // Successful lookup counts as a hit
    auto value = c.get("a");

    REQUIRE(value != nullptr);
    CHECK_EQ(*value, 10);

    // Unsuccessful lookup counts as a miss
    CHECK(c.get("missing") == nullptr);

    // Adding a new key should evict b
    c.put("c", 3);

    CHECK(c.contains("a"));
    CHECK(c.contains("c"));
    CHECK(!c.contains("b"));

    CHECK_EQ(c.stats().hits, std::size_t{1});
    CHECK_EQ(c.stats().misses, std::size_t{1});
    CHECK_EQ(c.stats().evictions, std::size_t{1});
}

// Test 17: Protected items exceed the available budget.
TEST(ctx_over_budget) {
    std::vector<ContextItem> items{
        {Role::System, 20, false},    // 0: system
        {Role::Tool, 10, false},      // 1: removable
        {Role::User, 20, true},       // 2: pinned
        {Role::Assistant, 20, false}  // 3: recent
    };

    // Protected items alone require 60 tokens
    ContextPlan p = select_context(items, 30, 1);

    CHECK_EQ(p.keep,
             (std::vector<std::size_t>{0, 2, 3}));

    CHECK_EQ(p.total_tokens, std::size_t{60});

    // The budget cannot be reached without removing protected items
    CHECK(p.over_budget);

    // Verify nothing is removed when the budget is sufficient
    ContextPlan fullPlan = select_context(items, 100, 1);

    CHECK_EQ(fullPlan.keep,
             (std::vector<std::size_t>{0, 1, 2, 3}));

    CHECK_EQ(fullPlan.total_tokens, std::size_t{70});
    CHECK(!fullPlan.over_budget);
}

// Test 18: Verify nested chains and empty chain behavior.
TEST(pol_nested_chain) {
    CommandRequest req;
    req.program = "git";

    PolicyChain outer;

    // An empty chain must deny by default
    Decision emptyDecision = outer.evaluate(req);

    CHECK(emptyDecision.kind == Decision::Kind::Deny);
    CHECK_EQ(emptyDecision.policy, std::string("chain"));

    // A null policy must not be added
    CHECK(!outer.add(nullptr));
    CHECK_EQ(outer.size(), std::size_t{0});

    // Verify an all-Allow chain
    REQUIRE(outer.add(std::make_unique<FixedPolicy>(
        Decision::Kind::Allow, "allow")));

    Decision allowDecision = outer.evaluate(req);

    CHECK(allowDecision.kind == Decision::Kind::Allow);
    CHECK_EQ(allowDecision.policy, std::string("chain"));

    // Create an inner policy chain
    auto inner = std::make_unique<PolicyChain>();

    REQUIRE(inner->add(std::make_unique<FixedPolicy>(
        Decision::Kind::Ask, "inner_ask")));

    REQUIRE(inner->add(std::make_unique<FixedPolicy>(
        Decision::Kind::Deny, "inner_deny")));

    REQUIRE(outer.add(std::move(inner)));

    // Add a policy after the nested chain
    auto after = std::make_unique<FixedPolicy>(
        Decision::Kind::Allow, "after");

    FixedPolicy* afterPtr = after.get();

    REQUIRE(outer.add(std::move(after)));

    // The nested Deny must override the Ask
    Decision d = outer.evaluate(req);

    CHECK(d.kind == Decision::Kind::Deny);

    // Preserve the original leaf policy name
    CHECK_EQ(d.policy, std::string("inner_deny"));

    // Verify the outer chain stops immediately
    CHECK_EQ(afterPtr->calls, 0);
}

// Test 19: Erasing the head, middle and tail nodes.
TEST(lru_erase_positions) {
    LruCache<std::string, int> c(5);

    c.put("a", 1);
    c.put("b", 2);
    c.put("c", 3);
    c.put("d", 4);
    c.put("e", 5);

    CHECK_EQ(c.keys_mru_to_lru(),
             (std::vector<std::string>{"e", "d", "c", "b", "a"}));

    // Remove the head
    c.erase("e");

    CHECK_EQ(c.keys_mru_to_lru(),
             (std::vector<std::string>{"d", "c", "b", "a"}));

    // Remove a middle node
    c.erase("c");

    CHECK_EQ(c.keys_mru_to_lru(),
             (std::vector<std::string>{"d", "b", "a"}));

    // Remove the tail
    c.erase("a");

    CHECK_EQ(c.keys_mru_to_lru(),
             (std::vector<std::string>{"d", "b"}));

    CHECK(!c.contains("e"));
    CHECK(!c.contains("c"));
    CHECK(!c.contains("a"));

    // Verify the remaining entries are still accessible
    REQUIRE(c.get("d") != nullptr);
    REQUIRE(c.get("b") != nullptr);
}


// Test 20: Missing dependencies and BFS dependent ordering.
TEST(graph_missing_and_dependents) {
    DepGraph g;

    for (const char* name : {"root", "a", "b", "c", "d", "e"}) {
        g.add_node(name);
    }

    // Add dependencies in non-alphabetical order
    g.add_edge("b", "root");
    g.add_edge("a", "root");
    g.add_edge("d", "a");
    g.add_edge("c", "b");
    g.add_edge("e", "c");

    // Dependents should be ordered by distance,
    // then alphabetically within each distance
    CHECK_EQ(g.dependents("root"),
             (std::vector<std::string>{"a", "b", "c", "d", "e"}));

    // Add a dependency that does not exist
    g.add_edge("a", "missing");

    std::vector<std::string> order;
    std::string error;

    CHECK(!g.order_from("a", &order, &error));

    CHECK_EQ(error,
             std::string("missing: missing (required by a)"));

    // Dependents should work even for missing nodes
    CHECK_EQ(g.dependents("missing"),
             (std::vector<std::string>{"a", "d"}));

    // Verify an unknown root produces the correct error
    CHECK(!g.order_from("unknown", &order, &error));

    CHECK_EQ(error, std::string("unknown: unknown"));

    // Add a cycle and verify BFS does not revisit nodes
    g.add_edge("root", "e");

    CHECK_EQ(g.dependents("root"),
             (std::vector<std::string>{"a", "b", "c", "d", "e"}));
}

// Test 21: Verify tree height and compare insertion orders.
TEST(bst_height_comparison) {
    MemoryIndex knownTree;

    // Construct a tree with a known shape
    for (std::uint64_t id : {50, 30, 70, 20, 40, 60, 80}) {
        REQUIRE(knownTree.insert(MemoryRecord{id, "memory"}));
    }

    // Three levels, or two edges from root to deepest leaf
    CHECK_EQ(knownTree.height(), std::size_t{3});

    MemoryIndex sequentialTree;
    MemoryIndex shuffledTree;

    std::vector<std::uint64_t> ids;

    // Insert 1,000 IDs in sequential order
    for (std::uint64_t id = 1; id <= 1000; id++) {
        ids.push_back(id);

        REQUIRE(sequentialTree.insert(
            MemoryRecord{id, "memory"}));
    }

    // Shuffle the same IDs
    std::mt19937 generator(42);

    std::shuffle(ids.begin(), ids.end(), generator);

    // Insert the shuffled IDs into a separate tree
    for (std::uint64_t id : ids) {
        REQUIRE(shuffledTree.insert(
            MemoryRecord{id, "memory"}));
    }

    CHECK_EQ(sequentialTree.size(), std::size_t{1000});
    CHECK_EQ(shuffledTree.size(), std::size_t{1000});

    CHECK_EQ(sequentialTree.height(), std::size_t{1000});
    CHECK(shuffledTree.height() < sequentialTree.height());

    // Print the heights for the design log
    std::cout << "\nBST height comparison (1,000 records):\n";

    std::cout << "Sequential height: "
              << sequentialTree.height() << "\n";

    std::cout << "Shuffled height: "
              << shuffledTree.height() << "\n";
}


// Test 22: Compare top_k against a full sort.
TEST(heap_top_k_performance) {
    std::vector<int> numbers;

    // Generate 100,000 random numbers
    std::mt19937 generator(42);
    std::uniform_int_distribution<int> distribution(1, 1000000);

    for (int i = 0; i < 100000; i++) {
        numbers.push_back(distribution(generator));
    }

    // Create a copy for the full sort
    std::vector<int> sortedNumbers = numbers;

    // Measure top_k execution time
    auto heapStart = std::chrono::steady_clock::now();

    auto heapResult = top_k(numbers, 10, std::less<int>{});

    auto heapEnd = std::chrono::steady_clock::now();

    // Measure full sort execution time
    auto sortStart = std::chrono::steady_clock::now();

    std::sort(sortedNumbers.begin(), sortedNumbers.end(),
              std::greater<int>{});

    auto sortEnd = std::chrono::steady_clock::now();

    // Keep only the ten largest numbers
    sortedNumbers.resize(10);

    // Verify both methods produce the same result
    CHECK_EQ(heapResult, sortedNumbers);

    auto heapTime = std::chrono::duration_cast<
        std::chrono::microseconds>(heapEnd - heapStart).count();

    auto sortTime = std::chrono::duration_cast<
        std::chrono::microseconds>(sortEnd - sortStart).count();

    // Print results for the design log
    std::cout << "\nHeap performance (100,000 numbers):\n";
    std::cout << "top_k: " << heapTime << " us\n";
    std::cout << "std::sort: " << sortTime << " us\n";
}


// Test 23: Compare inverted index search with linear search.
TEST(index_search_performance) {
    std::vector<std::string> queries{
        "table",
        "format",
        "csv",
        "report",
        "table format"
    };

    const int repetitions = 20;

    // Test three different document collection sizes
    for (std::size_t documentCount : {100, 1000, 5000}) {
        SkillIndex ix;
        std::vector<std::string> documents;

        // Generate documents and build the inverted index
        for (std::size_t id = 0; id < documentCount; id++) {
            std::string text = "document";

            if (id % 5 == 0) {
                text += " table";
            }

            if (id % 7 == 0) {
                text += " format";
            }

            if (id % 11 == 0) {
                text += " csv";
            }

            if (id % 13 == 0) {
                text += " report";
            }

            documents.push_back(text);
            ix.add(id, text);
        }

        // Verify both search methods produce identical results
        for (const std::string& query : queries) {
            CHECK_EQ(ix.search(query, 10),
                     linear_search(documents, query, 10));
        }

        std::size_t indexedMatches = 0;
        std::size_t linearMatches = 0;

        // Measure inverted index search time
        auto indexStart = std::chrono::steady_clock::now();

        for (int i = 0; i < repetitions; i++) {
            for (const std::string& query : queries) {
                indexedMatches += ix.search(query, 10).size();
            }
        }

        auto indexEnd = std::chrono::steady_clock::now();

        // Measure linear search time
        auto linearStart = std::chrono::steady_clock::now();

        for (int i = 0; i < repetitions; i++) {
            for (const std::string& query : queries) {
                linearMatches +=
                    linear_search(documents, query, 10).size();
            }
        }

        auto linearEnd = std::chrono::steady_clock::now();

        CHECK_EQ(indexedMatches, linearMatches);

        // Calculate the average time per query
        double queryCount = repetitions * queries.size();

        double indexTime = std::chrono::duration<
            double, std::micro>(indexEnd - indexStart).count()
            / queryCount;

        double linearTime = std::chrono::duration<
            double, std::micro>(linearEnd - linearStart).count()
            / queryCount;

        // Print results for the design log
        std::cout << "\nIndex performance:\n";
        std::cout << "Documents: " << documentCount << "\n";

        std::cout << "Index search: " << indexTime
                  << " us/query\n";

        std::cout << "Linear search: " << linearTime
                  << " us/query\n";
    }
}

int main(int argc, char** argv) { return mt::run_all(argc, argv); }
