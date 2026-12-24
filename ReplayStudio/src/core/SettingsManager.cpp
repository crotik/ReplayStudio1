#include "core/SettingsManager.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <algorithm>

SettingsManager::SettingsManager(QString path) : path_(std::move(path)) {}

static QString oneOf(const QJsonValue& v, const QStringList& allowed, const QString& def) {
    return allowed.contains(v.toString()) ? v.toString() : def;
}

Settings SettingsManager::load() const {
    Settings s;
    s.saveDir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) + "/ReplayStudio";
    QFile f(path_);
    if (!f.open(QIODevice::ReadOnly)) return s;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject()) {
        qWarning("config.json повреждён, копия сохранена как .bad");
        QFile::remove(path_ + ".bad");
        QFile::copy(path_, path_ + ".bad");
        return s;
    }
    const QJsonObject o = doc.object();
    s.bufferSeconds = std::clamp(o["bufferSeconds"].toInt(s.bufferSeconds), 60, 600);
    s.fps = o["fps"].toInt(s.fps) == 30 ? 30 : 60;
    s.resolution = oneOf(o["resolution"], {"original", "1080p", "720p"}, s.resolution);
    s.codec = oneOf(o["codec"], {"h264", "h265"}, s.codec);
    s.bitrateMbps = std::clamp(o["bitrateMbps"].toInt(s.bitrateMbps), 5, 30);
    s.quality = oneOf(o["quality"], {"performance", "balanced", "quality"}, s.quality);
    s.saveDir = o["saveDir"].toString(s.saveDir);
    s.minimizeToTray = o["minimizeToTray"].toBool(s.minimizeToTray);
    s.keySave = o["keySave"].toString(s.keySave);
    s.keyShot = o["keyShot"].toString(s.keyShot);
    s.systemAudio = o["systemAudio"].toBool(true);
    s.microphone = o["microphone"].toBool(false);
    s.monitor = std::clamp(o["monitor"].toInt(0), 0, 7);
    const QStringList keys = o["extraKeys"].toVariant().toStringList();
    if (keys.size() == s.extraKeys.size()) s.extraKeys = keys;
    s.idleMinutes = std::clamp(o["idleMinutes"].toInt(0), 0, 120);
    s.blacklist = o["blacklist"].toString();
    return s;
}

bool SettingsManager::save(const Settings& s) const {
    QDir().mkpath(QFileInfo(path_).absolutePath());
    const QJsonObject o{{"version", 5}, {"extraKeys", QJsonArray::fromStringList(s.extraKeys)},
        {"idleMinutes", s.idleMinutes}, {"blacklist", s.blacklist}, {"monitor", s.monitor}, {"systemAudio", s.systemAudio}, {"microphone", s.microphone}, {"keySave", s.keySave}, {"keyShot", s.keyShot}, {"bufferSeconds", s.bufferSeconds}, {"fps", s.fps},
        {"resolution", s.resolution}, {"codec", s.codec}, {"bitrateMbps", s.bitrateMbps},
        {"quality", s.quality}, {"saveDir", s.saveDir}, {"minimizeToTray", s.minimizeToTray}};
    QSaveFile f(path_); // атомарная запись
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(o).toJson());
    return f.commit();
}
