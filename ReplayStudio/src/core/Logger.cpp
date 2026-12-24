#include "core/Logger.h"
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QStandardPaths>

static void handler(QtMsgType type, const QMessageLogContext&, const QString& msg) {
    static QMutex mutex;
    QMutexLocker lock(&mutex);
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    QFile f(dir + "/replaystudio.log");
    if (f.size() > 2 * 1024 * 1024) {
        QFile::remove(f.fileName() + ".old");
        QFile::rename(f.fileName(), f.fileName() + ".old");
    }
    if (!f.open(QIODevice::Append | QIODevice::Text)) return;
    const char* level = type == QtInfoMsg ? "INFO" : type == QtDebugMsg ? "DEBUG"
                      : type == QtWarningMsg ? "WARN" : "ERROR";
    f.write(QStringLiteral("%1 [%2] %3\n")
                .arg(QDateTime::currentDateTime().toString(Qt::ISODateWithMs),
                     QString::fromLatin1(level), msg).toUtf8());
}

void Logger::install() { qInstallMessageHandler(handler); }
