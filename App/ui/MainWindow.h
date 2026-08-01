#pragma once
#include "Core/Repository.h"
#include "App/ui/ChangesPanel.h"
#include "App/ui/HistoryGraphView.h"
#include "App/ui/BranchManagerPanel.h"
#include "App/ui/DiffViewerPanel.h"
#include <QMainWindow>
#include <QLabel>
#include <QListWidget>
#include <QStackedWidget>
#include <QSplitter>
#include <QPushButton>
#include <QProgressBar>
#include <QPropertyAnimation>
#include <memory>
#include <optional>

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);

    minigit::Repository* currentRepository();
    void refreshAll();

private slots:
    void onInitRepository();
    void onOpenRepository();
    void onNavChanged(int row);
    void onPush();
    void onPull();
    void onBranchesChangedWithCrossfade();

private:
    void buildUi();
    void setRepository(minigit::Repository repo);
    void refreshDashboard();
    void refreshBranchLabel();
    void runStubSync(const QString& label);

    std::unique_ptr<minigit::Repository> repo_;

    QListWidget* nav_ = nullptr;
    QStackedWidget* pages_ = nullptr;
    QLabel* branchLabel_ = nullptr;
    QLabel* repoPathLabel_ = nullptr;

    // Dashboard page widgets
    QWidget* dashboardPage_ = nullptr;
    QLabel* dashRepoValue_ = nullptr;
    QLabel* dashBranchValue_ = nullptr;
    QLabel* dashCommitValue_ = nullptr;
    QLabel* dashCountValue_ = nullptr;

    // Placeholder pages replaced by Tasks 19/20/21
    ChangesPanel* changesPage_ = nullptr;
    HistoryGraphView* historyPage_ = nullptr;
    BranchManagerPanel* branchesPage_ = nullptr;
    QWidget* settingsPage_ = nullptr;

    // Changes + diff viewer split, added by Task 22
    QSplitter* changesSplitter_ = nullptr;
    DiffViewerPanel* diffViewerPage_ = nullptr;

    // Push/Pull stub sync, added by Task 23
    QPushButton* pushButton_ = nullptr;
    QPushButton* pullButton_ = nullptr;
    QProgressBar* syncProgress_ = nullptr;
    QLabel* syncStatusLabel_ = nullptr;
};
