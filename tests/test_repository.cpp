#include <doctest/doctest.h>
#include "Core/Repository.h"
#include "Core/Tree.h"
#include "Core/Commit.h"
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

TEST_CASE("init on an already-initialized repository throws instead of clobbering it") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_repo_double_init";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "a.txt", "1");
    repo.stageFile("a.txt");
    std::string first = repo.commit("first", "Deepak", "d@example.com");

    CHECK_THROWS_AS(minigit::Repository::init(dir), std::runtime_error);

    // The original repository state must survive the failed re-init attempt.
    auto reopened = minigit::Repository::open(dir);
    CHECK(reopened.currentCommitId().value() == first);

    std::filesystem::remove_all(dir);
}

TEST_CASE("commit builds a correct tree for sibling files and sibling subdirectories at multiple nesting levels") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_repo_deep_tree";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "root.txt", "root");
    minigit::fileutils::writeFile(dir / "src" / "main.cpp", "main");
    minigit::fileutils::writeFile(dir / "src" / "util.cpp", "util");
    minigit::fileutils::writeFile(dir / "src" / "lib" / "core.cpp", "core");
    minigit::fileutils::writeFile(dir / "src" / "lib" / "helper.cpp", "helper");
    minigit::fileutils::writeFile(dir / "docs" / "readme.md", "docs");

    repo.stageFile("root.txt");
    repo.stageFile("src/main.cpp");
    repo.stageFile("src/util.cpp");
    repo.stageFile("src/lib/core.cpp");
    repo.stageFile("src/lib/helper.cpp");
    repo.stageFile("docs/readme.md");

    std::string commitId = repo.commit("deep tree", "Deepak", "d@example.com");
    CHECK(commitId.size() == 40);

    auto commitObj = repo.objectStore().readObject(commitId);
    auto commitData = minigit::Commit::parse(commitObj.payload);
    auto rootEntries = minigit::Tree::parse(repo.objectStore().readObject(commitData.tree).payload);
    REQUIRE(rootEntries.size() == 3); // root.txt, src/, docs/

    auto findEntry = [](const std::vector<minigit::TreeEntry>& entries, const std::string& name) {
        for (const auto& e : entries) {
            if (e.name == name) return e;
        }
        FAIL("entry not found: ", name);
        return minigit::TreeEntry{};
    };

    auto rootTxt = findEntry(rootEntries, "root.txt");
    CHECK(rootTxt.type == "blob");
    auto srcDir = findEntry(rootEntries, "src");
    CHECK(srcDir.type == "tree");
    auto docsDir = findEntry(rootEntries, "docs");
    CHECK(docsDir.type == "tree");

    auto srcEntries = minigit::Tree::parse(repo.objectStore().readObject(srcDir.sha).payload);
    REQUIRE(srcEntries.size() == 3); // main.cpp, util.cpp, lib/
    auto libDir = findEntry(srcEntries, "lib");
    CHECK(libDir.type == "tree");

    auto libEntries = minigit::Tree::parse(repo.objectStore().readObject(libDir.sha).payload);
    REQUIRE(libEntries.size() == 2); // core.cpp, helper.cpp
    CHECK(findEntry(libEntries, "core.cpp").type == "blob");
    CHECK(findEntry(libEntries, "helper.cpp").type == "blob");

    std::filesystem::remove_all(dir);
}

TEST_CASE("unstageFile before commit excludes the file from the resulting tree") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_repo_unstage";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "keep.txt", "keep");
    minigit::fileutils::writeFile(dir / "drop.txt", "drop");
    repo.stageFile("keep.txt");
    repo.stageFile("drop.txt");
    repo.unstageFile("drop.txt");

    CHECK(repo.index().entries().size() == 1);

    std::string commitId = repo.commit("only keep.txt", "Deepak", "d@example.com");
    auto commitObj = repo.objectStore().readObject(commitId);
    auto commitData = minigit::Commit::parse(commitObj.payload);
    auto rootEntries = minigit::Tree::parse(repo.objectStore().readObject(commitData.tree).payload);

    REQUIRE(rootEntries.size() == 1);
    CHECK(rootEntries[0].name == "keep.txt");

    std::filesystem::remove_all(dir);
}

TEST_CASE("committing while HEAD is detached moves HEAD but leaves the branch ref unchanged") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_repo_detached_commit";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "a.txt", "1");
    repo.stageFile("a.txt");
    std::string first = repo.commit("first", "Deepak", "d@example.com");

    repo.refs().setHeadDetached(first);

    minigit::fileutils::writeFile(dir / "a.txt", "2");
    repo.stageFile("a.txt");
    std::string second = repo.commit("second (detached)", "Deepak", "d@example.com");

    auto head = repo.refs().getHead();
    CHECK(head.detached);
    CHECK(head.value == second);
    CHECK(repo.currentCommitId().value() == second);

    // "main" must still point at the first commit; detached commits don't move branches.
    CHECK(repo.refs().resolveBranch("main").value() == first);

    std::filesystem::remove_all(dir);
}
