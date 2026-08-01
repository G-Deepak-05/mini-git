#pragma once
#include "Core/ObjectStore.h"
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
};

} // namespace minigit
