# Mini Git Desktop Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build Mini Git Desktop end to end: a from-scratch C++17 Git-like VCS engine (`minigit_core`) plus a `minigit` CLI, a `doctest` test suite, and a Qt6 desktop GUI (`minigit_desktop`) styled after GitHub Desktop with animated state transitions.

**Architecture:** Layered static-lib-first design. `minigit_core` implements the object database, staging index, commits, refs/branches, checkout, status, diff, and merge with zero UI dependency. `minigit` (CLI) and `minigit_desktop` (Qt6) both link `minigit_core` and never shell out to each other or to real `git`.

**Tech Stack:** C++17, CMake, system zlib, doctest (CMake FetchContent), Qt6 Widgets (Homebrew).

## Global Constraints

- C++17 throughout; no external crypto library — SHA-1 is implemented from scratch in `Utils/SHA1.*`.
- Objects are stored as `"<type> <payload-size>\0<payload>"`, zlib-deflated, at `.minigit/objects/<id[0:2]>/<id[2:]>`, id = SHA-1 hex of the full envelope.
- Tree/commit payloads are sorted plain text (not Git's binary format) — see spec section 2.
- Index, refs, HEAD, config are plain text files — no JSON, no nlohmann/json dependency anywhere in `minigit_core` or `minigit`.
- `.minigitignore` glob support is limited to `*`, `?`, and a trailing `/` for directory-only patterns — no `**`, no negation.
- Core library code never calls `exit()`, never writes to stdout/stderr, and never catches its own exceptions — only `std::runtime_error` (or a purpose-named subclass, e.g. `CheckoutError`) and `std::optional` cross the API boundary; the CLI and GUI each own their own top-level try/catch.
- `minigit_desktop` talks to `minigit_core` C++ classes directly in-process; it never shells out to the `minigit` CLI or to a `git` binary.
- Every core module ships with a doctest file under `tests/` before being wired into the CLI or GUI.
- cmake, zlib, and Qt6 are already installed via Homebrew on this machine; do not attempt to reinstall them.

## File Structure

```
mini-git/
├── CMakeLists.txt
├── Utils/
│   ├── SHA1.h / SHA1.cpp
│   ├── Compression.h / Compression.cpp
│   ├── FileUtils.h / FileUtils.cpp
│   └── IgnoreMatcher.h / IgnoreMatcher.cpp
├── Core/
│   ├── ObjectStore.h / ObjectStore.cpp
│   ├── Blob.h / Blob.cpp
│   ├── Tree.h / Tree.cpp
│   ├── Commit.h / Commit.cpp
│   ├── Index.h / Index.cpp
│   ├── Refs.h / Refs.cpp
│   ├── Repository.h / Repository.cpp
│   ├── Checkout.h / Checkout.cpp
│   ├── StatusEngine.h / StatusEngine.cpp
│   ├── DiffEngine.h / DiffEngine.cpp
│   └── Merge.h / Merge.cpp
├── App/
│   ├── cli_main.cpp
│   └── ui/
│       ├── ui_main.cpp
│       ├── MainWindow.h / MainWindow.cpp
│       ├── ChangesPanel.h / ChangesPanel.cpp   (owns the commit message box + Commit button — no separate CommitPanel file; GitHub Desktop pairs them in one view and splitting them would just be indirection)
│       ├── HistoryGraphView.h / HistoryGraphView.cpp
│       ├── BranchManagerPanel.h / BranchManagerPanel.cpp
│       ├── DiffViewerPanel.h / DiffViewerPanel.cpp
│       └── Theme.h / Theme.cpp
└── tests/
    ├── test_sha1.cpp
    ├── test_compression.cpp
    ├── test_fileutils.cpp
    ├── test_objectstore.cpp
    ├── test_blob.cpp
    ├── test_tree.cpp
    ├── test_commit.cpp
    ├── test_index.cpp
    ├── test_refs.cpp
    ├── test_repository.cpp
    ├── test_ignorematcher.cpp
    ├── test_checkout.cpp
    ├── test_status.cpp
    ├── test_diff.cpp
    ├── test_merge.cpp
    └── test_integration.cpp
```

## Locked Interfaces (referenced by name across tasks)

```cpp
// Utils/SHA1.h
namespace minigit { std::string sha1_hex(const std::string& data); }

// Utils/Compression.h
namespace minigit {
  std::string zlib_compress(const std::string& data);
  std::string zlib_decompress(const std::string& data, size_t expectedSize);
}

// Utils/FileUtils.h
namespace minigit::fileutils {
  std::string readFile(const std::filesystem::path& path);
  void writeFile(const std::filesystem::path& path, const std::string& content);
  void ensureDir(const std::filesystem::path& path);
  std::vector<std::filesystem::path> listFilesRecursive(const std::filesystem::path& root);
}

// Utils/IgnoreMatcher.h
namespace minigit {
  class IgnoreMatcher {
  public:
    static IgnoreMatcher loadFromFile(const std::filesystem::path& ignoreFilePath);
    bool isIgnored(const std::string& relPath) const;
  private:
    std::vector<std::string> patterns_;
  };
}

// Core/ObjectStore.h
namespace minigit {
  enum class ObjectType { Blob, Tree, Commit };
  std::string objectTypeName(ObjectType type);
  ObjectType parseObjectType(const std::string& name);
  struct RawObject { ObjectType type; std::string payload; };
  class ObjectStore {
  public:
    explicit ObjectStore(std::filesystem::path minigitDir);
    std::string writeObject(ObjectType type, const std::string& payload);
    RawObject readObject(const std::string& id) const;
    bool exists(const std::string& id) const;
  };
}

// Core/Blob.h
namespace minigit::blob {
  std::string createFromFile(ObjectStore& store, const std::filesystem::path& filePath);
}

// Core/Tree.h
namespace minigit {
  struct TreeEntry { std::string mode; std::string type; std::string sha; std::string name; };
  class Tree {
  public:
    static std::string build(ObjectStore& store, std::vector<TreeEntry> entries);
    static std::vector<TreeEntry> parse(const std::string& payload);
    // Added in Task 12: recursively flattens a tree into path -> blob-sha (files only).
    static std::map<std::string, std::string> flatten(ObjectStore& store, const std::string& treeId);
  };
}

// Core/Commit.h
namespace minigit {
  struct CommitData {
    std::string tree; std::vector<std::string> parents;
    std::string authorName; std::string authorEmail;
    long long timestamp; std::string message;
  };
  class Commit {
  public:
    static std::string serialize(const CommitData& data);
    static CommitData parse(const std::string& payload);
    static std::string create(ObjectStore& store, const CommitData& data);
  };
}

// Core/Index.h
namespace minigit {
  struct IndexEntry { std::string mode; std::string sha; uint64_t size; int64_t mtime; std::string path; };
  class Index {
  public:
    explicit Index(std::filesystem::path indexPath);
    void load();
    void save() const;
    void addEntry(const IndexEntry& entry);
    void removeEntry(const std::string& path);
    void clear();
    const std::map<std::string, IndexEntry>& entries() const;
  };
}

// Core/Refs.h
namespace minigit {
  class Refs {
  public:
    explicit Refs(std::filesystem::path minigitDir);
    std::optional<std::string> resolveBranch(const std::string& name) const;
    void updateBranch(const std::string& name, const std::string& commitSha);
    std::vector<std::string> listBranches() const;
    void createBranch(const std::string& name, const std::string& startCommitSha);
    void deleteBranch(const std::string& name);
    struct Head { bool detached; std::string value; };
    Head getHead() const;
    void setHeadToBranch(const std::string& name);
    void setHeadDetached(const std::string& commitSha);
  };
}

// Core/Repository.h
namespace minigit {
  struct CommitInfo { std::string id; std::string message; std::string authorName; std::string authorEmail; long long timestamp; std::vector<std::string> parents; };
  class Repository {
  public:
    static Repository init(const std::filesystem::path& projectRoot);
    static Repository open(const std::filesystem::path& projectRoot);
    void stageFile(const std::string& relPath);
    void unstageFile(const std::string& relPath);
    std::string buildTreeFromIndex();
    std::string commit(const std::string& message, const std::string& authorName, const std::string& authorEmail);
    std::vector<CommitInfo> log() const;
    std::optional<std::string> currentCommitId() const;
    ObjectStore& objectStore();
    Index& index();
    Refs& refs();
    const std::filesystem::path& root() const;
    const std::filesystem::path& minigitDir() const;
  };
}

// Core/Checkout.h
namespace minigit {
  class CheckoutError : public std::runtime_error { public: explicit CheckoutError(const std::string& msg); };
  namespace checkout {
    void restoreTreeToWorkingDir(ObjectStore& store, const std::string& treeId, const std::filesystem::path& root);
    bool hasUncommittedChanges(Repository& repo);
    // Removes working-dir files tracked at HEAD but absent from targetCommitId,
    // restores targetCommitId's tree, and rewrites the index — without touching
    // HEAD/refs. Exposed (not just used internally) because Merge (Task 15)
    // reuses it for fast-forwards.
    void syncWorkingDirToCommit(Repository& repo, const std::string& targetCommitId);
    void checkoutBranch(Repository& repo, const std::string& branchName, bool force = false);
    void checkoutCommit(Repository& repo, const std::string& commitId, bool force = false);
  }
}

// Core/StatusEngine.h
namespace minigit {
  enum class FileChangeType { Added, Modified, Deleted };
  struct StatusResult {
    std::vector<std::pair<std::string, FileChangeType>> staged;
    std::vector<std::pair<std::string, FileChangeType>> unstaged;
    std::vector<std::string> untracked;
  };
  StatusResult computeStatus(Repository& repo);
}

// Core/DiffEngine.h
namespace minigit {
  enum class DiffOp { Equal, Insert, Delete };
  struct DiffLine { DiffOp op; std::string text; };
  struct DiffResult { bool binary; std::vector<DiffLine> lines; };
  DiffResult diffText(const std::string& oldContent, const std::string& newContent);
}

// Core/Merge.h
namespace minigit {
  enum class MergeOutcome { UpToDate, FastForward, Success, Conflicts };
  struct MergeResult { MergeOutcome outcome; std::vector<std::string> conflictedPaths; };
  std::optional<std::string> findMergeBase(Repository& repo, const std::string& commitA, const std::string& commitB);
  MergeResult mergeBranch(Repository& repo, const std::string& branchName);
}
```

---

### Task 0: Project scaffolding (CMake + doctest)

**Files:**
- Create: `CMakeLists.txt`
- Create: `.gitignore`
- Create: `tests/test_main.cpp`

**Interfaces:**
- Consumes: nothing (first task).
- Produces: `minigit_core` (empty static lib target, ready for sources), `minigit_tests` (executable, links doctest + `minigit_core`), both buildable via `cmake --build build`.

- [ ] **Step 1: Write `.gitignore`**

```
build/
*.o
*.obj
.DS_Store
```

- [ ] **Step 2: Write the top-level `CMakeLists.txt`**

```cmake
cmake_minimum_required(VERSION 3.20)
project(MiniGit CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ZLIB REQUIRED)

include(FetchContent)
FetchContent_Declare(
  doctest
  GIT_REPOSITORY https://github.com/doctest/doctest.git
  GIT_TAG v2.4.11
)
FetchContent_MakeAvailable(doctest)

file(GLOB CORE_SOURCES CONFIGURE_DEPENDS
  ${CMAKE_SOURCE_DIR}/Utils/*.cpp
  ${CMAKE_SOURCE_DIR}/Core/*.cpp
)

add_library(minigit_core STATIC ${CORE_SOURCES})
target_include_directories(minigit_core PUBLIC ${CMAKE_SOURCE_DIR})
target_link_libraries(minigit_core PUBLIC ZLIB::ZLIB)

file(GLOB TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.cpp)
add_executable(minigit_tests ${TEST_SOURCES})
target_link_libraries(minigit_tests PRIVATE minigit_core doctest::doctest)

enable_testing()
add_test(NAME minigit_tests COMMAND minigit_tests)

add_executable(minigit App/cli_main.cpp)
target_link_libraries(minigit PRIVATE minigit_core)

find_package(Qt6 QUIET COMPONENTS Widgets)
if(Qt6_FOUND)
  set(CMAKE_AUTOMOC ON)
  file(GLOB UI_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/App/ui/*.cpp)
  add_executable(minigit_desktop ${UI_SOURCES})
  target_link_libraries(minigit_desktop PRIVATE minigit_core Qt6::Widgets)
else()
  message(WARNING "Qt6 not found - minigit_desktop target skipped")
endif()
```

- [ ] **Step 3: Write `tests/test_main.cpp`** (doctest needs exactly one file that defines the main function)

```cpp
#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include <doctest/doctest.h>
```

- [ ] **Step 4: Create placeholder dirs so the globs don't break on an empty tree**

Run:
```bash
mkdir -p Utils Core App/ui
printf '// SHA1 module goes here (Task 1)\n' > Utils/.gitkeep_reason 2>/dev/null || true
```
(Remove the `.gitkeep_reason` file again once Task 1 adds real sources — it only exists so `App/cli_main.cpp` below has something to link against during this step.)

- [ ] **Step 5: Write a minimal `App/cli_main.cpp` stub so the `minigit` target links**

```cpp
#include <cstdio>
int main(int argc, char** argv) {
    std::printf("minigit: no command given\n");
    return argc > 1 ? 0 : 1;
}
```

- [ ] **Step 6: Configure and build**

Run: `cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug && cmake --build build`
Expected: configure succeeds, `minigit_core` (empty), `minigit_tests` (0 tests), and `minigit` build successfully. Qt6 warning is fine at this stage.

- [ ] **Step 7: Run the (empty) test suite**

Run: `./build/minigit_tests`
Expected: `[doctest] test cases: 0 | 0 passed | 0 failed`

- [ ] **Step 8: Commit**

```bash
git add CMakeLists.txt .gitignore tests/test_main.cpp App/cli_main.cpp
git commit -m "Add CMake scaffolding with doctest and Qt6 detection"
```

---

### Task 1: SHA-1 (`Utils/SHA1`)

**Files:**
- Create: `Utils/SHA1.h`
- Create: `Utils/SHA1.cpp`
- Test: `tests/test_sha1.cpp`

**Interfaces:**
- Consumes: nothing.
- Produces: `minigit::sha1_hex(const std::string&) -> std::string` (40 lowercase hex chars), used by `ObjectStore` (Task 4) to derive object IDs.

- [ ] **Step 1: Write the failing test**

```cpp
// tests/test_sha1.cpp
#include <doctest/doctest.h>
#include "Utils/SHA1.h"

TEST_CASE("sha1_hex of empty string matches known vector") {
    CHECK(minigit::sha1_hex("") == "da39a3ee5e6b4b0d3255bfef95601890afd80709");
}

TEST_CASE("sha1_hex of 'abc' matches known vector") {
    CHECK(minigit::sha1_hex("abc") == "a9993e364706816aba3e25717850c26c9cd0d89d");
}

TEST_CASE("sha1_hex of a 64-byte-boundary-crossing string matches known vector") {
    std::string input(56, 'a');
    CHECK(minigit::sha1_hex(input) == "c2db330f6083854c99d4b5bfb6e8f29f201be699");
}
```

- [ ] **Step 2: Write `Utils/SHA1.h`**

```cpp
#pragma once
#include <string>

namespace minigit {
std::string sha1_hex(const std::string& data);
}
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build build && ./build/minigit_tests`
Expected: FAIL to link/compile — `sha1_hex` has no definition.

- [ ] **Step 4: Implement `Utils/SHA1.cpp`** (standard RFC 3174 SHA-1)

```cpp
#include "Utils/SHA1.h"
#include <array>
#include <cstdint>
#include <cstring>
#include <sstream>
#include <iomanip>

namespace minigit {
namespace {

uint32_t leftRotate(uint32_t value, int bits) {
    return (value << bits) | (value >> (32 - bits));
}

} // namespace

std::string sha1_hex(const std::string& data) {
    uint32_t h0 = 0x67452301, h1 = 0xEFCDAB89, h2 = 0x98BADCFE,
             h3 = 0x10325476, h4 = 0xC3D2E1F0;

    std::string message = data;
    uint64_t originalBitLen = static_cast<uint64_t>(message.size()) * 8;

    message.push_back(static_cast<char>(0x80));
    while (message.size() % 64 != 56) {
        message.push_back(static_cast<char>(0x00));
    }
    for (int i = 7; i >= 0; --i) {
        message.push_back(static_cast<char>((originalBitLen >> (i * 8)) & 0xFF));
    }

    for (size_t chunkStart = 0; chunkStart < message.size(); chunkStart += 64) {
        std::array<uint32_t, 80> w{};
        for (int i = 0; i < 16; ++i) {
            const unsigned char* p =
                reinterpret_cast<const unsigned char*>(message.data() + chunkStart + i * 4);
            w[i] = (static_cast<uint32_t>(p[0]) << 24) |
                   (static_cast<uint32_t>(p[1]) << 16) |
                   (static_cast<uint32_t>(p[2]) << 8) |
                   static_cast<uint32_t>(p[3]);
        }
        for (int i = 16; i < 80; ++i) {
            w[i] = leftRotate(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        }

        uint32_t a = h0, b = h1, c = h2, d = h3, e = h4;

        for (int i = 0; i < 80; ++i) {
            uint32_t f, k;
            if (i < 20) {
                f = (b & c) | ((~b) & d);
                k = 0x5A827999;
            } else if (i < 40) {
                f = b ^ c ^ d;
                k = 0x6ED9EBA1;
            } else if (i < 60) {
                f = (b & c) | (b & d) | (c & d);
                k = 0x8F1BBCDC;
            } else {
                f = b ^ c ^ d;
                k = 0xCA62C1D6;
            }
            uint32_t temp = leftRotate(a, 5) + f + e + k + w[i];
            e = d;
            d = c;
            c = leftRotate(b, 30);
            b = a;
            a = temp;
        }

        h0 += a; h1 += b; h2 += c; h3 += d; h4 += e;
    }

    std::ostringstream out;
    out << std::hex << std::setfill('0');
    for (uint32_t h : {h0, h1, h2, h3, h4}) {
        out << std::setw(8) << h;
    }
    return out.str();
}

} // namespace minigit
```

- [ ] **Step 5: Run test to verify it passes**

Run: `cmake --build build && ./build/minigit_tests`
Expected: `3 test cases, 3 passed`.

- [ ] **Step 6: Commit**

```bash
git add Utils/SHA1.h Utils/SHA1.cpp tests/test_sha1.cpp
git commit -m "Implement SHA-1 from scratch (Utils/SHA1)"
```

---

### Task 2: zlib wrapper (`Utils/Compression`)

**Files:**
- Create: `Utils/Compression.h`
- Create: `Utils/Compression.cpp`
- Test: `tests/test_compression.cpp`

**Interfaces:**
- Consumes: system zlib (`ZLIB::ZLIB` already linked into `minigit_core` in Task 0).
- Produces: `minigit::zlib_compress`, `minigit::zlib_decompress`, used by `ObjectStore` (Task 4).

- [ ] **Step 1: Write the failing test**

```cpp
// tests/test_compression.cpp
#include <doctest/doctest.h>
#include "Utils/Compression.h"

TEST_CASE("compress then decompress round-trips arbitrary text") {
    std::string original = "blob 11\0hello world";
    std::string compressed = minigit::zlib_compress(original);
    CHECK(compressed != original);
    std::string restored = minigit::zlib_decompress(compressed, original.size());
    CHECK(restored == original);
}

TEST_CASE("compress then decompress round-trips empty string") {
    std::string compressed = minigit::zlib_compress("");
    std::string restored = minigit::zlib_decompress(compressed, 0);
    CHECK(restored.empty());
}
```

- [ ] **Step 2: Write `Utils/Compression.h`**

```cpp
#pragma once
#include <string>

namespace minigit {
std::string zlib_compress(const std::string& data);
std::string zlib_decompress(const std::string& data, size_t expectedSize);
}
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build build && ./build/minigit_tests`
Expected: link failure — `zlib_compress`/`zlib_decompress` undefined.

- [ ] **Step 4: Implement `Utils/Compression.cpp`**

```cpp
#include "Utils/Compression.h"
#include <zlib.h>
#include <stdexcept>
#include <vector>

namespace minigit {

std::string zlib_compress(const std::string& data) {
    uLongf boundLen = compressBound(static_cast<uLong>(data.size()));
    std::vector<Bytef> buffer(boundLen);
    uLongf actualLen = boundLen;
    int result = compress2(buffer.data(), &actualLen,
                            reinterpret_cast<const Bytef*>(data.data()),
                            static_cast<uLong>(data.size()),
                            Z_BEST_COMPRESSION);
    if (result != Z_OK) {
        throw std::runtime_error("zlib_compress failed with code " + std::to_string(result));
    }
    return std::string(reinterpret_cast<char*>(buffer.data()), actualLen);
}

std::string zlib_decompress(const std::string& data, size_t expectedSize) {
    if (expectedSize == 0) {
        return std::string();
    }
    std::vector<Bytef> buffer(expectedSize);
    uLongf actualLen = static_cast<uLongf>(expectedSize);
    int result = uncompress(buffer.data(), &actualLen,
                             reinterpret_cast<const Bytef*>(data.data()),
                             static_cast<uLong>(data.size()));
    if (result != Z_OK) {
        throw std::runtime_error("zlib_decompress failed with code " + std::to_string(result));
    }
    return std::string(reinterpret_cast<char*>(buffer.data()), actualLen);
}

} // namespace minigit
```

- [ ] **Step 5: Run test to verify it passes**

Run: `cmake --build build && ./build/minigit_tests`
Expected: 2 new test cases pass (5 total).

- [ ] **Step 6: Commit**

```bash
git add Utils/Compression.h Utils/Compression.cpp tests/test_compression.cpp
git commit -m "Add zlib compression wrapper (Utils/Compression)"
```

---

### Task 3: File utilities (`Utils/FileUtils`)

**Files:**
- Create: `Utils/FileUtils.h`
- Create: `Utils/FileUtils.cpp`
- Test: `tests/test_fileutils.cpp`

**Interfaces:**
- Consumes: `std::filesystem` only.
- Produces: `minigit::fileutils::{readFile, writeFile, ensureDir, listFilesRecursive}`, used by `ObjectStore`, `Blob`, `Checkout`, `StatusEngine`, `IgnoreMatcher`.

- [ ] **Step 1: Write the failing test**

```cpp
// tests/test_fileutils.cpp
#include <doctest/doctest.h>
#include "Utils/FileUtils.h"
#include <filesystem>

TEST_CASE("writeFile then readFile round-trips content, creating parent dirs") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_fileutils";
    std::filesystem::remove_all(dir);
    auto file = dir / "nested" / "a.txt";

    minigit::fileutils::writeFile(file, "hello");
    CHECK(minigit::fileutils::readFile(file) == "hello");

    std::filesystem::remove_all(dir);
}

TEST_CASE("listFilesRecursive finds nested files, sorted, relative paths") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_listfiles";
    std::filesystem::remove_all(dir);
    minigit::fileutils::writeFile(dir / "b.txt", "b");
    minigit::fileutils::writeFile(dir / "sub" / "a.txt", "a");

    auto files = minigit::fileutils::listFilesRecursive(dir);
    std::vector<std::string> rel;
    for (auto& p : files) rel.push_back(p.string());
    std::sort(rel.begin(), rel.end());

    REQUIRE(rel.size() == 2);
    CHECK(rel[0] == "b.txt");
    CHECK(rel[1] == std::string("sub") + "/" + "a.txt");

    std::filesystem::remove_all(dir);
}
```

- [ ] **Step 2: Write `Utils/FileUtils.h`**

```cpp
#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace minigit::fileutils {
std::string readFile(const std::filesystem::path& path);
void writeFile(const std::filesystem::path& path, const std::string& content);
void ensureDir(const std::filesystem::path& path);
std::vector<std::filesystem::path> listFilesRecursive(const std::filesystem::path& root);
}
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build build && ./build/minigit_tests`
Expected: link failure — the four functions are undefined.

- [ ] **Step 4: Implement `Utils/FileUtils.cpp`**

```cpp
#include "Utils/FileUtils.h"
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <algorithm>

namespace minigit::fileutils {

std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("readFile: cannot open " + path.string());
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

void ensureDir(const std::filesystem::path& path) {
    std::filesystem::create_directories(path);
}

void writeFile(const std::filesystem::path& path, const std::string& content) {
    if (path.has_parent_path()) {
        ensureDir(path.parent_path());
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) {
        throw std::runtime_error("writeFile: cannot open " + path.string());
    }
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
}

std::vector<std::filesystem::path> listFilesRecursive(const std::filesystem::path& root) {
    std::vector<std::filesystem::path> result;
    if (!std::filesystem::exists(root)) {
        return result;
    }
    for (auto it = std::filesystem::recursive_directory_iterator(root);
         it != std::filesystem::recursive_directory_iterator(); ++it) {
        if (it->is_regular_file()) {
            result.push_back(std::filesystem::relative(it->path(), root));
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

} // namespace minigit::fileutils
```

- [ ] **Step 5: Run test to verify it passes**

Run: `cmake --build build && ./build/minigit_tests`
Expected: 2 new test cases pass (7 total).

- [ ] **Step 6: Commit**

```bash
git add Utils/FileUtils.h Utils/FileUtils.cpp tests/test_fileutils.cpp
git commit -m "Add filesystem helpers (Utils/FileUtils)"
```

---

### Task 4: Object store (`Core/ObjectStore`)

**Files:**
- Create: `Core/ObjectStore.h`
- Create: `Core/ObjectStore.cpp`
- Test: `tests/test_objectstore.cpp`

**Interfaces:**
- Consumes: `minigit::sha1_hex` (Task 1), `minigit::zlib_compress`/`zlib_decompress` (Task 2), `minigit::fileutils::{writeFile, readFile, ensureDir}` (Task 3).
- Produces: `minigit::ObjectType`, `minigit::RawObject`, `minigit::ObjectStore{writeObject, readObject, exists}`, used by `Blob`/`Tree`/`Commit` (Tasks 5-7) and `Repository` (Task 10).

- [ ] **Step 1: Write the failing test**

```cpp
// tests/test_objectstore.cpp
#include <doctest/doctest.h>
#include "Core/ObjectStore.h"
#include <filesystem>

TEST_CASE("writeObject then readObject round-trips a blob payload") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_objectstore";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    std::string id = store.writeObject(minigit::ObjectType::Blob, "hello world");
    CHECK(id.size() == 40);
    CHECK(store.exists(id));

    auto obj = store.readObject(id);
    CHECK(obj.type == minigit::ObjectType::Blob);
    CHECK(obj.payload == "hello world");

    std::filesystem::remove_all(dir);
}

TEST_CASE("identical content produces the same object id (deduplication)") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_objectstore_dedupe";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    std::string id1 = store.writeObject(minigit::ObjectType::Blob, "same content");
    std::string id2 = store.writeObject(minigit::ObjectType::Blob, "same content");
    CHECK(id1 == id2);

    std::filesystem::remove_all(dir);
}

TEST_CASE("exists returns false for an unknown id") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_objectstore_missing";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);
    CHECK_FALSE(store.exists(std::string(40, '0')));
    std::filesystem::remove_all(dir);
}
```

- [ ] **Step 2: Write `Core/ObjectStore.h`**

```cpp
#pragma once
#include <string>
#include <filesystem>

namespace minigit {

enum class ObjectType { Blob, Tree, Commit };

std::string objectTypeName(ObjectType type);
ObjectType parseObjectType(const std::string& name);

struct RawObject {
    ObjectType type;
    std::string payload;
};

class ObjectStore {
public:
    explicit ObjectStore(std::filesystem::path minigitDir);

    std::string writeObject(ObjectType type, const std::string& payload);
    RawObject readObject(const std::string& id) const;
    bool exists(const std::string& id) const;

private:
    std::filesystem::path objectsDir_;
    std::filesystem::path pathForId(const std::string& id) const;
};

} // namespace minigit
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build build && ./build/minigit_tests`
Expected: compile/link failure — `ObjectStore` has no implementation yet.

- [ ] **Step 4: Implement `Core/ObjectStore.cpp`**

```cpp
#include "Core/ObjectStore.h"
#include "Utils/SHA1.h"
#include "Utils/Compression.h"
#include "Utils/FileUtils.h"
#include <stdexcept>

namespace minigit {

std::string objectTypeName(ObjectType type) {
    switch (type) {
        case ObjectType::Blob: return "blob";
        case ObjectType::Tree: return "tree";
        case ObjectType::Commit: return "commit";
    }
    throw std::runtime_error("objectTypeName: unknown type");
}

ObjectType parseObjectType(const std::string& name) {
    if (name == "blob") return ObjectType::Blob;
    if (name == "tree") return ObjectType::Tree;
    if (name == "commit") return ObjectType::Commit;
    throw std::runtime_error("parseObjectType: unknown type '" + name + "'");
}

ObjectStore::ObjectStore(std::filesystem::path minigitDir)
    : objectsDir_(std::move(minigitDir) / "objects") {
    fileutils::ensureDir(objectsDir_);
}

std::filesystem::path ObjectStore::pathForId(const std::string& id) const {
    return objectsDir_ / id.substr(0, 2) / id.substr(2);
}

std::string ObjectStore::writeObject(ObjectType type, const std::string& payload) {
    std::string header = objectTypeName(type) + " " + std::to_string(payload.size());
    std::string envelope = header + '\0' + payload;
    std::string id = sha1_hex(envelope);

    auto path = pathForId(id);
    if (!std::filesystem::exists(path)) {
        std::string compressed = zlib_compress(envelope);
        fileutils::writeFile(path, compressed);
    }
    return id;
}

RawObject ObjectStore::readObject(const std::string& id) const {
    auto path = pathForId(id);
    std::string compressed = fileutils::readFile(path);

    // Decompress in growing steps since we don't store the envelope size
    // separately; start from a reasonable guess and grow until it fits.
    size_t guess = compressed.size() * 4 + 64;
    for (int attempt = 0; attempt < 20; ++attempt) {
        try {
            std::string envelope = zlib_decompress(compressed, guess);
            size_t nul = envelope.find('\0');
            if (nul == std::string::npos) {
                throw std::runtime_error("readObject: corrupt envelope for " + id);
            }
            std::string header = envelope.substr(0, nul);
            size_t space = header.find(' ');
            std::string typeName = header.substr(0, space);
            size_t declaredSize = std::stoul(header.substr(space + 1));
            std::string payload = envelope.substr(nul + 1, declaredSize);
            return RawObject{parseObjectType(typeName), payload};
        } catch (const std::runtime_error&) {
            guess *= 2;
        }
    }
    throw std::runtime_error("readObject: failed to decompress object " + id);
}

bool ObjectStore::exists(const std::string& id) const {
    return std::filesystem::exists(pathForId(id));
}

} // namespace minigit
```

- [ ] **Step 5: Run test to verify it passes**

Run: `cmake --build build && ./build/minigit_tests`
Expected: 3 new test cases pass (10 total).

- [ ] **Step 6: Commit**

```bash
git add Core/ObjectStore.h Core/ObjectStore.cpp tests/test_objectstore.cpp
git commit -m "Add content-addressable ObjectStore"
```

---

### Task 5: Blob (`Core/Blob`)

**Files:**
- Create: `Core/Blob.h`
- Create: `Core/Blob.cpp`
- Test: `tests/test_blob.cpp`

**Interfaces:**
- Consumes: `minigit::ObjectStore::writeObject` (Task 4), `minigit::fileutils::readFile` (Task 3).
- Produces: `minigit::blob::createFromFile(ObjectStore&, path) -> std::string id`, used by `Repository::stageFile` (Task 10).

- [ ] **Step 1: Write the failing test**

```cpp
// tests/test_blob.cpp
#include <doctest/doctest.h>
#include "Core/Blob.h"
#include "Core/ObjectStore.h"
#include "Utils/FileUtils.h"
#include <filesystem>

TEST_CASE("createFromFile stores file bytes as a blob and returns its id") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_blob";
    std::filesystem::remove_all(dir);
    minigit::fileutils::writeFile(dir / "workdir" / "a.txt", "file contents");
    minigit::ObjectStore store(dir / ".minigit");

    std::string id = minigit::blob::createFromFile(store, dir / "workdir" / "a.txt");
    auto obj = store.readObject(id);

    CHECK(obj.type == minigit::ObjectType::Blob);
    CHECK(obj.payload == "file contents");

    std::filesystem::remove_all(dir);
}
```

- [ ] **Step 2: Write `Core/Blob.h`**

```cpp
#pragma once
#include "Core/ObjectStore.h"
#include <filesystem>
#include <string>

namespace minigit::blob {
std::string createFromFile(ObjectStore& store, const std::filesystem::path& filePath);
}
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build build && ./build/minigit_tests`
Expected: link failure — `createFromFile` undefined.

- [ ] **Step 4: Implement `Core/Blob.cpp`**

```cpp
#include "Core/Blob.h"
#include "Utils/FileUtils.h"

namespace minigit::blob {

std::string createFromFile(ObjectStore& store, const std::filesystem::path& filePath) {
    std::string content = fileutils::readFile(filePath);
    return store.writeObject(ObjectType::Blob, content);
}

} // namespace minigit::blob
```

- [ ] **Step 5: Run test to verify it passes**

Run: `cmake --build build && ./build/minigit_tests`
Expected: 1 new test case passes (11 total).

- [ ] **Step 6: Commit**

```bash
git add Core/Blob.h Core/Blob.cpp tests/test_blob.cpp
git commit -m "Add Blob object creation from working-directory files"
```

---

### Task 6: Tree (`Core/Tree`)

**Files:**
- Create: `Core/Tree.h`
- Create: `Core/Tree.cpp`
- Test: `tests/test_tree.cpp`

**Interfaces:**
- Consumes: `minigit::ObjectStore::writeObject` (Task 4).
- Produces: `minigit::TreeEntry`, `minigit::Tree::{build, parse}`, used by `Repository::buildTreeFromIndex` (Task 10) and `Checkout` (Task 12).

- [ ] **Step 1: Write the failing test**

```cpp
// tests/test_tree.cpp
#include <doctest/doctest.h>
#include "Core/Tree.h"
#include "Core/ObjectStore.h"
#include <filesystem>

TEST_CASE("Tree::build sorts entries by name and Tree::parse recovers them") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_tree";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    std::vector<minigit::TreeEntry> entries = {
        {"100644", "blob", std::string(40, 'b'), "readme.md"},
        {"040000", "tree", std::string(40, 't'), "src"},
        {"100644", "blob", std::string(40, 'a'), "main.cpp"},
    };

    std::string id = minigit::Tree::build(store, entries);
    auto obj = store.readObject(id);
    CHECK(obj.type == minigit::ObjectType::Tree);

    auto parsed = minigit::Tree::parse(obj.payload);
    REQUIRE(parsed.size() == 3);
    CHECK(parsed[0].name == "main.cpp");
    CHECK(parsed[1].name == "readme.md");
    CHECK(parsed[2].name == "src");
    CHECK(parsed[2].mode == "040000");
}

TEST_CASE("Tree::build is deterministic regardless of input order") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_tree_determinism";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    std::vector<minigit::TreeEntry> a = {
        {"100644", "blob", std::string(40, '1'), "z.txt"},
        {"100644", "blob", std::string(40, '2'), "a.txt"},
    };
    std::vector<minigit::TreeEntry> b = {
        {"100644", "blob", std::string(40, '2'), "a.txt"},
        {"100644", "blob", std::string(40, '1'), "z.txt"},
    };

    CHECK(minigit::Tree::build(store, a) == minigit::Tree::build(store, b));
}
```

- [ ] **Step 2: Write `Core/Tree.h`**

```cpp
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
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build build && ./build/minigit_tests`
Expected: link failure — `Tree::build`/`Tree::parse` undefined.

- [ ] **Step 4: Implement `Core/Tree.cpp`**

```cpp
#include "Core/Tree.h"
#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace minigit {

std::string Tree::build(ObjectStore& store, std::vector<TreeEntry> entries) {
    std::sort(entries.begin(), entries.end(),
              [](const TreeEntry& a, const TreeEntry& b) { return a.name < b.name; });

    std::ostringstream out;
    for (const auto& e : entries) {
        out << e.mode << ' ' << e.type << ' ' << e.sha << '\t' << e.name << '\n';
    }
    return store.writeObject(ObjectType::Tree, out.str());
}

std::vector<TreeEntry> Tree::parse(const std::string& payload) {
    std::vector<TreeEntry> entries;
    std::istringstream in(payload);
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        size_t sp1 = line.find(' ');
        size_t sp2 = line.find(' ', sp1 + 1);
        size_t tab = line.find('\t', sp2 + 1);
        if (sp1 == std::string::npos || sp2 == std::string::npos || tab == std::string::npos) {
            throw std::runtime_error("Tree::parse: malformed line '" + line + "'");
        }
        TreeEntry e;
        e.mode = line.substr(0, sp1);
        e.type = line.substr(sp1 + 1, sp2 - sp1 - 1);
        e.sha = line.substr(sp2 + 1, tab - sp2 - 1);
        e.name = line.substr(tab + 1);
        entries.push_back(std::move(e));
    }
    return entries;
}

} // namespace minigit
```

- [ ] **Step 5: Run test to verify it passes**

Run: `cmake --build build && ./build/minigit_tests`
Expected: 2 new test cases pass (13 total).

- [ ] **Step 6: Commit**

```bash
git add Core/Tree.h Core/Tree.cpp tests/test_tree.cpp
git commit -m "Add Tree object build/parse with deterministic sorted encoding"
```

---

### Task 7: Commit (`Core/Commit`)

**Files:**
- Create: `Core/Commit.h`
- Create: `Core/Commit.cpp`
- Test: `tests/test_commit.cpp`

**Interfaces:**
- Consumes: `minigit::ObjectStore::writeObject` (Task 4).
- Produces: `minigit::CommitData`, `minigit::Commit::{serialize, parse, create}`, used by `Repository::commit`/`log` (Task 10) and `Merge` (Task 15).

- [ ] **Step 1: Write the failing test**

```cpp
// tests/test_commit.cpp
#include <doctest/doctest.h>
#include "Core/Commit.h"
#include "Core/ObjectStore.h"
#include <filesystem>

TEST_CASE("Commit::serialize then Commit::parse round-trips a root commit") {
    minigit::CommitData data;
    data.tree = std::string(40, 'a');
    data.parents = {};
    data.authorName = "Deepak";
    data.authorEmail = "deepak@example.com";
    data.timestamp = 1720000000;
    data.message = "Initial commit";

    std::string payload = minigit::Commit::serialize(data);
    minigit::CommitData parsed = minigit::Commit::parse(payload);

    CHECK(parsed.tree == data.tree);
    CHECK(parsed.parents.empty());
    CHECK(parsed.authorName == data.authorName);
    CHECK(parsed.authorEmail == data.authorEmail);
    CHECK(parsed.timestamp == data.timestamp);
    CHECK(parsed.message == data.message);
}

TEST_CASE("Commit::parse recovers two parents for a merge commit") {
    minigit::CommitData data;
    data.tree = std::string(40, 'b');
    data.parents = {std::string(40, '1'), std::string(40, '2')};
    data.authorName = "Deepak";
    data.authorEmail = "deepak@example.com";
    data.timestamp = 1720000001;
    data.message = "Merge branch 'feature'";

    auto parsed = minigit::Commit::parse(minigit::Commit::serialize(data));
    REQUIRE(parsed.parents.size() == 2);
    CHECK(parsed.parents[0] == std::string(40, '1'));
    CHECK(parsed.parents[1] == std::string(40, '2'));
}

TEST_CASE("Commit::create stores the commit and returns a readable id") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_commit_create";
    std::filesystem::remove_all(dir);
    minigit::ObjectStore store(dir);

    minigit::CommitData data;
    data.tree = std::string(40, 'c');
    data.authorName = "Deepak";
    data.authorEmail = "deepak@example.com";
    data.timestamp = 1720000002;
    data.message = "Added login page";

    std::string id = minigit::Commit::create(store, data);
    auto obj = store.readObject(id);
    CHECK(obj.type == minigit::ObjectType::Commit);

    std::filesystem::remove_all(dir);
}
```

- [ ] **Step 2: Write `Core/Commit.h`**

```cpp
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
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build build && ./build/minigit_tests`
Expected: link failure — `Commit::serialize`/`parse`/`create` undefined.

- [ ] **Step 4: Implement `Core/Commit.cpp`**

```cpp
#include "Core/Commit.h"
#include <sstream>
#include <stdexcept>

namespace minigit {

std::string Commit::serialize(const CommitData& data) {
    std::ostringstream out;
    out << "tree " << data.tree << '\n';
    for (const auto& p : data.parents) {
        out << "parent " << p << '\n';
    }
    out << "author " << data.authorName << ' ' << data.authorEmail << ' '
        << data.timestamp << '\n';
    out << "message\n\n" << data.message;
    return out.str();
}

CommitData Commit::parse(const std::string& payload) {
    CommitData data;
    std::istringstream in(payload);
    std::string line;

    if (!std::getline(in, line) || line.rfind("tree ", 0) != 0) {
        throw std::runtime_error("Commit::parse: missing tree line");
    }
    data.tree = line.substr(5);

    std::streampos posBeforeLine = in.tellg();
    while (std::getline(in, line)) {
        if (line.rfind("parent ", 0) == 0) {
            data.parents.push_back(line.substr(7));
            posBeforeLine = in.tellg();
            continue;
        }
        break;
    }

    if (line.rfind("author ", 0) != 0) {
        throw std::runtime_error("Commit::parse: missing author line");
    }
    std::string rest = line.substr(7);
    size_t lastSpace = rest.find_last_of(' ');
    size_t secondLastSpace = rest.find_last_of(' ', lastSpace - 1);
    data.authorName = rest.substr(0, secondLastSpace);
    data.authorEmail = rest.substr(secondLastSpace + 1, lastSpace - secondLastSpace - 1);
    data.timestamp = std::stoll(rest.substr(lastSpace + 1));

    std::getline(in, line); // "message" marker
    std::getline(in, line); // blank line
    std::ostringstream messageBody;
    bool first = true;
    while (std::getline(in, line)) {
        if (!first) messageBody << '\n';
        messageBody << line;
        first = false;
    }
    data.message = messageBody.str();

    (void)posBeforeLine;
    return data;
}

std::string Commit::create(ObjectStore& store, const CommitData& data) {
    return store.writeObject(ObjectType::Commit, serialize(data));
}

} // namespace minigit
```

- [ ] **Step 5: Run test to verify it passes**

Run: `cmake --build build && ./build/minigit_tests`
Expected: 3 new test cases pass (16 total).

- [ ] **Step 6: Commit**

```bash
git add Core/Commit.h Core/Commit.cpp tests/test_commit.cpp
git commit -m "Add Commit object serialize/parse/create"
```

---

### Task 8: Index / staging area (`Core/Index`)

**Files:**
- Create: `Core/Index.h`
- Create: `Core/Index.cpp`
- Test: `tests/test_index.cpp`

**Interfaces:**
- Consumes: `minigit::fileutils::{readFile, writeFile}` (Task 3).
- Produces: `minigit::IndexEntry`, `minigit::Index::{load, save, addEntry, removeEntry, clear, entries}`, used by `Repository` (Task 10), `StatusEngine` (Task 13), `Merge` (Task 15).

- [ ] **Step 1: Write the failing test**

```cpp
// tests/test_index.cpp
#include <doctest/doctest.h>
#include "Core/Index.h"
#include <filesystem>

TEST_CASE("addEntry, save, and a fresh load round-trip entries sorted by path") {
    auto path = std::filesystem::temp_directory_path() / "minigit_test_index" / "index";
    std::filesystem::remove_all(path.parent_path());

    minigit::Index index(path);
    index.addEntry({"100644", std::string(40, 'b'), 11, 1720000000, "z.txt"});
    index.addEntry({"100644", std::string(40, 'a'), 5, 1720000001, "a.txt"});
    index.save();

    minigit::Index reloaded(path);
    reloaded.load();
    const auto& entries = reloaded.entries();

    REQUIRE(entries.size() == 2);
    CHECK(entries.at("a.txt").sha == std::string(40, 'a'));
    CHECK(entries.at("z.txt").size == 11);

    std::filesystem::remove_all(path.parent_path());
}

TEST_CASE("removeEntry drops a path and clear empties the index") {
    auto path = std::filesystem::temp_directory_path() / "minigit_test_index_remove" / "index";
    std::filesystem::remove_all(path.parent_path());

    minigit::Index index(path);
    index.addEntry({"100644", std::string(40, 'a'), 1, 1, "a.txt"});
    index.addEntry({"100644", std::string(40, 'b'), 1, 1, "b.txt"});
    index.removeEntry("a.txt");
    CHECK(index.entries().size() == 1);
    CHECK(index.entries().count("b.txt") == 1);

    index.clear();
    CHECK(index.entries().empty());

    std::filesystem::remove_all(path.parent_path());
}

TEST_CASE("load on a nonexistent index file yields an empty index, not an error") {
    auto path = std::filesystem::temp_directory_path() / "minigit_test_index_missing" / "index";
    std::filesystem::remove_all(path.parent_path());

    minigit::Index index(path);
    index.load();
    CHECK(index.entries().empty());
}
```

- [ ] **Step 2: Write `Core/Index.h`**

```cpp
#pragma once
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>

namespace minigit {

struct IndexEntry {
    std::string mode;
    std::string sha;
    uint64_t size;
    int64_t mtime;
    std::string path;
};

class Index {
public:
    explicit Index(std::filesystem::path indexPath);

    void load();
    void save() const;
    void addEntry(const IndexEntry& entry);
    void removeEntry(const std::string& path);
    void clear();
    const std::map<std::string, IndexEntry>& entries() const;

private:
    std::filesystem::path indexPath_;
    std::map<std::string, IndexEntry> entries_;
};

} // namespace minigit
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build build && ./build/minigit_tests`
Expected: link failure — `Index` methods undefined.

- [ ] **Step 4: Implement `Core/Index.cpp`**

```cpp
#include "Core/Index.h"
#include "Utils/FileUtils.h"
#include <sstream>

namespace minigit {

Index::Index(std::filesystem::path indexPath) : indexPath_(std::move(indexPath)) {}

void Index::load() {
    entries_.clear();
    if (!std::filesystem::exists(indexPath_)) {
        return;
    }
    std::istringstream in(fileutils::readFile(indexPath_));
    std::string line;
    while (std::getline(in, line)) {
        if (line.empty()) continue;
        std::istringstream ls(line);
        IndexEntry e;
        ls >> e.mode >> e.sha >> e.size >> e.mtime;
        ls.get(); // skip the single space before the path
        std::getline(ls, e.path);
        entries_[e.path] = e;
    }
}

void Index::save() const {
    std::ostringstream out;
    for (const auto& [path, e] : entries_) {
        out << e.mode << ' ' << e.sha << ' ' << e.size << ' ' << e.mtime << ' ' << e.path << '\n';
    }
    fileutils::writeFile(indexPath_, out.str());
}

void Index::addEntry(const IndexEntry& entry) {
    entries_[entry.path] = entry;
}

void Index::removeEntry(const std::string& path) {
    entries_.erase(path);
}

void Index::clear() {
    entries_.clear();
}

const std::map<std::string, IndexEntry>& Index::entries() const {
    return entries_;
}

} // namespace minigit
```

- [ ] **Step 5: Run test to verify it passes**

Run: `cmake --build build && ./build/minigit_tests`
Expected: 3 new test cases pass (19 total).

- [ ] **Step 6: Commit**

```bash
git add Core/Index.h Core/Index.cpp tests/test_index.cpp
git commit -m "Add plain-text staging Index"
```

---

### Task 9: Refs / branches / HEAD (`Core/Refs`)

**Files:**
- Create: `Core/Refs.h`
- Create: `Core/Refs.cpp`
- Test: `tests/test_refs.cpp`

**Interfaces:**
- Consumes: `minigit::fileutils::{readFile, writeFile, ensureDir}` (Task 3).
- Produces: `minigit::Refs::{resolveBranch, updateBranch, listBranches, createBranch, deleteBranch, getHead, setHeadToBranch, setHeadDetached}`, `Refs::Head`, used by `Repository` (Task 10), `Checkout` (Task 12), `Merge` (Task 15).

- [ ] **Step 1: Write the failing test**

```cpp
// tests/test_refs.cpp
#include <doctest/doctest.h>
#include "Core/Refs.h"
#include <filesystem>

TEST_CASE("createBranch then resolveBranch returns the commit sha") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_refs";
    std::filesystem::remove_all(dir);
    minigit::Refs refs(dir);

    refs.createBranch("main", std::string(40, 'a'));
    auto resolved = refs.resolveBranch("main");
    REQUIRE(resolved.has_value());
    CHECK(*resolved == std::string(40, 'a'));

    std::filesystem::remove_all(dir);
}

TEST_CASE("resolveBranch on an unknown branch returns nullopt") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_refs_unknown";
    std::filesystem::remove_all(dir);
    minigit::Refs refs(dir);
    CHECK_FALSE(refs.resolveBranch("nope").has_value());
    std::filesystem::remove_all(dir);
}

TEST_CASE("updateBranch moves an existing branch pointer, listBranches sees it, deleteBranch removes it") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_refs_update";
    std::filesystem::remove_all(dir);
    minigit::Refs refs(dir);

    refs.createBranch("main", std::string(40, 'a'));
    refs.updateBranch("main", std::string(40, 'b'));
    CHECK(*refs.resolveBranch("main") == std::string(40, 'b'));

    refs.createBranch("feature", std::string(40, 'c'));
    auto branches = refs.listBranches();
    CHECK(branches.size() == 2);

    refs.deleteBranch("feature");
    CHECK(refs.listBranches().size() == 1);

    std::filesystem::remove_all(dir);
}

TEST_CASE("HEAD defaults to attached-to-branch and can be moved or detached") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_refs_head";
    std::filesystem::remove_all(dir);
    minigit::Refs refs(dir);

    refs.setHeadToBranch("main");
    auto head = refs.getHead();
    CHECK_FALSE(head.detached);
    CHECK(head.value == "main");

    refs.setHeadDetached(std::string(40, 'd'));
    head = refs.getHead();
    CHECK(head.detached);
    CHECK(head.value == std::string(40, 'd'));

    std::filesystem::remove_all(dir);
}
```

- [ ] **Step 2: Write `Core/Refs.h`**

```cpp
#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace minigit {

class Refs {
public:
    explicit Refs(std::filesystem::path minigitDir);

    std::optional<std::string> resolveBranch(const std::string& name) const;
    void updateBranch(const std::string& name, const std::string& commitSha);
    std::vector<std::string> listBranches() const;
    void createBranch(const std::string& name, const std::string& startCommitSha);
    void deleteBranch(const std::string& name);

    struct Head {
        bool detached;
        std::string value; // branch name if !detached, else a commit sha
    };
    Head getHead() const;
    void setHeadToBranch(const std::string& name);
    void setHeadDetached(const std::string& commitSha);

private:
    std::filesystem::path minigitDir_;
    std::filesystem::path headsDir_;
    std::filesystem::path headFile_;
};

} // namespace minigit
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build build && ./build/minigit_tests`
Expected: link failure — `Refs` methods undefined.

- [ ] **Step 4: Implement `Core/Refs.cpp`**

```cpp
#include "Core/Refs.h"
#include "Utils/FileUtils.h"
#include <algorithm>

namespace minigit {

namespace {
std::string trim(std::string s) {
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) {
        s.pop_back();
    }
    return s;
}
} // namespace

Refs::Refs(std::filesystem::path minigitDir)
    : minigitDir_(std::move(minigitDir)),
      headsDir_(minigitDir_ / "refs" / "heads"),
      headFile_(minigitDir_ / "HEAD") {
    fileutils::ensureDir(headsDir_);
}

std::optional<std::string> Refs::resolveBranch(const std::string& name) const {
    auto path = headsDir_ / name;
    if (!std::filesystem::exists(path)) {
        return std::nullopt;
    }
    return trim(fileutils::readFile(path));
}

void Refs::updateBranch(const std::string& name, const std::string& commitSha) {
    fileutils::writeFile(headsDir_ / name, commitSha + "\n");
}

std::vector<std::string> Refs::listBranches() const {
    std::vector<std::string> names;
    if (!std::filesystem::exists(headsDir_)) {
        return names;
    }
    for (const auto& entry : std::filesystem::directory_iterator(headsDir_)) {
        if (entry.is_regular_file()) {
            names.push_back(entry.path().filename().string());
        }
    }
    std::sort(names.begin(), names.end());
    return names;
}

void Refs::createBranch(const std::string& name, const std::string& startCommitSha) {
    updateBranch(name, startCommitSha);
}

void Refs::deleteBranch(const std::string& name) {
    std::filesystem::remove(headsDir_ / name);
}

Refs::Head Refs::getHead() const {
    if (!std::filesystem::exists(headFile_)) {
        return Head{false, "main"};
    }
    std::string content = trim(fileutils::readFile(headFile_));
    const std::string prefix = "ref: refs/heads/";
    if (content.rfind(prefix, 0) == 0) {
        return Head{false, content.substr(prefix.size())};
    }
    return Head{true, content};
}

void Refs::setHeadToBranch(const std::string& name) {
    fileutils::writeFile(headFile_, "ref: refs/heads/" + name + "\n");
}

void Refs::setHeadDetached(const std::string& commitSha) {
    fileutils::writeFile(headFile_, commitSha + "\n");
}

} // namespace minigit
```

- [ ] **Step 5: Run test to verify it passes**

Run: `cmake --build build && ./build/minigit_tests`
Expected: 4 new test cases pass (23 total).

- [ ] **Step 6: Commit**

```bash
git add Core/Refs.h Core/Refs.cpp tests/test_refs.cpp
git commit -m "Add branch refs and HEAD management"
```

---

### Task 10: Repository façade (`Core/Repository`)

**Files:**
- Create: `Core/Repository.h`
- Create: `Core/Repository.cpp`
- Test: `tests/test_repository.cpp`

**Interfaces:**
- Consumes: `ObjectStore` (Task 4), `blob::createFromFile` (Task 5), `Tree` (Task 6), `Commit`/`CommitData` (Task 7), `Index`/`IndexEntry` (Task 8), `Refs` (Task 9), `fileutils::{ensureDir, writeFile, listFilesRecursive}` (Task 3).
- Produces: `minigit::CommitInfo`, `minigit::Repository::{init, open, stageFile, unstageFile, buildTreeFromIndex, commit, log, currentCommitId, objectStore, index, refs, root, minigitDir}`, used by `Checkout` (12), `StatusEngine` (13), `Merge` (15), CLI (16), GUI (18+).

- [ ] **Step 1: Write the failing test**

```cpp
// tests/test_repository.cpp
#include <doctest/doctest.h>
#include "Core/Repository.h"
#include "Utils/FileUtils.h"
#include <filesystem>

TEST_CASE("init creates .minigit layout with main branch and HEAD pointing at it") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_repo_init";
    std::filesystem::remove_all(dir);

    auto repo = minigit::Repository::init(dir);
    CHECK(std::filesystem::exists(dir / ".minigit" / "objects"));
    CHECK(std::filesystem::exists(dir / ".minigit" / "HEAD"));
    auto head = repo.refs().getHead();
    CHECK_FALSE(head.detached);
    CHECK(head.value == "main");
    CHECK_FALSE(repo.currentCommitId().has_value());

    std::filesystem::remove_all(dir);
}

TEST_CASE("stageFile + commit builds a tree, creates a commit, and moves the branch") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_repo_commit";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "main.cpp", "int main() {}");
    minigit::fileutils::writeFile(dir / "src" / "util.cpp", "void util() {}");

    repo.stageFile("main.cpp");
    repo.stageFile("src/util.cpp");
    std::string commitId = repo.commit("Initial commit", "Deepak", "deepak@example.com");

    CHECK(commitId.size() == 40);
    CHECK(repo.currentCommitId().value() == commitId);

    auto log = repo.log();
    REQUIRE(log.size() == 1);
    CHECK(log[0].message == "Initial commit");
    CHECK(log[0].parents.empty());

    std::filesystem::remove_all(dir);
}

TEST_CASE("a second commit has the first as its parent and log returns newest first") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_repo_log";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "a.txt", "1");
    repo.stageFile("a.txt");
    std::string first = repo.commit("first", "Deepak", "d@example.com");

    minigit::fileutils::writeFile(dir / "a.txt", "2");
    repo.stageFile("a.txt");
    std::string second = repo.commit("second", "Deepak", "d@example.com");

    auto log = repo.log();
    REQUIRE(log.size() == 2);
    CHECK(log[0].id == second);
    CHECK(log[0].parents == std::vector<std::string>{first});
    CHECK(log[1].id == first);

    std::filesystem::remove_all(dir);
}

TEST_CASE("open reattaches to an existing repository created by init") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_repo_open";
    std::filesystem::remove_all(dir);
    { auto repo = minigit::Repository::init(dir); }

    auto repo = minigit::Repository::open(dir);
    CHECK(repo.root() == std::filesystem::canonical(dir));

    std::filesystem::remove_all(dir);
}
```

- [ ] **Step 2: Write `Core/Repository.h`**

```cpp
#pragma once
#include "Core/ObjectStore.h"
#include "Core/Index.h"
#include "Core/Refs.h"
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace minigit {

struct CommitInfo {
    std::string id;
    std::string message;
    std::string authorName;
    std::string authorEmail;
    long long timestamp;
    std::vector<std::string> parents;
};

class Repository {
public:
    static Repository init(const std::filesystem::path& projectRoot);
    static Repository open(const std::filesystem::path& projectRoot);

    void stageFile(const std::string& relPath);
    void unstageFile(const std::string& relPath);
    std::string buildTreeFromIndex();
    std::string commit(const std::string& message, const std::string& authorName,
                        const std::string& authorEmail);
    std::vector<CommitInfo> log() const;
    std::optional<std::string> currentCommitId() const;

    ObjectStore& objectStore();
    Index& index();
    Refs& refs();
    const std::filesystem::path& root() const;
    const std::filesystem::path& minigitDir() const;

private:
    Repository(std::filesystem::path root, std::filesystem::path minigitDir);

    std::filesystem::path root_;
    std::filesystem::path minigitDir_;
    ObjectStore store_;
    Index index_;
    Refs refs_;
};

} // namespace minigit
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build build && ./build/minigit_tests`
Expected: link failure — `Repository` methods undefined.

- [ ] **Step 4: Implement `Core/Repository.cpp`**

```cpp
#include "Core/Repository.h"
#include "Core/Blob.h"
#include "Core/Tree.h"
#include "Core/Commit.h"
#include "Utils/FileUtils.h"
#include <algorithm>
#include <ctime>
#include <map>
#include <stdexcept>

namespace minigit {

namespace {

// Recursively groups a flat map of "a/b/c.txt" -> blob-sha into a tree of
// trees, writing one Tree object per directory level (including the root).
std::string buildTreeForPrefix(ObjectStore& store,
                                const std::map<std::string, IndexEntry>& entries,
                                const std::string& prefix) {
    std::map<std::string, TreeEntry> childBlobs;   // direct file children
    std::map<std::string, std::map<std::string, IndexEntry>> childDirs; // subdir -> its entries

    for (const auto& [path, entry] : entries) {
        if (prefix.empty() ? false : path.rfind(prefix, 0) != 0) continue;
        std::string rel = prefix.empty() ? path : path.substr(prefix.size());
        size_t slash = rel.find('/');
        if (slash == std::string::npos) {
            childBlobs[rel] = TreeEntry{entry.mode, "blob", entry.sha, rel};
        } else {
            std::string dirName = rel.substr(0, slash);
            childDirs[dirName][path] = entry;
        }
    }

    std::vector<TreeEntry> treeEntries;
    for (auto& [name, e] : childBlobs) {
        treeEntries.push_back(e);
    }
    for (auto& [dirName, subEntries] : childDirs) {
        std::string subPrefix = prefix + dirName + "/";
        std::string subTreeId = buildTreeForPrefix(store, subEntries, subPrefix);
        treeEntries.push_back(TreeEntry{"040000", "tree", subTreeId, dirName});
    }

    return Tree::build(store, treeEntries);
}

} // namespace

Repository::Repository(std::filesystem::path root, std::filesystem::path minigitDir)
    : root_(std::move(root)),
      minigitDir_(minigitDir),
      store_(minigitDir),
      index_(minigitDir / "index"),
      refs_(minigitDir) {
    index_.load();
}

Repository Repository::init(const std::filesystem::path& projectRoot) {
    fileutils::ensureDir(projectRoot);
    auto root = std::filesystem::canonical(projectRoot);
    auto minigitDir = root / ".minigit";
    fileutils::ensureDir(minigitDir / "objects");
    fileutils::ensureDir(minigitDir / "refs" / "heads");
    fileutils::writeFile(minigitDir / "HEAD", "ref: refs/heads/main\n");
    fileutils::writeFile(minigitDir / "config",
                          "user.name=\nuser.email=\ncore.defaultBranch=main\n");
    return Repository(root, minigitDir);
}

Repository Repository::open(const std::filesystem::path& projectRoot) {
    auto root = std::filesystem::canonical(projectRoot);
    auto minigitDir = root / ".minigit";
    if (!std::filesystem::exists(minigitDir)) {
        throw std::runtime_error("Repository::open: no .minigit directory at " + root.string());
    }
    return Repository(root, minigitDir);
}

void Repository::stageFile(const std::string& relPath) {
    auto fullPath = root_ / relPath;
    std::string id = blob::createFromFile(store_, fullPath);
    auto size = std::filesystem::file_size(fullPath);
    auto mtime = std::filesystem::last_write_time(fullPath).time_since_epoch().count();
    index_.addEntry(IndexEntry{"100644", id, static_cast<uint64_t>(size),
                                static_cast<int64_t>(mtime), relPath});
    index_.save();
}

void Repository::unstageFile(const std::string& relPath) {
    index_.removeEntry(relPath);
    index_.save();
}

std::string Repository::buildTreeFromIndex() {
    return buildTreeForPrefix(store_, index_.entries(), "");
}

std::string Repository::commit(const std::string& message, const std::string& authorName,
                                const std::string& authorEmail) {
    std::string treeId = buildTreeFromIndex();

    CommitData data;
    data.tree = treeId;
    if (auto parent = currentCommitId()) {
        data.parents.push_back(*parent);
    }
    data.authorName = authorName;
    data.authorEmail = authorEmail;
    data.timestamp = static_cast<long long>(std::time(nullptr));
    data.message = message;

    std::string commitId = Commit::create(store_, data);

    auto head = refs_.getHead();
    if (head.detached) {
        refs_.setHeadDetached(commitId);
    } else {
        refs_.updateBranch(head.value, commitId);
    }
    return commitId;
}

std::optional<std::string> Repository::currentCommitId() const {
    auto head = refs_.getHead();
    if (head.detached) {
        return head.value;
    }
    return refs_.resolveBranch(head.value);
}

std::vector<CommitInfo> Repository::log() const {
    std::vector<CommitInfo> result;
    auto current = currentCommitId();
    while (current) {
        auto obj = store_.readObject(*current);
        CommitData data = Commit::parse(obj.payload);
        result.push_back(CommitInfo{*current, data.message, data.authorName,
                                     data.authorEmail, data.timestamp, data.parents});
        if (data.parents.empty()) break;
        current = data.parents[0]; // follow first parent only
    }
    return result;
}

ObjectStore& Repository::objectStore() { return store_; }
Index& Repository::index() { return index_; }
Refs& Repository::refs() { return refs_; }
const std::filesystem::path& Repository::root() const { return root_; }
const std::filesystem::path& Repository::minigitDir() const { return minigitDir_; }

} // namespace minigit
```

- [ ] **Step 5: Run test to verify it passes**

Run: `cmake --build build && ./build/minigit_tests`
Expected: 4 new test cases pass (27 total).

- [ ] **Step 6: Commit**

```bash
git add Core/Repository.h Core/Repository.cpp tests/test_repository.cpp
git commit -m "Add Repository facade: init/open, staging, commit, log"
```

---

### Task 11: Ignore matcher (`Utils/IgnoreMatcher`)

**Files:**
- Create: `Utils/IgnoreMatcher.h`
- Create: `Utils/IgnoreMatcher.cpp`
- Test: `tests/test_ignorematcher.cpp`

**Interfaces:**
- Consumes: `minigit::fileutils::readFile` (Task 3).
- Produces: `minigit::IgnoreMatcher::{loadFromFile, isIgnored}`, used by `StatusEngine` (Task 12).

- [ ] **Step 1: Write the failing test**

```cpp
// tests/test_ignorematcher.cpp
#include <doctest/doctest.h>
#include "Utils/IgnoreMatcher.h"
#include "Utils/FileUtils.h"
#include <filesystem>

TEST_CASE("wildcard pattern without a slash matches basenames at any depth") {
    auto path = std::filesystem::temp_directory_path() / "minigit_test_ignore1" / ".minigitignore";
    std::filesystem::remove_all(path.parent_path());
    minigit::fileutils::writeFile(path, "*.obj\n# a comment\n\n");

    auto matcher = minigit::IgnoreMatcher::loadFromFile(path);
    CHECK(matcher.isIgnored("foo.obj"));
    CHECK(matcher.isIgnored("src/nested/foo.obj"));
    CHECK_FALSE(matcher.isIgnored("readme.md"));

    std::filesystem::remove_all(path.parent_path());
}

TEST_CASE("trailing-slash directory pattern ignores the directory and everything under it") {
    auto path = std::filesystem::temp_directory_path() / "minigit_test_ignore2" / ".minigitignore";
    std::filesystem::remove_all(path.parent_path());
    minigit::fileutils::writeFile(path, "build/\n");

    auto matcher = minigit::IgnoreMatcher::loadFromFile(path);
    CHECK(matcher.isIgnored("build/output.bin"));
    CHECK(matcher.isIgnored("nested/build/x.txt"));
    CHECK_FALSE(matcher.isIgnored("buildscript.sh"));

    std::filesystem::remove_all(path.parent_path());
}

TEST_CASE("loadFromFile on a missing .minigitignore ignores nothing") {
    auto path = std::filesystem::temp_directory_path() / "minigit_test_ignore_missing" / ".minigitignore";
    std::filesystem::remove_all(path.parent_path());

    auto matcher = minigit::IgnoreMatcher::loadFromFile(path);
    CHECK_FALSE(matcher.isIgnored("anything.txt"));
}
```

- [ ] **Step 2: Write `Utils/IgnoreMatcher.h`**

```cpp
#pragma once
#include <filesystem>
#include <string>
#include <vector>

namespace minigit {

class IgnoreMatcher {
public:
    static IgnoreMatcher loadFromFile(const std::filesystem::path& ignoreFilePath);
    bool isIgnored(const std::string& relPath) const;

private:
    std::vector<std::string> patterns_;
};

} // namespace minigit
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build build && ./build/minigit_tests`
Expected: link failure — `IgnoreMatcher` methods undefined.

- [ ] **Step 4: Implement `Utils/IgnoreMatcher.cpp`**

```cpp
#include "Utils/IgnoreMatcher.h"
#include "Utils/FileUtils.h"
#include <sstream>

namespace minigit {

namespace {

bool globMatch(const std::string& pattern, const std::string& text,
               size_t pi = 0, size_t ti = 0) {
    if (pi == pattern.size()) return ti == text.size();
    char pc = pattern[pi];
    if (pc == '*') {
        for (size_t k = ti; k <= text.size(); ++k) {
            if (globMatch(pattern, text, pi + 1, k)) return true;
        }
        return false;
    }
    if (ti == text.size()) return false;
    if (pc == '?' || pc == text[ti]) {
        return globMatch(pattern, text, pi + 1, ti + 1);
    }
    return false;
}

std::string basename(const std::string& path) {
    size_t slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

bool hasPathSegment(const std::string& path, const std::string& segment) {
    std::istringstream in(path);
    std::string part;
    while (std::getline(in, part, '/')) {
        if (part == segment) return true;
    }
    return false;
}

} // namespace

IgnoreMatcher IgnoreMatcher::loadFromFile(const std::filesystem::path& ignoreFilePath) {
    IgnoreMatcher matcher;
    if (!std::filesystem::exists(ignoreFilePath)) {
        return matcher;
    }
    std::istringstream in(fileutils::readFile(ignoreFilePath));
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        matcher.patterns_.push_back(line);
    }
    return matcher;
}

bool IgnoreMatcher::isIgnored(const std::string& relPath) const {
    for (const auto& rawPattern : patterns_) {
        bool dirOnly = !rawPattern.empty() && rawPattern.back() == '/';
        std::string pattern = dirOnly ? rawPattern.substr(0, rawPattern.size() - 1) : rawPattern;
        bool anchored = pattern.find('/') != std::string::npos;

        if (dirOnly) {
            if (anchored) {
                if (relPath == pattern || relPath.rfind(pattern + "/", 0) == 0) return true;
            } else if (hasPathSegment(relPath, pattern)) {
                return true;
            }
            continue;
        }

        if (anchored) {
            if (globMatch(pattern, relPath)) return true;
        } else if (globMatch(pattern, basename(relPath))) {
            return true;
        }
    }
    return false;
}

} // namespace minigit
```

- [ ] **Step 5: Run test to verify it passes**

Run: `cmake --build build && ./build/minigit_tests`
Expected: 3 new test cases pass (30 total).

- [ ] **Step 6: Commit**

```bash
git add Utils/IgnoreMatcher.h Utils/IgnoreMatcher.cpp tests/test_ignorematcher.cpp
git commit -m "Add .minigitignore glob matcher"
```

---

### Task 12: Status engine (`Core/StatusEngine`, extends `Core/Tree`)

**Files:**
- Modify: `Core/Tree.h`, `Core/Tree.cpp` (add `Tree::flatten`)
- Create: `Core/StatusEngine.h`
- Create: `Core/StatusEngine.cpp`
- Test: `tests/test_status.cpp`

**Interfaces:**
- Consumes: `Repository` (Task 10), `Tree::parse` (Task 6, extended here with `Tree::flatten`), `Commit::parse` (Task 7), `IgnoreMatcher` (Task 11), `fileutils::listFilesRecursive` (Task 3), `sha1_hex` (Task 1).
- Produces: `Tree::flatten(ObjectStore&, treeId) -> std::map<std::string,std::string>` (path -> blob sha, files only), `minigit::FileChangeType`, `minigit::StatusResult`, `minigit::computeStatus(Repository&)`, used by `Checkout` (Task 13), `Merge` (Task 15), CLI (16), GUI Changes panel (Task 18).

- [ ] **Step 1: Write the failing test**

```cpp
// tests/test_status.cpp
#include <doctest/doctest.h>
#include "Core/StatusEngine.h"
#include "Core/Repository.h"
#include "Utils/FileUtils.h"
#include <filesystem>

TEST_CASE("a freshly staged, uncommitted file shows up as staged Added") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_status_added";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "a.txt", "hello");
    repo.stageFile("a.txt");

    auto status = minigit::computeStatus(repo);
    REQUIRE(status.staged.size() == 1);
    CHECK(status.staged[0].first == "a.txt");
    CHECK(status.staged[0].second == minigit::FileChangeType::Added);
    CHECK(status.untracked.empty());

    std::filesystem::remove_all(dir);
}

TEST_CASE("editing a committed file after staging it shows unstaged Modified") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_status_modified";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "a.txt", "v1");
    repo.stageFile("a.txt");
    repo.commit("initial", "D", "d@example.com");

    minigit::fileutils::writeFile(dir / "a.txt", "v2");
    auto status = minigit::computeStatus(repo);

    CHECK(status.staged.empty());
    REQUIRE(status.unstaged.size() == 1);
    CHECK(status.unstaged[0].first == "a.txt");
    CHECK(status.unstaged[0].second == minigit::FileChangeType::Modified);

    std::filesystem::remove_all(dir);
}

TEST_CASE("an untracked file not matching .minigitignore is reported, an ignored one is not") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_status_untracked";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / ".minigitignore", "*.log\n");
    minigit::fileutils::writeFile(dir / "notes.txt", "hi");
    minigit::fileutils::writeFile(dir / "debug.log", "noise");

    auto status = minigit::computeStatus(repo);
    CHECK(std::find(status.untracked.begin(), status.untracked.end(), "notes.txt") != status.untracked.end());
    CHECK(std::find(status.untracked.begin(), status.untracked.end(), "debug.log") == status.untracked.end());

    std::filesystem::remove_all(dir);
}
```

- [ ] **Step 2a: Extend `Core/Tree.h`** — add one declaration to the existing `Tree` class

```cpp
    static std::map<std::string, std::string> flatten(ObjectStore& store, const std::string& treeId);
```

(Add `#include <map>` to `Core/Tree.h`'s includes alongside the existing `<string>`/`<vector>`.)

- [ ] **Step 2b: Write `Core/StatusEngine.h`**

```cpp
#pragma once
#include "Core/Repository.h"
#include <string>
#include <utility>
#include <vector>

namespace minigit {

enum class FileChangeType { Added, Modified, Deleted };

struct StatusResult {
    std::vector<std::pair<std::string, FileChangeType>> staged;
    std::vector<std::pair<std::string, FileChangeType>> unstaged;
    std::vector<std::string> untracked;
};

StatusResult computeStatus(Repository& repo);

} // namespace minigit
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build build && ./build/minigit_tests`
Expected: link failure — `Tree::flatten` and `computeStatus` undefined.

- [ ] **Step 4a: Implement `Tree::flatten` in `Core/Tree.cpp`** (append to the file)

```cpp
std::map<std::string, std::string> Tree::flatten(ObjectStore& store, const std::string& treeId) {
    std::map<std::string, std::string> result;
    auto obj = store.readObject(treeId);
    for (const auto& entry : Tree::parse(obj.payload)) {
        if (entry.type == "blob") {
            result[entry.name] = entry.sha;
        } else {
            auto sub = flatten(store, entry.sha);
            for (auto& [subPath, sha] : sub) {
                result[entry.name + "/" + subPath] = sha;
            }
        }
    }
    return result;
}
```

- [ ] **Step 4b: Implement `Core/StatusEngine.cpp`**

```cpp
#include "Core/StatusEngine.h"
#include "Core/Tree.h"
#include "Core/Commit.h"
#include "Utils/FileUtils.h"
#include "Utils/IgnoreMatcher.h"
#include "Utils/SHA1.h"
#include <algorithm>
#include <set>

namespace minigit {

namespace {

std::string hashWorkingFileAsBlob(const std::filesystem::path& path) {
    std::string content = fileutils::readFile(path);
    std::string header = "blob " + std::to_string(content.size());
    return sha1_hex(header + '\0' + content);
}

std::map<std::string, std::string> headTreeBlobs(Repository& repo) {
    auto commitId = repo.currentCommitId();
    if (!commitId) return {};
    auto obj = repo.objectStore().readObject(*commitId);
    CommitData data = Commit::parse(obj.payload);
    return Tree::flatten(repo.objectStore(), data.tree);
}

} // namespace

StatusResult computeStatus(Repository& repo) {
    StatusResult result;

    auto headBlobs = headTreeBlobs(repo);
    const auto& indexEntries = repo.index().entries();

    std::set<std::string> stagedPaths;
    for (const auto& [path, sha] : headBlobs) stagedPaths.insert(path);
    for (const auto& [path, entry] : indexEntries) stagedPaths.insert(path);

    for (const auto& path : stagedPaths) {
        bool inHead = headBlobs.count(path) != 0;
        bool inIndex = indexEntries.count(path) != 0;
        if (inIndex && !inHead) {
            result.staged.emplace_back(path, FileChangeType::Added);
        } else if (!inIndex && inHead) {
            result.staged.emplace_back(path, FileChangeType::Deleted);
        } else if (inIndex && inHead && indexEntries.at(path).sha != headBlobs.at(path)) {
            result.staged.emplace_back(path, FileChangeType::Modified);
        }
    }

    auto ignore = IgnoreMatcher::loadFromFile(repo.root() / ".minigitignore");
    auto workingFiles = fileutils::listFilesRecursive(repo.root());

    std::set<std::string> workingSet;
    for (const auto& relPath : workingFiles) {
        std::string rel = relPath.generic_string();
        if (rel.rfind(".minigit/", 0) == 0 || rel == ".minigit") continue;
        workingSet.insert(rel);
    }

    for (const auto& [path, entry] : indexEntries) {
        auto fullPath = repo.root() / path;
        if (!std::filesystem::exists(fullPath)) {
            result.unstaged.emplace_back(path, FileChangeType::Deleted);
        } else if (hashWorkingFileAsBlob(fullPath) != entry.sha) {
            result.unstaged.emplace_back(path, FileChangeType::Modified);
        }
    }

    for (const auto& path : workingSet) {
        if (path == ".minigitignore") continue;
        if (indexEntries.count(path) != 0) continue;
        if (ignore.isIgnored(path)) continue;
        result.untracked.push_back(path);
    }
    std::sort(result.untracked.begin(), result.untracked.end());

    return result;
}

} // namespace minigit
```

- [ ] **Step 5: Run test to verify it passes**

Run: `cmake --build build && ./build/minigit_tests`
Expected: 3 new test cases pass (33 total).

- [ ] **Step 6: Commit**

```bash
git add Core/Tree.h Core/Tree.cpp Core/StatusEngine.h Core/StatusEngine.cpp tests/test_status.cpp
git commit -m "Add StatusEngine (staged/unstaged/untracked) and Tree::flatten"
```

---

### Task 13: Checkout (`Core/Checkout`)

**Files:**
- Create: `Core/Checkout.h`
- Create: `Core/Checkout.cpp`
- Test: `tests/test_checkout.cpp`

**Interfaces:**
- Consumes: `Tree::{parse, flatten}` (Tasks 6/12), `computeStatus` (Task 12), `Repository`/`Refs` (Tasks 9/10), `fileutils::{writeFile, ensureDir}` (Task 3).
- Produces: `minigit::CheckoutError`, `minigit::checkout::{restoreTreeToWorkingDir, hasUncommittedChanges, checkoutBranch, checkoutCommit}`, used by CLI (16) and GUI branch switching (Task 21).

- [ ] **Step 1: Write the failing test**

```cpp
// tests/test_checkout.cpp
#include <doctest/doctest.h>
#include "Core/Checkout.h"
#include "Core/Repository.h"
#include "Utils/FileUtils.h"
#include <filesystem>

TEST_CASE("checkoutBranch restores files from that branch's last commit") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_checkout_branch";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "a.txt", "on main");
    repo.stageFile("a.txt");
    repo.commit("main commit", "D", "d@example.com");

    repo.refs().createBranch("feature", *repo.currentCommitId());
    repo.refs().setHeadToBranch("feature");
    minigit::fileutils::writeFile(dir / "a.txt", "on feature");
    repo.stageFile("a.txt");
    repo.commit("feature commit", "D", "d@example.com");

    minigit::checkout::checkoutBranch(repo, "main");
    CHECK(minigit::fileutils::readFile(dir / "a.txt") == "on main");
    CHECK(repo.refs().getHead().value == "main");

    std::filesystem::remove_all(dir);
}

TEST_CASE("checkoutBranch removes a file that does not exist on the target branch") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_checkout_remove";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "shared.txt", "shared");
    repo.stageFile("shared.txt");
    repo.commit("base", "D", "d@example.com");
    repo.refs().createBranch("feature", *repo.currentCommitId());

    minigit::fileutils::writeFile(dir / "only-on-main.txt", "main only");
    repo.stageFile("only-on-main.txt");
    repo.commit("main adds a file", "D", "d@example.com");

    minigit::checkout::checkoutBranch(repo, "feature");
    CHECK_FALSE(std::filesystem::exists(dir / "only-on-main.txt"));
    CHECK(std::filesystem::exists(dir / "shared.txt"));

    std::filesystem::remove_all(dir);
}

TEST_CASE("checkoutBranch refuses to run when there are uncommitted changes, unless forced") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_checkout_dirty";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "a.txt", "v1");
    repo.stageFile("a.txt");
    repo.commit("initial", "D", "d@example.com");
    repo.refs().createBranch("other", *repo.currentCommitId());

    minigit::fileutils::writeFile(dir / "a.txt", "dirty edit");
    CHECK_THROWS_AS(minigit::checkout::checkoutBranch(repo, "other"), minigit::CheckoutError);

    CHECK_NOTHROW(minigit::checkout::checkoutBranch(repo, "other", true));

    std::filesystem::remove_all(dir);
}

TEST_CASE("checkoutCommit detaches HEAD to a raw commit id") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_checkout_detached";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "a.txt", "v1");
    repo.stageFile("a.txt");
    std::string firstCommit = repo.commit("first", "D", "d@example.com");

    minigit::fileutils::writeFile(dir / "a.txt", "v2");
    repo.stageFile("a.txt");
    repo.commit("second", "D", "d@example.com");

    minigit::checkout::checkoutCommit(repo, firstCommit);
    CHECK(minigit::fileutils::readFile(dir / "a.txt") == "v1");
    CHECK(repo.refs().getHead().detached);
    CHECK(repo.refs().getHead().value == firstCommit);

    std::filesystem::remove_all(dir);
}
```

- [ ] **Step 2: Write `Core/Checkout.h`**

```cpp
#pragma once
#include "Core/Repository.h"
#include <filesystem>
#include <stdexcept>
#include <string>

namespace minigit {

class CheckoutError : public std::runtime_error {
public:
    explicit CheckoutError(const std::string& msg) : std::runtime_error(msg) {}
};

namespace checkout {

void restoreTreeToWorkingDir(ObjectStore& store, const std::string& treeId,
                              const std::filesystem::path& root);
bool hasUncommittedChanges(Repository& repo);
// Removes working-dir files tracked at the current HEAD but absent from
// targetCommitId's tree, restores targetCommitId's tree, and rewrites the
// index to match — without touching HEAD/refs. Exposed (not just used
// internally by checkoutBranch/checkoutCommit) because Merge (Task 15)
// reuses it for fast-forwards.
void syncWorkingDirToCommit(Repository& repo, const std::string& targetCommitId);
void checkoutBranch(Repository& repo, const std::string& branchName, bool force = false);
void checkoutCommit(Repository& repo, const std::string& commitId, bool force = false);

} // namespace checkout
} // namespace minigit
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build build && ./build/minigit_tests`
Expected: link failure — `checkout::*` functions undefined.

- [ ] **Step 4: Implement `Core/Checkout.cpp`**

```cpp
#include "Core/Checkout.h"
#include "Core/StatusEngine.h"
#include "Core/Tree.h"
#include "Core/Commit.h"
#include "Utils/FileUtils.h"
#include <map>

namespace minigit::checkout {

namespace {

std::map<std::string, std::string> treeBlobsForCommit(Repository& repo, const std::string& commitId) {
    auto obj = repo.objectStore().readObject(commitId);
    CommitData data = Commit::parse(obj.payload);
    return Tree::flatten(repo.objectStore(), data.tree);
}

} // namespace

void restoreTreeToWorkingDir(ObjectStore& store, const std::string& treeId,
                              const std::filesystem::path& root) {
    for (const auto& [relPath, sha] : Tree::flatten(store, treeId)) {
        auto obj = store.readObject(sha);
        fileutils::writeFile(root / relPath, obj.payload);
    }
}

bool hasUncommittedChanges(Repository& repo) {
    auto status = computeStatus(repo);
    return !status.staged.empty() || !status.unstaged.empty();
}

void syncWorkingDirToCommit(Repository& repo, const std::string& targetCommitId) {
    auto currentCommitId = repo.currentCommitId();
    std::map<std::string, std::string> currentBlobs =
        currentCommitId ? treeBlobsForCommit(repo, *currentCommitId)
                         : std::map<std::string, std::string>{};
    std::map<std::string, std::string> targetBlobs = treeBlobsForCommit(repo, targetCommitId);

    for (const auto& [path, sha] : currentBlobs) {
        if (targetBlobs.count(path) == 0) {
            std::filesystem::remove(repo.root() / path);
        }
    }
    restoreTreeToWorkingDir(repo.objectStore(),
                            Commit::parse(repo.objectStore().readObject(targetCommitId).payload).tree,
                            repo.root());

    repo.index().clear();
    for (const auto& [path, sha] : targetBlobs) {
        auto fullPath = repo.root() / path;
        auto size = std::filesystem::file_size(fullPath);
        auto mtime = std::filesystem::last_write_time(fullPath).time_since_epoch().count();
        repo.index().addEntry(IndexEntry{"100644", sha, static_cast<uint64_t>(size),
                                          static_cast<int64_t>(mtime), path});
    }
    repo.index().save();
}

void checkoutBranch(Repository& repo, const std::string& branchName, bool force) {
    if (!force && hasUncommittedChanges(repo)) {
        throw CheckoutError("checkoutBranch: uncommitted changes would be overwritten; use force");
    }
    auto targetCommit = repo.refs().resolveBranch(branchName);
    if (!targetCommit) {
        throw CheckoutError("checkoutBranch: unknown branch '" + branchName + "'");
    }
    syncWorkingDirToCommit(repo, *targetCommit);
    repo.refs().setHeadToBranch(branchName);
}

void checkoutCommit(Repository& repo, const std::string& commitId, bool force) {
    if (!force && hasUncommittedChanges(repo)) {
        throw CheckoutError("checkoutCommit: uncommitted changes would be overwritten; use force");
    }
    syncWorkingDirToCommit(repo, commitId);
    repo.refs().setHeadDetached(commitId);
}

} // namespace minigit::checkout
```

- [ ] **Step 5: Run test to verify it passes**

Run: `cmake --build build && ./build/minigit_tests`
Expected: 4 new test cases pass (37 total).

- [ ] **Step 6: Commit**

```bash
git add Core/Checkout.h Core/Checkout.cpp tests/test_checkout.cpp
git commit -m "Add Checkout: restore working dir, branch/commit checkout with safety check"
```

---

### Task 14: Diff engine (`Core/DiffEngine`)

**Files:**
- Create: `Core/DiffEngine.h`
- Create: `Core/DiffEngine.cpp`
- Test: `tests/test_diff.cpp`

**Interfaces:**
- Consumes: nothing beyond the standard library.
- Produces: `minigit::DiffOp`, `minigit::DiffLine`, `minigit::DiffResult`, `minigit::diffText(old, new) -> DiffResult`, used by CLI `diff` (Task 16) and the GUI diff viewer (Task 22).

- [ ] **Step 1: Write the failing test**

```cpp
// tests/test_diff.cpp
#include <doctest/doctest.h>
#include "Core/DiffEngine.h"

TEST_CASE("identical content produces only Equal lines") {
    auto result = minigit::diffText("a\nb\nc", "a\nb\nc");
    CHECK_FALSE(result.binary);
    for (auto& line : result.lines) {
        CHECK(line.op == minigit::DiffOp::Equal);
    }
    CHECK(result.lines.size() == 3);
}

TEST_CASE("a single changed line produces a Delete of the old line and an Insert of the new one") {
    auto result = minigit::diffText("a\nb\nc", "a\nX\nc");
    REQUIRE(result.lines.size() == 4);
    CHECK(result.lines[0].op == minigit::DiffOp::Equal);
    CHECK(result.lines[0].text == "a");
    CHECK(result.lines[1].op == minigit::DiffOp::Delete);
    CHECK(result.lines[1].text == "b");
    CHECK(result.lines[2].op == minigit::DiffOp::Insert);
    CHECK(result.lines[2].text == "X");
    CHECK(result.lines[3].op == minigit::DiffOp::Equal);
    CHECK(result.lines[3].text == "c");
}

TEST_CASE("content containing a NUL byte is reported as binary with no line diff") {
    std::string withNul = std::string("abc") + '\0' + "def";
    auto result = minigit::diffText(withNul, "abc");
    CHECK(result.binary);
    CHECK(result.lines.empty());
}

TEST_CASE("appending a line at the end shows as a trailing Insert") {
    auto result = minigit::diffText("a\nb", "a\nb\nc");
    REQUIRE(result.lines.size() == 3);
    CHECK(result.lines[2].op == minigit::DiffOp::Insert);
    CHECK(result.lines[2].text == "c");
}
```

- [ ] **Step 2: Write `Core/DiffEngine.h`**

```cpp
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
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build build && ./build/minigit_tests`
Expected: link failure — `diffText` undefined.

- [ ] **Step 4: Implement `Core/DiffEngine.cpp`** (shortest edit script via LCS dynamic programming — the same result a Myers diff produces, computed with a simpler O(N·M) table since files in this project are small)

```cpp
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
```

- [ ] **Step 5: Run test to verify it passes**

Run: `cmake --build build && ./build/minigit_tests`
Expected: 4 new test cases pass (41 total).

- [ ] **Step 6: Commit**

```bash
git add Core/DiffEngine.h Core/DiffEngine.cpp tests/test_diff.cpp
git commit -m "Add line-based diff engine (shortest edit script)"
```

---

### Task 15: Merge (`Core/Merge`, extends `Core/Repository`)

A non-fast-forward merge must not silently produce a single-parent commit —
the on-disk commit format (design spec section 2) has room for two parents
specifically for this case, and `Commit::parse` (Task 7) already round-trips
a two-parent commit. To actually produce one, this task adds a `MERGE_HEAD`
file (same mechanism real Git uses): `mergeBranch` records the other
branch's tip there whenever it does real content merging (`Success` or
`Conflicts`), and `Repository::commit` picks it up as a second parent the
next time the user commits, then deletes it.

**Files:**
- Create: `Core/Merge.h`
- Create: `Core/Merge.cpp`
- Modify: `Core/Repository.cpp` (consume `MERGE_HEAD` in `commit()`)
- Test: `tests/test_merge.cpp`

**Interfaces:**
- Consumes: `Repository`/`Refs`/`ObjectStore` (Tasks 9/10/4), `Commit::{parse, create}` (Task 7), `Tree::flatten` (Task 12), `checkout::syncWorkingDirToCommit` (Task 13), `fileutils::{readFile, writeFile}` (Task 3).
- Produces: `minigit::MergeOutcome`, `minigit::MergeResult`, `minigit::findMergeBase`, `minigit::mergeBranch` (writes `.minigit/MERGE_HEAD` on `Success`/`Conflicts`), and a modified `Repository::commit` that consumes it. Used by CLI `merge` (Task 16) and the GUI (Task 25 branch manager "Merge into current").

- [ ] **Step 1: Write the failing test**

```cpp
// tests/test_merge.cpp
#include <doctest/doctest.h>
#include "Core/Merge.h"
#include "Core/Repository.h"
#include "Core/Checkout.h"
#include "Utils/FileUtils.h"
#include <filesystem>

namespace {
minigit::Repository makeBaseRepo(const std::filesystem::path& dir) {
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);
    minigit::fileutils::writeFile(dir / "a.txt", "base");
    repo.stageFile("a.txt");
    repo.commit("base commit", "D", "d@example.com");
    return repo;
}
}

TEST_CASE("merging a branch with no new commits reports UpToDate") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_merge_uptodate";
    auto repo = makeBaseRepo(dir);
    repo.refs().createBranch("feature", *repo.currentCommitId());

    auto result = minigit::mergeBranch(repo, "feature");
    CHECK(result.outcome == minigit::MergeOutcome::UpToDate);

    std::filesystem::remove_all(dir);
}

TEST_CASE("merging a branch that is strictly ahead fast-forwards") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_merge_ff";
    auto repo = makeBaseRepo(dir);
    repo.refs().createBranch("feature", *repo.currentCommitId());
    repo.refs().setHeadToBranch("feature");

    minigit::fileutils::writeFile(dir / "a.txt", "feature edit");
    repo.stageFile("a.txt");
    std::string featureCommit = repo.commit("feature commit", "D", "d@example.com");

    repo.refs().setHeadToBranch("main");
    minigit::checkout::syncWorkingDirToCommit(repo, *repo.refs().resolveBranch("main"));

    auto result = minigit::mergeBranch(repo, "feature");
    CHECK(result.outcome == minigit::MergeOutcome::FastForward);
    CHECK(*repo.refs().resolveBranch("main") == featureCommit);
    CHECK(minigit::fileutils::readFile(dir / "a.txt") == "feature edit");

    std::filesystem::remove_all(dir);
}

TEST_CASE("merging two branches that changed different files succeeds without conflicts") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_merge_clean";
    auto repo = makeBaseRepo(dir);
    repo.refs().createBranch("feature", *repo.currentCommitId());

    minigit::fileutils::writeFile(dir / "main-only.txt", "from main");
    repo.stageFile("main-only.txt");
    repo.commit("main adds a file", "D", "d@example.com");

    repo.refs().setHeadToBranch("feature");
    minigit::checkout::syncWorkingDirToCommit(repo, *repo.refs().resolveBranch("feature"));
    minigit::fileutils::writeFile(dir / "feature-only.txt", "from feature");
    repo.stageFile("feature-only.txt");
    repo.commit("feature adds a file", "D", "d@example.com");

    repo.refs().setHeadToBranch("main");
    minigit::checkout::syncWorkingDirToCommit(repo, *repo.refs().resolveBranch("main"));

    auto result = minigit::mergeBranch(repo, "feature");
    CHECK(result.outcome == minigit::MergeOutcome::Success);
    CHECK(result.conflictedPaths.empty());
    CHECK(std::filesystem::exists(dir / "main-only.txt"));
    CHECK(std::filesystem::exists(dir / "feature-only.txt"));

    std::filesystem::remove_all(dir);
}

TEST_CASE("merging two branches that both changed the same file reports a conflict with markers") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_merge_conflict";
    auto repo = makeBaseRepo(dir);
    repo.refs().createBranch("feature", *repo.currentCommitId());

    minigit::fileutils::writeFile(dir / "a.txt", "main version");
    repo.stageFile("a.txt");
    repo.commit("main edits a.txt", "D", "d@example.com");

    repo.refs().setHeadToBranch("feature");
    minigit::checkout::syncWorkingDirToCommit(repo, *repo.refs().resolveBranch("feature"));
    minigit::fileutils::writeFile(dir / "a.txt", "feature version");
    repo.stageFile("a.txt");
    repo.commit("feature edits a.txt", "D", "d@example.com");

    repo.refs().setHeadToBranch("main");
    minigit::checkout::syncWorkingDirToCommit(repo, *repo.refs().resolveBranch("main"));

    auto result = minigit::mergeBranch(repo, "feature");
    CHECK(result.outcome == minigit::MergeOutcome::Conflicts);
    REQUIRE(result.conflictedPaths.size() == 1);
    CHECK(result.conflictedPaths[0] == "a.txt");

    std::string content = minigit::fileutils::readFile(dir / "a.txt");
    CHECK(content.find("<<<<<<<") != std::string::npos);
    CHECK(content.find("main version") != std::string::npos);
    CHECK(content.find("=======") != std::string::npos);
    CHECK(content.find("feature version") != std::string::npos);
    CHECK(content.find(">>>>>>>") != std::string::npos);

    std::filesystem::remove_all(dir);
}

TEST_CASE("committing after a non-fast-forward merge produces a two-parent commit") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_merge_commit_parents";
    auto repo = makeBaseRepo(dir);
    std::string baseCommit = *repo.currentCommitId();
    repo.refs().createBranch("feature", baseCommit);

    minigit::fileutils::writeFile(dir / "main-only.txt", "from main");
    repo.stageFile("main-only.txt");
    std::string mainCommit = repo.commit("main adds a file", "D", "d@example.com");

    repo.refs().setHeadToBranch("feature");
    minigit::checkout::syncWorkingDirToCommit(repo, baseCommit);
    minigit::fileutils::writeFile(dir / "feature-only.txt", "from feature");
    repo.stageFile("feature-only.txt");
    std::string featureCommit = repo.commit("feature adds a file", "D", "d@example.com");

    repo.refs().setHeadToBranch("main");
    minigit::checkout::syncWorkingDirToCommit(repo, mainCommit);

    auto result = minigit::mergeBranch(repo, "feature");
    REQUIRE(result.outcome == minigit::MergeOutcome::Success);
    CHECK(std::filesystem::exists(dir / ".minigit" / "MERGE_HEAD"));

    std::string mergeCommit = repo.commit("Merge branch 'feature'", "D", "d@example.com");
    auto log = repo.log();
    REQUIRE(log[0].id == mergeCommit);
    REQUIRE(log[0].parents.size() == 2);
    CHECK(log[0].parents[0] == mainCommit);
    CHECK(log[0].parents[1] == featureCommit);
    CHECK_FALSE(std::filesystem::exists(dir / ".minigit" / "MERGE_HEAD"));

    std::filesystem::remove_all(dir);
}
```

- [ ] **Step 2: Write `Core/Merge.h`**

```cpp
#pragma once
#include "Core/Repository.h"
#include <optional>
#include <string>
#include <vector>

namespace minigit {

enum class MergeOutcome { UpToDate, FastForward, Success, Conflicts };

struct MergeResult {
    MergeOutcome outcome;
    std::vector<std::string> conflictedPaths;
};

std::optional<std::string> findMergeBase(Repository& repo, const std::string& commitA,
                                          const std::string& commitB);
MergeResult mergeBranch(Repository& repo, const std::string& branchName);

} // namespace minigit
```

- [ ] **Step 3: Run test to verify it fails**

Run: `cmake --build build && ./build/minigit_tests`
Expected: link failure — `findMergeBase`/`mergeBranch` undefined.

- [ ] **Step 4: Implement `Core/Merge.cpp`**

```cpp
#include "Core/Merge.h"
#include "Core/Commit.h"
#include "Core/Tree.h"
#include "Core/Checkout.h"
#include "Utils/FileUtils.h"
#include <queue>
#include <set>
#include <stdexcept>

namespace minigit {

namespace {

std::set<std::string> collectAncestors(Repository& repo, const std::string& start) {
    std::set<std::string> visited;
    std::vector<std::string> stack{start};
    while (!stack.empty()) {
        std::string id = stack.back();
        stack.pop_back();
        if (visited.count(id)) continue;
        visited.insert(id);
        CommitData data = Commit::parse(repo.objectStore().readObject(id).payload);
        for (const auto& p : data.parents) stack.push_back(p);
    }
    return visited;
}

std::string treeIdForCommit(Repository& repo, const std::string& commitId) {
    return Commit::parse(repo.objectStore().readObject(commitId).payload).tree;
}

} // namespace

std::optional<std::string> findMergeBase(Repository& repo, const std::string& commitA,
                                          const std::string& commitB) {
    auto ancestorsOfA = collectAncestors(repo, commitA);

    std::set<std::string> visited;
    std::queue<std::string> queue;
    queue.push(commitB);
    while (!queue.empty()) {
        std::string id = queue.front();
        queue.pop();
        if (visited.count(id)) continue;
        visited.insert(id);
        if (ancestorsOfA.count(id)) return id;
        CommitData data = Commit::parse(repo.objectStore().readObject(id).payload);
        for (const auto& p : data.parents) queue.push(p);
    }
    return std::nullopt;
}

MergeResult mergeBranch(Repository& repo, const std::string& branchName) {
    auto currentOpt = repo.currentCommitId();
    auto otherOpt = repo.refs().resolveBranch(branchName);
    if (!otherOpt) {
        throw std::runtime_error("mergeBranch: unknown branch '" + branchName + "'");
    }
    std::string other = *otherOpt;

    if (!currentOpt) {
        checkout::syncWorkingDirToCommit(repo, other);
        auto head = repo.refs().getHead();
        if (!head.detached) repo.refs().updateBranch(head.value, other);
        return MergeResult{MergeOutcome::FastForward, {}};
    }
    std::string current = *currentOpt;

    if (current == other) {
        return MergeResult{MergeOutcome::UpToDate, {}};
    }

    auto baseOpt = findMergeBase(repo, current, other);
    if (!baseOpt) {
        throw std::runtime_error("mergeBranch: no common ancestor between current HEAD and '" +
                                  branchName + "'");
    }
    std::string base = *baseOpt;

    if (base == other) {
        return MergeResult{MergeOutcome::UpToDate, {}};
    }
    if (base == current) {
        checkout::syncWorkingDirToCommit(repo, other);
        auto head = repo.refs().getHead();
        if (!head.detached) repo.refs().updateBranch(head.value, other);
        return MergeResult{MergeOutcome::FastForward, {}};
    }

    auto baseBlobs = Tree::flatten(repo.objectStore(), treeIdForCommit(repo, base));
    auto oursBlobs = Tree::flatten(repo.objectStore(), treeIdForCommit(repo, current));
    auto theirsBlobs = Tree::flatten(repo.objectStore(), treeIdForCommit(repo, other));

    std::set<std::string> allPaths;
    for (auto& [p, s] : baseBlobs) allPaths.insert(p);
    for (auto& [p, s] : oursBlobs) allPaths.insert(p);
    for (auto& [p, s] : theirsBlobs) allPaths.insert(p);

    std::vector<std::string> conflicts;

    for (const auto& path : allPaths) {
        bool inBase = baseBlobs.count(path) != 0;
        bool inOurs = oursBlobs.count(path) != 0;
        bool inTheirs = theirsBlobs.count(path) != 0;

        std::string baseSha = inBase ? baseBlobs[path] : "";
        std::string oursSha = inOurs ? oursBlobs[path] : "";
        std::string theirsSha = inTheirs ? theirsBlobs[path] : "";

        if (oursSha == theirsSha) {
            continue; // identical on both sides (including both-deleted) - nothing to do
        }
        if (inBase && oursSha == baseSha) {
            // only theirs changed it (including deletion) - take theirs
            if (inTheirs) {
                auto obj = repo.objectStore().readObject(theirsSha);
                fileutils::writeFile(repo.root() / path, obj.payload);
                repo.stageFile(path);
            } else {
                std::filesystem::remove(repo.root() / path);
                repo.unstageFile(path);
            }
            continue;
        }
        if (inBase && theirsSha == baseSha) {
            continue; // only ours changed it (or both-side-consistent) - keep ours as-is
        }
        if (!inBase && !inOurs && inTheirs) {
            // added only on theirs
            auto obj = repo.objectStore().readObject(theirsSha);
            fileutils::writeFile(repo.root() / path, obj.payload);
            repo.stageFile(path);
            continue;
        }
        if (!inBase && inOurs && !inTheirs) {
            continue; // added only on ours - keep it
        }

        // Both sides changed this path differently (or both newly added it
        // with different content): conflict.
        std::string oursContent = inOurs ? fileutils::readFile(repo.root() / path) : "";
        std::string theirsContent = inTheirs ? repo.objectStore().readObject(theirsSha).payload : "";
        std::string merged = "<<<<<<< HEAD\n" + oursContent +
                              (oursContent.empty() || oursContent.back() == '\n' ? "" : "\n") +
                              "=======\n" + theirsContent +
                              (theirsContent.empty() || theirsContent.back() == '\n' ? "" : "\n") +
                              ">>>>>>> " + branchName + "\n";
        fileutils::writeFile(repo.root() / path, merged);
        conflicts.push_back(path);
    }

    // Both branches actually diverged and were merged (or need conflict
    // resolution) rather than fast-forwarding — record the other tip as a
    // pending second parent so the next commit becomes a real merge commit.
    fileutils::writeFile(repo.minigitDir() / "MERGE_HEAD", other + "\n");

    if (!conflicts.empty()) {
        return MergeResult{MergeOutcome::Conflicts, conflicts};
    }
    return MergeResult{MergeOutcome::Success, {}};
}

} // namespace minigit
```

- [ ] **Step 5: Modify `Core/Repository.cpp`** — make `commit()` consume a pending `MERGE_HEAD`

Replace the existing `Repository::commit` body:
```cpp
std::string Repository::commit(const std::string& message, const std::string& authorName,
                                const std::string& authorEmail) {
    std::string treeId = buildTreeFromIndex();

    CommitData data;
    data.tree = treeId;
    if (auto parent = currentCommitId()) {
        data.parents.push_back(*parent);
    }
    data.authorName = authorName;
    data.authorEmail = authorEmail;
    data.timestamp = static_cast<long long>(std::time(nullptr));
    data.message = message;

    std::string commitId = Commit::create(store_, data);

    auto head = refs_.getHead();
    if (head.detached) {
        refs_.setHeadDetached(commitId);
    } else {
        refs_.updateBranch(head.value, commitId);
    }
    return commitId;
}
```
with:
```cpp
std::string Repository::commit(const std::string& message, const std::string& authorName,
                                const std::string& authorEmail) {
    std::string treeId = buildTreeFromIndex();

    CommitData data;
    data.tree = treeId;
    if (auto parent = currentCommitId()) {
        data.parents.push_back(*parent);
    }

    auto mergeHeadPath = minigitDir_ / "MERGE_HEAD";
    if (std::filesystem::exists(mergeHeadPath)) {
        std::string mergeParent = fileutils::readFile(mergeHeadPath);
        while (!mergeParent.empty() && (mergeParent.back() == '\n' || mergeParent.back() == '\r')) {
            mergeParent.pop_back();
        }
        data.parents.push_back(mergeParent);
    }

    data.authorName = authorName;
    data.authorEmail = authorEmail;
    data.timestamp = static_cast<long long>(std::time(nullptr));
    data.message = message;

    std::string commitId = Commit::create(store_, data);

    auto head = refs_.getHead();
    if (head.detached) {
        refs_.setHeadDetached(commitId);
    } else {
        refs_.updateBranch(head.value, commitId);
    }

    std::filesystem::remove(mergeHeadPath); // no-op if a merge wasn't pending

    return commitId;
}
```

- [ ] **Step 6: Run test to verify it passes**

Run: `cmake --build build && ./build/minigit_tests`
Expected: 5 new test cases pass (46 total).

- [ ] **Step 7: Commit**

```bash
git add Core/Merge.h Core/Merge.cpp Core/Repository.cpp tests/test_merge.cpp
git commit -m "Add fast-forward and three-way merge; record MERGE_HEAD for real two-parent merge commits"
```

---

### Task 16: CLI (`App/cli_main.cpp`)

**Files:**
- Modify: `App/cli_main.cpp` (replace the Task 0 stub entirely)
- Test: manual (no doctest for the CLI; verified by running the built binary)

**Interfaces:**
- Consumes: `Repository`, `StatusEngine::computeStatus`, `checkout::{checkoutBranch, checkoutCommit}`, `DiffEngine::diffText`, `Merge::mergeBranch`, `fileutils::{readFile, writeFile, listFilesRecursive}`, `IgnoreMatcher`.
- Produces: the `minigit` executable with subcommands `init`, `add`, `commit`, `status`, `log`, `branch`, `checkout`, `diff`, `merge`.

- [ ] **Step 1: Replace `App/cli_main.cpp`**

```cpp
#include "Core/Repository.h"
#include "Core/StatusEngine.h"
#include "Core/Checkout.h"
#include "Core/DiffEngine.h"
#include "Core/Merge.h"
#include "Core/Commit.h"
#include "Utils/FileUtils.h"
#include "Utils/IgnoreMatcher.h"
#include <cstdio>
#include <filesystem>
#include <iostream>
#include <map>
#include <sstream>
#include <vector>

using namespace minigit;
namespace fs = std::filesystem;

namespace {

std::map<std::string, std::string> readConfig(const fs::path& root) {
    std::map<std::string, std::string> config;
    auto path = root / ".minigit" / "config";
    if (!fs::exists(path)) return config;
    std::istringstream in(fileutils::readFile(path));
    std::string line;
    while (std::getline(in, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        config[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return config;
}

char statusChar(FileChangeType type) {
    switch (type) {
        case FileChangeType::Added: return 'A';
        case FileChangeType::Modified: return 'M';
        case FileChangeType::Deleted: return 'D';
    }
    return '?';
}

void cmdInit(const std::vector<std::string>& args) {
    fs::path target = args.empty() ? fs::current_path() : fs::path(args[0]);
    Repository::init(target);
    std::cout << "Initialized empty Mini Git repository in " << (target / ".minigit").string() << "\n";
}

void cmdAdd(const std::vector<std::string>& args) {
    auto repo = Repository::open(fs::current_path());
    if (args.empty()) {
        std::cerr << "usage: minigit add <path...|.>\n";
        return;
    }
    if (args.size() == 1 && args[0] == ".") {
        auto ignore = IgnoreMatcher::loadFromFile(repo.root() / ".minigitignore");
        for (const auto& rel : fileutils::listFilesRecursive(repo.root())) {
            std::string relStr = rel.generic_string();
            if (relStr.rfind(".minigit/", 0) == 0 || relStr == ".minigitignore") continue;
            if (ignore.isIgnored(relStr)) continue;
            repo.stageFile(relStr);
        }
        return;
    }
    for (const auto& a : args) {
        repo.stageFile(a);
    }
}

void cmdCommit(const std::vector<std::string>& args) {
    std::string message;
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "-m" && i + 1 < args.size()) {
            message = args[i + 1];
        }
    }
    if (message.empty()) {
        std::cerr << "usage: minigit commit -m <message>\n";
        return;
    }
    auto repo = Repository::open(fs::current_path());
    auto config = readConfig(repo.root());
    std::string name = config.count("user.name") && !config["user.name"].empty()
                            ? config["user.name"] : "Unknown";
    std::string email = config.count("user.email") && !config["user.email"].empty()
                             ? config["user.email"] : "unknown@example.com";
    std::string id = repo.commit(message, name, email);
    std::cout << "Committed " << id << "\n";
}

void cmdStatus() {
    auto repo = Repository::open(fs::current_path());
    auto status = computeStatus(repo);

    std::cout << "Staged changes:\n";
    for (auto& [path, type] : status.staged) {
        std::cout << "  " << statusChar(type) << "  " << path << "\n";
    }
    std::cout << "Unstaged changes:\n";
    for (auto& [path, type] : status.unstaged) {
        std::cout << "  " << statusChar(type) << "  " << path << "\n";
    }
    std::cout << "Untracked files:\n";
    for (auto& path : status.untracked) {
        std::cout << "  ?  " << path << "\n";
    }
}

void cmdLog() {
    auto repo = Repository::open(fs::current_path());
    for (auto& commit : repo.log()) {
        std::cout << "commit " << commit.id << "\n";
        std::cout << "Author: " << commit.authorName << " <" << commit.authorEmail << ">\n";
        std::cout << "Date:   " << commit.timestamp << "\n\n";
        std::cout << "    " << commit.message << "\n\n";
    }
}

void cmdBranch(const std::vector<std::string>& args) {
    auto repo = Repository::open(fs::current_path());
    if (args.empty()) {
        auto head = repo.refs().getHead();
        for (auto& name : repo.refs().listBranches()) {
            std::cout << (!head.detached && head.value == name ? "* " : "  ") << name << "\n";
        }
        return;
    }
    if (args[0] == "create" && args.size() > 1) {
        auto current = repo.currentCommitId();
        repo.refs().createBranch(args[1], current ? *current : std::string(40, '0'));
    } else if (args[0] == "delete" && args.size() > 1) {
        repo.refs().deleteBranch(args[1]);
    } else {
        std::cerr << "usage: minigit branch [create|delete] <name>\n";
    }
}

void cmdCheckout(const std::vector<std::string>& args) {
    if (args.empty()) {
        std::cerr << "usage: minigit checkout <branch|commit>\n";
        return;
    }
    auto repo = Repository::open(fs::current_path());
    if (repo.refs().resolveBranch(args[0])) {
        checkout::checkoutBranch(repo, args[0]);
    } else {
        checkout::checkoutCommit(repo, args[0]);
    }
    std::cout << "Switched to '" << args[0] << "'\n";
}

void printDiffForPath(Repository& repo, const std::string& path, const IndexEntry& entry) {
    auto fullPath = repo.root() / path;
    if (!fs::exists(fullPath)) return;
    std::string workingContent = fileutils::readFile(fullPath);
    std::string indexContent = repo.objectStore().readObject(entry.sha).payload;
    auto diff = diffText(indexContent, workingContent);
    if (diff.binary) {
        std::cout << "diff --minigit a/" << path << " b/" << path << "\nBinary files differ\n";
        return;
    }
    std::cout << "diff --minigit a/" << path << " b/" << path << "\n";
    for (auto& line : diff.lines) {
        char prefix = line.op == DiffOp::Insert ? '+' : (line.op == DiffOp::Delete ? '-' : ' ');
        std::cout << prefix << line.text << "\n";
    }
}

void cmdDiff(const std::vector<std::string>& args) {
    auto repo = Repository::open(fs::current_path());
    const auto& entries = repo.index().entries();
    if (!args.empty()) {
        auto it = entries.find(args[0]);
        if (it != entries.end()) printDiffForPath(repo, args[0], it->second);
        return;
    }
    for (auto& [path, entry] : entries) {
        printDiffForPath(repo, path, entry);
    }
}

void cmdMerge(const std::vector<std::string>& args) {
    if (args.empty()) {
        std::cerr << "usage: minigit merge <branch>\n";
        return;
    }
    auto repo = Repository::open(fs::current_path());
    auto result = mergeBranch(repo, args[0]);
    switch (result.outcome) {
        case MergeOutcome::UpToDate: std::cout << "Already up to date.\n"; break;
        case MergeOutcome::FastForward: std::cout << "Fast-forward merge complete.\n"; break;
        case MergeOutcome::Success: std::cout << "Merge staged. Run `minigit commit -m ...` to record the merge commit.\n"; break;
        case MergeOutcome::Conflicts:
            std::cout << "Merge conflicts in:\n";
            for (auto& p : result.conflictedPaths) std::cout << "  " << p << "\n";
            std::cout << "Resolve them, stage the files, then commit to finish the merge.\n";
            break;
    }
}

} // namespace

int main(int argc, char** argv) {
    std::vector<std::string> args(argv + 1, argv + argc);
    if (args.empty()) {
        std::cerr << "usage: minigit <init|add|commit|status|log|branch|checkout|diff|merge> ...\n";
        return 1;
    }
    std::string cmd = args[0];
    std::vector<std::string> rest(args.begin() + 1, args.end());

    try {
        if (cmd == "init") cmdInit(rest);
        else if (cmd == "add") cmdAdd(rest);
        else if (cmd == "commit") cmdCommit(rest);
        else if (cmd == "status") cmdStatus();
        else if (cmd == "log") cmdLog();
        else if (cmd == "branch") cmdBranch(rest);
        else if (cmd == "checkout") cmdCheckout(rest);
        else if (cmd == "diff") cmdDiff(rest);
        else if (cmd == "merge") cmdMerge(rest);
        else {
            std::cerr << "unknown command: " << cmd << "\n";
            return 1;
        }
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
```

- [ ] **Step 2: Build**

Run: `cmake --build build`
Expected: `minigit` builds with no errors.

- [ ] **Step 3: Manually smoke-test the full workflow in a scratch directory**

Run:
```bash
rm -rf /tmp/minigit_smoke && mkdir /tmp/minigit_smoke && cd /tmp/minigit_smoke
/path/to/build/minigit init .
echo "hello" > a.txt
/path/to/build/minigit add .
/path/to/build/minigit commit -m "first commit"
/path/to/build/minigit log
/path/to/build/minigit branch create feature
/path/to/build/minigit branch
echo "world" >> a.txt
/path/to/build/minigit status
/path/to/build/minigit diff
```
Expected: each command prints sensible output (commit hash, one log entry, `feature` and `* main` branches, a Modified entry for `a.txt` in status, and a `+world` diff line) with no crashes or exceptions.

- [ ] **Step 4: Commit**

```bash
git add App/cli_main.cpp
git commit -m "Implement minigit CLI over Core: init/add/commit/status/log/branch/checkout/diff/merge"
```

---

### Task 17: End-to-end integration test (`tests/test_integration.cpp`)

**Files:**
- Create: `tests/test_integration.cpp`

**Interfaces:**
- Consumes: `Repository`, `checkout::checkoutBranch`, `mergeBranch`, `computeStatus`, `fileutils::{writeFile, readFile}` — every Core module together.
- Produces: nothing new; this is a regression net across module boundaries.

- [ ] **Step 1: Write the integration test**

```cpp
// tests/test_integration.cpp
#include <doctest/doctest.h>
#include "Core/Repository.h"
#include "Core/Checkout.h"
#include "Core/Merge.h"
#include "Core/StatusEngine.h"
#include "Utils/FileUtils.h"
#include <filesystem>

TEST_CASE("end to end: init, add, commit, branch, checkout, diverge, merge") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_e2e";
    std::filesystem::remove_all(dir);

    auto repo = minigit::Repository::init(dir);
    minigit::fileutils::writeFile(dir / "README.md", "# Mini Git\n");
    minigit::fileutils::writeFile(dir / "src" / "main.cpp", "int main() { return 0; }\n");
    repo.stageFile("README.md");
    repo.stageFile("src/main.cpp");
    std::string firstCommit = repo.commit("Initial commit", "Deepak", "deepak@example.com");
    CHECK(repo.log().size() == 1);

    repo.refs().createBranch("feature-login", firstCommit);
    repo.refs().setHeadToBranch("feature-login");
    minigit::fileutils::writeFile(dir / "src" / "login.cpp", "void login() {}\n");
    repo.stageFile("src/login.cpp");
    std::string featureCommit = repo.commit("Added login page", "Deepak", "deepak@example.com");

    repo.refs().setHeadToBranch("main");
    minigit::checkout::checkoutBranch(repo, "main");
    CHECK_FALSE(std::filesystem::exists(dir / "src" / "login.cpp"));

    minigit::fileutils::writeFile(dir / "README.md", "# Mini Git\n\nUpdated on main.\n");
    repo.stageFile("README.md");
    repo.commit("Update README on main", "Deepak", "deepak@example.com");

    auto result = minigit::mergeBranch(repo, "feature-login");
    CHECK(result.outcome == minigit::MergeOutcome::Success);
    CHECK(std::filesystem::exists(dir / "src" / "login.cpp"));
    CHECK(minigit::fileutils::readFile(dir / "README.md").find("Updated on main") != std::string::npos);

    auto status = minigit::computeStatus(repo);
    CHECK(status.untracked.empty());

    std::filesystem::remove_all(dir);
}
```

- [ ] **Step 2: Run the full suite**

Run: `cmake --build build && ./build/minigit_tests`
Expected: all previous test cases plus this new one pass (47 total), 0 failures.

- [ ] **Step 3: Commit**

```bash
git add tests/test_integration.cpp
git commit -m "Add end-to-end integration test across init/add/commit/branch/checkout/merge"
```

---

## Qt6 Desktop UI

The remaining tasks build `minigit_desktop`. There are no doctest unit tests for
Qt widgets in this plan (per spec section 6, the GUI is verified manually) —
each UI task's verification step is "build, run, and check the described
behavior in the actual window."

Common note for every `.h` file below with a `Q_OBJECT` macro: `CMAKE_AUTOMOC`
is already `ON` from Task 0, so moc generation is automatic as long as the
header is `#include`d by a `.cpp` in `App/ui/` — no CMake changes needed in
these tasks.

### Task 18: Qt scaffolding — Theme + MainWindow shell

**Files:**
- Create: `App/ui/Theme.h`
- Create: `App/ui/Theme.cpp`
- Create: `App/ui/MainWindow.h`
- Create: `App/ui/MainWindow.cpp`
- Create: `App/ui/ui_main.cpp`

**Interfaces:**
- Consumes: `minigit::Repository::{init, open, log, root, refs}` (Task 10).
- Produces: `minigit::ui::stylesheet() -> QString`, `minigit::ui::Accent`/color constants, `MainWindow` (QMainWindow) with a left nav (`Dashboard`/`Changes`/`History`/`Branches`/`Settings`), a `QStackedWidget` of pages, and `MainWindow::currentRepository() -> Repository*` — the accessor Tasks 19-24 use to reach the open repo. `Changes`/`History`/`Branches` pages are placeholder empty `QWidget`s in this task; Tasks 19/20/21 replace them with the real panels.

- [ ] **Step 1: Write `App/ui/Theme.h`**

```cpp
#pragma once
#include <QString>

namespace minigit::ui {

constexpr const char* kBackground = "#1b1d23";
constexpr const char* kSurface = "#22252c";
constexpr const char* kSurfaceAlt = "#2a2e37";
constexpr const char* kBorder = "#383c46";
constexpr const char* kText = "#e6e8ee";
constexpr const char* kTextMuted = "#9aa0ac";
constexpr const char* kAccent = "#5b8cff";
constexpr const char* kAccentHover = "#7aa2ff";
constexpr const char* kAdded = "#4fbf67";
constexpr const char* kModified = "#e0a63a";
constexpr const char* kDeleted = "#e05555";

QString stylesheet();

} // namespace minigit::ui
```

- [ ] **Step 2: Write `App/ui/Theme.cpp`**

```cpp
#include "App/ui/Theme.h"

namespace minigit::ui {

QString stylesheet() {
    return QString(R"(
        QWidget { background-color: %1; color: %2; font-family: -apple-system, "Segoe UI", sans-serif; font-size: 13px; }
        QMainWindow { background-color: %1; }
        QListWidget#Sidebar { background-color: %3; border: none; padding: 8px; }
        QListWidget#Sidebar::item { padding: 10px 12px; border-radius: 6px; }
        QListWidget#Sidebar::item:selected { background-color: %6; color: white; }
        QListWidget#Sidebar::item:hover:!selected { background-color: %4; }
        QFrame#Toolbar { background-color: %3; border-bottom: 1px solid %4; }
        QPushButton { background-color: %6; color: white; border: none; border-radius: 6px; padding: 6px 14px; }
        QPushButton:hover { background-color: %7; }
        QPushButton:disabled { background-color: %4; color: %5; }
        QPushButton#Secondary { background-color: %4; }
        QPushButton#Secondary:hover { background-color: %3; }
        QLineEdit, QTextEdit, QPlainTextEdit { background-color: %3; border: 1px solid %4; border-radius: 6px; padding: 4px; }
        QListWidget { background-color: %1; border: 1px solid %4; border-radius: 6px; }
    )").arg(kBackground, kText, kSurface, kBorder, kTextMuted, kAccent, kAccentHover);
}

} // namespace minigit::ui
```

- [ ] **Step 3: Write `App/ui/MainWindow.h`**

```cpp
#pragma once
#include "Core/Repository.h"
#include <QMainWindow>
#include <QLabel>
#include <QListWidget>
#include <QStackedWidget>
#include <memory>
#include <optional>

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);

    minigit::Repository* currentRepository();
    void refreshAll();

private slots:
    void onInitRepository();
    void onOpenRepository();
    void onNavChanged(int row);

private:
    void buildUi();
    void setRepository(minigit::Repository repo);
    void refreshDashboard();
    void refreshBranchLabel();

    std::unique_ptr<minigit::Repository> repo_;

    QListWidget* nav_ = nullptr;
    QStackedWidget* pages_ = nullptr;
    QLabel* branchLabel_ = nullptr;
    QLabel* repoPathLabel_ = nullptr;

    // Dashboard page widgets
    QWidget* dashboardPage_ = nullptr;
    QLabel* dashRepoValue_ = nullptr;
    QLabel* dashBranchValue_ = nullptr;
    QLabel* dashCommitValue_ = nullptr;
    QLabel* dashCountValue_ = nullptr;

    // Placeholder pages replaced by Tasks 19/20/21
    QWidget* changesPage_ = nullptr;
    QWidget* historyPage_ = nullptr;
    QWidget* branchesPage_ = nullptr;
    QWidget* settingsPage_ = nullptr;
};
```

- [ ] **Step 4: Write `App/ui/MainWindow.cpp`**

```cpp
#include "App/ui/MainWindow.h"
#include "App/ui/Theme.h"
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPushButton>
#include <QLineEdit>
#include <QFormLayout>
#include <QMessageBox>

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    buildUi();
    setWindowTitle("Mini Git Desktop");
    resize(1180, 760);
}

void MainWindow::buildUi() {
    auto* central = new QWidget(this);
    auto* rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    auto* toolbar = new QFrame(central);
    toolbar->setObjectName("Toolbar");
    auto* toolbarLayout = new QHBoxLayout(toolbar);
    repoPathLabel_ = new QLabel("No repository open", toolbar);
    branchLabel_ = new QLabel("", toolbar);
    auto* initBtn = new QPushButton("Initialize Repository", toolbar);
    auto* openBtn = new QPushButton("Open Repository", toolbar);
    initBtn->setObjectName("Secondary");
    openBtn->setObjectName("Secondary");
    toolbarLayout->addWidget(repoPathLabel_);
    toolbarLayout->addWidget(branchLabel_);
    toolbarLayout->addStretch();
    toolbarLayout->addWidget(initBtn);
    toolbarLayout->addWidget(openBtn);
    connect(initBtn, &QPushButton::clicked, this, &MainWindow::onInitRepository);
    connect(openBtn, &QPushButton::clicked, this, &MainWindow::onOpenRepository);

    auto* body = new QWidget(central);
    auto* bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);

    nav_ = new QListWidget(body);
    nav_->setObjectName("Sidebar");
    nav_->setFixedWidth(180);
    nav_->addItems({"Dashboard", "Changes", "History", "Branches", "Settings"});
    connect(nav_, &QListWidget::currentRowChanged, this, &MainWindow::onNavChanged);

    pages_ = new QStackedWidget(body);

    dashboardPage_ = new QWidget();
    auto* dashLayout = new QFormLayout(dashboardPage_);
    dashRepoValue_ = new QLabel("-");
    dashBranchValue_ = new QLabel("-");
    dashCommitValue_ = new QLabel("-");
    dashCountValue_ = new QLabel("-");
    dashLayout->addRow("Repository:", dashRepoValue_);
    dashLayout->addRow("Current Branch:", dashBranchValue_);
    dashLayout->addRow("Last Commit:", dashCommitValue_);
    dashLayout->addRow("Commit Count:", dashCountValue_);

    changesPage_ = new QWidget();
    historyPage_ = new QWidget();
    branchesPage_ = new QWidget();

    settingsPage_ = new QWidget();
    auto* settingsLayout = new QFormLayout(settingsPage_);
    auto* nameEdit = new QLineEdit(settingsPage_);
    auto* emailEdit = new QLineEdit(settingsPage_);
    auto* saveBtn = new QPushButton("Save", settingsPage_);
    settingsLayout->addRow("User name:", nameEdit);
    settingsLayout->addRow("Email:", emailEdit);
    settingsLayout->addRow(saveBtn);
    connect(saveBtn, &QPushButton::clicked, this, [this, nameEdit, emailEdit]() {
        if (!repo_) return;
        auto configPath = repo_->minigitDir() / "config";
        std::string content = "user.name=" + nameEdit->text().toStdString() +
                               "\nuser.email=" + emailEdit->text().toStdString() +
                               "\ncore.defaultBranch=main\n";
        minigit::fileutils::writeFile(configPath, content);
        QMessageBox::information(this, "Settings", "Saved.");
    });

    pages_->addWidget(dashboardPage_);
    pages_->addWidget(changesPage_);
    pages_->addWidget(historyPage_);
    pages_->addWidget(branchesPage_);
    pages_->addWidget(settingsPage_);

    bodyLayout->addWidget(nav_);
    bodyLayout->addWidget(pages_, 1);
    body->setLayout(bodyLayout);

    rootLayout->addWidget(toolbar);
    rootLayout->addWidget(body, 1);
    central->setLayout(rootLayout);
    setCentralWidget(central);

    nav_->setCurrentRow(0);
}

void MainWindow::setRepository(minigit::Repository repo) {
    repo_ = std::make_unique<minigit::Repository>(std::move(repo));
    repoPathLabel_->setText(QString::fromStdString(repo_->root().string()));
    refreshAll();
}

void MainWindow::onInitRepository() {
    QString dir = QFileDialog::getExistingDirectory(this, "Choose a folder to initialize");
    if (dir.isEmpty()) return;
    try {
        setRepository(minigit::Repository::init(dir.toStdString()));
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Initialize failed", e.what());
    }
}

void MainWindow::onOpenRepository() {
    QString dir = QFileDialog::getExistingDirectory(this, "Choose an existing Mini Git repository");
    if (dir.isEmpty()) return;
    try {
        setRepository(minigit::Repository::open(dir.toStdString()));
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Open failed", e.what());
    }
}

void MainWindow::onNavChanged(int row) {
    pages_->setCurrentIndex(row);
}

minigit::Repository* MainWindow::currentRepository() {
    return repo_.get();
}

void MainWindow::refreshBranchLabel() {
    if (!repo_) { branchLabel_->setText(""); return; }
    auto head = repo_->refs().getHead();
    branchLabel_->setText(head.detached
        ? QString("detached @ %1").arg(QString::fromStdString(head.value).left(8))
        : QString("on %1").arg(QString::fromStdString(head.value)));
}

void MainWindow::refreshDashboard() {
    if (!repo_) return;
    dashRepoValue_->setText(QString::fromStdString(repo_->root().filename().string()));
    auto head = repo_->refs().getHead();
    dashBranchValue_->setText(head.detached ? "(detached)" : QString::fromStdString(head.value));
    auto log = repo_->log();
    dashCountValue_->setText(QString::number(log.size()));
    dashCommitValue_->setText(log.empty() ? "(none)" : QString::fromStdString(log.front().message));
}

void MainWindow::refreshAll() {
    refreshBranchLabel();
    refreshDashboard();
    // Tasks 19-21 extend this method to also refresh ChangesPanel,
    // HistoryGraphView, and BranchManagerPanel.
}
```

- [ ] **Step 5: Write `App/ui/ui_main.cpp`**

```cpp
#include "App/ui/MainWindow.h"
#include "App/ui/Theme.h"
#include <QApplication>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setStyleSheet(minigit::ui::stylesheet());

    MainWindow window;
    window.show();

    return app.exec();
}
```

- [ ] **Step 6: Build**

Run: `cmake --build build`
Expected: `minigit_desktop` builds with no errors (moc runs automatically on `MainWindow.h`).

- [ ] **Step 7: Manually verify the shell**

Run: `./build/minigit_desktop`
Expected: a dark-themed window opens with a left sidebar (Dashboard/Changes/History/Branches/Settings), clicking each switches the visible page, "Initialize Repository" on a scratch folder populates the Dashboard page with a repo name and branch, and "Settings" saves user.name/email into `.minigit/config`.

- [ ] **Step 8: Commit**

```bash
git add App/ui/Theme.h App/ui/Theme.cpp App/ui/MainWindow.h App/ui/MainWindow.cpp App/ui/ui_main.cpp
git commit -m "Add Qt6 desktop shell: dark theme, sidebar nav, dashboard, settings"
```

---

### Task 19: Changes panel — stage/discard/commit (`App/ui/ChangesPanel`)

**Files:**
- Create: `App/ui/ChangesPanel.h`
- Create: `App/ui/ChangesPanel.cpp`
- Modify: `App/ui/MainWindow.h`, `App/ui/MainWindow.cpp` (replace the `changesPage_` placeholder with a real `ChangesPanel`)

**Interfaces:**
- Consumes: `computeStatus` (Task 12), `Repository::{stageFile, index, objectStore, root}` (Task 10), `fileutils::{readFile, writeFile}` (Task 3).
- Produces: `ChangesPanel::{setRepository, refresh}`, signal `filePicked(QString path)` (consumed by `DiffViewerPanel` in Task 22) and `changesCommitted()` (consumed by `MainWindow::refreshAll`).

- [ ] **Step 1: Write `App/ui/ChangesPanel.h`**

```cpp
#pragma once
#include "Core/Repository.h"
#include <QWidget>
#include <QListWidget>
#include <QTextEdit>
#include <QPushButton>

class ChangesPanel : public QWidget {
    Q_OBJECT
public:
    explicit ChangesPanel(QWidget* parent = nullptr);

    void setRepository(minigit::Repository* repo);
    void refresh();

signals:
    void filePicked(QString path);
    void changesCommitted();

private slots:
    void onStageSelected();
    void onDiscardSelected();
    void onCommitClicked();
    void onUnstagedItemClicked(QListWidgetItem* item);
    void onStagedItemClicked(QListWidgetItem* item);

private:
    void updateCommitButtonState();

    minigit::Repository* repo_ = nullptr;
    QListWidget* stagedList_ = nullptr;
    QListWidget* unstagedList_ = nullptr;
    QTextEdit* messageEdit_ = nullptr;
    QPushButton* commitButton_ = nullptr;
    QPushButton* stageButton_ = nullptr;
    QPushButton* discardButton_ = nullptr;
};
```

- [ ] **Step 2: Write `App/ui/ChangesPanel.cpp`**

```cpp
#include "App/ui/ChangesPanel.h"
#include "App/ui/Theme.h"
#include "Core/StatusEngine.h"
#include "Utils/FileUtils.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <filesystem>
#include <sstream>

namespace {

std::map<std::string, std::string> readConfig(minigit::Repository& repo) {
    std::map<std::string, std::string> config;
    auto path = repo.minigitDir() / "config";
    if (!std::filesystem::exists(path)) return config;
    std::istringstream in(minigit::fileutils::readFile(path));
    std::string line;
    while (std::getline(in, line)) {
        auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        config[line.substr(0, eq)] = line.substr(eq + 1);
    }
    return config;
}

QListWidgetItem* makeItem(const std::string& path, char kind, const char* color) {
    auto* item = new QListWidgetItem(QString("%1  %2").arg(kind).arg(QString::fromStdString(path)));
    item->setData(Qt::UserRole, QString::fromStdString(path));
    item->setForeground(QColor(color));
    return item;
}

} // namespace

ChangesPanel::ChangesPanel(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);

    layout->addWidget(new QLabel("Changes"));
    unstagedList_ = new QListWidget(this);
    unstagedList_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    layout->addWidget(unstagedList_, 1);

    auto* unstagedButtons = new QHBoxLayout();
    stageButton_ = new QPushButton("Stage Selected", this);
    discardButton_ = new QPushButton("Discard Selected", this);
    discardButton_->setObjectName("Secondary");
    unstagedButtons->addWidget(stageButton_);
    unstagedButtons->addWidget(discardButton_);
    layout->addLayout(unstagedButtons);

    layout->addWidget(new QLabel("Staged Changes"));
    stagedList_ = new QListWidget(this);
    layout->addWidget(stagedList_, 1);

    messageEdit_ = new QTextEdit(this);
    messageEdit_->setPlaceholderText("Commit message...");
    messageEdit_->setFixedHeight(70);
    layout->addWidget(messageEdit_);

    commitButton_ = new QPushButton("Commit", this);
    layout->addWidget(commitButton_);

    connect(stageButton_, &QPushButton::clicked, this, &ChangesPanel::onStageSelected);
    connect(discardButton_, &QPushButton::clicked, this, &ChangesPanel::onDiscardSelected);
    connect(commitButton_, &QPushButton::clicked, this, &ChangesPanel::onCommitClicked);
    connect(unstagedList_, &QListWidget::itemClicked, this, &ChangesPanel::onUnstagedItemClicked);
    connect(stagedList_, &QListWidget::itemClicked, this, &ChangesPanel::onStagedItemClicked);
    connect(messageEdit_, &QTextEdit::textChanged, this, &ChangesPanel::updateCommitButtonState);

    updateCommitButtonState();
}

void ChangesPanel::setRepository(minigit::Repository* repo) {
    repo_ = repo;
    refresh();
}

void ChangesPanel::refresh() {
    stagedList_->clear();
    unstagedList_->clear();
    if (!repo_) { updateCommitButtonState(); return; }

    auto status = minigit::computeStatus(*repo_);
    for (auto& [path, type] : status.staged) {
        char c = type == minigit::FileChangeType::Added ? 'A'
               : type == minigit::FileChangeType::Deleted ? 'D' : 'M';
        const char* color = type == minigit::FileChangeType::Added ? minigit::ui::kAdded
                          : type == minigit::FileChangeType::Deleted ? minigit::ui::kDeleted
                          : minigit::ui::kModified;
        stagedList_->addItem(makeItem(path, c, color));
    }
    for (auto& [path, type] : status.unstaged) {
        char c = type == minigit::FileChangeType::Deleted ? 'D' : 'M';
        const char* color = type == minigit::FileChangeType::Deleted ? minigit::ui::kDeleted : minigit::ui::kModified;
        unstagedList_->addItem(makeItem(path, c, color));
    }
    for (auto& path : status.untracked) {
        unstagedList_->addItem(makeItem(path, '?', minigit::ui::kAdded));
    }
    updateCommitButtonState();
}

void ChangesPanel::onStageSelected() {
    if (!repo_) return;
    for (auto* item : unstagedList_->selectedItems()) {
        std::string path = item->data(Qt::UserRole).toString().toStdString();
        auto fullPath = repo_->root() / path;
        if (std::filesystem::exists(fullPath)) {
            repo_->stageFile(path);
        } else {
            repo_->index().removeEntry(path);
            repo_->index().save();
        }
    }
    refresh();
}

void ChangesPanel::onDiscardSelected() {
    if (!repo_) return;
    const auto& entries = repo_->index().entries();
    for (auto* item : unstagedList_->selectedItems()) {
        std::string path = item->data(Qt::UserRole).toString().toStdString();
        auto it = entries.find(path);
        auto fullPath = repo_->root() / path;
        if (it == entries.end()) {
            std::filesystem::remove(fullPath); // untracked: just delete it
        } else {
            auto obj = repo_->objectStore().readObject(it->second.sha);
            minigit::fileutils::writeFile(fullPath, obj.payload); // restore staged/index version
        }
    }
    refresh();
}

void ChangesPanel::onCommitClicked() {
    if (!repo_ || stagedList_->count() == 0) return;
    auto config = readConfig(*repo_);
    std::string name = config.count("user.name") && !config["user.name"].empty() ? config["user.name"] : "Unknown";
    std::string email = config.count("user.email") && !config["user.email"].empty() ? config["user.email"] : "unknown@example.com";
    repo_->commit(messageEdit_->toPlainText().toStdString(), name, email);
    messageEdit_->clear();
    refresh();
    emit changesCommitted();
}

void ChangesPanel::onUnstagedItemClicked(QListWidgetItem* item) {
    emit filePicked(item->data(Qt::UserRole).toString());
}

void ChangesPanel::onStagedItemClicked(QListWidgetItem* item) {
    emit filePicked(item->data(Qt::UserRole).toString());
}

void ChangesPanel::updateCommitButtonState() {
    bool canCommit = repo_ && stagedList_->count() > 0 && !messageEdit_->toPlainText().trimmed().isEmpty();
    commitButton_->setEnabled(canCommit);
}
```

- [ ] **Step 3: Wire `ChangesPanel` into `MainWindow`** — modify `App/ui/MainWindow.h`:

```cpp
// Add near the top, alongside the other includes:
#include "App/ui/ChangesPanel.h"

// Replace: QWidget* changesPage_ = nullptr;
// With:
ChangesPanel* changesPage_ = nullptr;
```

- [ ] **Step 4: Modify `App/ui/MainWindow.cpp`** — replace the placeholder construction and extend `refreshAll`

```cpp
// Replace: changesPage_ = new QWidget();
// With:
changesPage_ = new ChangesPanel();
connect(changesPage_, &ChangesPanel::changesCommitted, this, &MainWindow::refreshAll);
```

```cpp
// Extend MainWindow::refreshAll (replace the whole function body):
void MainWindow::refreshAll() {
    refreshBranchLabel();
    refreshDashboard();
    changesPage_->setRepository(repo_.get());
    // Tasks 20/21 extend this further with HistoryGraphView/BranchManagerPanel.
}
```

- [ ] **Step 5: Build**

Run: `cmake --build build`
Expected: builds with no errors.

- [ ] **Step 6: Manually verify staging and committing**

Run: `./build/minigit_desktop`, initialize a repository into a scratch folder that already has a couple of files in it (create them from a terminal first).
Expected: the new files show up under "Changes" as untracked (`?`); selecting one and clicking "Stage Selected" moves it into "Staged Changes"; typing a commit message enables the "Commit" button; clicking it creates a commit, clears the staged list and message box, and the Dashboard's commit count increases by one.

- [ ] **Step 7: Commit**

```bash
git add App/ui/ChangesPanel.h App/ui/ChangesPanel.cpp App/ui/MainWindow.h App/ui/MainWindow.cpp
git commit -m "Add ChangesPanel: stage/discard/commit wired to Core, replacing placeholder page"
```

---

### Task 20: Commit history graph (`App/ui/HistoryGraphView`)

**Files:**
- Create: `App/ui/HistoryGraphView.h`
- Create: `App/ui/HistoryGraphView.cpp`
- Modify: `App/ui/MainWindow.h`, `App/ui/MainWindow.cpp` (replace the `historyPage_` placeholder)

**Interfaces:**
- Consumes: `Repository::log() -> std::vector<CommitInfo>` (Task 10).
- Produces: `HistoryGraphView::{setRepository, refresh}`, signal `commitSelected(QString commitId)` (available for a future detail panel; not required to be consumed elsewhere in this plan).

This is the PRD's "do something different, not a plain list" visualization
(section 15/20/28): a custom-painted, hand-drawn commit graph rather than a
`QListWidget`/`QTreeView`. Since `Repository::log()` only follows first
parents (spec section 3), the graph is a single vertical line of nodes for
now — still hand-painted with hover/selection state, not a stock list widget.

- [ ] **Step 1: Write `App/ui/HistoryGraphView.h`**

```cpp
#pragma once
#include "Core/Repository.h"
#include <QWidget>
#include <vector>

class HistoryGraphView : public QWidget {
    Q_OBJECT
public:
    explicit HistoryGraphView(QWidget* parent = nullptr);

    void setRepository(minigit::Repository* repo);
    void refresh();

signals:
    void commitSelected(QString commitId);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    QSize sizeHint() const override;

private:
    int rowAt(int y) const;

    minigit::Repository* repo_ = nullptr;
    std::vector<minigit::CommitInfo> commits_;
    int selectedRow_ = -1;
    static constexpr int kRowHeight = 56;
    static constexpr int kNodeX = 32;
    static constexpr int kNodeRadius = 6;
};
```

- [ ] **Step 2: Write `App/ui/HistoryGraphView.cpp`**

```cpp
#include "App/ui/HistoryGraphView.h"
#include "App/ui/Theme.h"
#include <QPainter>
#include <QMouseEvent>

HistoryGraphView::HistoryGraphView(QWidget* parent) : QWidget(parent) {
    setMinimumWidth(320);
}

void HistoryGraphView::setRepository(minigit::Repository* repo) {
    repo_ = repo;
    refresh();
}

void HistoryGraphView::refresh() {
    commits_ = repo_ ? repo_->log() : std::vector<minigit::CommitInfo>{};
    selectedRow_ = -1;
    updateGeometry();
    update();
}

QSize HistoryGraphView::sizeHint() const {
    return QSize(400, static_cast<int>(commits_.size()) * kRowHeight + 40);
}

int HistoryGraphView::rowAt(int y) const {
    int row = (y - kRowHeight / 2) / kRowHeight;
    if (row < 0 || row >= static_cast<int>(commits_.size())) return -1;
    return row;
}

void HistoryGraphView::mousePressEvent(QMouseEvent* event) {
    int row = rowAt(event->position().y());
    if (row < 0) return;
    selectedRow_ = row;
    update();
    emit commitSelected(QString::fromStdString(commits_[row].id));
}

void HistoryGraphView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), QColor(minigit::ui::kBackground));

    if (commits_.empty()) {
        painter.setPen(QColor(minigit::ui::kTextMuted));
        painter.drawText(rect(), Qt::AlignCenter, "No commits yet");
        return;
    }

    int centerY = kRowHeight / 2;
    if (commits_.size() > 1) {
        painter.setPen(QPen(QColor(minigit::ui::kBorder), 2));
        painter.drawLine(kNodeX, centerY, kNodeX,
                          centerY + static_cast<int>(commits_.size() - 1) * kRowHeight);
    }

    for (size_t i = 0; i < commits_.size(); ++i) {
        int y = centerY + static_cast<int>(i) * kRowHeight;
        bool selected = static_cast<int>(i) == selectedRow_;

        painter.setBrush(QColor(selected ? minigit::ui::kAccentHover : minigit::ui::kAccent));
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPoint(kNodeX, y), kNodeRadius, kNodeRadius);

        painter.setPen(QColor(minigit::ui::kText));
        QFont bold = painter.font();
        bold.setBold(true);
        painter.setFont(bold);
        painter.drawText(kNodeX + 24, y - 6, QString::fromStdString(commits_[i].message));

        painter.setPen(QColor(minigit::ui::kTextMuted));
        QFont regular = painter.font();
        regular.setBold(false);
        painter.setFont(regular);
        QString meta = QString("%1 <%2> · %3")
                           .arg(QString::fromStdString(commits_[i].authorName))
                           .arg(QString::fromStdString(commits_[i].authorEmail))
                           .arg(commits_[i].timestamp);
        painter.drawText(kNodeX + 24, y + 12, meta);
    }
}
```

- [ ] **Step 3: Wire into `MainWindow`** — modify `App/ui/MainWindow.h`:

```cpp
// Add near the other includes:
#include "App/ui/HistoryGraphView.h"

// Replace: QWidget* historyPage_ = nullptr;
// With:
HistoryGraphView* historyPage_ = nullptr;
```

- [ ] **Step 4: Modify `App/ui/MainWindow.cpp`**

```cpp
// Replace: historyPage_ = new QWidget();
// With:
historyPage_ = new HistoryGraphView();
```

```cpp
// Extend MainWindow::refreshAll again (add one line before the closing brace):
void MainWindow::refreshAll() {
    refreshBranchLabel();
    refreshDashboard();
    changesPage_->setRepository(repo_.get());
    historyPage_->setRepository(repo_.get());
    // Task 21 extends this further with BranchManagerPanel.
}
```

- [ ] **Step 5: Build**

Run: `cmake --build build`
Expected: builds with no errors.

- [ ] **Step 6: Manually verify**

Run: `./build/minigit_desktop`, open a repository with a few commits (use the `minigit` CLI from Task 16 to make 3-4 commits in a scratch folder first, then "Open Repository" on it in the GUI).
Expected: the "History" page shows one node per commit, newest first, connected by a vertical line, each with its message and author/date; clicking a node highlights it.

- [ ] **Step 7: Commit**

```bash
git add App/ui/HistoryGraphView.h App/ui/HistoryGraphView.cpp App/ui/MainWindow.h App/ui/MainWindow.cpp
git commit -m "Add hand-painted commit history graph, replacing placeholder page"
```

---

### Task 21: Branch manager (`App/ui/BranchManagerPanel`)

**Files:**
- Create: `App/ui/BranchManagerPanel.h`
- Create: `App/ui/BranchManagerPanel.cpp`
- Modify: `App/ui/MainWindow.h`, `App/ui/MainWindow.cpp` (replace the `branchesPage_` placeholder)

**Interfaces:**
- Consumes: `Refs::{listBranches, createBranch, deleteBranch, updateBranch, resolveBranch, getHead, setHeadToBranch}` (Task 9), `checkout::checkoutBranch` (Task 13), `Repository::currentCommitId` (Task 10).
- Produces: `BranchManagerPanel::{setRepository, refresh}`, signal `branchesChanged()` (consumed by `MainWindow::refreshAll`, since a checkout changes every other panel's data too).

- [ ] **Step 1: Write `App/ui/BranchManagerPanel.h`**

```cpp
#pragma once
#include "Core/Repository.h"
#include <QWidget>
#include <QListWidget>

class BranchManagerPanel : public QWidget {
    Q_OBJECT
public:
    explicit BranchManagerPanel(QWidget* parent = nullptr);

    void setRepository(minigit::Repository* repo);
    void refresh();

signals:
    void branchesChanged();

private slots:
    void onCreate();
    void onDelete();
    void onRename();
    void onCheckout();

private:
    QString selectedBranchName() const;

    minigit::Repository* repo_ = nullptr;
    QListWidget* list_ = nullptr;
};
```

- [ ] **Step 2: Write `App/ui/BranchManagerPanel.cpp`**

```cpp
#include "App/ui/BranchManagerPanel.h"
#include "Core/Checkout.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QInputDialog>
#include <QMessageBox>

BranchManagerPanel::BranchManagerPanel(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    list_ = new QListWidget(this);
    layout->addWidget(list_, 1);

    auto* buttons = new QHBoxLayout();
    auto* createBtn = new QPushButton("Create", this);
    auto* deleteBtn = new QPushButton("Delete", this);
    auto* renameBtn = new QPushButton("Rename", this);
    auto* checkoutBtn = new QPushButton("Checkout", this);
    deleteBtn->setObjectName("Secondary");
    renameBtn->setObjectName("Secondary");
    buttons->addWidget(createBtn);
    buttons->addWidget(checkoutBtn);
    buttons->addWidget(renameBtn);
    buttons->addWidget(deleteBtn);
    layout->addLayout(buttons);

    connect(createBtn, &QPushButton::clicked, this, &BranchManagerPanel::onCreate);
    connect(deleteBtn, &QPushButton::clicked, this, &BranchManagerPanel::onDelete);
    connect(renameBtn, &QPushButton::clicked, this, &BranchManagerPanel::onRename);
    connect(checkoutBtn, &QPushButton::clicked, this, &BranchManagerPanel::onCheckout);
}

void BranchManagerPanel::setRepository(minigit::Repository* repo) {
    repo_ = repo;
    refresh();
}

void BranchManagerPanel::refresh() {
    list_->clear();
    if (!repo_) return;
    auto head = repo_->refs().getHead();
    for (auto& name : repo_->refs().listBranches()) {
        auto* item = new QListWidgetItem(
            (!head.detached && head.value == name ? "* " : "  ") + QString::fromStdString(name));
        item->setData(Qt::UserRole, QString::fromStdString(name));
        list_->addItem(item);
    }
}

QString BranchManagerPanel::selectedBranchName() const {
    auto* item = list_->currentItem();
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void BranchManagerPanel::onCreate() {
    if (!repo_) return;
    bool ok = false;
    QString name = QInputDialog::getText(this, "Create Branch", "Branch name:", QLineEdit::Normal, "", &ok);
    if (!ok || name.isEmpty()) return;
    auto current = repo_->currentCommitId();
    repo_->refs().createBranch(name.toStdString(), current ? *current : std::string(40, '0'));
    refresh();
    emit branchesChanged();
}

void BranchManagerPanel::onDelete() {
    if (!repo_) return;
    QString name = selectedBranchName();
    if (name.isEmpty()) return;
    auto head = repo_->refs().getHead();
    if (!head.detached && head.value == name.toStdString()) {
        QMessageBox::warning(this, "Delete Branch", "Cannot delete the currently checked-out branch.");
        return;
    }
    repo_->refs().deleteBranch(name.toStdString());
    refresh();
    emit branchesChanged();
}

void BranchManagerPanel::onRename() {
    if (!repo_) return;
    QString oldName = selectedBranchName();
    if (oldName.isEmpty()) return;
    bool ok = false;
    QString newName = QInputDialog::getText(this, "Rename Branch", "New name:", QLineEdit::Normal, oldName, &ok);
    if (!ok || newName.isEmpty() || newName == oldName) return;

    auto commitId = repo_->refs().resolveBranch(oldName.toStdString());
    if (!commitId) return;
    repo_->refs().createBranch(newName.toStdString(), *commitId);
    repo_->refs().deleteBranch(oldName.toStdString());

    auto head = repo_->refs().getHead();
    if (!head.detached && head.value == oldName.toStdString()) {
        repo_->refs().setHeadToBranch(newName.toStdString());
    }
    refresh();
    emit branchesChanged();
}

void BranchManagerPanel::onCheckout() {
    if (!repo_) return;
    QString name = selectedBranchName();
    if (name.isEmpty()) return;
    try {
        minigit::checkout::checkoutBranch(*repo_, name.toStdString());
    } catch (const minigit::CheckoutError&) {
        auto answer = QMessageBox::question(this, "Uncommitted Changes",
            "You have uncommitted changes that would be overwritten. Discard them and switch anyway?");
        if (answer != QMessageBox::Yes) return;
        minigit::checkout::checkoutBranch(*repo_, name.toStdString(), true);
    }
    refresh();
    emit branchesChanged();
}
```

- [ ] **Step 3: Wire into `MainWindow`** — modify `App/ui/MainWindow.h`:

```cpp
// Add near the other includes:
#include "App/ui/BranchManagerPanel.h"

// Replace: QWidget* branchesPage_ = nullptr;
// With:
BranchManagerPanel* branchesPage_ = nullptr;
```

- [ ] **Step 4: Modify `App/ui/MainWindow.cpp`**

```cpp
// Replace: branchesPage_ = new QWidget();
// With:
branchesPage_ = new BranchManagerPanel();
connect(branchesPage_, &BranchManagerPanel::branchesChanged, this, &MainWindow::refreshAll);
```

```cpp
// Extend MainWindow::refreshAll one more time:
void MainWindow::refreshAll() {
    refreshBranchLabel();
    refreshDashboard();
    changesPage_->setRepository(repo_.get());
    historyPage_->setRepository(repo_.get());
    branchesPage_->setRepository(repo_.get());
}
```

- [ ] **Step 5: Build**

Run: `cmake --build build`
Expected: builds with no errors.

- [ ] **Step 6: Manually verify**

Run: `./build/minigit_desktop` against a repo with at least one commit. On the "Branches" page: Create a branch, see it appear; Checkout it, see the `*` move and the toolbar's branch label update; Rename it, see the new name with `*` still on it; Delete a non-current branch, see it disappear; attempt to delete the current branch and see the warning.

- [ ] **Step 7: Commit**

```bash
git add App/ui/BranchManagerPanel.h App/ui/BranchManagerPanel.cpp App/ui/MainWindow.h App/ui/MainWindow.cpp
git commit -m "Add branch manager: create/delete/rename/checkout, replacing placeholder page"
```

---

### Task 22: Diff viewer (`App/ui/DiffViewerPanel`)

**Files:**
- Create: `App/ui/DiffViewerPanel.h`
- Create: `App/ui/DiffViewerPanel.cpp`
- Modify: `App/ui/MainWindow.h`, `App/ui/MainWindow.cpp` (put it beside `ChangesPanel` in a splitter instead of adding `changesPage_` directly to `pages_`)

**Interfaces:**
- Consumes: `DiffEngine::diffText` (Task 14), `Repository::{root, objectStore, index}` (Task 10), `fileutils::readFile` (Task 3).
- Produces: `DiffViewerPanel::{setRepository, showDiffForPath(QString)}` (a slot), driven by `ChangesPanel::filePicked`.

- [ ] **Step 1: Write `App/ui/DiffViewerPanel.h`**

```cpp
#pragma once
#include "Core/Repository.h"
#include <QWidget>
#include <QLabel>
#include <QTextEdit>

class DiffViewerPanel : public QWidget {
    Q_OBJECT
public:
    explicit DiffViewerPanel(QWidget* parent = nullptr);
    void setRepository(minigit::Repository* repo);

public slots:
    void showDiffForPath(QString path);

private:
    minigit::Repository* repo_ = nullptr;
    QLabel* pathLabel_ = nullptr;
    QTextEdit* diffView_ = nullptr;
};
```

- [ ] **Step 2: Write `App/ui/DiffViewerPanel.cpp`**

```cpp
#include "App/ui/DiffViewerPanel.h"
#include "App/ui/Theme.h"
#include "Core/DiffEngine.h"
#include "Utils/FileUtils.h"
#include <QVBoxLayout>
#include <QFont>
#include <filesystem>

DiffViewerPanel::DiffViewerPanel(QWidget* parent) : QWidget(parent) {
    auto* layout = new QVBoxLayout(this);
    pathLabel_ = new QLabel("Select a file to see its diff", this);
    diffView_ = new QTextEdit(this);
    diffView_->setReadOnly(true);
    diffView_->setFont(QFont("Menlo", 12));
    layout->addWidget(pathLabel_);
    layout->addWidget(diffView_, 1);
}

void DiffViewerPanel::setRepository(minigit::Repository* repo) {
    repo_ = repo;
}

void DiffViewerPanel::showDiffForPath(QString path) {
    if (!repo_) return;
    pathLabel_->setText(path);
    std::string relPath = path.toStdString();

    std::string indexContent;
    const auto& entries = repo_->index().entries();
    auto it = entries.find(relPath);
    if (it != entries.end()) {
        indexContent = repo_->objectStore().readObject(it->second.sha).payload;
    }

    auto fullPath = repo_->root() / relPath;
    std::string workingContent = std::filesystem::exists(fullPath)
                                      ? minigit::fileutils::readFile(fullPath)
                                      : std::string();

    auto diff = minigit::diffText(indexContent, workingContent);
    if (diff.binary) {
        diffView_->setPlainText("Binary files differ");
        return;
    }

    QString html;
    for (auto& line : diff.lines) {
        QString escaped = QString::fromStdString(line.text).toHtmlEscaped();
        if (line.op == minigit::DiffOp::Insert) {
            html += QString("<div style='color:%1'>+ %2</div>").arg(minigit::ui::kAdded, escaped);
        } else if (line.op == minigit::DiffOp::Delete) {
            html += QString("<div style='color:%1'>- %2</div>").arg(minigit::ui::kDeleted, escaped);
        } else {
            html += QString("<div style='color:%1'>&nbsp;&nbsp;%2</div>").arg(minigit::ui::kTextMuted, escaped);
        }
    }
    diffView_->setHtml(html);
}
```

- [ ] **Step 3: Wire into `MainWindow`** — modify `App/ui/MainWindow.h`:

```cpp
// Add near the other includes:
#include "App/ui/DiffViewerPanel.h"
#include <QSplitter>

// Add alongside the other page members:
QSplitter* changesSplitter_ = nullptr;
DiffViewerPanel* diffViewerPage_ = nullptr;
```

- [ ] **Step 4: Modify `App/ui/MainWindow.cpp`** — replace this block from `buildUi()`:

```cpp
    pages_->addWidget(dashboardPage_);
    pages_->addWidget(changesPage_);
    pages_->addWidget(historyPage_);
    pages_->addWidget(branchesPage_);
    pages_->addWidget(settingsPage_);
```

with:

```cpp
    pages_->addWidget(dashboardPage_);

    changesSplitter_ = new QSplitter(Qt::Horizontal);
    changesSplitter_->addWidget(changesPage_);
    diffViewerPage_ = new DiffViewerPanel();
    changesSplitter_->addWidget(diffViewerPage_);
    changesSplitter_->setStretchFactor(0, 1);
    changesSplitter_->setStretchFactor(1, 2);
    connect(changesPage_, &ChangesPanel::filePicked, diffViewerPage_, &DiffViewerPanel::showDiffForPath);
    pages_->addWidget(changesSplitter_);

    pages_->addWidget(historyPage_);
    pages_->addWidget(branchesPage_);
    pages_->addWidget(settingsPage_);
```

Also extend `refreshAll` once more (add one line):

```cpp
void MainWindow::refreshAll() {
    refreshBranchLabel();
    refreshDashboard();
    changesPage_->setRepository(repo_.get());
    historyPage_->setRepository(repo_.get());
    branchesPage_->setRepository(repo_.get());
    diffViewerPage_->setRepository(repo_.get());
}
```

- [ ] **Step 5: Build**

Run: `cmake --build build`
Expected: builds with no errors.

- [ ] **Step 6: Manually verify**

Run: `./build/minigit_desktop`, open a repo, edit a tracked file so it shows as unstaged Modified, click it in the Changes list.
Expected: the right-hand panel shows the file path and a colored diff (red `-` lines for the old content, green `+` lines for the new), and clicking an untracked file shows the whole file as green `+` lines.

- [ ] **Step 7: Commit**

```bash
git add App/ui/DiffViewerPanel.h App/ui/DiffViewerPanel.cpp App/ui/MainWindow.h App/ui/MainWindow.cpp
git commit -m "Add diff viewer beside Changes list, wired to DiffEngine"
```

---

### Task 23: Push/Pull toolbar buttons with animated progress (stub transport)

**Files:**
- Modify: `App/ui/MainWindow.h`, `App/ui/MainWindow.cpp`

**Interfaces:**
- Consumes: nothing from Core — networking is out of scope (spec section 1 non-goals). This wires the button, progress bar, and success animation only.
- Produces: `MainWindow::{onPush, onPull, runStubSync}` — a seam a future networking sub-project replaces the body of `runStubSync`'s "do the work" step with real fetch/push calls; everything else (button disabling, progress animation, success fade) stays as-is.

- [ ] **Step 1: Modify `App/ui/MainWindow.h`** — add includes and members

```cpp
// Add near the other includes:
#include <QProgressBar>
#include <QPropertyAnimation>

// Add to the private slots section:
void onPush();
void onPull();

// Add to the private section (near the other methods):
void runStubSync(const QString& label);

// Add to the private members section:
QPushButton* pushButton_ = nullptr;
QPushButton* pullButton_ = nullptr;
QProgressBar* syncProgress_ = nullptr;
QLabel* syncStatusLabel_ = nullptr;
```

(`QPushButton` is already forward-usable since `MainWindow.cpp` includes `<QPushButton>`; add `#include <QPushButton>` to the header too since it now declares `QPushButton*` members directly.)

- [ ] **Step 2: Modify `App/ui/MainWindow.cpp`** — replace the toolbar button block

Replace:
```cpp
    auto* initBtn = new QPushButton("Initialize Repository", toolbar);
    auto* openBtn = new QPushButton("Open Repository", toolbar);
    initBtn->setObjectName("Secondary");
    openBtn->setObjectName("Secondary");
    toolbarLayout->addWidget(repoPathLabel_);
    toolbarLayout->addWidget(branchLabel_);
    toolbarLayout->addStretch();
    toolbarLayout->addWidget(initBtn);
    toolbarLayout->addWidget(openBtn);
    connect(initBtn, &QPushButton::clicked, this, &MainWindow::onInitRepository);
    connect(openBtn, &QPushButton::clicked, this, &MainWindow::onOpenRepository);
```

With:
```cpp
    auto* initBtn = new QPushButton("Initialize Repository", toolbar);
    auto* openBtn = new QPushButton("Open Repository", toolbar);
    initBtn->setObjectName("Secondary");
    openBtn->setObjectName("Secondary");

    syncStatusLabel_ = new QLabel("", toolbar);
    syncStatusLabel_->setVisible(false);
    syncProgress_ = new QProgressBar(toolbar);
    syncProgress_->setFixedWidth(120);
    syncProgress_->setTextVisible(false);
    syncProgress_->setVisible(false);
    pushButton_ = new QPushButton("Push", toolbar);
    pullButton_ = new QPushButton("Pull", toolbar);
    pushButton_->setObjectName("Secondary");
    pullButton_->setObjectName("Secondary");

    toolbarLayout->addWidget(repoPathLabel_);
    toolbarLayout->addWidget(branchLabel_);
    toolbarLayout->addStretch();
    toolbarLayout->addWidget(syncStatusLabel_);
    toolbarLayout->addWidget(syncProgress_);
    toolbarLayout->addWidget(pullButton_);
    toolbarLayout->addWidget(pushButton_);
    toolbarLayout->addWidget(initBtn);
    toolbarLayout->addWidget(openBtn);
    connect(initBtn, &QPushButton::clicked, this, &MainWindow::onInitRepository);
    connect(openBtn, &QPushButton::clicked, this, &MainWindow::onOpenRepository);
    connect(pushButton_, &QPushButton::clicked, this, &MainWindow::onPush);
    connect(pullButton_, &QPushButton::clicked, this, &MainWindow::onPull);
```

- [ ] **Step 3: Add the implementation** — append to `App/ui/MainWindow.cpp`

```cpp
#include <QGraphicsOpacityEffect>
#include <QTimer>
#include <QEasingCurve>

void MainWindow::runStubSync(const QString& label) {
    pushButton_->setEnabled(false);
    pullButton_->setEnabled(false);
    syncProgress_->setValue(0);
    syncProgress_->setVisible(true);
    syncStatusLabel_->setText(label + "...");
    syncStatusLabel_->setVisible(true);

    auto* progressAnim = new QPropertyAnimation(syncProgress_, "value", this);
    progressAnim->setDuration(900);
    progressAnim->setStartValue(0);
    progressAnim->setEndValue(100);
    progressAnim->setEasingCurve(QEasingCurve::OutCubic);

    connect(progressAnim, &QPropertyAnimation::finished, this, [this, label]() {
        syncStatusLabel_->setText(label + " complete");
        pushButton_->setEnabled(true);
        pullButton_->setEnabled(true);

        auto* effect = new QGraphicsOpacityEffect(syncStatusLabel_);
        syncStatusLabel_->setGraphicsEffect(effect);
        auto* fadeAnim = new QPropertyAnimation(effect, "opacity", this);
        fadeAnim->setDuration(1200);
        fadeAnim->setStartValue(1.0);
        fadeAnim->setEndValue(0.0);
        connect(fadeAnim, &QPropertyAnimation::finished, this, [this]() {
            syncProgress_->setVisible(false);
            syncStatusLabel_->setVisible(false);
        });
        QTimer::singleShot(600, this, [fadeAnim]() {
            fadeAnim->start(QAbstractAnimation::DeleteWhenStopped);
        });
    });

    progressAnim->start(QAbstractAnimation::DeleteWhenStopped);
}

void MainWindow::onPush() { runStubSync("Push"); }
void MainWindow::onPull() { runStubSync("Pull"); }
```

- [ ] **Step 4: Build**

Run: `cmake --build build`
Expected: builds with no errors.

- [ ] **Step 5: Manually verify**

Run: `./build/minigit_desktop`, open any repository, click "Push".
Expected: the Push/Pull buttons disable, a progress bar animates smoothly from empty to full over roughly one second, a "Push complete" label appears, then both the bar and label fade out and the buttons re-enable. Same for "Pull".

- [ ] **Step 6: Commit**

```bash
git add App/ui/MainWindow.h App/ui/MainWindow.cpp
git commit -m "Add animated Push/Pull toolbar buttons (stub transport, real animation)"
```

---

### Task 24: Animation pass — staging slide, commit pulse, history node animate-in, branch-switch crossfade

**Files:**
- Modify: `App/ui/ChangesPanel.h`, `App/ui/ChangesPanel.cpp`
- Modify: `App/ui/HistoryGraphView.h`, `App/ui/HistoryGraphView.cpp`
- Modify: `App/ui/MainWindow.h`, `App/ui/MainWindow.cpp`

**Interfaces:**
- Consumes: nothing new from Core — this task only adds `QPropertyAnimation`/`QVariantAnimation`/`QGraphicsOpacityEffect` choreography around the already-working actions from Tasks 19-21.
- Produces: no new public methods; behavior only.

This is where the PRD's "nice animations" and "do something different, not a
static list" requirements (design spec section 5) actually land. Each piece
below is independent — implement and manually verify one at a time.

- [ ] **Step 1: Staging slide — modify `App/ui/ChangesPanel.h`**

```cpp
// Add to the private section:
void animateStaging(QListWidgetItem* item);
void pulseCommitButton();
```

- [ ] **Step 2: Modify `App/ui/ChangesPanel.cpp`** — add includes, add the two new methods, and call them from the existing handlers

```cpp
// Add to the includes:
#include <QPropertyAnimation>
#include <QParallelAnimationGroup>
#include <QSequentialAnimationGroup>
#include <QGraphicsOpacityEffect>
#include <QLabel>
```

```cpp
void ChangesPanel::animateStaging(QListWidgetItem* item) {
    QRect startRect = unstagedList_->visualItemRect(item);
    QPoint startLocal = mapFromGlobal(unstagedList_->viewport()->mapToGlobal(startRect.topLeft()));
    QPoint endLocal = mapFromGlobal(stagedList_->viewport()->mapToGlobal(QPoint(0, 0)));

    auto* ghost = new QLabel(item->text(), this);
    ghost->setStyleSheet(QString("background-color: %1; color: white; border-radius: 4px; padding: 2px 6px;")
                              .arg(minigit::ui::kAccent));
    ghost->setGeometry(startLocal.x(), startLocal.y(), startRect.width(), startRect.height());
    ghost->show();
    ghost->raise();

    auto* moveAnim = new QPropertyAnimation(ghost, "geometry", this);
    moveAnim->setDuration(320);
    moveAnim->setStartValue(QRect(startLocal, startRect.size()));
    moveAnim->setEndValue(QRect(endLocal, startRect.size()));
    moveAnim->setEasingCurve(QEasingCurve::InOutQuad);

    auto* effect = new QGraphicsOpacityEffect(ghost);
    ghost->setGraphicsEffect(effect);
    auto* fadeAnim = new QPropertyAnimation(effect, "opacity", this);
    fadeAnim->setDuration(320);
    fadeAnim->setStartValue(1.0);
    fadeAnim->setEndValue(0.15);

    auto* group = new QParallelAnimationGroup(this);
    group->addAnimation(moveAnim);
    group->addAnimation(fadeAnim);
    connect(group, &QParallelAnimationGroup::finished, ghost, &QObject::deleteLater);
    group->start(QAbstractAnimation::DeleteWhenStopped);
}

void ChangesPanel::pulseCommitButton() {
    auto* effect = new QGraphicsOpacityEffect(commitButton_);
    commitButton_->setGraphicsEffect(effect);

    auto* dim = new QPropertyAnimation(effect, "opacity", this);
    dim->setDuration(100);
    dim->setStartValue(1.0);
    dim->setEndValue(0.35);

    auto* restore = new QPropertyAnimation(effect, "opacity", this);
    restore->setDuration(220);
    restore->setStartValue(0.35);
    restore->setEndValue(1.0);

    auto* seq = new QSequentialAnimationGroup(this);
    seq->addAnimation(dim);
    seq->addAnimation(restore);
    connect(seq, &QSequentialAnimationGroup::finished, this, [this]() {
        commitButton_->setGraphicsEffect(nullptr);
    });
    seq->start(QAbstractAnimation::DeleteWhenStopped);
}
```

Replace the body of `onStageSelected` (add one call before `refresh()`):

```cpp
void ChangesPanel::onStageSelected() {
    if (!repo_) return;
    for (auto* item : unstagedList_->selectedItems()) {
        std::string path = item->data(Qt::UserRole).toString().toStdString();
        auto fullPath = repo_->root() / path;
        if (std::filesystem::exists(fullPath)) {
            repo_->stageFile(path);
        } else {
            repo_->index().removeEntry(path);
            repo_->index().save();
        }
        animateStaging(item);
    }
    refresh();
}
```

Replace the body of `onCommitClicked` (add one call right after the commit succeeds):

```cpp
void ChangesPanel::onCommitClicked() {
    if (!repo_ || stagedList_->count() == 0) return;
    auto config = readConfig(*repo_);
    std::string name = config.count("user.name") && !config["user.name"].empty() ? config["user.name"] : "Unknown";
    std::string email = config.count("user.email") && !config["user.email"].empty() ? config["user.email"] : "unknown@example.com";
    repo_->commit(messageEdit_->toPlainText().toStdString(), name, email);
    pulseCommitButton();
    messageEdit_->clear();
    refresh();
    emit changesCommitted();
}
```

- [ ] **Step 3: Build and manually verify staging/commit animations**

Run: `cmake --build build && ./build/minigit_desktop`
Expected: staging a selected file shows a small accent-colored label sliding from its row in "Changes" toward "Staged Changes" while fading out; clicking "Commit" makes the Commit button briefly dim and un-dim (a pulse) before the message box clears.

- [ ] **Step 4: History node animate-in — modify `App/ui/HistoryGraphView.h`**

```cpp
// Add to the includes:
#include <QVariantAnimation>

// Add to the private section:
qreal newestNodeAppear_ = 1.0;
QVariantAnimation* nodeAppearAnim_ = nullptr;
```

- [ ] **Step 5: Modify `App/ui/HistoryGraphView.cpp`** — replace `refresh()` and the per-node drawing loop in `paintEvent`

```cpp
void HistoryGraphView::refresh() {
    size_t oldCount = commits_.size();
    commits_ = repo_ ? repo_->log() : std::vector<minigit::CommitInfo>{};
    selectedRow_ = -1;
    updateGeometry();

    bool grew = oldCount > 0 && commits_.size() > oldCount;
    if (nodeAppearAnim_) { nodeAppearAnim_->stop(); nodeAppearAnim_ = nullptr; }

    if (grew) {
        newestNodeAppear_ = 0.0;
        nodeAppearAnim_ = new QVariantAnimation(this);
        nodeAppearAnim_->setDuration(280);
        nodeAppearAnim_->setStartValue(0.0);
        nodeAppearAnim_->setEndValue(1.0);
        nodeAppearAnim_->setEasingCurve(QEasingCurve::OutBack);
        connect(nodeAppearAnim_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
            newestNodeAppear_ = v.toReal();
            update();
        });
        nodeAppearAnim_->start(QAbstractAnimation::DeleteWhenStopped);
    } else {
        newestNodeAppear_ = 1.0;
        update();
    }
}
```

```cpp
    // Inside paintEvent's existing "for (size_t i = 0; i < commits_.size(); ++i)" loop,
    // replace the node-drawing lines with:
    qreal appear = (i == 0) ? newestNodeAppear_ : 1.0;
    painter.setOpacity(appear);
    painter.setBrush(QColor(selected ? minigit::ui::kAccentHover : minigit::ui::kAccent));
    painter.setPen(Qt::NoPen);
    int radius = static_cast<int>(kNodeRadius * (0.4 + 0.6 * appear));
    painter.drawEllipse(QPoint(kNodeX, y), radius, radius);
    painter.setOpacity(1.0);
    // ...then the existing text-drawing lines continue unchanged below this.
```

- [ ] **Step 6: Build and manually verify the history animation**

Run: `cmake --build build && ./build/minigit_desktop`. Open a repo, go to "History", switch to "Changes", stage and commit a new file, switch back to "History".
Expected: the newest commit's node scales/fades in with a slight overshoot ("pop") rather than just appearing instantly; older nodes are unaffected.

- [ ] **Step 7: Branch-switch crossfade — modify `App/ui/MainWindow.h`**

```cpp
// Add to the private slots section:
void onBranchesChangedWithCrossfade();
```

- [ ] **Step 8: Modify `App/ui/MainWindow.cpp`**

Replace:
```cpp
connect(branchesPage_, &BranchManagerPanel::branchesChanged, this, &MainWindow::refreshAll);
```
with:
```cpp
connect(branchesPage_, &BranchManagerPanel::branchesChanged, this, &MainWindow::onBranchesChangedWithCrossfade);
```

Append the new method:

```cpp
void MainWindow::onBranchesChangedWithCrossfade() {
    auto* effect = new QGraphicsOpacityEffect(changesSplitter_);
    changesSplitter_->setGraphicsEffect(effect);

    auto* fadeOut = new QPropertyAnimation(effect, "opacity", this);
    fadeOut->setDuration(150);
    fadeOut->setStartValue(1.0);
    fadeOut->setEndValue(0.0);

    connect(fadeOut, &QPropertyAnimation::finished, this, [this, effect]() {
        refreshAll();
        auto* fadeIn = new QPropertyAnimation(effect, "opacity", this);
        fadeIn->setDuration(200);
        fadeIn->setStartValue(0.0);
        fadeIn->setEndValue(1.0);
        connect(fadeIn, &QPropertyAnimation::finished, this, [this]() {
            changesSplitter_->setGraphicsEffect(nullptr);
        });
        fadeIn->start(QAbstractAnimation::DeleteWhenStopped);
    });
    fadeOut->start(QAbstractAnimation::DeleteWhenStopped);
}
```

- [ ] **Step 9: Build and manually verify the crossfade**

Run: `cmake --build build && ./build/minigit_desktop`. Open a repo with two branches, go to "Branches", checkout the other branch.
Expected: the Changes panel (and its diff viewer) briefly fades to transparent and back in, rather than updating instantly, while the file list underneath changes to reflect the new branch.

- [ ] **Step 10: Commit**

```bash
git add App/ui/ChangesPanel.h App/ui/ChangesPanel.cpp App/ui/HistoryGraphView.h App/ui/HistoryGraphView.cpp App/ui/MainWindow.h App/ui/MainWindow.cpp
git commit -m "Add animation pass: staging slide, commit pulse, history node pop-in, branch crossfade"
```

---

### Task 25: Merge action in the Branch Manager (`App/ui/BranchManagerPanel`)

Task 21 shipped Create/Delete/Rename/Checkout, matching the PRD's Branch
Manager button row (design spec section 5 lists these explicitly). `Merge`
(`Core/Merge`, Task 15) is fully implemented and CLI-verified but so far has
no GUI entry point — this task adds one so FR-15 is reachable from the
desktop app too, not just the CLI.

**Files:**
- Modify: `App/ui/BranchManagerPanel.h`, `App/ui/BranchManagerPanel.cpp`

**Interfaces:**
- Consumes: `mergeBranch(Repository&, branchName) -> MergeResult` (Task 15).
- Produces: a "Merge into current" button; no new public API.

- [ ] **Step 1: Modify `App/ui/BranchManagerPanel.h`**

```cpp
// Add to the private slots section:
void onMerge();
```

- [ ] **Step 2: Modify `App/ui/BranchManagerPanel.cpp`** — add the button and its handler

Replace the button-creation block in the constructor:
```cpp
    auto* createBtn = new QPushButton("Create", this);
    auto* deleteBtn = new QPushButton("Delete", this);
    auto* renameBtn = new QPushButton("Rename", this);
    auto* checkoutBtn = new QPushButton("Checkout", this);
    deleteBtn->setObjectName("Secondary");
    renameBtn->setObjectName("Secondary");
    buttons->addWidget(createBtn);
    buttons->addWidget(checkoutBtn);
    buttons->addWidget(renameBtn);
    buttons->addWidget(deleteBtn);
```
with:
```cpp
    auto* createBtn = new QPushButton("Create", this);
    auto* deleteBtn = new QPushButton("Delete", this);
    auto* renameBtn = new QPushButton("Rename", this);
    auto* checkoutBtn = new QPushButton("Checkout", this);
    auto* mergeBtn = new QPushButton("Merge into current", this);
    deleteBtn->setObjectName("Secondary");
    renameBtn->setObjectName("Secondary");
    buttons->addWidget(createBtn);
    buttons->addWidget(checkoutBtn);
    buttons->addWidget(mergeBtn);
    buttons->addWidget(renameBtn);
    buttons->addWidget(deleteBtn);
    connect(mergeBtn, &QPushButton::clicked, this, &BranchManagerPanel::onMerge);
```

Add the handler (include `"Core/Merge.h"` alongside the existing `"Core/Checkout.h"` include):

```cpp
void BranchManagerPanel::onMerge() {
    if (!repo_) return;
    QString name = selectedBranchName();
    if (name.isEmpty()) return;

    minigit::MergeResult result;
    try {
        result = minigit::mergeBranch(*repo_, name.toStdString());
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Merge failed", e.what());
        return;
    }

    switch (result.outcome) {
        case minigit::MergeOutcome::UpToDate:
            QMessageBox::information(this, "Merge", "Already up to date.");
            break;
        case minigit::MergeOutcome::FastForward:
            QMessageBox::information(this, "Merge", "Fast-forward merge complete.");
            break;
        case minigit::MergeOutcome::Success:
            QMessageBox::information(this, "Merge",
                "Merge staged. Go to Changes and commit to record the merge commit.");
            break;
        case minigit::MergeOutcome::Conflicts: {
            QString paths;
            for (auto& p : result.conflictedPaths) paths += QString::fromStdString(p) + "\n";
            QMessageBox::warning(this, "Merge Conflicts",
                "Conflicts in the following files (resolve them, stage, then commit to finish the merge):\n" + paths);
            break;
        }
    }
    refresh();
    emit branchesChanged();
}
```

- [ ] **Step 3: Build**

Run: `cmake --build build`
Expected: builds with no errors.

- [ ] **Step 4: Manually verify**

Using two branches that both changed the same file (set this up via the `minigit` CLI in a scratch repo, matching the `test_merge.cpp` conflict scenario from Task 15), select the other branch in "Branches" and click "Merge into current".
Expected: a dialog reports the conflicted file(s); opening that file in "Changes" → diff view shows the `<<<<<<<`/`=======`/`>>>>>>>` markers written into the working copy.

- [ ] **Step 5: Commit**

```bash
git add App/ui/BranchManagerPanel.h App/ui/BranchManagerPanel.cpp
git commit -m "Add Merge action to the branch manager, exposing Core/Merge in the GUI"
```

---

### Task 26: Final full-app manual verification pass

**Files:** none (verification only; fix forward in whatever file is actually broken if a check fails, then re-run that check before moving on)

**Interfaces:** none — this exercises every previous task's surface together in one running app.

- [ ] **Step 1: Build everything from a clean slate**

Run: `rm -rf build && cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug && cmake --build build`
Expected: `minigit_core`, `minigit`, `minigit_tests`, and `minigit_desktop` all build with zero errors and zero warnings-as-issues.

- [ ] **Step 2: Full automated suite**

Run: `./build/minigit_tests`
Expected: 47 test cases, 0 failures (see the running total noted at the end of each Core task; Task 17 lands at 47).

- [ ] **Step 3: Full manual walkthrough of `minigit_desktop`**

Run: `./build/minigit_desktop` and, in a scratch folder, work through this checklist in order, fixing forward and re-checking if any step misbehaves:

1. Initialize a new repository from the GUI; Dashboard shows its name, branch `main`, 0 commits.
2. Add a couple of files to the folder from a terminal; they appear as untracked (`?`) in Changes.
3. Stage one, confirm the slide-to-staged animation plays and it moves to "Staged Changes".
4. Enter a commit message, confirm the Commit button enables only once staged + message are both non-empty, commit, confirm the pulse animation plays and Dashboard's commit count becomes 1.
5. Edit the committed file; confirm it shows as unstaged Modified, and clicking it shows a colored diff (red old lines, green new lines).
6. Add a `.minigitignore` with one pattern, add a matching file, confirm it does NOT show up as untracked.
7. Go to History; confirm the one commit is shown with its message/author/date; commit again and confirm the new node's pop-in animation plays.
8. Go to Branches; create a branch, checkout it, confirm the crossfade plays and the toolbar branch label updates; rename it; delete a non-current branch; attempt (and get blocked) deleting the current one.
9. Create a genuine conflict between two branches (edit the same file differently on each) and use "Merge into current"; confirm the conflict dialog and the `<<<<<<<`/`=======`/`>>>>>>>` markers in the file.
10. Click Push, then Pull; confirm both animate a progress bar to completion and fade a success label out.
11. Go to Settings, set a name/email, save, confirm the next commit's author reflects it (check via `minigit log` in a terminal against the same folder).

- [ ] **Step 4: Commit any fixes made during the walkthrough**

If step 3 required no code changes, there is nothing to commit. If it did, commit each fix with a message describing the specific bug (e.g. `git commit -m "Fix: BranchManagerPanel crash when no branch selected on Merge"`), one commit per distinct fix — do not bundle unrelated fixes together.

---
