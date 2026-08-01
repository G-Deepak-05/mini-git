#include "App/ui/BranchManagerPanel.h"
#include "Core/Checkout.h"
#include "Core/Merge.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QPushButton>
#include <QInputDialog>
#include <QLineEdit>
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
    auto* mergeBtn = new QPushButton("Merge into current", this);
    deleteBtn->setObjectName("Secondary");
    renameBtn->setObjectName("Secondary");
    buttons->addWidget(createBtn);
    buttons->addWidget(checkoutBtn);
    buttons->addWidget(mergeBtn);
    buttons->addWidget(renameBtn);
    buttons->addWidget(deleteBtn);
    layout->addLayout(buttons);

    connect(createBtn, &QPushButton::clicked, this, &BranchManagerPanel::onCreate);
    connect(deleteBtn, &QPushButton::clicked, this, &BranchManagerPanel::onDelete);
    connect(renameBtn, &QPushButton::clicked, this, &BranchManagerPanel::onRename);
    connect(checkoutBtn, &QPushButton::clicked, this, &BranchManagerPanel::onCheckout);
    connect(mergeBtn, &QPushButton::clicked, this, &BranchManagerPanel::onMerge);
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
    // Core::Refs::createBranch() -> updateBranch() -> fileutils::writeFile(),
    // which can throw std::runtime_error on I/O failure. Not in the brief's
    // literal code, but guarded per the established convention (Task 19) of
    // never letting a Core exception escape a Qt slot.
    try {
        auto current = repo_->currentCommitId();
        repo_->refs().createBranch(name.toStdString(), current ? *current : std::string(40, '0'));
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Create Branch failed", e.what());
        return;
    }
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
    // Refs::deleteBranch() uses the throwing std::filesystem::remove overload,
    // which can raise std::filesystem_error on I/O failure. Guarded per the
    // same convention as onCreate.
    try {
        repo_->refs().deleteBranch(name.toStdString());
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Delete Branch failed", e.what());
        return;
    }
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
    // createBranch/deleteBranch/setHeadToBranch all bottom out in
    // fileutils::writeFile or std::filesystem::remove, either of which can
    // throw on I/O failure. Guarded per the same convention as onCreate.
    try {
        repo_->refs().createBranch(newName.toStdString(), *commitId);
        repo_->refs().deleteBranch(oldName.toStdString());

        auto head = repo_->refs().getHead();
        if (!head.detached && head.value == oldName.toStdString()) {
            repo_->refs().setHeadToBranch(newName.toStdString());
        }
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Rename Branch failed", e.what());
        return;
    }
    refresh();
    emit branchesChanged();
}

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

void BranchManagerPanel::onCheckout() {
    if (!repo_) return;
    QString name = selectedBranchName();
    if (name.isEmpty()) return;

    bool needsForce = false;
    try {
        minigit::checkout::checkoutBranch(*repo_, name.toStdString());
    } catch (const minigit::CheckoutError&) {
        needsForce = true;
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Checkout failed", e.what());
        return;
    }

    if (needsForce) {
        auto answer = QMessageBox::question(this, "Uncommitted Changes",
            "You have uncommitted changes that would be overwritten. Discard them and switch anyway?");
        if (answer != QMessageBox::Yes) return;
        // The brief's reference code calls this force=true retry unguarded,
        // which would let any exception (e.g. filesystem I/O failure during
        // syncWorkingDirToCommit) escape this Qt slot uncaught. Guarded per
        // the Task 19 convention this task's brief explicitly calls out.
        try {
            minigit::checkout::checkoutBranch(*repo_, name.toStdString(), true);
        } catch (const std::exception& e) {
            QMessageBox::critical(this, "Checkout failed", e.what());
            return;
        }
    }

    refresh();
    emit branchesChanged();
}
