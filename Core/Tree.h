#pragma once
#include "Core/ObjectStore.h"
#include <map>
#include <string>
#include <vector>

namespace minigit {

struct TreeEntry {
    std::string mode; // "100644" or "040000"
    std::string type; // "blob" or "tree"
    std::string sha;
    std::string name;
};

class Tree {
public:
    static std::string build(ObjectStore& store, std::vector<TreeEntry> entries);
    static std::vector<TreeEntry> parse(const std::string& payload);

    // Recursively walks the tree object identified by treeId (and its
    // subtrees), producing a flat map of relative file path -> blob sha.
    // Only file (blob) entries appear in the result; directory (tree)
    // entries are traversed but never emitted themselves.
    static std::map<std::string, std::string> flatten(ObjectStore& store, const std::string& treeId);
};

} // namespace minigit
