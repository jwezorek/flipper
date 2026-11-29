#include "main_window.hpp"
#include <QApplication>


int main(int argc, char *argv[]) {

    QApplication app(argc, argv);
    
    jw::main_window window(jw::from_json("D:\\work\\flipper\\levels\\test.json"));
    window.show();

    return app.exec();
}
