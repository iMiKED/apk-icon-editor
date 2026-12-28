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
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

class ReviewDialog : public QDialog
{
    Q_OBJECT

public:
    ReviewDialog(Apk::File &file, const DrawArea *preview, QWidget *parent = nullptr);
    bool hasChanges() const { return !entries.isEmpty(); }

private:
    struct Entry {
        QString title, before, after, resource, path;
        QList<IconsModel::Change> variants;
        QAbstractItemModel *model = nullptr;
        int row = -1;
    };
    struct Field {
        QAbstractItemModel *model;
        int row;
        QVariant value;
    };
    struct Restoration {
        IconsModel::ReviewState icons;
        QList<Field> fields;
        int selection;
        bool isolated;
    };
    class Comparison;
    void collect();
    void refresh(int index, bool isolated, const Entry *keep = nullptr);
    void restore(const QList<int> &rows, const QString &question = {}, bool allIcons = false);
    void replay(bool forward);
    QList<int> branch() const;
    QWidget *buildDetails();
    void select(QTreeWidgetItem *item);
    void updateImages();
    void showDetail(int row, const QString &name, const QString &value);

    Apk::File &file;
    QList<Restoration> undoStack, redoStack;
    QList<Entry> entries;
    const Entry *selected = nullptr;
    const DrawArea *preview;
    QLabel *count;
    QWidget *empty, *details;
    QPushButton *restoreAll, *restoreBranch, *bringBack, *pack;
    QToolButton *undo, *redo;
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
