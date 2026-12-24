#pragma once
#include "audio/AudioCapture.h"
#include "core/SettingsManager.h"
#include <QProcess>
#include <QThread>
#include <deque>

// ffmpeg захватывает и кодирует экран, сжатый MPEG-TS хранится только в RAM
class Recorder : public QObject {
    Q_OBJECT
public:
    explicit Recorder(QObject* parent = nullptr);
    ~Recorder() override;
    void start(const Settings& s);
    void stop();
    void save();
    void frame(int secondsAgo); // PNG из буфера
    void setAudio(bool system, bool mic) { s_.systemAudio = system; s_.microphone = mic; audio_.set(system, mic); }
    bool active() const { return active_; }
    QString status() const;
signals:
    void message(const QString& text);
private:
    struct Chunk { qint64 ms; QByteArray data; };
    bool detect();
    QStringList args(const QString& enc, bool gpu) const;
    void launch();
    static QString ffmpeg();
    QProcess proc_;
    AudioCapture audio_;
    class QTimer* pump_ = nullptr;
    Settings s_;
    std::deque<Chunk> buf_;
    qint64 bytes_ = 0;
    QString enc_, error_;
    bool gpu_ = false, active_ = false;
};
