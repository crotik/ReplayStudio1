#include "hotkeys/Hotkeys.h"
#include <QCoreApplication>
#ifdef Q_OS_WIN
#include <windows.h>
#endif

Hotkeys::Hotkeys() { qApp->installNativeEventFilter(this); }
Hotkeys::~Hotkeys() { set(1, {}); set(2, {}); }

bool Hotkeys::set(int id, const QKeySequence& key) {
#ifdef Q_OS_WIN
    UnregisterHotKey(nullptr, id);
    if (key.isEmpty()) return true;
    const int k = key[0].key();
    const auto m = key[0].keyboardModifiers();
    UINT vk = 0;
    if (k >= Qt::Key_F1 && k <= Qt::Key_F24) vk = VK_F1 + (k - Qt::Key_F1);
    else if ((k >= Qt::Key_A && k <= Qt::Key_Z) || (k >= Qt::Key_0 && k <= Qt::Key_9)) vk = k;
    else return false;
    UINT mods = MOD_NOREPEAT;
    if (m & Qt::ControlModifier) mods |= MOD_CONTROL;
    if (m & Qt::AltModifier) mods |= MOD_ALT;
    if (m & Qt::ShiftModifier) mods |= MOD_SHIFT;
    if (m & Qt::MetaModifier) mods |= MOD_WIN;
    return RegisterHotKey(nullptr, id, mods, vk);
#else
    Q_UNUSED(id); Q_UNUSED(key);
    return true;
#endif
}

bool Hotkeys::nativeEventFilter(const QByteArray&, void* msg, qintptr*) {
#ifdef Q_OS_WIN
    const MSG* m = static_cast<MSG*>(msg);
    if (m->message == WM_HOTKEY) { emit pressed(int(m->wParam)); return true; }
#else
    Q_UNUSED(msg);
#endif
    return false;
}
