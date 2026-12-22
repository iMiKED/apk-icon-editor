#include "iconsmodel.h"
#include "adaptiveicon.h"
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
    }
    qDebug() << "Added icon variants:" << items.size();
    endInsertRows();
    sortIcons();
}

void IconsModel::protectSharedForegrounds()
{
    QMap<QString, QString> owners;
    QSet<QString> protectedPaths;
    QSet<QString> detached;
    for (const Icon *icon : icons) {
        if (!icon->isAdaptiveIcon()) {
            protectedPaths.insert(icon->getFilename());
            continue;
        }
        const auto &layer = icon->getAdaptiveDescriptor();
        protectedPaths.insert(layer.backgroundPath);
        protectedPaths.insert(layer.monochromePath);
        if (layer.needsXmlPatch()) detached.insert(layer.xmlPath);
        if (layer.foregroundPath.isEmpty()) continue;
        const auto owner = owners.constFind(layer.foregroundPath);
        if (owner == owners.cend()) owners.insert(layer.foregroundPath, layer.xmlPath);
        else if (owner.value() != layer.xmlPath) protectedPaths.insert(layer.foregroundPath);
    }
    // One foreground binding covers all densities, even if only one file is shared.
    for (const Icon *icon : icons) {
        const auto &layer = icon->getAdaptiveDescriptor();
        if (!layer.foregroundPath.isEmpty() && protectedPaths.contains(layer.foregroundPath))
            detached.insert(layer.xmlPath);
    }
    for (Icon *icon : icons) {
        if (detached.contains(icon->getAdaptiveXmlPath())) icon->detachForeground();
    }
}

void IconsModel::sortIcons()
{
    emit layoutAboutToBeChanged();
    const QModelIndexList oldIndexes = persistentIndexList();
    std::stable_sort(icons.begin(), icons.end(), [](const Icon *a, const Icon *b) -> bool {
        if (a->isCalendarDay() != b->isCalendarDay()) return a->isCalendarDay();
        if (a->isDisabledLauncher() != b->isDisabledLauncher()) return !a->isDisabledLauncher();
        if (a->getEntryPriority() != b->getEntryPriority()) {
            return a->getEntryPriority() < b->getEntryPriority();
        }
        if (a->calendarDay().number != b->calendarDay().number)
            return a->calendarDay().number < b->calendarDay().number;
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
                    legacyBeforeReplacement.remove(icon);
                    savedFiles.remove(icon->getFilename());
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

bool IconsModel::replaceAdaptive(Icon *source, const QPixmap &image, const AdaptiveBackground &background,
                                 bool updateLegacy, const QSize &selectedSize, const MonochromeEdit &monochrome)
{
    if (!source || !source->isAdaptiveIcon()) return false;
    const bool editMask = monochrome.mode != MonochromeEdit::Keep;
    if (image.isNull() && (!editMask || updateLegacy || background.isValid())) return false;
    if (monochrome.mode == MonochromeEdit::Remove && !source->hasMonochromeLayer()) return false;
    const auto &current = background.isValid() ? background : source->getReplacementBackground();
    const auto family = xmlFamily(source);
    const auto legacy = updateLegacy ? legacyAlternatives(source) : QList<Icon *>();
    if (family.isEmpty()) return false;
    // Validate all densities before touching the colour icon or linked legacy images.
    QMap<Icon *, MonochromeLayer> masks;
    for (Icon *icon : family) {
        const auto &descriptor = icon->getAdaptiveDescriptor();
        if (icon->isReadOnly() || (current.isValid() && (descriptor.fullForegroundPath.isEmpty()
                || descriptor.fullBackgroundPath.isEmpty()))) return false;
        if (editMask) {
            if (descriptor.customMonochromePath.isEmpty()) return false;
            const auto layer = icon->prepareMonochrome(monochrome, image, current.isValid());
            if (monochrome.mode != MonochromeEdit::Remove && layer.status != MonochromeLayer::Ready) return false;
            masks.insert(icon, layer);
        }
    }
    for (Icon *icon : legacy) {
        if (icon->isReadOnly()) return false;
    }

    qDebug().noquote() << (image.isNull() ? "Monochrome edit:" : current.isValid() ? "Full adaptive icon replacement:" : "Adaptive foreground replacement:")
                       << Path::display(source->getAdaptiveXmlPath())
                       << "densities:" << family.size() << "legacy files:" << legacy.size();
    for (Icon *icon : family) {
        if (image.isNull()) continue;
        if (current.isValid()) {
            if (!icon->replaceAdaptive(image, current)) return false;
        } else {
            const QSize size = icon == source && !selectedSize.isEmpty()
                    ? selectedSize : QSize(icon->width(), icon->height());
            if (!icon->replace(image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation))) return false;
        }
    }
    for (Icon *icon : legacy) {
        const QSize size(icon->width(), icon->height());
        const QPixmap bitmap = current.isValid() ? AdaptiveIcon::composeReplacement(image, current, size).preview
                : image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (!replaceLegacy(icon, bitmap)) return false;
    }
    if (editMask) {
        for (Icon *icon : family) icon->setMonochrome(masks.value(icon));
    }
    return true;
}

bool IconsModel::replaceLegacy(Icon *icon, const QPixmap &image)
{
    if (!icon->isLinkedLegacy()) legacyBeforeReplacement.insert(icon, icon->editState());
    return icon->replace(image, true);
}

bool IconsModel::revert(Icon *source)
{
    if (!source || source->isReadOnly()) return false;
    if (source->isLinkedLegacy()) {
        for (Icon *icon : icons) {
            if (icon->isAdaptiveIcon() && icon->getFamilyPath() == source->getFamilyPath()) {
                source = icon;
                break;
            }
        }
    }
    if (!source->isAdaptiveIcon() && !source->isXmlDrawableIcon()) return source->revert();

    bool ok = true;
    for (Icon *icon : xmlFamily(source)) ok = icon->revert() && ok;
    for (Icon *icon : legacyAlternatives(source)) {
        const auto it = legacyBeforeReplacement.find(icon);
        if (it == legacyBeforeReplacement.end()) continue;
        if (icon->isLinkedLegacy()) icon->restoreEditState(it.value());
        legacyBeforeReplacement.erase(it);
    }
    return ok;
}

void IconsModel::updateXmlFamily(Icon *source, bool updateLegacy)
{
    if (!source || source->isReadOnly() || (!source->isAdaptiveIcon() && !source->isXmlDrawableIcon())) {
        return;
    }

    if (source->hasReplacementBackground()) {
        replaceAdaptive(source, source->getForeground(), source->getReplacementBackground(), updateLegacy);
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
                replaceLegacy(icon, sourcePixmap.scaled(icon->width(), icon->height(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
            }
        }
    }
    qDebug() << "XML family replacement: update legacy =" << updateLegacy;
}

bool IconsModel::save(const QSet<QString> &modifiedDrawables, QString *failedPath, const std::function<bool()> &saveManifest)
{
    IconFiles files(savedFiles, failedPath);
    // One adaptive XML controls all densities. Never switch it to an incomplete set.
    QSet<QString> replacements;
    for (Icon *icon : icons) {
        if (icon->hasReplacementBackground()) replacements.insert(icon->getFamilyPath());
    }
    for (Icon *icon : icons) {
        if (icon->isAdaptiveIcon() && replacements.contains(icon->getFamilyPath()) && !icon->hasReplacementBackground()) {
            return files.fail(icon->getAdaptiveXmlPath());
        }
    }
    for (Icon *icon : icons) {
        if (!icon->stageFiles(files, modifiedDrawables.contains(icon->drawableReplacement()))) return false;
    }
    return files.commit(saveManifest);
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
        if ((*it)->getScope() == Icon::ScopeApplication && (*it)->getEntryRole() == Icon::EntryApplicationIcon && (*it)->isAdaptiveIcon()) return *it;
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
