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

TEST_CASE("mergeBranch refuses to merge with uncommitted working-directory changes") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_merge_dirty_wd";
    auto repo = makeBaseRepo(dir);
    repo.refs().createBranch("feature", *repo.currentCommitId());

    // Dirty the working directory without staging or committing.
    minigit::fileutils::writeFile(dir / "a.txt", "dirty edit, not staged");

    CHECK_THROWS_AS(minigit::mergeBranch(repo, "feature"), std::runtime_error);

    std::filesystem::remove_all(dir);
}

TEST_CASE("committing after a Conflicts merge without resolving throws MergeConflictError") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_merge_commit_unresolved";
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
    REQUIRE(result.outcome == minigit::MergeOutcome::Conflicts);

    CHECK_THROWS_AS(repo.commit("attempt merge commit", "D", "d@example.com"),
                     minigit::MergeConflictError);

    std::filesystem::remove_all(dir);
}

TEST_CASE("resolving a Conflicts merge via stageFile then commit produces a two-parent commit") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_merge_resolve_commit";
    auto repo = makeBaseRepo(dir);
    repo.refs().createBranch("feature", *repo.currentCommitId());

    minigit::fileutils::writeFile(dir / "a.txt", "main version");
    repo.stageFile("a.txt");
    std::string mainCommit = repo.commit("main edits a.txt", "D", "d@example.com");

    repo.refs().setHeadToBranch("feature");
    minigit::checkout::syncWorkingDirToCommit(repo, *repo.refs().resolveBranch("feature"));
    minigit::fileutils::writeFile(dir / "a.txt", "feature version");
    repo.stageFile("a.txt");
    std::string featureCommit = repo.commit("feature edits a.txt", "D", "d@example.com");

    repo.refs().setHeadToBranch("main");
    minigit::checkout::syncWorkingDirToCommit(repo, mainCommit);

    auto result = minigit::mergeBranch(repo, "feature");
    REQUIRE(result.outcome == minigit::MergeOutcome::Conflicts);
    REQUIRE(result.conflictedPaths.size() == 1);

    // Resolve by writing the reconciled content and re-staging.
    minigit::fileutils::writeFile(dir / "a.txt", "resolved version");
    repo.stageFile("a.txt");

    std::string mergeCommit = repo.commit("Merge branch 'feature'", "D", "d@example.com");
    auto log = repo.log();
    REQUIRE(log[0].id == mergeCommit);
    REQUIRE(log[0].parents.size() == 2);
    CHECK(log[0].parents[0] == mainCommit);
    CHECK(log[0].parents[1] == featureCommit);
    CHECK_FALSE(std::filesystem::exists(dir / ".minigit" / "MERGE_HEAD"));
    CHECK_FALSE(std::filesystem::exists(dir / ".minigit" / "MERGE_CONFLICTS"));
    CHECK(minigit::fileutils::readFile(dir / "a.txt") == "resolved version");

    std::filesystem::remove_all(dir);
}

TEST_CASE("pendingConflicts reflects unresolved paths and clears once resolved") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_merge_pending_conflicts";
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

    CHECK(repo.pendingConflicts().empty());

    auto result = minigit::mergeBranch(repo, "feature");
    REQUIRE(result.outcome == minigit::MergeOutcome::Conflicts);

    auto pending = repo.pendingConflicts();
    REQUIRE(pending.size() == 1);
    CHECK(pending[0] == "a.txt");

    minigit::fileutils::writeFile(dir / "a.txt", "resolved version");
    repo.stageFile("a.txt");

    CHECK(repo.pendingConflicts().empty());

    std::filesystem::remove_all(dir);
}

TEST_CASE("starting a new merge while a previous merge's conflicts are unresolved throws") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_merge_stale_conflicts";
    auto repo = makeBaseRepo(dir);
    repo.refs().createBranch("feature", *repo.currentCommitId());
    repo.refs().createBranch("other", *repo.currentCommitId());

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
    REQUIRE(result.outcome == minigit::MergeOutcome::Conflicts);

    // Conflicts from the first merge are still unresolved; a second merge
    // attempt must be refused rather than silently piling more markers on
    // top or overwriting MERGE_HEAD.
    CHECK_THROWS_AS(minigit::mergeBranch(repo, "other"), std::runtime_error);

    std::filesystem::remove_all(dir);
}
