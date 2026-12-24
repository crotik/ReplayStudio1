#include "ui/LibraryPage.h"
#include "ui/PlayerDialog.h"
#include <QCheckBox>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <algorithm>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QThread>
#include <QTimeEdit>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

static QString ffmpegPath();
static bool isVideo(const QString& p) {
    for (const char* ext : {".mp4", ".mkv", ".mov", ".avi"})
        if (p.endsWith(QLatin1String(ext), Qt::CaseInsensitive)) return true;
    return false;
}
static void openPath(const QString& p) { QDesktopServices::openUrl(QUrl::fromLocalFile(p)); }

LibraryPage::LibraryPage(std::function<QString()> dir) : dir_(std::move(dir)) {
    auto* box = new QVBoxLayout(this);
    list_ = new QTreeWidget;
    list_->setHeaderLabels({"Файл", "Дата", "МБ"});
    list_->setRootIsDecorated(false);
    list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list_->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    list_->header()->setStretchLastSection(false);
    auto* search = new QLineEdit;
    search->setPlaceholderText("Поиск по названию");
    connect(search, &QLineEdit::textChanged, this, [this](const QString& s) {
        for (int i = 0; i < list_->topLevelItemCount(); ++i) {
            auto* item = list_->topLevelItem(i);
            item->setHidden(!item->text(0).contains(s, Qt::CaseInsensitive));
            if (item->isHidden()) item->setSelected(false);
        }
    });
    search_ = search;
    box->addWidget(search);
    box->addWidget(list_);
    list_->setSortingEnabled(true);
    list_->sortByColumn(1, Qt::DescendingOrder);
    auto* row = new QHBoxLayout;
    auto button = [&](QHBoxLayout* l, const QString& text, auto fn) {
        auto* b = new QPushButton(text);
        l->addWidget(b);
        connect(b, &QPushButton::clicked, this, fn);
        return b;
    };
    button(row, "Открыть", [this] { if (!selected().isEmpty()) openPath(selected()); });
    button(row, "Папка", [this] { QDir().mkpath(dir_()); openPath(dir_()); });
    button(row, "Переименовать", [this] {
        const QFileInfo f(selected());
        if (selected().isEmpty()) return;
        const QString name = QInputDialog::getText(this, "Переименовать", "Новое имя",
                                                   QLineEdit::Normal, f.completeBaseName());
        if (name.isEmpty() || name.contains('/') || name.contains('\\')) return;
        if (!QFile::rename(f.filePath(), f.path() + "/" + name + "." + f.suffix()))
            info_->setText("Не удалось переименовать");
        refresh();
    });
    button(row, "Удалить", [this] {
        const QString p = selected();
        if (p.isEmpty() || QMessageBox::question(this, "Удалить", "Переместить в корзину?\n" + p) != QMessageBox::Yes)
            return;
        if (!QFile::moveToTrash(p)) info_->setText("Не удалось удалить");
        refresh();
    });
    button(row, "Склеить", [this] { if (!busy_ && proc_.state() == QProcess::NotRunning) merge(); });
#ifdef HAS_PLAYER
    button(row, "Плеер", [this] {
        const QString p = selected();
        if (!isVideo(p)) return;
        QTime from = from_->time(), to = to_->time();
        showPlayer(this, p, from, to);
        from_->setTime(from);
        to_->setTime(to);
    });
#endif
    button(row, "Импорт", [this] {
        if (busy_) return;
        const QStringList files = QFileDialog::getOpenFileNames(this, "Импорт видео", {},
                                                                "Видео (*.mp4 *.mkv *.mov *.avi)");
        if (files.isEmpty()) return;
        busy_ = true;
        info_->setText("Копирование…");
        auto* th = QThread::create([this, files, dir = dir_()] {
            QDir().mkpath(dir);
            int failed = 0;
            for (const QString& src : files) {
                const QFileInfo f(src);
                QString dst = dir + "/" + f.fileName();
                for (int n = 2; QFile::exists(dst); ++n) // существующие файлы не перезаписываем
                    dst = dir + "/" + f.completeBaseName() + QString(" (%1).").arg(n) + f.suffix();
                if (!QFile::copy(src, dst)) ++failed;
            }
            QMetaObject::invokeMethod(this, [this, failed] {
                busy_ = false;
                info_->setText(failed ? QString("Не скопировано файлов: %1").arg(failed) : "Импорт завершён");
                refresh();
            });
        });
        th->setParent(this);
        connect(th, &QThread::finished, th, &QObject::deleteLater);
        th->start();
    });
    box->addLayout(row);

    auto* trim = new QHBoxLayout;
    auto time = [&](const QString& label) {
        trim->addWidget(new QLabel(label));
        auto* t = new QTimeEdit;
        t->setDisplayFormat("mm:ss.zzz");
        trim->addWidget(t);
        return t;
    };
    from_ = time("Начало");
    to_ = time("Конец");
    precise_ = new QCheckBox("Точно до кадра");
    precise_->setChecked(true);
    trim->addWidget(precise_);
    button(trim, "Обрезать", [this] {
        in_ = selected();
        if (!isVideo(in_)) {
            info_->setText("Выберите видео");
            return;
        }
        if (to_->time() <= from_->time()) { info_->setText("Конец должен быть позже начала"); return; }
        if (!busy_ && proc_.state() == QProcess::NotRunning) cut(true);
    });
    cancel_ = button(trim, "Отмена", [this] { cancelled_ = true; proc_.kill(); });
    cancel_->setEnabled(false);
    box->addLayout(trim);
    auto* edits = new QHBoxLayout;
    button(edits, "Разрезать по «Начало»", [this] { edit(false); });
    button(edits, "Вырезать фрагмент", [this] { edit(true); });
    box->addLayout(edits);
    info_ = new QLabel("Без галочки обрезка быстрая, но начало может сместиться к ключевому кадру.");
    info_->setWordWrap(true);
    box->addWidget(info_);

    connect(&proc_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus st) {
        const bool ok = st == QProcess::NormalExit && code == 0;
        // NVENC недоступен: повтор на процессоре
        if (!ok && !cancelled_ && hardware_ && precise_->isChecked()) { cut(false); return; }
        if (!ok) QFile::remove(out_);
        cancel_->setEnabled(false);
        info_->setText(ok ? "Сохранено: " + out_ : cancelled_ ? "Отменено" : "Ошибка обработки видео");
        refresh();
    });
    connect(&proc_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) { cancel_->setEnabled(false); info_->setText("Не найден ffmpeg.exe"); }
    });
}

QString LibraryPage::selected() const {
    const auto* item = list_->currentItem();
    return item ? item->data(0, Qt::UserRole).toString() : QString();
}

void LibraryPage::refresh() {
    const QString keep = selected();
    list_->clear();
    const auto files = QDir(dir_()).entryInfoList({"*.mp4", "*.mkv", "*.mov", "*.avi", "*.png", "*.jpg"}, QDir::Files, QDir::Time);
    for (const QFileInfo& f : files) {
        auto* item = new QTreeWidgetItem(list_, {f.fileName()});
        item->setData(1, Qt::DisplayRole, f.lastModified());
        item->setData(2, Qt::DisplayRole, qRound(f.size() / 104857.6) / 10.0);
        item->setData(0, Qt::UserRole, f.filePath());
        if (f.filePath() == keep) list_->setCurrentItem(item);
        item->setHidden(!f.fileName().contains(search_->text(), Qt::CaseInsensitive));
    }
}

void LibraryPage::cut(bool hardware) {
    hardware_ = hardware;
    cancelled_ = false;
    const QFileInfo f(in_);
    out_ = f.path() + "/" + f.completeBaseName() + "_cut_" + QDateTime::currentDateTime().toString("HHmmss-zzz") + ".mp4";
    const auto sec = [](QTime t) { return QString::number(t.msecsSinceStartOfDay() / 1000.0, 'f', 3); };
    QStringList a{"-y", "-loglevel", "error", "-ss", sec(from_->time()), "-i", in_, "-t",
                  QString::number(from_->time().msecsTo(to_->time()) / 1000.0, 'f', 3)};
    if (!precise_->isChecked()) a << "-c" << "copy";
    else if (hardware) a << "-c:v" << "h264_nvenc" << "-cq" << "19" << "-b:v" << "0" << "-c:a" << "aac";
    else a << "-c:v" << "libx264" << "-crf" << "18" << "-preset" << "veryfast" << "-c:a" << "aac";
    const QString local = QCoreApplication::applicationDirPath() + "/ffmpeg.exe";
    cancel_->setEnabled(true);
    info_->setText("Обрезка…");
    proc_.start(QFile::exists(local) ? local : "ffmpeg", a << out_);
}

static QString ffmpegPath() {
    const QString local = QCoreApplication::applicationDirPath() + "/ffmpeg.exe";
    return QFile::exists(local) ? local : QStringLiteral("ffmpeg");
}

// кодек, разрешение и формат звука: без совпадения склейка без перекодирования испортит файл
static QString signature(const QString& file) {
    QProcess p;
    p.start(ffmpegPath(), {"-hide_banner", "-i", file});
    p.waitForFinished(5000);
    const QString text = QString::fromUtf8(p.readAllStandardError());
    static const QRegularExpression video("Video: (\\w+).*?, (\\d{3,}x\\d{3,})");
    static const QRegularExpression audio("Audio: (\\w+).*?, (\\d+) Hz, (\\w+)");
    const auto v = video.match(text), a = audio.match(text);
    if (!v.hasMatch()) return {};
    return v.captured(1) + v.captured(2) + a.captured(1) + a.captured(2) + a.captured(3);
}

void LibraryPage::merge() {
    QStringList files;
    // список отсортирован от новых к старым, склеиваем от старых к новым
    for (int i = list_->topLevelItemCount() - 1; i >= 0; --i) {
        auto* item = list_->topLevelItem(i);
        const QString p = item->data(0, Qt::UserRole).toString();
        if (item->isSelected() && isVideo(p)) files << p;
    }
    std::sort(files.begin(), files.end(), [](const QString& x, const QString& y) {
        return QFileInfo(x).lastModified() < QFileInfo(y).lastModified();
    });
    if (files.size() < 2) { info_->setText("Выделите минимум два видео (Ctrl+клик)"); return; }
    const QString first = signature(files.first());
    for (const QString& f : files)
        if (first.isEmpty() || signature(f) != first) {
            info_->setText("Видео различаются по кодеку, разрешению или звуку");
            return;
        }
    QFile list(QDir::tempPath() + "/replaystudio_concat.txt");
    if (!list.open(QIODevice::WriteOnly)) { info_->setText("Не удалось создать список"); return; }
    for (QString f : files) list.write(("file '" + f.replace("'", "'\\''") + "'\n").toUtf8());
    list.close();
    hardware_ = false;
    cancelled_ = false;
    out_ = QFileInfo(files.first()).path() + "/Merged_" +
           QDateTime::currentDateTime().toString("yyyy-MM-dd_HH-mm-ss-zzz") + ".mp4";
    cancel_->setEnabled(true);
    info_->setText("Склейка…");
    proc_.start(ffmpegPath(), {"-y", "-loglevel", "error", "-f", "concat", "-safe", "0",
                               "-i", list.fileName(), "-c", "copy", out_});
}

LibraryPage::~LibraryPage() {
    for (auto* th : findChildren<QThread*>()) th->wait();
}

void LibraryPage::edit(bool remove) {
    const QString in = selected();
    if (busy_ || proc_.state() != QProcess::NotRunning) return;
    if (!isVideo(in)) {
        info_->setText("Выберите видео");
        return;
    }
    const int a = from_->time().msecsSinceStartOfDay(), b = to_->time().msecsSinceStartOfDay();
    if (remove ? b <= a : a <= 0) { info_->setText("Проверьте метки «Начало» и «Конец»"); return; }
    const QFileInfo f(in);
    const QString base = f.path() + "/" + f.completeBaseName() + "_" +
                         QDateTime::currentDateTime().toString("HHmmss-zzz");
    busy_ = true;
    info_->setText("Обработка…");
    auto* th = QThread::create([this, in, base, a, b, remove, exe = ffmpegPath()] {
        const auto sec = [](int ms) { return QString::number(ms / 1000.0, 'f', 3); };
        const auto run = [&exe](const QStringList& args) {
            return QProcess::execute(exe, QStringList{"-y", "-loglevel", "error"} + args) == 0;
        };
        const auto encode = [&run](const QStringList& in, const QString& out) {
            return run(in + QStringList{"-c:v", "h264_nvenc", "-cq", "19", "-b:v", "0", "-c:a", "aac", out})
                || run(in + QStringList{"-c:v", "libx264", "-crf", "18", "-preset", "veryfast", "-c:a", "aac", out});
        };
        const QString head = base + "_part1.mp4", tail = base + "_part2.mp4";
        bool ok = true;
        if (a > 0) ok = encode({"-i", in, "-t", sec(a)}, head);
        ok = ok && encode({"-ss", sec(remove ? b : a), "-i", in}, tail);
        ok = ok && QFileInfo(tail).size() > 1000; // метка за концом видео
        if (ok && remove) {
            const QString out = base + "_edited.mp4";
            if (a <= 0) ok = QFile::rename(tail, out);
            else {
                QFile list(base + ".txt");
                ok = list.open(QIODevice::WriteOnly);
                for (QString part : {head, tail})
                    list.write(("file '" + part.replace("'", "'\\''") + "'\n").toUtf8());
                list.close();
                ok = ok && run({"-f", "concat", "-safe", "0", "-i", list.fileName(), "-c", "copy", out});
                list.remove();
            }
            QFile::remove(head);
            QFile::remove(tail);
            if (!ok) QFile::remove(out);
        }
        QMetaObject::invokeMethod(this, [this, ok] {
            busy_ = false;
            info_->setText(ok ? "Готово, оригинал не изменён" : "Ошибка обработки видео");
            refresh();
        });
    });
    th->setParent(this);
    connect(th, &QThread::finished, th, &QObject::deleteLater);
    th->start();
}
