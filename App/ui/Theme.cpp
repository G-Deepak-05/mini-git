#include "App/ui/Theme.h"

namespace minigit::ui {

QString stylesheet() {
    return QString(R"(
        QWidget { background-color: %1; color: %2; font-family: -apple-system, "Segoe UI", sans-serif; font-size: 13px; }
        QMainWindow { background-color: %1; }
        QListWidget#Sidebar { background-color: %3; border: none; padding: 8px; }
        QListWidget#Sidebar::item { padding: 10px 12px; border-radius: 6px; }
        QListWidget#Sidebar::item:selected { background-color: %6; color: white; }
        QListWidget#Sidebar::item:hover:!selected { background-color: %4; }
        QFrame#Toolbar { background-color: %3; border-bottom: 1px solid %4; }
        QPushButton { background-color: %6; color: white; border: none; border-radius: 6px; padding: 6px 14px; }
        QPushButton:hover { background-color: %7; }
        QPushButton:disabled { background-color: %4; color: %5; }
        QPushButton#Secondary { background-color: %4; }
        QPushButton#Secondary:hover { background-color: %3; }
        QLineEdit, QTextEdit, QPlainTextEdit { background-color: %3; border: 1px solid %4; border-radius: 6px; padding: 4px; }
        QListWidget { background-color: %1; border: 1px solid %4; border-radius: 6px; }
    )").arg(kBackground, kText, kSurface, kBorder, kTextMuted, kAccent, kAccentHover);
}

} // namespace minigit::ui
