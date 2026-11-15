#include <QApplication>
#include <QMainWindow>
#include <QLabel>
#include <QMenuBar>
#include <QMessageBox>
int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QMainWindow window;
    window.setWindowTitle("Temporary Qt regression fixture");
    window.setCentralWidget(new QLabel("Traditional Qt window", &window));
    auto menu = window.menuBar()->addMenu("Menu");
    menu->addAction("Dialog", &window, [&window] {
        QMessageBox::information(&window, "Temporary dialog", "Isolated Qt dialog");
    });
    window.resize(650, 400); window.show(); return app.exec();
}
