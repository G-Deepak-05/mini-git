#include "App/ui/DiffViewerPanel.h"
#include "App/ui/Theme.h"
#include "Core/DiffEngine.h"
#include "Utils/FileUtils.h"
#include <QVBoxLayout>
#include <QFont>
#include <QMessageBox>
#include <filesystem>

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

void DiffViewerPanel::showDiffForPath(QString path) {
    if (!repo_) return;
    pathLabel_->setText(path);
    std::string relPath = path.toStdString();

    std::string indexContent;
    const auto& entries = repo_->index().entries();
    auto it = entries.find(relPath);
    if (it != entries.end()) {
        try {
            indexContent = repo_->objectStore().readObject(it->second.sha).payload;
        } catch (const std::exception& e) {
            QMessageBox::critical(this, "Diff failed", e.what());
            return;
        }
    }

    auto fullPath = repo_->root() / relPath;
    std::string workingContent;
    if (std::filesystem::exists(fullPath)) {
        try {
            workingContent = minigit::fileutils::readFile(fullPath);
        } catch (const std::exception& e) {
            QMessageBox::critical(this, "Diff failed", e.what());
            return;
        }
    }

    auto diff = minigit::diffText(indexContent, workingContent);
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
