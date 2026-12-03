# Final Project Design Log
**Author:** Nolan Smeal · **P2 code used:** Instructor reference · **P3 code used:** Instructor reference · 
**Tools used:** ChatGPT (GPT-6.2) was used to assist with debugging, troubleshooting code, explaining various programming concepts and data structures throughout the project.

## 1. LRU cache: why get and put are O(1)
I implemented the LRU cache using a doubly linked list and an unordered map, where the map provides direct access to nodes and the list maintains their order of use. When get() finds a middle node, its previous node's next pointer and its next node's prev pointer are updated to connect the surrounding nodes. Both pointers of the current node are set to nullptr before moving it to the front. Its next pointer is then set to the original head, and both the original head's prev pointer and the head pointer are updated to the current node. When put() inserts a new entry, the node is created with both pointers set to nullptr and added to the unordered map. If the cache exceeds its capacity, the previous node's next pointer becomes nullptr, and the tail moves to the previous node. If the removed node was the only node, both head and tail become nullptr. The removed node's pointers are set to nullptr before it is erased from the map and deleted. The new node's next pointer points to the head, the original head's prev pointer is updated if it exists, and the head becomes the new node. If the list was empty, the tail also points to the new node. Both operations have expected constant-time performance, amortized for put(), because hash map operations are efficient and the number of pointer changes is independent of cache size.

## 2. Heap and top_k
The top_k function uses a min-heap to find the k largest elements without sorting the entire collection. The heap maintains a maximum of k elements, with the smallest of those elements at the root. As each element is examined, it is added if the heap is not full. Otherwise, if the element is larger than the root, it replaces the smallest element in the heap. After all elements have been examined, the remaining elements are removed from the heap in ascending order and reversed to produce the final result in descending order. Since there are n elements to examine and each heap insertion or removal takes O(log k) time, the overall time complexity is O(n log k) for k ≥ 2, including the final O(k log k) removal step. In comparison, a full sort takes O(n log n) time. Using a min-heap is more efficient when k is significantly smaller than n because it avoids sorting unnecessary elements. In my performance test, which involved finding the 10 largest numbers out of 100,000 randomly generated numbers, top_k took 2.202 ms, while a full sort took 20.574 ms for the same dataset. This demonstrates that top_k was approximately 9.34 times faster than a full sort.

## 3. BST height
When inserting IDs 1 through 1,000 in sequential order, the binary search tree becomes unbalanced because each new ID is greater than the previous one. This causes every new node to become the right child of the previous node, making the tree behave like a linked list. As a result, the time complexity of find() increases from O(log n) in a balanced tree to O(n) in a degenerate tree. When the IDs are shuffled before insertion, the nodes are generally distributed more evenly throughout the tree, resulting in a smaller height and more efficient searches. In my test, the sequential insertion produced a height of 1,000, while the shuffled insertion produced a height of 21. To prevent the tree from becoming unbalanced, I could implement an AVL tree, which uses rotations to maintain balance and guarantees O(log n) search, insertion, and removal operations.

## 4. Three colors in DFS
White represents an unvisited node, gray represents a node currently being explored, and black represents a fully explored node. Gray and black must be different because reaching a gray node indicates a cycle, while reaching a black node does not. For example, consider A → B, A → C, and C → B. If DFS explores B before C, a visited/not-visited approach could incorrectly detect a cycle when C reaches B. The three-color approach avoids this because B is already black.

## 5. Inverted index vs. linear scan
An inverted index maps words to the documents containing them, while a linear scan examines every document individually. My test results showed that the inverted index was approximately 8.67 times faster at 100 documents and 16.33 times faster at 5,000 documents. These results demonstrate that the inverted index scales more efficiently as the dataset grows.

| documents | index (ms/query) | linear (ms/query) |
|-----------|------------------|--------------------|
| 100       |    0.0225617    |    0.195613         |
| 1,000     |  0.128238        |     1.85824        |
| 5,000     |   0.580354       |     9.47878        |

## 6. Threat model
The default policy chain helps prevent unauthorized and potentially dangerous commands through predefined security policies, including an allowlist. Although command execution is simulated, allowed commands are not necessarily safe in a real system. For example, python3 is allowed with user confirmation but could still execute malicious code, access sensitive files, or modify the system. Therefore, the policy chain provides basic security but does not replace proper sandboxing or operating system permissions.

## 7. What I would design differently
If I were to redesign this project, I would implement an AVL tree instead of a standard binary search tree. My test results showed that sequential insertion produced a height of 1,000 compared to 21 for shuffled insertion, demonstrating the importance of maintaining a balanced tree. I would also strengthen the policy chain's security restrictions and develop more test cases throughout the implementation process to improve the security and reliability of the system.
