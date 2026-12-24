#pragma once
#include "capture/Recorder.h"
#include "core/SettingsManager.h"
#include "hotkeys/Hotkeys.h"
#include <QMainWindow>

class TrayManager;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(SettingsManager& manager, TrayManager& tray);
protected:
    void closeEvent(QCloseEvent* e) override;
private:
    QWidget* settingsPage();
    QWidget* homePage();
    void screenshot();
    void applyHotkeys();
    void autoPause();
    bool autoPaused_ = false;
    Recorder recorder_;
    Hotkeys hotkeys_;
    SettingsManager& manager_;
    TrayManager& tray_;
    Settings settings_;
};
