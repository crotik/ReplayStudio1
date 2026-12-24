#include "tray/TrayManager.h"

TrayManager::TrayManager(const QIcon& icon, QObject* parent) : QObject(parent), tray_(icon) {
    menu_.addAction("Открыть", this, &TrayManager::showRequested);
    menu_.addSeparator();
    menu_.addAction("Выход", this, &TrayManager::quitRequested);
    tray_.setContextMenu(&menu_);
    tray_.setToolTip("Replay Studio");
    connect(&tray_, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::Trigger || r == QSystemTrayIcon::DoubleClick) emit showRequested();
    });
    tray_.show();
}

bool TrayManager::available() const { return QSystemTrayIcon::isSystemTrayAvailable(); }
