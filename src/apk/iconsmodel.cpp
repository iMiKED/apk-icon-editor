#include "iconsmodel.h"
#include "globals.h"
#include <QDebug>
#include <QPainter>

IconsModel::~IconsModel()
{
    qDeleteAll(icons);
}

void IconsModel::add(const QString &filename, Icon::Type type, Icon::Scope scope, Icon::EntryRole entryRole)
{
    addIcons({ new Icon(filename, type, scope, entryRole) });
}

void IconsModel::addIcons(const QList<Icon *> &items)
{
    if (items.isEmpty()) return;
    beginInsertRows(QModelIndex(), icons.count(), icons.count() + items.count() - 1);
    for (Icon *icon : items) {
        icons.append(icon);
        connect(icon, &Icon::updated, this, [this, icon]() {
            const QModelIndex changed = index(icons.indexOf(icon), 0);
            emit dataChanged(changed, changed);
        });
        const QString kind = icon->isAdaptiveIcon() ? "adaptive " : icon->isLegacyIcon() ? "legacy "
                : icon->isXmlDrawableIcon() ? "XML drawable " : "";
        qDebug().noquote() << QString("Added %1%2: %3").arg(kind, icon->getEntryRoleTitle(), Path::display(icon->getFilename()));
    }
    endInsertRows();
    sortIcons();
}

void IconsModel::sortIcons()
{
    emit layoutAboutToBeChanged();
    const QModelIndexList oldIndexes = persistentIndexList();
    std::stable_sort(icons.begin(), icons.end(), [](const Icon *a, const Icon *b) -> bool {
        if (a->isDisabledLauncher() != b->isDisabledLauncher()) return !a->isDisabledLauncher();
        if (a->getEntryPriority() != b->getEntryPriority()) {
            return a->getEntryPriority() < b->getEntryPriority();
        }
        if (a->isLegacyIcon() != b->isLegacyIcon()) return !a->isLegacyIcon();
        return a->getType() < b->getType();
    });
    QModelIndexList newIndexes;
    for (const QModelIndex &old : oldIndexes) {
        newIndexes << index(icons.indexOf(static_cast<Icon *>(old.internalPointer())), 0);
    }
    changePersistentIndexList(oldIndexes, newIndexes);
    emit layoutChanged();
}

bool IconsModel::remove(Icon *icon)
{
    QMutableListIterator<Icon *> it(icons);
    while (it.hasNext()) {
        if (icon == it.next()) {
            int index = icons.indexOf(icon);
            if (index >= 0) {
                beginRemoveRows(QModelIndex(), index, index);
                    it.remove();
                    delete icon;
                endRemoveRows();
                return true;
            }
        }
    }
    return false;
}

void IconsModel::clone(Icon *source)
{
    if (source) {
        if (source->isAdaptiveIcon() || source->isXmlDrawableIcon()) {
            updateXmlFamily(source);
            return;
        }
        foreach (Icon *icon, icons) {
            if (icon->isReadOnly() || icon->isAdaptiveIcon() || icon->isXmlDrawableIcon()) continue;
            if (source->isDisabledLauncher() != icon->isDisabledLauncher()) continue;
            if (source->isDisabledLauncher() && source->getResourceRef() != icon->getResourceRef()) continue;
            if (source->isLegacyIcon() && icon->getFamilyPath() != source->getFamilyPath()) continue;
            if (!source->isLegacyIcon() && icon->isLegacyIcon()) continue;
            if (icon->getType() != Icon::Unknown) {
                if ((source->getType() == Icon::TvBanner) == (icon->getType() == Icon::TvBanner)) {
                    const QPixmap image = source->getPixmap();
                    icon->replace(source->isDisabledLauncher()
                            ? image.scaled(icon->width(), icon->height(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                            : image);
                }
            }
        }
    }
}

QList<Icon *> IconsModel::legacyAlternatives(const Icon *source) const
{
    QList<Icon *> result;
    if (!source || !source->isAdaptiveIcon()) return result;
    for (Icon *icon : icons) {
        if (icon->isLegacyIcon() && icon->getFamilyPath() == source->getFamilyPath()) result << icon;
    }
    return result;
}

QList<Icon *> IconsModel::xmlFamily(const Icon *source) const
{
    QList<Icon *> result;
    for (Icon *icon : icons) {
        if (source->sameXmlFamily(icon)) result << icon;
    }
    return result;
}

bool IconsModel::replaceDrawable(Icon *source, const QPixmap &image)
{
    if (!source || !source->isXmlDrawableIcon() || image.isNull()) return false;
    const auto family = xmlFamily(source);
    if (family.isEmpty()) return false;
    for (Icon *icon : family) {
        if (icon->isReadOnly()) return false;
    }
    // Always use the import, even when the user selected the smallest preview.
    for (Icon *icon : family) {
        const QSize size(icon->width(), icon->height());
        QPixmap scaled = image.scaled(size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (scaled.isNull()) return false;
        if (scaled.size() != size) {
            QPixmap padded(size);
            padded.fill(Qt::transparent);
            QPainter painter(&padded);
            painter.drawPixmap((size.width() - scaled.width()) / 2, (size.height() - scaled.height()) / 2, scaled);
            painter.end();
            scaled = padded;
        }
        if (!icon->replace(scaled)) return false;
    }
    return true;
}

void IconsModel::updateXmlFamily(Icon *source, bool updateLegacy)
{
    if (!source || source->isReadOnly() || (!source->isAdaptiveIcon() && !source->isXmlDrawableIcon())) {
        return;
    }

    const QPixmap sourcePixmap = source->getPixmap();
    for (Icon *icon : xmlFamily(source)) {
        if (icon == source || icon->getType() == Icon::Unknown || icon->isReadOnly()) {
            continue;
        }
        icon->replace(sourcePixmap.scaled(icon->width(), icon->height(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    }
    if (updateLegacy) {
        for (Icon *icon : legacyAlternatives(source)) {
            if (!icon->isReadOnly()) {
                icon->replace(sourcePixmap.scaled(icon->width(), icon->height(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
            }
        }
    }
    qDebug() << "XML family replacement: update legacy =" << updateLegacy;
}

bool IconsModel::save(const QSet<QString> &modifiedDrawables, QString *failedPath)
{
    for (Icon *icon : icons) {
        if (!icon->save(QString(), failedPath, modifiedDrawables.contains(icon->drawableReplacement()))) return false;
    }
    return true;
}

bool IconsModel::hasIcon(Icon::Type type, Icon::Scope scope) const
{
    QListIterator<Icon *> it(icons);
    while (it.hasNext()) {
        Icon *icon = it.next();
        if (icon->getScope() == scope && icon->getType() == type) {
            return true;
        }
    }
    return false;
}

Icon *IconsModel::first()
{
    return icons.first();
}

Icon *IconsModel::last()
{
    return icons.last();
}

Icon *IconsModel::getLargestIcon()
{
    for (auto it = icons.crbegin(); it != icons.crend(); ++it) {
        if ((*it)->getEntryRole() == Icon::EntryApplicationIcon && (*it)->isAdaptiveIcon()) return *it;
    }
    for (int i = icons.size() - 1; i >= 0; --i) {
        Icon *icon = icons.at(i);
        if (icon->getScope() == Icon::ScopeApplication && icon->getType() != Icon::TvBanner) {
            return icon;
        }
    }
    return nullptr;
}

bool IconsModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    Q_UNUSED(role);
    if (index.isValid()) {
        Icon *icon = icons.at(index.row());
        if (!icon->replace(value.value<QPixmap>())) return false;
        emit dataChanged(index, index);
        return true;
    }
    return false;
}

QVariant IconsModel::data(const QModelIndex &index, int role) const
{
    if (index.isValid()) {
        Icon *icon = icons.at(index.row());
        if (role == Qt::DisplayRole) {
            return icon->getTitle();
        } else if (role == Qt::DecorationRole) {
            return icon->getPixmap();
        } else if (role == Qt::ToolTipRole) {
            return icon->getToolTip();
        }
    }
    return QVariant();
}

QModelIndex IconsModel::index(int row, int column, const QModelIndex &parent) const
{
    if (hasIndex(row, column, parent)) {
        return createIndex(row, column, icons.at(row));
    }
    return QModelIndex();
}

int IconsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : icons.count();
}
