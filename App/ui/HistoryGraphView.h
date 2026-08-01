#pragma once
#include "Core/Repository.h"
#include <QWidget>
#include <QVariantAnimation>
#include <vector>

class HistoryGraphView : public QWidget {
    Q_OBJECT
public:
    explicit HistoryGraphView(QWidget* parent = nullptr);

    void setRepository(minigit::Repository* repo);
    void refresh();

signals:
    void commitSelected(QString commitId);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    QSize sizeHint() const override;

private:
    int rowAt(int y) const;

    minigit::Repository* repo_ = nullptr;
    std::vector<minigit::CommitInfo> commits_;
    int selectedRow_ = -1;
    static constexpr int kRowHeight = 56;
    static constexpr int kNodeX = 32;
    static constexpr int kNodeRadius = 6;

    qreal newestNodeAppear_ = 1.0;
    QVariantAnimation* nodeAppearAnim_ = nullptr;
};
