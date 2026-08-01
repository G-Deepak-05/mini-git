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
