#include "Core/DiffEngine.h"
#include <algorithm>

namespace minigit {

namespace {

bool looksBinary(const std::string& s) {
    size_t n = std::min(s.size(), static_cast<size_t>(8000));
    return s.substr(0, n).find('\0') != std::string::npos;
}

std::vector<std::string> splitLines(const std::string& s) {
    std::vector<std::string> lines;
    size_t start = 0;
    while (start <= s.size()) {
        size_t nl = s.find('\n', start);
        if (nl == std::string::npos) {
            if (start < s.size()) lines.push_back(s.substr(start));
            break;
        }
        lines.push_back(s.substr(start, nl - start));
        start = nl + 1;
    }
    return lines;
}

} // namespace

DiffResult diffText(const std::string& oldContent, const std::string& newContent) {
    if (looksBinary(oldContent) || looksBinary(newContent)) {
        return DiffResult{true, {}};
    }

    auto oldLines = splitLines(oldContent);
    auto newLines = splitLines(newContent);
    size_t n = oldLines.size();
    size_t m = newLines.size();

    std::vector<std::vector<int>> dp(n + 1, std::vector<int>(m + 1, 0));
    for (size_t i = n; i-- > 0;) {
        for (size_t j = m; j-- > 0;) {
            dp[i][j] = (oldLines[i] == newLines[j])
                           ? dp[i + 1][j + 1] + 1
                           : std::max(dp[i + 1][j], dp[i][j + 1]);
        }
    }

    DiffResult result{false, {}};
    size_t i = 0, j = 0;
    while (i < n && j < m) {
        if (oldLines[i] == newLines[j]) {
            result.lines.push_back({DiffOp::Equal, oldLines[i]});
            ++i; ++j;
        } else if (dp[i + 1][j] >= dp[i][j + 1]) {
            result.lines.push_back({DiffOp::Delete, oldLines[i]});
            ++i;
        } else {
            result.lines.push_back({DiffOp::Insert, newLines[j]});
            ++j;
        }
    }
    while (i < n) { result.lines.push_back({DiffOp::Delete, oldLines[i]}); ++i; }
    while (j < m) { result.lines.push_back({DiffOp::Insert, newLines[j]}); ++j; }

    return result;
}

} // namespace minigit
