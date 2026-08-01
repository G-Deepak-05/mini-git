#include "App/ui/ChangesPanel.h"
#include "App/ui/Theme.h"
#include "Core/StatusEngine.h"
#include "Utils/FileUtils.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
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
    try {
        repo_->commit(messageEdit_->toPlainText().toStdString(), name, email);
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Commit failed", e.what());
        return;
    }
    messageEdit_->clear();
    refresh();
    emit changesCommitted();
}

void ChangesPanel::onUnstagedItemClicked(QListWidgetItem* item) {
    emit filePicked(item->data(Qt::UserRole).toString(), false);
}

void ChangesPanel::onStagedItemClicked(QListWidgetItem* item) {
    emit filePicked(item->data(Qt::UserRole).toString(), true);
}

void ChangesPanel::updateCommitButtonState() {
    bool canCommit = repo_ && stagedList_->count() > 0 && !messageEdit_->toPlainText().trimmed().isEmpty();
    commitButton_->setEnabled(canCommit);
}
