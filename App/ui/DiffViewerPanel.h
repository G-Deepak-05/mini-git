#pragma once
#include "Core/Repository.h"
#include <QWidget>
#include <QLabel>
#include <QTextEdit>

class DiffViewerPanel : public QWidget {
    Q_OBJECT
public:
    explicit DiffViewerPanel(QWidget* parent = nullptr);
    void setRepository(minigit::Repository* repo);

public slots:
    void showDiffForPath(QString path, bool staged);

private:
    minigit::Repository* repo_ = nullptr;
    QLabel* pathLabel_ = nullptr;
    QTextEdit* diffView_ = nullptr;
};
