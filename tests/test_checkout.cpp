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

    // Switching back should re-create the file that exists on main but was
    // absent on feature (present in new tree, absent from old tree).
    minigit::checkout::checkoutBranch(repo, "main");
    REQUIRE(std::filesystem::exists(dir / "only-on-main.txt"));
    CHECK(minigit::fileutils::readFile(dir / "only-on-main.txt") == "main only");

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
    auto headBefore = repo.refs().getHead();
    CHECK_THROWS_AS(minigit::checkout::checkoutBranch(repo, "other"), minigit::CheckoutError);

    // The refusal must fail BEFORE any mutation: the dirty working-dir
    // content and HEAD must be byte-for-byte what they were before the
    // failed attempt, not partially switched.
    CHECK(minigit::fileutils::readFile(dir / "a.txt") == "dirty edit");
    auto headAfter = repo.refs().getHead();
    CHECK(headAfter.detached == headBefore.detached);
    CHECK(headAfter.value == headBefore.value);

    CHECK_NOTHROW(minigit::checkout::checkoutBranch(repo, "other", true));

    std::filesystem::remove_all(dir);
}

TEST_CASE("checkoutBranch refuses to run when a change is staged but not committed, unless forced") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_checkout_staged_dirty";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "a.txt", "v1");
    repo.stageFile("a.txt");
    repo.commit("initial", "D", "d@example.com");
    repo.refs().createBranch("other", *repo.currentCommitId());

    // Stage a change but never commit it: hasUncommittedChanges must catch
    // this via status.staged, independent of any unstaged working-dir edit.
    minigit::fileutils::writeFile(dir / "a.txt", "staged edit");
    repo.stageFile("a.txt");

    CHECK_THROWS_AS(minigit::checkout::checkoutBranch(repo, "other"), minigit::CheckoutError);
    CHECK(minigit::fileutils::readFile(dir / "a.txt") == "staged edit");

    CHECK_NOTHROW(minigit::checkout::checkoutBranch(repo, "other", true));

    std::filesystem::remove_all(dir);
}

TEST_CASE("checkoutBranch never touches an untracked bystander file") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_checkout_untracked_survives";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "a.txt", "on main");
    repo.stageFile("a.txt");
    repo.commit("main commit", "D", "d@example.com");

    repo.refs().createBranch("feature", *repo.currentCommitId());
    repo.refs().setHeadToBranch("feature");
    minigit::fileutils::writeFile(dir / "a.txt", "on feature");
    repo.stageFile("a.txt");
    minigit::fileutils::writeFile(dir / "feature-only.txt", "feature only");
    repo.stageFile("feature-only.txt");
    repo.commit("feature commit", "D", "d@example.com");

    // A loose, never-staged file sitting in the working dir (and one nested
    // in a subdirectory), simulating a build artifact. Neither commit's
    // tree nor the index knows about these; checkout must leave them alone
    // regardless of how many tracked files it deletes/restores/renames.
    minigit::fileutils::writeFile(dir / "build-artifact.o", "not tracked");
    minigit::fileutils::writeFile(dir / "nested" / "scratch.log", "also not tracked");

    minigit::checkout::checkoutBranch(repo, "main");

    CHECK(std::filesystem::exists(dir / "build-artifact.o"));
    CHECK(minigit::fileutils::readFile(dir / "build-artifact.o") == "not tracked");
    CHECK(std::filesystem::exists(dir / "nested" / "scratch.log"));
    CHECK(minigit::fileutils::readFile(dir / "nested" / "scratch.log") == "also not tracked");
    // Meanwhile the tracked, feature-only file correctly disappears.
    CHECK_FALSE(std::filesystem::exists(dir / "feature-only.txt"));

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

TEST_CASE("syncWorkingDirToCommit actually deletes the file's bytes from disk, not just the index entry") {
    auto dir = std::filesystem::temp_directory_path() / "minigit_test_checkout_sync_delete";
    std::filesystem::remove_all(dir);
    auto repo = minigit::Repository::init(dir);

    minigit::fileutils::writeFile(dir / "keep.txt", "keep");
    minigit::fileutils::writeFile(dir / "gone.txt", "gone");
    repo.stageFile("keep.txt");
    repo.stageFile("gone.txt");
    std::string baseCommit = repo.commit("base with two files", "D", "d@example.com");

    repo.unstageFile("gone.txt");
    // Rebuild a commit containing only keep.txt, simulating a target commit
    // that never had gone.txt.
    std::string onlyKeepCommit = repo.commit("only keep", "D", "d@example.com");

    // Reintroduce gone.txt into the working dir/index as if it were still
    // present at "HEAD" prior to sync, then sync down to onlyKeepCommit.
    minigit::fileutils::writeFile(dir / "gone.txt", "gone");
    repo.stageFile("gone.txt");
    repo.commit("bring gone.txt back", "D", "d@example.com");

    minigit::checkout::syncWorkingDirToCommit(repo, onlyKeepCommit);

    CHECK_FALSE(std::filesystem::exists(dir / "gone.txt"));
    CHECK(std::filesystem::exists(dir / "keep.txt"));
    CHECK(repo.index().entries().count("gone.txt") == 0);
    CHECK(repo.index().entries().count("keep.txt") == 1);

    (void)baseCommit;
    std::filesystem::remove_all(dir);
}
