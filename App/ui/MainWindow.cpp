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
    toolbarLayout->addWidget(repoPathLabel_);
    toolbarLayout->addWidget(branchLabel_);
    toolbarLayout->addStretch();
    toolbarLayout->addWidget(initBtn);
    toolbarLayout->addWidget(openBtn);
    connect(initBtn, &QPushButton::clicked, this, &MainWindow::onInitRepository);
    connect(openBtn, &QPushButton::clicked, this, &MainWindow::onOpenRepository);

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
    connect(branchesPage_, &BranchManagerPanel::branchesChanged, this, &MainWindow::refreshAll);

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
