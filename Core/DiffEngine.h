#pragma once
#include <string>
#include <vector>

namespace minigit {

enum class DiffOp { Equal, Insert, Delete };

struct DiffLine {
    DiffOp op;
    std::string text;
};

struct DiffResult {
    bool binary;
    std::vector<DiffLine> lines;
};

DiffResult diffText(const std::string& oldContent, const std::string& newContent);

} // namespace minigit
