#include "titlesmodel.h"
#include <QCoreApplication>
#include <QFileInfo>
#include <QLocale>
#include <QRegularExpression>

TitlesModel::~TitlesModel()
{
    qDeleteAll(titles);
}

void TitlesModel::add(const QString &filepath, const QString &key, const QString &value)
{
    beginInsertRows(QModelIndex(), rowCount(), rowCount());
    titles.append(new String(filepath, key, value));
    endInsertRows();
}

void TitlesModel::applyToAll(const QString &value)
{
    foreach (String *title, titles) {
        title->setValue(value);
    }
    emit dataChanged(index(0, 0), index(rowCount() - 1, columnCount() - 1));
}

bool TitlesModel::stage(Apk::PackFiles &files, QString *failedPath) const
{
    foreach (String *title, titles) {
        if (title->wasModified() && !title->stage(files)) {
            if (failedPath) *failedPath = title->getFilePath();
            return false;
        }
    }
    return true;
}

void TitlesModel::accept()
{
    for (auto *title : std::as_const(titles)) title->accept();
}

bool TitlesModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (index.isValid() && role == Qt::EditRole) {
        const int row = index.row();
        String *title = titles.at(row);
        title->setValue(value.toString());
        emit dataChanged(index, index);
        return true;
    }
    return false;
}

QVariant TitlesModel::data(const QModelIndex &index, int role) const
{
    if (index.isValid()) {
        String *title = titles.at(index.row());
        QFileInfo fi(title->getFilePath());
        const QString qualifiers = fi.path().split('/').last();
        if (role == Qt::DisplayRole || role == Qt::EditRole) {
            switch (index.column()) {
            case Value:
                return title->getValue();
            case Language: {
                QRegularExpression regex("-([a-z]{2}(-r[A-Z]{2})?)(?:-|$)");
                QString locale = regex.match(qualifiers).captured(1).replace("-r", "-");
                QString native = QLocale(locale).nativeLanguageName();
                if (!native.isEmpty()) {
                    native[0] = native[0].toUpper();
                }
                return native;
            }
            case Path:
                QFileInfo fi(title->getFilePath());
                return QString("%1/%2").arg(qualifiers, fi.fileName());
            }
        }
    }
    return QVariant();
}

QVariant TitlesModel::headerData(int section, Qt::Orientation orientation, int role) const
{
    if (role == Qt::DisplayRole && orientation == Qt::Horizontal) {
        switch (section) {
            case Value:    return QCoreApplication::translate("MainWindow", "Application Name");
            case Language: return QCoreApplication::translate("MainWindow", "Language");
            case Path:     return QCoreApplication::translate("TitlesModel", "Resource");
        }
    }
    return QVariant();
}

QModelIndex TitlesModel::index(int row, int column, const QModelIndex &parent) const
{
    if (Q_UNLIKELY(parent.isValid())) {
        return QModelIndex();
    }
    return createIndex(row, column);
}

int TitlesModel::rowCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);
    return titles.count();
}

int TitlesModel::columnCount(const QModelIndex &parent) const
{
    Q_UNUSED(parent);
    return ColumnCount;
}

Qt::ItemFlags TitlesModel::flags(const QModelIndex &index) const
{
    if (index.column() == 0) {
        return QAbstractItemModel::flags(index) | Qt::ItemIsEditable;
    } else {
        return QAbstractItemModel::flags(index);
    }
}
