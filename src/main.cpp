#include "mainwindow.h"
#include <QApplication>
int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName("室内环境监测与智能调节系统");
    MainWindow w;
    w.show();
    return app.exec();
}
