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
