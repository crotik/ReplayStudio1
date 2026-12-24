#pragma once
#include <QProcess>
#include <QWidget>
#include <functional>

class QTreeWidget;
class QTimeEdit;
class QCheckBox;
class QPushButton;
class QLabel;

class LibraryPage : public QWidget {
    Q_OBJECT
public:
    explicit LibraryPage(std::function<QString()> dir);
    ~LibraryPage() override;
    void refresh();
protected:
    void showEvent(QShowEvent*) override { refresh(); }
private:
    QString selected() const;
    void cut(bool hardware);
    void merge();
    void edit(bool remove); // false: разрезать по «Начало», true: вырезать фрагмент
    bool busy_ = false;
    std::function<QString()> dir_;
    QTreeWidget* list_;
    class QLineEdit* search_ = nullptr;
    QTimeEdit *from_, *to_;
    QCheckBox* precise_;
    QPushButton* cancel_;
    QLabel* info_;
    QProcess proc_;
    QString in_, out_;
    bool hardware_ = false, cancelled_ = false;
};
