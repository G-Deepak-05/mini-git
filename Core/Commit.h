#pragma once
#include "Core/ObjectStore.h"
#include <string>
#include <vector>

namespace minigit {

struct CommitData {
    std::string tree;
    std::vector<std::string> parents;
    std::string authorName;
    std::string authorEmail;
    long long timestamp;
    std::string message;
};

class Commit {
public:
    static std::string serialize(const CommitData& data);
    static CommitData parse(const std::string& payload);
    static std::string create(ObjectStore& store, const CommitData& data);
};

} // namespace minigit
