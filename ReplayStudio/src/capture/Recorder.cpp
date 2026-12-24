#include "capture/Recorder.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QTimer>

static qint64 now() {
    static QElapsedTimer t = [] { QElapsedTimer x; x.start(); return x; }();
    return t.elapsed();
}

QString Recorder::ffmpeg() {
    const QString local = QCoreApplication::applicationDirPath() + "/ffmpeg.exe";
    return QFile::exists(local) ? local : QStringLiteral("ffmpeg");
}

Recorder::Recorder(QObject* parent) : QObject(parent) {
    pump_ = new QTimer(this);
    connect(pump_, &QTimer::timeout, this, [this] {
        if (proc_.state() != QProcess::Running) return;
        const auto pcm = audio_.pull();
        if (!pcm.empty() && proc_.bytesToWrite() < 4'000'000)
            proc_.write(reinterpret_cast<const char*>(pcm.data()), qint64(pcm.size() * sizeof(float)));
    });
    connect(&proc_, &QProcess::readyReadStandardOutput, this, [this] {
        const QByteArray d = proc_.readAllStandardOutput();
        if (d.isEmpty()) return;
        buf_.push_back({now(), d});
        bytes_ += d.size();
        const qint64 limit = 4LL << 30;
        while (!buf_.empty() && (bytes_ > limit || now() - buf_.front().ms > s_.bufferSeconds * 1000LL)) {
            bytes_ -= buf_.front().data.size();
            buf_.pop_front();
        }
    });
    connect(&proc_, &QProcess::readyReadStandardError, this, [this] {
        error_ = QString::fromUtf8(proc_.readAllStandardError()).right(300);
        qWarning().noquote() << error_;
    });
    // потеря захвата (блокировка, смена разрешения): перезапуск
    connect(&proc_, &QProcess::finished, this, [this] {
        if (!active_) return;
        emit message("Захват прерван, перезапуск… " + error_);
        QTimer::singleShot(3000, this, [this] {
            if (active_ && proc_.state() == QProcess::NotRunning) launch();
        });
    });
}

Recorder::~Recorder() {
    stop();
    for (auto* t : findChildren<QThread*>()) t->wait();
}

QStringList Recorder::args(const QString& enc, bool gpu) const {
    QString src = QString("ddagrab=framerate=%1:output_idx=%2").arg(s_.fps).arg(s_.monitor);
    if (!gpu) src += ",hwdownload,format=bgra";
    QStringList a{"-hide_banner", "-loglevel", "error", "-f", "lavfi", "-i", src};
    QStringList vf;
    if (s_.resolution != "original") vf << "scale=-2:" + s_.resolution.chopped(1);
    if (enc.endsWith("qsv")) vf << "format=nv12";
    if (enc.startsWith("lib")) vf << "format=yuv420p";
    if (!vf.isEmpty()) a << "-vf" << vf.join(',');
    const int q = s_.quality == "performance" ? 0 : s_.quality == "balanced" ? 1 : 2;
    a << "-c:v" << enc << "-preset";
    if (enc.endsWith("nvenc")) a << QStringList{"p1", "p4", "p6"}[q];
    else if (enc.endsWith("qsv")) a << QStringList{"veryfast", "medium", "slower"}[q];
    else a << "ultrafast";
    const QString rate = QString::number(s_.bitrateMbps) + "M";
    a << "-b:v" << rate << "-maxrate" << rate << "-bufsize" << rate << "-g" << QString::number(s_.fps);
    return a;
}

bool Recorder::detect() {
    const bool h265 = s_.codec == "h265";
    const QString nv = h265 ? "hevc_nvenc" : "h264_nvenc";
    const QList<std::pair<QString, bool>> list{{nv, true}, {nv, false},
        {h265 ? "hevc_qsv" : "h264_qsv", false}, {h265 ? "libx265" : "libx264", false}};
    for (const auto& [enc, gpu] : list) {
        if (gpu && s_.resolution != "original") continue;
        QProcess p;
        p.start(ffmpeg(), args(enc, gpu) << "-frames:v" << "10" << "-f" << "null" << "-");
        if (p.waitForFinished(8000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0) {
            enc_ = enc;
            gpu_ = gpu;
            return true;
        }
        error_ = p.error() == QProcess::FailedToStart ? "не найден ffmpeg.exe"
                                                      : QString::fromUtf8(p.readAllStandardError()).right(300);
    }
    return false;
}

void Recorder::start(const Settings& s) {
    stop();
    s_ = s;
    if (!detect()) { emit message("Запись не запущена: " + error_); return; }
    active_ = true;
    launch();
}

void Recorder::launch() {
    buf_.clear();
    bytes_ = 0;
    QStringList a = args(enc_, gpu_);
    pump_->stop();
    { // дорожка есть всегда, чтобы источники можно было включать на лету
        qsizetype i = a.indexOf("-vf");
        if (i < 0) i = a.indexOf("-c:v");
        for (const char* x : {"-thread_queue_size", "1024", "-f", "f32le", "-ar", "48000", "-ac", "2", "-i", "pipe:0"})
            a.insert(i++, QString::fromLatin1(x));
        a << "-c:a" << "aac" << "-b:a" << "160k";
        audio_.start(s_.systemAudio, s_.microphone);
        pump_->start(10);
    }
    proc_.start(ffmpeg(), a << "-f" << "mpegts" << "pipe:1");
}

void Recorder::stop() {
    active_ = false;
    pump_->stop();
    audio_.stop();
    proc_.kill();
    proc_.waitForFinished(2000);
    buf_.clear();
    bytes_ = 0;
}

QString Recorder::status() const {
    if (!active_) return "Запись остановлена";
    const qint64 sec = buf_.empty() ? 0 : (now() - buf_.front().ms) / 1000;
    return QString("● Идёт запись\nВ буфере: %1 с\nRAM: %2 МБ\nЭнкодер: %3")
        .arg(sec).arg(bytes_ >> 20).arg(enc_);
}

void Recorder::save() {
    if (buf_.empty()) { emit message("Буфер пуст"); return; }
    QDir().mkpath(s_.saveDir);
    const QString out = s_.saveDir + "/Replay_" +
        QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss-zzz") + ".mp4";
    auto* t = QThread::create([this, out, copy = buf_, exe = ffmpeg()] {
        QFile f(out + ".ts");
        bool ok = f.open(QIODevice::WriteOnly);
        for (const auto& c : copy) ok = ok && f.write(c.data) == c.data.size();
        f.close();
        ok = ok && QProcess::execute(exe, {"-y", "-loglevel", "error", "-i", f.fileName(),
                                           "-c", "copy", "-movflags", "+faststart", out}) == 0;
        if (ok) f.remove();
        emit message(ok ? "Сохранено: " + out : "Ошибка сохранения: " + out);
    });
    t->setParent(this);
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}

void Recorder::frame(int secondsAgo) {
    if (buf_.empty()) { emit message("Буфер пуст"); return; }
    // берём только хвост буфера с запасом на ключевой кадр
    std::deque<Chunk> tail;
    for (const auto& c : buf_)
        if (now() - c.ms <= (secondsAgo + 3) * 1000LL) tail.push_back(c);
    QDir().mkpath(s_.saveDir);
    const QString out = s_.saveDir + "/Frame_" +
        QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss-zzz") + ".png";
    auto* t = QThread::create([this, out, tail, secondsAgo, exe = ffmpeg()] {
        QFile f(out + ".ts");
        bool ok = f.open(QIODevice::WriteOnly);
        for (const auto& c : tail) ok = ok && f.write(c.data) == c.data.size();
        f.close();
        ok = ok && QProcess::execute(exe, {"-y", "-loglevel", "error", "-sseof",
                 "-" + QString::number(secondsAgo), "-i", f.fileName(), "-frames:v", "1", out}) == 0;
        f.remove();
        emit message(ok && QFile::exists(out) ? "Кадр сохранён: " + out : "Не удалось извлечь кадр");
    });
    t->setParent(this);
    connect(t, &QThread::finished, t, &QObject::deleteLater);
    t->start();
}
