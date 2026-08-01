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
