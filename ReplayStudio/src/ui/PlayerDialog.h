#pragma once
#include <QString>
#include <QTime>

class QWidget;
// Плеер: метки I / O записываются в from и to
void showPlayer(QWidget* parent, const QString& file, QTime& from, QTime& to);
