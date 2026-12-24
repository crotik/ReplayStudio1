#pragma once
#include <QAbstractNativeEventFilter>
#include <QKeySequence>
#include <QObject>

class Hotkeys : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
public:
    Hotkeys();
    ~Hotkeys() override;
    bool set(int id, const QKeySequence& key); // false: занято или не поддерживается
    bool nativeEventFilter(const QByteArray& type, void* msg, qintptr* result) override;
signals:
    void pressed(int id);
};
