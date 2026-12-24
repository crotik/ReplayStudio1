#pragma once
#include <QMenu>
#include <QSystemTrayIcon>

class TrayManager : public QObject {
    Q_OBJECT
public:
    explicit TrayManager(const QIcon& icon, QObject* parent = nullptr);
    bool available() const;
signals:
    void showRequested();
    void quitRequested();
private:
    QMenu menu_;
    QSystemTrayIcon tray_;
};
