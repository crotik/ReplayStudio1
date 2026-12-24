#pragma once
#include <QStringList>

struct Settings {
    int bufferSeconds = 300;
    int fps = 60;
    QString resolution = "original"; // original | 1080p | 720p
    QString codec = "h264";          // h264 | h265
    int bitrateMbps = 15;
    QString quality = "balanced";    // performance | balanced | quality
    QString saveDir;
    bool minimizeToTray = true;
    QString keySave = "Ctrl+Alt+S";
    QString keyShot = "Ctrl+Alt+P";
    bool systemAudio = true;
    bool microphone = false;
    int monitor = 0;
    // старт/стоп, повтор+скриншот, микрофон, звук системы, папка
    QStringList extraKeys{"Ctrl+Alt+R", "Ctrl+Alt+B", "Ctrl+Alt+M", "Ctrl+Alt+A", "Ctrl+Alt+O"};
    int idleMinutes = 0;
    QString blacklist; // имена .exe через запятую
};

class SettingsManager {
public:
    explicit SettingsManager(QString path);
    Settings load() const;
    bool save(const Settings& s) const;
private:
    QString path_;
};
