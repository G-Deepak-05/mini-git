#include "App/ui/MainWindow.h"
#include "App/ui/Theme.h"
#include "Utils/FileUtils.h"
#include <QFileDialog>
#include <QFrame>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QPushButton>
#include <QLineEdit>
#include <QFormLayout>
#include <QMessageBox>
#include <QGraphicsOpacityEffect>
#include <QTimer>
#include <QEasingCurve>
#include <QParallelAnimationGroup>

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    buildUi();
    setWindowTitle("Mini Git Desktop");
    resize(1180, 760);
}

void MainWindow::buildUi() {
    auto* central = new QWidget(this);
    auto* rootLayout = new QVBoxLayout(central);
    rootLayout->setContentsMargins(0, 0, 0, 0);
    rootLayout->setSpacing(0);

    auto* toolbar = new QFrame(central);
    toolbar->setObjectName("Toolbar");
    auto* toolbarLayout = new QHBoxLayout(toolbar);
    repoPathLabel_ = new QLabel("No repository open", toolbar);
    branchLabel_ = new QLabel("", toolbar);
    auto* initBtn = new QPushButton("Initialize Repository", toolbar);
    auto* openBtn = new QPushButton("Open Repository", toolbar);
    initBtn->setObjectName("Secondary");
    openBtn->setObjectName("Secondary");

    syncStatusLabel_ = new QLabel("", toolbar);
    syncStatusLabel_->setVisible(false);
    syncProgress_ = new QProgressBar(toolbar);
    syncProgress_->setFixedWidth(120);
    syncProgress_->setTextVisible(false);
    syncProgress_->setVisible(false);
    pushButton_ = new QPushButton("Push", toolbar);
    pullButton_ = new QPushButton("Pull", toolbar);
    pushButton_->setObjectName("Secondary");
    pullButton_->setObjectName("Secondary");

    toolbarLayout->addWidget(repoPathLabel_);
    toolbarLayout->addWidget(branchLabel_);
    toolbarLayout->addStretch();
    toolbarLayout->addWidget(syncStatusLabel_);
    toolbarLayout->addWidget(syncProgress_);
    toolbarLayout->addWidget(pullButton_);
    toolbarLayout->addWidget(pushButton_);
    toolbarLayout->addWidget(initBtn);
    toolbarLayout->addWidget(openBtn);
    connect(initBtn, &QPushButton::clicked, this, &MainWindow::onInitRepository);
    connect(openBtn, &QPushButton::clicked, this, &MainWindow::onOpenRepository);
    connect(pushButton_, &QPushButton::clicked, this, &MainWindow::onPush);
    connect(pullButton_, &QPushButton::clicked, this, &MainWindow::onPull);

    auto* body = new QWidget(central);
    auto* bodyLayout = new QHBoxLayout(body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);

    nav_ = new QListWidget(body);
    nav_->setObjectName("Sidebar");
    nav_->setFixedWidth(180);
    nav_->addItems({"Dashboard", "Changes", "History", "Branches", "Settings"});
    connect(nav_, &QListWidget::currentRowChanged, this, &MainWindow::onNavChanged);

    pages_ = new QStackedWidget(body);

    dashboardPage_ = new QWidget();
    auto* dashLayout = new QFormLayout(dashboardPage_);
    dashRepoValue_ = new QLabel("-");
    dashBranchValue_ = new QLabel("-");
    dashCommitValue_ = new QLabel("-");
    dashCountValue_ = new QLabel("-");
    dashLayout->addRow("Repository:", dashRepoValue_);
    dashLayout->addRow("Current Branch:", dashBranchValue_);
    dashLayout->addRow("Last Commit:", dashCommitValue_);
    dashLayout->addRow("Commit Count:", dashCountValue_);

    changesPage_ = new ChangesPanel();
    connect(changesPage_, &ChangesPanel::changesCommitted, this, &MainWindow::refreshAll);
    historyPage_ = new HistoryGraphView();
    branchesPage_ = new BranchManagerPanel();
    connect(branchesPage_, &BranchManagerPanel::branchesChanged, this, &MainWindow::onBranchesChangedWithCrossfade);

    settingsPage_ = new QWidget();
    auto* settingsLayout = new QFormLayout(settingsPage_);
    auto* nameEdit = new QLineEdit(settingsPage_);
    auto* emailEdit = new QLineEdit(settingsPage_);
    auto* saveBtn = new QPushButton("Save", settingsPage_);
    settingsLayout->addRow("User name:", nameEdit);
    settingsLayout->addRow("Email:", emailEdit);
    settingsLayout->addRow(saveBtn);
    connect(saveBtn, &QPushButton::clicked, this, [this, nameEdit, emailEdit]() {
        if (!repo_) return;
        auto configPath = repo_->minigitDir() / "config";
        std::string content = "user.name=" + nameEdit->text().toStdString() +
                               "\nuser.email=" + emailEdit->text().toStdString() +
                               "\ncore.defaultBranch=main\n";
        minigit::fileutils::writeFile(configPath, content);
        QMessageBox::information(this, "Settings", "Saved.");
    });

    pages_->addWidget(dashboardPage_);

    changesSplitter_ = new QSplitter(Qt::Horizontal);
    changesSplitter_->addWidget(changesPage_);
    diffViewerPage_ = new DiffViewerPanel();
    changesSplitter_->addWidget(diffViewerPage_);
    changesSplitter_->setStretchFactor(0, 1);
    changesSplitter_->setStretchFactor(1, 2);
    connect(changesPage_, &ChangesPanel::filePicked, diffViewerPage_, &DiffViewerPanel::showDiffForPath);
    pages_->addWidget(changesSplitter_);

    pages_->addWidget(historyPage_);
    pages_->addWidget(branchesPage_);
    pages_->addWidget(settingsPage_);

    bodyLayout->addWidget(nav_);
    bodyLayout->addWidget(pages_, 1);
    body->setLayout(bodyLayout);

    rootLayout->addWidget(toolbar);
    rootLayout->addWidget(body, 1);
    central->setLayout(rootLayout);
    setCentralWidget(central);

    nav_->setCurrentRow(0);
}

void MainWindow::setRepository(minigit::Repository repo) {
    repo_ = std::make_unique<minigit::Repository>(std::move(repo));
    repoPathLabel_->setText(QString::fromStdString(repo_->root().string()));
    refreshAll();
}

void MainWindow::onInitRepository() {
    QString dir = QFileDialog::getExistingDirectory(this, "Choose a folder to initialize");
    if (dir.isEmpty()) return;
    try {
        setRepository(minigit::Repository::init(dir.toStdString()));
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Initialize failed", e.what());
    }
}

void MainWindow::onOpenRepository() {
    QString dir = QFileDialog::getExistingDirectory(this, "Choose an existing Mini Git repository");
    if (dir.isEmpty()) return;
    try {
        setRepository(minigit::Repository::open(dir.toStdString()));
    } catch (const std::exception& e) {
        QMessageBox::critical(this, "Open failed", e.what());
    }
}

void MainWindow::onNavChanged(int row) {
    pages_->setCurrentIndex(row);
}

minigit::Repository* MainWindow::currentRepository() {
    return repo_.get();
}

void MainWindow::refreshBranchLabel() {
    if (!repo_) { branchLabel_->setText(""); return; }
    auto head = repo_->refs().getHead();
    branchLabel_->setText(head.detached
        ? QString("detached @ %1").arg(QString::fromStdString(head.value).left(8))
        : QString("on %1").arg(QString::fromStdString(head.value)));
}

void MainWindow::refreshDashboard() {
    if (!repo_) return;
    dashRepoValue_->setText(QString::fromStdString(repo_->root().filename().string()));
    auto head = repo_->refs().getHead();
    dashBranchValue_->setText(head.detached ? "(detached)" : QString::fromStdString(head.value));
    auto log = repo_->log();
    dashCountValue_->setText(QString::number(log.size()));
    dashCommitValue_->setText(log.empty() ? "(none)" : QString::fromStdString(log.front().message));
}

void MainWindow::refreshAll() {
    refreshBranchLabel();
    refreshDashboard();
    changesPage_->setRepository(repo_.get());
    historyPage_->setRepository(repo_.get());
    branchesPage_->setRepository(repo_.get());
    diffViewerPage_->setRepository(repo_.get());
}

void MainWindow::runStubSync(const QString& label) {
    pushButton_->setEnabled(false);
    pullButton_->setEnabled(false);
    syncProgress_->setValue(0);
    syncProgress_->setVisible(true);
    syncStatusLabel_->setText(label + "...");
    syncStatusLabel_->setVisible(true);

    auto* progressAnim = new QPropertyAnimation(syncProgress_, "value", this);
    progressAnim->setDuration(900);
    progressAnim->setStartValue(0);
    progressAnim->setEndValue(100);
    progressAnim->setEasingCurve(QEasingCurve::OutCubic);

    connect(progressAnim, &QPropertyAnimation::finished, this, [this, label]() {
        syncStatusLabel_->setText(label + " complete");
        // Note: pushButton_/pullButton_ stay disabled here — re-enabling happens
        // only once the fade-out below fully completes, so the buttons are
        // unclickable for the ENTIRE sync lifecycle (progress fill -> delay ->
        // fade out), not just the ~900ms progress-fill phase. This closes the
        // race window where a second click during the delay/fade tail could
        // start an overlapping runStubSync() against the same widgets.

        auto* labelEffect = new QGraphicsOpacityEffect(syncStatusLabel_);
        syncStatusLabel_->setGraphicsEffect(labelEffect);
        auto* labelFade = new QPropertyAnimation(labelEffect, "opacity");
        labelFade->setDuration(1200);
        labelFade->setStartValue(1.0);
        labelFade->setEndValue(0.0);

        auto* progressEffect = new QGraphicsOpacityEffect(syncProgress_);
        syncProgress_->setGraphicsEffect(progressEffect);
        auto* progressFade = new QPropertyAnimation(progressEffect, "opacity");
        progressFade->setDuration(1200);
        progressFade->setStartValue(1.0);
        progressFade->setEndValue(0.0);

        auto* fadeGroup = new QParallelAnimationGroup(this);
        fadeGroup->addAnimation(labelFade);
        fadeGroup->addAnimation(progressFade);

        connect(fadeGroup, &QParallelAnimationGroup::finished, this, [this]() {
            syncProgress_->setVisible(false);
            syncStatusLabel_->setVisible(false);
            pushButton_->setEnabled(true);
            pullButton_->setEnabled(true);
        });
        QTimer::singleShot(600, this, [fadeGroup]() {
            fadeGroup->start(QAbstractAnimation::DeleteWhenStopped);
        });
    });

    progressAnim->start(QAbstractAnimation::DeleteWhenStopped);
}

void MainWindow::onPush() { runStubSync("Push"); }
void MainWindow::onPull() { runStubSync("Pull"); }

void MainWindow::onBranchesChangedWithCrossfade() {
    auto* effect = new QGraphicsOpacityEffect(changesSplitter_);
    changesSplitter_->setGraphicsEffect(effect);

    auto* fadeOut = new QPropertyAnimation(effect, "opacity", this);
    fadeOut->setDuration(150);
    fadeOut->setStartValue(1.0);
    fadeOut->setEndValue(0.0);

    // changesSplitter_'s graphics effect is shared mutable state: a second
    // branch checkout while this crossfade is still in flight would call
    // setGraphicsEffect() again below, replacing (and destroying) `effect`.
    // Guard every continuation by identity against the splitter's *current*
    // effect so a superseded fadeOut/fadeIn chain becomes a no-op instead of
    // calling refreshAll() twice or clobbering the newer crossfade's effect.
    connect(fadeOut, &QPropertyAnimation::finished, this, [this, effect]() {
        if (changesSplitter_->graphicsEffect() != effect) return;
        refreshAll();
        auto* fadeIn = new QPropertyAnimation(effect, "opacity", this);
        fadeIn->setDuration(200);
        fadeIn->setStartValue(0.0);
        fadeIn->setEndValue(1.0);
        connect(fadeIn, &QPropertyAnimation::finished, this, [this, effect]() {
            if (changesSplitter_->graphicsEffect() == effect) {
                changesSplitter_->setGraphicsEffect(nullptr);
            }
        });
        fadeIn->start(QAbstractAnimation::DeleteWhenStopped);
    });
    fadeOut->start(QAbstractAnimation::DeleteWhenStopped);
}
