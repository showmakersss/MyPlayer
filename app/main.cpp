#include <QApplication>
#include <QWidget>

int main(int argc, char *argv[]){
    QApplication app(argc, argv);
    //一个应用程序对象

    //创建一个窗口
    QWidget QWindow;

    QWindow.setWindowTitle("MyPlayer");

    QWindow.resize(960,540);

    QWindow.show();

    return app.exec();

}