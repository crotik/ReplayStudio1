#include "ui/MainWindow.h"
#include "tray/TrayManager.h"
#include "ui/LibraryPage.h"
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QScrollArea>
#include <QUrl>
#ifdef Q_OS_WIN
#include <windows.h>
#endif
#include <QGuiApplication>
#include <QInputDialog>
#include <QKeySequenceEdit>
#include <QScreen>
#include <QTimer>
#include <QVBoxLayout>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStatusBar>
#include <QTabWidget>

MainWindow::MainWindow(SettingsManager& manager, TrayManager& tray)
    : manager_(manager), tray_(tray), settings_(manager.load()) {
    setWindowTitle("Replay Studio");
    resize(720, 480);
    auto* tabs = new QTabWidget;
    tabs->addTab(homePage(), "HOME");
    tabs->addTab(new LibraryPage([this] { return settings_.saveDir; }), "LIBRARY");
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setWidget(settingsPage());
    tabs->addTab(scroll, "SETTINGS");
    setCentralWidget(tabs);
    connect(&recorder_, &Recorder::message, this, [this](const QString& m) { statusBar()->showMessage(m, 8000); });
    connect(&hotkeys_, &Hotkeys::pressed, this, [this](int id) {
        if (id == 1 || id == 4) recorder_.save();
        if (id == 2 || id == 4) screenshot();
        if (id == 3) {
            autoPaused_ = false;
            if (recorder_.active()) recorder_.stop(); else recorder_.start(settings_);
        }
        if (id == 5 || id == 6) {
            bool& on = id == 5 ? settings_.microphone : settings_.systemAudio;
            on = !on;
            recorder_.setAudio(settings_.systemAudio, settings_.microphone);
            manager_.save(settings_);
            if (auto* box = findChild<QCheckBox*>(id == 5 ? "mic" : "sysAudio")) box->setChecked(on);
            statusBar()->showMessage(QString(id == 5 ? "Микрофон: " : "Звук системы: ") + (on ? "вкл" : "выкл"), 4000);
        }
        if (id == 7) QDesktopServices::openUrl(QUrl::fromLocalFile(settings_.saveDir));
    });
    auto* watch = new QTimer(this);
    connect(watch, &QTimer::timeout, this, [this] { autoPause(); });
    watch->start(2000);
    applyHotkeys();
    QTimer::singleShot(200, this, [this] { recorder_.start(settings_); });
}

QWidget* MainWindow::homePage() {
    auto* page = new QWidget;
    auto* box = new QVBoxLayout(page);
    auto* status = new QLabel;
    status->setAlignment(Qt::AlignCenter);
    box->addWidget(status, 1);
    auto button = [&](const QString& text) {
        auto* b = new QPushButton(text);
        b->setMinimumHeight(40);
        box->addWidget(b);
        return b;
    };
    connect(button("Сохранить повтор"), &QPushButton::clicked, this, [this] { recorder_.save(); });
    connect(button("Скриншот"), &QPushButton::clicked, this, [this] { screenshot(); });
    connect(button("Кадр из повтора…"), &QPushButton::clicked, this, [this] {
        bool ok = false;
        const int sec = QInputDialog::getInt(this, "Кадр из повтора", "Сколько секунд назад?",
                                             5, 1, settings_.bufferSeconds, 1, &ok);
        if (ok) recorder_.frame(sec);
    });
    connect(button("Старт / стоп записи (очищает буфер)"), &QPushButton::clicked, this, [this] {
        if (recorder_.active()) recorder_.stop(); else recorder_.start(settings_);
    });
    connect(button("Открыть журнал ошибок"), &QPushButton::clicked, this, [] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/replaystudio.log"));
    });
    auto* timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this, status] { status->setText(recorder_.status()); });
    timer->start(500);
    return page;
}

void MainWindow::screenshot() {
    const auto screens = QGuiApplication::screens();
    QScreen* screen = settings_.monitor < screens.size() ? screens[settings_.monitor]
                                                         : QGuiApplication::primaryScreen();
    const QPixmap shot = screen->grabWindow(0);
    QDir().mkpath(settings_.saveDir);
    const QString path = settings_.saveDir + "/Shot_" +
        QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss-zzz") + ".png";
    QGuiApplication::clipboard()->setPixmap(shot);
    statusBar()->showMessage(shot.save(path) ? "Скриншот: " + path : "Не удалось сохранить скриншот", 6000);
}

void MainWindow::applyHotkeys() {
    const bool a = hotkeys_.set(1, QKeySequence(settings_.keySave));
    const bool b = hotkeys_.set(2, QKeySequence(settings_.keyShot));
    bool c = true;
    for (int i = 0; i < settings_.extraKeys.size(); ++i)
        c = hotkeys_.set(3 + i, QKeySequence(settings_.extraKeys[i])) && c;
    if (!a || !b || !c) statusBar()->showMessage("Горячая клавиша занята или не поддерживается", 8000);
}

QWidget* MainWindow::settingsPage() {
    auto* page = new QWidget;
    auto* form = new QFormLayout(page);
    auto spin = [&](const QString& label, int min, int max, int value) {
        auto* w = new QSpinBox;
        w->setRange(min, max);
        w->setValue(value);
        form->addRow(label, w);
        return w;
    };
    auto combo = [&](const QString& label, const QStringList& items, const QString& value) {
        auto* w = new QComboBox;
        w->addItems(items);
        w->setCurrentText(value);
        form->addRow(label, w);
        return w;
    };
    auto* monitor = spin("Монитор (0 = первый)", 0, 7, settings_.monitor);
    auto* seconds = spin("Буфер, секунд", 60, 600, settings_.bufferSeconds);
    auto* fps = combo("FPS", {"30", "60"}, QString::number(settings_.fps));
    auto* res = combo("Разрешение", {"original", "1080p", "720p"}, settings_.resolution);
    auto* codec = combo("Кодек", {"h264", "h265"}, settings_.codec);
    auto* bitrate = spin("Битрейт, Мбит/с", 5, 30, settings_.bitrateMbps);
    auto* quality = combo("Качество", {"performance", "balanced", "quality"}, settings_.quality);
    auto* dir = new QLineEdit(settings_.saveDir);
    auto* browse = new QPushButton("Выбрать папку…");
    auto* toTray = new QCheckBox("Сворачивать в трей при закрытии");
    toTray->setChecked(settings_.minimizeToTray);
    auto* save = new QPushButton("Сохранить");
    form->addRow("Папка сохранения", dir);
    form->addRow("", browse);
    form->addRow(toTray);
    auto* keySave = new QKeySequenceEdit(QKeySequence(settings_.keySave));
    auto* keyShot = new QKeySequenceEdit(QKeySequence(settings_.keyShot));
    form->addRow("Клавиша: повтор", keySave);
    form->addRow("Клавиша: скриншот", keyShot);
    const QStringList names{"старт/стоп", "повтор+скриншот", "микрофон", "звук системы", "папка"};
    QList<QKeySequenceEdit*> extra;
    for (int i = 0; i < names.size(); ++i) {
        extra << new QKeySequenceEdit(QKeySequence(settings_.extraKeys[i]));
        form->addRow("Клавиша: " + names[i], extra.last());
    }
    auto* idle = spin("Пауза при простое, мин (0 = нет)", 0, 120, settings_.idleMinutes);
    auto* black = new QLineEdit(settings_.blacklist);
    black->setPlaceholderText("bank.exe, keepass.exe");
    form->addRow("Пауза для программ", black);
    auto* sysAudio = new QCheckBox("Записывать звук системы");
    sysAudio->setChecked(settings_.systemAudio);
    auto* mic = new QCheckBox("Записывать микрофон");
    mic->setChecked(settings_.microphone);
    sysAudio->setObjectName("sysAudio");
    mic->setObjectName("mic");
    form->addRow(sysAudio);
    form->addRow(mic);
    auto* reset = new QPushButton("Клавиши по умолчанию");
    connect(reset, &QPushButton::clicked, this, [keySave, keyShot, extra] {
        const Settings def;
        keySave->setKeySequence(QKeySequence(def.keySave));
        keyShot->setKeySequence(QKeySequence(def.keyShot));
        for (int i = 0; i < extra.size(); ++i) extra[i]->setKeySequence(QKeySequence(def.extraKeys[i]));
    });
    form->addRow(reset);
    for (auto* edit : QList<QKeySequenceEdit*>{keySave, keyShot} + extra)
        edit->setClearButtonEnabled(true);
    form->addRow(save);

    connect(browse, &QPushButton::clicked, this, [this, dir] {
        const QString d = QFileDialog::getExistingDirectory(this, "Папка", dir->text());
        if (!d.isEmpty()) dir->setText(d);
    });
    connect(save, &QPushButton::clicked, this, [=, this] {
        QStringList used;
        for (auto* edit : QList<QKeySequenceEdit*>{keySave, keyShot} + extra) {
            const QString key = edit->keySequence().toString();
            if (key.isEmpty()) continue;
            if (used.contains(key)) {
                QMessageBox::warning(this, "Конфликт клавиш",
                                     key + " назначена дважды. Настройки не сохранены.");
                return;
            }
            used << key;
        }
        settings_ = {seconds->value(), fps->currentText().toInt(), res->currentText(),
                     codec->currentText(), bitrate->value(), quality->currentText(),
                     dir->text(), toTray->isChecked(),
                     keySave->keySequence().toString(), keyShot->keySequence().toString(),
                     sysAudio->isChecked(), mic->isChecked(), monitor->value(), settings_.extraKeys};
        for (int i = 0; i < extra.size(); ++i) settings_.extraKeys[i] = extra[i]->keySequence().toString();
        settings_.idleMinutes = idle->value();
        settings_.blacklist = black->text();
        applyHotkeys();
        if (recorder_.active()) recorder_.start(settings_);
        statusBar()->showMessage(manager_.save(settings_) ? "Настройки сохранены"
                                                          : "Ошибка записи настроек", 4000);
    });
    return page;
}

void MainWindow::closeEvent(QCloseEvent* e) {
    if (settings_.minimizeToTray && tray_.available()) {
        hide();
        e->ignore();
    } else {
        e->accept();
        qApp->quit();
    }
}

void MainWindow::autoPause() {
    bool pause = false;
#ifdef Q_OS_WIN
    if (HDESK d = OpenInputDesktop(0, FALSE, DESKTOP_SWITCHDESKTOP)) CloseDesktop(d);
    else pause = true; // Windows заблокирована
    LASTINPUTINFO li{sizeof(li), 0};
    if (settings_.idleMinutes > 0 && GetLastInputInfo(&li) &&
        GetTickCount() - li.dwTime > DWORD(settings_.idleMinutes) * 60000) pause = true;
    DWORD pid = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    if (HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid)) {
        wchar_t path[MAX_PATH];
        DWORD n = MAX_PATH;
        if (QueryFullProcessImageNameW(p, 0, path, &n)) {
            const QString exe = QString::fromWCharArray(path, int(n)).section('\\', -1);
            for (const QString& item : settings_.blacklist.split(',', Qt::SkipEmptyParts))
                if (exe.compare(item.trimmed(), Qt::CaseInsensitive) == 0) pause = true;
        }
        CloseHandle(p);
    }
#endif
    if (pause && recorder_.active()) {
        recorder_.stop();
        autoPaused_ = true;
    } else if (!pause && autoPaused_) {
        autoPaused_ = false;
        recorder_.start(settings_);
    }
}
