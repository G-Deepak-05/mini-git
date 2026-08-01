#include "App/ui/DiffViewerPanel.h"
#include "App/ui/Theme.h"
#include "Core/Commit.h"
#include "Core/DiffEngine.h"
#include "Core/Tree.h"
#include "Utils/FileUtils.h"
#include <QVBoxLayout>
#include <QFont>
#include <QMessageBox>
#include <filesystem>
#include <map>

namespace {

// Mirrors the private headTreeBlobs() helper in Core/StatusEngine.cpp:
// resolves HEAD's commit -> tree -> flattened path->blob-sha map. Empty
// map if there is no HEAD commit yet (fresh repo with nothing committed).
std::map<std::string, std::string> headTreeBlobs(minigit::Repository& repo) {
    auto commitId = repo.currentCommitId();
    if (!commitId) return {};
    auto obj = repo.objectStore().readObject(*commitId);
    minigit::CommitData data = minigit::Commit::parse(obj.payload);
    return minigit::Tree::flatten(repo.objectStore(), data.tree);
}

} // namespace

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

void DiffViewerPanel::showDiffForPath(QString path, bool staged) {
    if (!repo_) return;
    std::string relPath = path.toStdString();

    // Resolve the "old" and "new" sides of the diff first, without
    // touching any widget state, so the header and body never end up
    // describing two different files if a read throws partway through.
    std::string oldContent;
    std::string newContent;

    try {
        if (staged) {
            // "What's about to be committed": HEAD's blob (old) vs the
            // index's blob (new) for this path.
            auto headBlobs = headTreeBlobs(*repo_);
            auto headIt = headBlobs.find(relPath);
            if (headIt != headBlobs.end()) {
                oldContent = repo_->objectStore().readObject(headIt->second).payload;
            } // else: staged-Added -> old content stays empty

            const auto& entries = repo_->index().entries();
            auto indexIt = entries.find(relPath);
            if (indexIt != entries.end()) {
                newContent = repo_->objectStore().readObject(indexIt->second.sha).payload;
            } // else: staged-Deleted -> new content stays empty
        } else {
            // Working-tree changes not yet staged: index's blob (old,
            // absent for untracked files) vs the on-disk file (new).
            const auto& entries = repo_->index().entries();
            auto it = entries.find(relPath);
            if (it != entries.end()) {
                oldContent = repo_->objectStore().readObject(it->second.sha).payload;
            }

            auto fullPath = repo_->root() / relPath;
            if (std::filesystem::exists(fullPath)) {
                newContent = minigit::fileutils::readFile(fullPath);
            }
        }
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Diff failed", e.what());
        pathLabel_->setText(path + " (failed to load diff)");
        diffView_->setPlainText(QString("Failed to load diff: %1").arg(e.what()));
        return;
    }

    pathLabel_->setText(path);

    auto diff = minigit::diffText(oldContent, newContent);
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
