#pragma once
#include "Core/Repository.h"
#include <QWidget>
#include <QListWidget>

class BranchManagerPanel : public QWidget {
    Q_OBJECT
public:
    explicit BranchManagerPanel(QWidget* parent = nullptr);

    void setRepository(minigit::Repository* repo);
    void refresh();

signals:
    void branchesChanged();

private slots:
    void onCreate();
    void onDelete();
    void onRename();
    void onCheckout();
    void onMerge();

private:
    QString selectedBranchName() const;

    minigit::Repository* repo_ = nullptr;
    QListWidget* list_ = nullptr;
};
