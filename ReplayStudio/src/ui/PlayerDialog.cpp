#include "ui/PlayerDialog.h"
#include <QAudioOutput>
#include <QComboBox>
#include <QCoreApplication>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QMediaPlayer>
#include <QPushButton>
#include <QShortcut>
#include <QSlider>
#include <QUrl>
#include <QVBoxLayout>
#include <QVideoWidget>

void showPlayer(QWidget* parent, const QString& file, QTime& from, QTime& to) {
    QDialog d(parent);
    d.setWindowTitle("Плеер");
    d.resize(800, 520);
    auto* video = new QVideoWidget;
    auto* slider = new QSlider(Qt::Horizontal);
    auto* info = new QLabel;
    auto* player = new QMediaPlayer(&d);
    auto* audio = new QAudioOutput(&d);
    player->setAudioOutput(audio);
    player->setVideoOutput(video);
    auto* box = new QVBoxLayout(&d);
    box->addWidget(video, 1);
    auto* strip = new QLabel("Миниатюры создаются…");
    strip->setFixedHeight(52);
    strip->setScaledContents(true);
    strip->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    box->addWidget(strip);
    box->addWidget(slider);
    QTemporaryDir tmp;
    QProcess thumbs; // только ключевые кадры, чтобы не нагружать процессор
    bool started = false;
    QObject::connect(&thumbs, &QProcess::finished, &d, [&] {
        const QPixmap p(tmp.filePath("strip.png"));
        if (p.isNull()) strip->setText("Миниатюры недоступны"); else strip->setPixmap(p);
    });
    auto makeThumbs = [&](qint64 ms) {
        if (started || ms <= 0 || !tmp.isValid()) return;
        started = true;
        const QString local = QCoreApplication::applicationDirPath() + "/ffmpeg.exe";
        thumbs.start(QFile::exists(local) ? local : "ffmpeg",
                     {"-loglevel", "error", "-skip_frame", "nokey", "-i", file, "-vf",
                      QString("fps=%1,scale=96:54,tile=10x1").arg(10000.0 / ms, 0, 'f', 6),
                      "-frames:v", "1", tmp.filePath("strip.png")});
    };
    box->addWidget(info);
    auto* row = new QHBoxLayout;
    box->addLayout(row);

    auto text = [&] {
        const auto f = [](qint64 ms) { return QTime(0, 0).addMSecs(int(ms)).toString("mm:ss.zzz"); };
        info->setText(f(player->position()) + " / " + f(player->duration()) +
                      "    начало " + from.toString("mm:ss.zzz") + ", конец " + to.toString("mm:ss.zzz"));
    };
    auto add = [&](const QString& name, const QKeySequence& key, auto fn) {
        auto* b = new QPushButton(name);
        b->setFocusPolicy(Qt::NoFocus);
        row->addWidget(b);
        QObject::connect(b, &QPushButton::clicked, &d, fn);
        QObject::connect(new QShortcut(key, &d), &QShortcut::activated, &d, fn);
    };
    auto seek = [&](qint64 delta) {
        player->pause();
        player->setPosition(qBound<qint64>(0, player->position() + delta, player->duration()));
    };
    add("Пуск / пауза", Qt::Key_Space, [&] {
        if (player->playbackState() == QMediaPlayer::PlayingState) player->pause(); else player->play();
    });
    add("−5 с", Qt::Key_J, [&] { seek(-5000); });
    add("+5 с", Qt::Key_L, [&] { seek(5000); });
    add("−кадр", Qt::Key_Left, [&] { seek(-17); }); // шаг для 60 FPS
    add("+кадр", Qt::Key_Right, [&] { seek(17); });
    add("Начало (I)", Qt::Key_I, [&] { from = QTime(0, 0).addMSecs(int(player->position())); text(); });
    add("Конец (O)", Qt::Key_O, [&] { to = QTime(0, 0).addMSecs(int(player->position())); text(); });
    auto* speed = new QComboBox;
    speed->addItems({"0.25", "0.5", "1", "1.5", "2"});
    speed->setCurrentText("1");
    speed->setFocusPolicy(Qt::NoFocus);
    row->addWidget(speed);
    QObject::connect(speed, &QComboBox::currentTextChanged, &d,
                     [&](const QString& s) { player->setPlaybackRate(s.toDouble()); });
    QObject::connect(slider, &QSlider::sliderMoved, &d, [&](int v) { player->setPosition(v); });
    QObject::connect(player, &QMediaPlayer::durationChanged, &d,
                     [&](qint64 v) { slider->setMaximum(int(v)); makeThumbs(v); text(); });
    QObject::connect(player, &QMediaPlayer::positionChanged, &d, [&](qint64 v) {
        if (!slider->isSliderDown()) slider->setValue(int(v));
        text();
    });
    QObject::connect(player, &QMediaPlayer::errorOccurred, &d,
                     [&](QMediaPlayer::Error, const QString& e) { info->setText("Ошибка: " + e); });
    player->setSource(QUrl::fromLocalFile(file));
    player->play();
    d.exec();
    thumbs.disconnect();
    thumbs.kill();
    thumbs.waitForFinished(2000);
    player->stop();
    player->setVideoOutput(nullptr);
}
