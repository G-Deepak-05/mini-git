#include "App/ui/MainWindow.h"
#include "App/ui/Theme.h"
#include <QApplication>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    app.setStyleSheet(minigit::ui::stylesheet());

    MainWindow window;
    window.show();

    return app.exec();
}
