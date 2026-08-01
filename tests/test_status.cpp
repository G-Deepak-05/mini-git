#include <doctest/doctest.h>
#include "Core/StatusEngine.h"
#include "Core/Repository.h"
#include "Utils/FileUtils.h"
#include <algorithm>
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

TEST_CASE("a committed-then-deleted-from-working-dir file shows unstaged Deleted") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_status_deleted_unstaged";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "a.txt", "v1");
    repo.stageFile("a.txt");
    repo.commit("initial", "D", "d@example.com");

    std::filesystem::remove(dir / "a.txt");
    auto status = minigit::computeStatus(repo);

    REQUIRE(status.unstaged.size() == 1);
    CHECK(status.unstaged[0].first == "a.txt");
    CHECK(status.unstaged[0].second == minigit::FileChangeType::Deleted);

    std::filesystem::remove_all(dir);
}

TEST_CASE("unstaging a committed file (removed from index but still committed) shows staged Deleted") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_status_deleted_staged";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "a.txt", "v1");
    repo.stageFile("a.txt");
    repo.commit("initial", "D", "d@example.com");

    repo.unstageFile("a.txt");
    auto status = minigit::computeStatus(repo);

    REQUIRE(status.staged.size() == 1);
    CHECK(status.staged[0].first == "a.txt");
    CHECK(status.staged[0].second == minigit::FileChangeType::Deleted);

    std::filesystem::remove_all(dir);
}

TEST_CASE("a file staged again after further edits does not appear unstaged") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_status_staged_again";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "a.txt", "v1");
    repo.stageFile("a.txt");
    repo.commit("initial", "D", "d@example.com");

    minigit::fileutils::writeFile(dir / "a.txt", "v2");
    repo.stageFile("a.txt");

    auto status = minigit::computeStatus(repo);
    REQUIRE(status.staged.size() == 1);
    CHECK(status.staged[0].first == "a.txt");
    CHECK(status.staged[0].second == minigit::FileChangeType::Modified);
    CHECK(status.unstaged.empty());

    std::filesystem::remove_all(dir);
}

TEST_CASE("a file staged as Modified and then further edited without re-staging shows up in both staged and unstaged") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_status_staged_and_unstaged_modified";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "a.txt", "v1");
    repo.stageFile("a.txt");
    repo.commit("initial", "D", "d@example.com");

    minigit::fileutils::writeFile(dir / "a.txt", "v2");
    repo.stageFile("a.txt");

    minigit::fileutils::writeFile(dir / "a.txt", "v3");

    auto status = minigit::computeStatus(repo);

    REQUIRE(status.staged.size() == 1);
    CHECK(status.staged[0].first == "a.txt");
    CHECK(status.staged[0].second == minigit::FileChangeType::Modified);

    REQUIRE(status.unstaged.size() == 1);
    CHECK(status.unstaged[0].first == "a.txt");
    CHECK(status.unstaged[0].second == minigit::FileChangeType::Modified);

    std::filesystem::remove_all(dir);
}
