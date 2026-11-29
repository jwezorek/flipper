#include "main_window.hpp"
#include <QApplication>


int main(int argc, char *argv[]) {

    QApplication app(argc, argv);
    
    const QString path = QStringLiteral(FLIPPER_DEFAULT_LEVELS);
    jw::main_window window(jw::from_json(path.toStdString()), nullptr, path);
    window.show();

    return app.exec();
}
