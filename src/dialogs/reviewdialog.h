#ifndef REVIEWDIALOG_H
#define REVIEWDIALOG_H

#include "iconsmodel.h"
#include <QDialog>

namespace Apk { class File; }
class DrawArea;
class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QTreeWidget;
class QTreeWidgetItem;

class ReviewDialog : public QDialog
{
    Q_OBJECT

public:
    ReviewDialog(const Apk::File &file, const DrawArea *preview, QWidget *parent = nullptr);

private:
    struct Entry {
        QString title, before, after, resource, path;
        QList<IconsModel::Change> variants;
    };
    class Comparison;
    void collect(const Apk::File &file);
    QWidget *buildDetails();
    void select(QTreeWidgetItem *item);
    void updateImages();
    void showDetail(int row, const QString &name, const QString &value);

    QList<Entry> entries;
    const Entry *selected = nullptr;
    const DrawArea *preview;
    QTreeWidget *tree;
    QLabel *heading;
    QStackedWidget *pages;
    Comparison *comparison;
    QWidget *displayModes;
    QPushButton *whole, *layer;
    QComboBox *density;
    QPlainTextEdit *beforeText, *afterText;
    QLabel *names[3], *values[3];
};

#endif // REVIEWDIALOG_H
