#ifndef ICONEXPORTDIALOG_H
#define ICONEXPORTDIALOG_H

#include <QDateTime>
#include <QDialog>
#include <QFutureWatcher>
#include <QPointer>

class DrawArea;
class Icon;
class IconsProxy;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QRadioButton;
class QTreeWidgetItem;

class IconExportDialog : public QDialog
{
    Q_OBJECT

public:
    IconExportDialog(const IconsProxy &icons, const DrawArea &preview, const QString &apkPath,
                     QTime time, QDate date, QWidget *parent = nullptr);

protected:
    void reject() override;

private:
    struct Item {
        QPointer<Icon> icon;
        QTreeWidgetItem *branch;
        QTreeWidgetItem *variant;
        QTreeWidgetItem *density;
        bool monochrome;
    };

    void updateSelection();
    void start();
    void writeNext();
    void finish(const QString &error = {});

    const DrawArea &preview;
    QTime time;
    QDate date;
    QList<Item> items;
    QList<Item> selected;
    QWidget *options;
    QWidget *destination;
    QRadioButton *previews;
    QLineEdit *folder;
    QLabel *status;
    QProgressBar *progress;
    QPushButton *exportButton;
    QPushButton *openButton;
    QPushButton *cancelButton;
    QFutureWatcher<QString> writer;
    bool running = false;
    bool stopping = false;
};

#endif
