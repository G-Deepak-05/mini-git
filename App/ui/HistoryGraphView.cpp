#include "App/ui/HistoryGraphView.h"
#include "App/ui/Theme.h"
#include <QPainter>
#include <QMouseEvent>

HistoryGraphView::HistoryGraphView(QWidget* parent) : QWidget(parent) {
    setMinimumWidth(320);
}

void HistoryGraphView::setRepository(minigit::Repository* repo) {
    repo_ = repo;
    refresh();
}

void HistoryGraphView::refresh() {
    commits_ = repo_ ? repo_->log() : std::vector<minigit::CommitInfo>{};
    selectedRow_ = -1;
    updateGeometry();
    update();
}

QSize HistoryGraphView::sizeHint() const {
    return QSize(400, static_cast<int>(commits_.size()) * kRowHeight + 40);
}

int HistoryGraphView::rowAt(int y) const {
    // Node centers are drawn at centerY(r) = kRowHeight/2 + r*kRowHeight (see
    // paintEvent). A plain y / kRowHeight bucket therefore has boundaries at
    // r*kRowHeight, i.e. the midpoint between consecutive node centers, so
    // each row's clickable band [r*kRowHeight, (r+1)*kRowHeight) is centered
    // on that row's own node -- covering its message text above the node and
    // the node itself. (Subtracting kRowHeight/2 before dividing, as an
    // earlier version did, shifts the bucket boundaries onto the node
    // centers themselves and misattributes clicks on a row's own message
    // text, or the top half of its node, to the row above.)
    int row = y / kRowHeight;
    if (row < 0 || row >= static_cast<int>(commits_.size())) return -1;
    return row;
}

void HistoryGraphView::mousePressEvent(QMouseEvent* event) {
    int row = rowAt(event->position().y());
    if (row < 0) return;
    selectedRow_ = row;
    update();
    emit commitSelected(QString::fromStdString(commits_[row].id));
}

void HistoryGraphView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), QColor(minigit::ui::kBackground));

    if (commits_.empty()) {
        painter.setPen(QColor(minigit::ui::kTextMuted));
        painter.drawText(rect(), Qt::AlignCenter, "No commits yet");
        return;
    }

    int centerY = kRowHeight / 2;
    if (commits_.size() > 1) {
        painter.setPen(QPen(QColor(minigit::ui::kBorder), 2));
        painter.drawLine(kNodeX, centerY, kNodeX,
                          centerY + static_cast<int>(commits_.size() - 1) * kRowHeight);
    }

    for (size_t i = 0; i < commits_.size(); ++i) {
        int y = centerY + static_cast<int>(i) * kRowHeight;
        bool selected = static_cast<int>(i) == selectedRow_;

        painter.setBrush(QColor(selected ? minigit::ui::kAccentHover : minigit::ui::kAccent));
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPoint(kNodeX, y), kNodeRadius, kNodeRadius);

        painter.setPen(QColor(minigit::ui::kText));
        QFont bold = painter.font();
        bold.setBold(true);
        painter.setFont(bold);
        painter.drawText(kNodeX + 24, y - 6, QString::fromStdString(commits_[i].message));

        painter.setPen(QColor(minigit::ui::kTextMuted));
        QFont regular = painter.font();
        regular.setBold(false);
        painter.setFont(regular);
        QString meta = QString("%1 <%2> · %3")
                           .arg(QString::fromStdString(commits_[i].authorName))
                           .arg(QString::fromStdString(commits_[i].authorEmail))
                           .arg(commits_[i].timestamp);
        painter.drawText(kNodeX + 24, y + 12, meta);
    }
}
