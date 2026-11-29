// src/skills/dep_graph.cpp — YOU IMPLEMENT. Spec §6.2.
// src/skills/dep_graph.cpp — YOU IMPLEMENT. Spec §6.2.

#include "skills/dep_graph.h"
#include <algorithm>
#include <unordered_set>

bool DepGraph::add_node(const std::string& name) {

    // Reject duplicate nodes
    if (has_node(name)) {
        return false;
    }

    // Add the node with an empty requirements list
    requires_[name] = {};

    return true;
}

bool DepGraph::add_edge(const std::string& from, const std::string& to) {

    // The source node must exist
    if (!has_node(from)) {
        return false;
    }

    // Get the source node's requirements
    auto& edges = requires_[from];

    // Reject duplicate edges
    for (const auto& edge : edges) {
        if (edge == to) {
            return false;
        }
    }

    // Add the edge to the forward adjacency list
    edges.push_back(to);

    // Add the edge to the reverse adjacency list
    required_by_[to].push_back(from);

    return true;
}

bool DepGraph::has_node(const std::string& name) const {

    // Check whether the node exists in the forward map
    return requires_.find(name) != requires_.end();
}

std::size_t DepGraph::node_count() const noexcept {

    // Return the total number of nodes
    return requires_.size();
}

const std::vector<std::string>& DepGraph::requirements(
    const std::string& name) const {

    // Empty vector for unknown nodes
    static const std::vector<std::string> kNone;

    // Search for the node
    auto it = requires_.find(name);

    // Return an empty vector if the node does not exist
    if (it == requires_.end()) {
        return kNone;
    }

    // Return the node's direct requirements
    return it->second;
}

bool DepGraph::order_from(const std::string& root,
                          std::vector<std::string>* out,
                          std::string* error) const {

    // Reject an unknown root node
    if (!has_node(root)) {
        *error = "unknown: " + root;
        return false;
    }

    // Track the visitation state of each node
    // 0 = unvisited, 1 = visiting, 2 = completed
    std::unordered_map<std::string, int> color;

    // Track the current DFS path
    std::vector<std::string> path;

    // Clear any previous output
    out->clear();

    // Begin DFS from the root
    return dfs(root, color, path, out, error);
}

bool DepGraph::dfs(const std::string& node,
                   std::unordered_map<std::string, int>& color,
                   std::vector<std::string>& path,
                   std::vector<std::string>* out,
                   std::string* error) const {

    // Mark the current node as visiting
    color[node] = 1;

    // Add the node to the current DFS path
    path.push_back(node);

    // Visit each requirement in insertion order
    for (const auto& requirement : requirements(node)) {

        // Check for a missing requirement
        if (!has_node(requirement)) {
            *error = "missing: " + requirement +
                     " (required by " + node + ")";

            return false;
        }

        // Detect a cycle if the requirement is already visiting
        if (color[requirement] == 1) {

            *error = "cycle: ";

            // Find where the cycle begins in the current path
            auto it = std::find(path.begin(),
                                path.end(),
                                requirement);

            // Append each node in the cycle
            for (; it != path.end(); ++it) {
                *error += *it + " -> ";
            }

            // Close the cycle
            *error += requirement;

            return false;
        }

        // Recursively visit unvisited requirements
        if (color[requirement] == 0) {
            if (!dfs(requirement, color, path, out, error)) {
                return false;
            }
        }

        // Completed requirements are skipped
    }

    // Mark the current node as completed
    color[node] = 2;

    // Remove the node from the current DFS path
    path.pop_back();

    // Append the node after all its requirements
    out->push_back(node);

    return true;
}

std::vector<std::string> DepGraph::dependents(
    const std::string& name) const {

    // Store the final BFS result
    std::vector<std::string> result;

    // Track nodes that have already been visited
    std::unordered_set<std::string> seen;

    // Store the nodes at the current BFS level
    std::vector<std::string> currentLevel;

    // Mark the starting node as seen to prevent cycles
    seen.insert(name);

    // Begin BFS from the requested node
    currentLevel.push_back(name);

    // Continue until all reachable dependents are visited
    while (!currentLevel.empty()) {

        // Store the nodes at the next BFS level
        std::vector<std::string> nextLevel;

        // Explore every node at the current level
        for (const auto& node : currentLevel) {

            // Find the nodes that depend on this node
            auto it = required_by_.find(node);

            // Skip nodes with no dependents
            if (it == required_by_.end()) {
                continue;
            }

            // Visit each dependent
            for (const auto& dependent : it->second) {

                // Only visit nodes that have not been seen
                if (seen.find(dependent) == seen.end()) {

                    seen.insert(dependent);
                    nextLevel.push_back(dependent);
                }
            }
        }

        // Sort dependents at the same distance alphabetically
        std::sort(nextLevel.begin(), nextLevel.end());

        // Append this level to the final result
        for (const auto& node : nextLevel) {
            result.push_back(node);
        }

        // Advance to the next BFS level
        currentLevel.swap(nextLevel);
    }

    return result;
}