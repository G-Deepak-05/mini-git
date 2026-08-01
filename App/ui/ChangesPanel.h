#pragma once
#include "Core/Repository.h"
#include <QWidget>
#include <QListWidget>
#include <QTextEdit>
#include <QPushButton>

class ChangesPanel : public QWidget {
    Q_OBJECT
public:
    explicit ChangesPanel(QWidget* parent = nullptr);

    void setRepository(minigit::Repository* repo);
    void refresh();

signals:
    void filePicked(QString path, bool staged);
    void changesCommitted();

private slots:
    void onStageSelected();
    void onDiscardSelected();
    void onCommitClicked();
    void onUnstagedItemClicked(QListWidgetItem* item);
    void onStagedItemClicked(QListWidgetItem* item);

private:
    void updateCommitButtonState();
    void animateStaging(QListWidgetItem* item);
    void pulseCommitButton();

    minigit::Repository* repo_ = nullptr;
    QListWidget* stagedList_ = nullptr;
    QListWidget* unstagedList_ = nullptr;
    QTextEdit* messageEdit_ = nullptr;
    QPushButton* commitButton_ = nullptr;
    QPushButton* stageButton_ = nullptr;
    QPushButton* discardButton_ = nullptr;
};
