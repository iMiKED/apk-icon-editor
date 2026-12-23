#ifndef ICONEXPORTDIALOG_H
#define ICONEXPORTDIALOG_H

#include "icon.h"
#include <QDateTime>
#include <QDialog>
#include <QFutureWatcher>
#include <QPointer>
#include <QProcess>
#include <QTemporaryDir>
#include <memory>

class DrawArea;
class IconsProxy;
class QCheckBox;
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
        IconLayer layer = IconLayer::Composite;
        bool xml = false;
    };

    void updateSelection();
    void start();
    void writeNext();
    void createArchive();
    void finish(const QString &error = {});

    const DrawArea &preview;
    QTime time;
    QDate date;
    QList<Item> items;
    QList<Item> selected;
    QWidget *options;
    QWidget *destination;
    QRadioButton *previews;
    QRadioButton *layers;
    QCheckBox *includeXml;
    QCheckBox *zip;
    QLineEdit *outputPath;
    QLabel *status;
    QProgressBar *progress;
    QPushButton *exportButton;
    QPushButton *openButton;
    QPushButton *cancelButton;
    QFutureWatcher<QString> writer;
    std::unique_ptr<QTemporaryDir> staging;
    QProcess archiver;
    bool running = false;
    bool stopping = false;
};

#endif
