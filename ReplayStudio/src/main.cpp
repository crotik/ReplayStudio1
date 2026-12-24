#include "core/Logger.h"
#include "core/SettingsManager.h"
#include "tray/TrayManager.h"
#include "ui/MainWindow.h"
#include <QApplication>
#include <QDir>
#include <QLockFile>
#include <QMessageBox>
#include <QStandardPaths>
#include <QStyle>
#include <QStyleFactory>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("ReplayStudio");
    QApplication::setQuitOnLastWindowClosed(false);
    Logger::install();

    const QString data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(data);
    QLockFile lock(data + "/app.lock");
    if (!lock.tryLock(100)) {
        QMessageBox::information(nullptr, "Replay Studio", "Программа уже запущена (см. трей).");
        return 0;
    }

    app.setStyle(QStyleFactory::create("Fusion"));
    QPalette p;
    const QColor bg(24, 25, 29), panel(33, 35, 40), text(230, 230, 235);
    for (auto role : {QPalette::Window, QPalette::AlternateBase}) p.setColor(role, bg);
    for (auto role : {QPalette::Base, QPalette::Button}) p.setColor(role, panel);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(role, text);
    p.setColor(QPalette::Highlight, QColor(90, 120, 255));
    app.setPalette(p);

    SettingsManager settings(data + "/config.json");
    TrayManager tray(app.style()->standardIcon(QStyle::SP_MediaPlay));
    MainWindow window(settings, tray);
    QObject::connect(&tray, &TrayManager::showRequested, &window, [&] {
        window.showNormal();
        window.raise();
        window.activateWindow();
    });
    QObject::connect(&tray, &TrayManager::quitRequested, &app, &QApplication::quit);
    window.show();
    qInfo("Replay Studio запущен");
    return app.exec();
}
