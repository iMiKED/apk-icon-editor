#include "iconsmodel.h"
#include "adaptiveicon.h"
#include "globals.h"
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <algorithm>

namespace {

const IconLayer layers[] = { IconLayer::Foreground, IconLayer::Background, IconLayer::Monochrome };

bool sameImage(const QPixmap &a, const QPixmap &b)
{
    return a.cacheKey() == b.cacheKey() || a.toImage() == b.toImage();
}

bool sameLayer(const IconsModel::Appearance &a, const IconsModel::Appearance &b, IconLayer layer)
{
    const auto old = a.layers.value(layer);
    const auto current = b.layers.value(layer);
    return old.kind == current.kind && old.image == current.image
            && (layer != IconLayer::Monochrome || a.monochrome == b.monochrome);
}

}

IconsModel::Appearance IconsModel::appearance(const Icon *icon)
{
    IconsModel::Appearance result;
    result.preview = icon->getPixmap();
    result.redirected = icon->isXmlDrawableIcon() && icon->isModified();
    if (icon->isAdaptiveIcon()) {
        result.mask = icon->themedMask();
        result.monochrome = icon->hasMonochromeLayer();
        result.foregroundOnly = icon->modified && !icon->edits.hasColor() && !icon->hasReplacementBackground();
        auto edits = icon->layerEdits();
        if (icon->hasReplacementBackground() && icon->getReplacementBackground().image.isNull()) {
            edits.background.kind = LayerEdit::Solid;
            edits.background.color = icon->getReplacementBackground().color;
        }
        for (auto layer : layers) {
            result.layers.insert(layer, icon->layerSource(layer));
            const auto &edit = edits.at(layer);
            if (edit.changed()) result.adjustments.insert(layer, edit);
        }
    }
    return result;
}

IconsModel::Appearance IconsModel::baseline(const Icon *icon) const
{
    if (added.contains(icon)) return {};
    const auto saved = packed.constFind(icon);
    if (saved != packed.cend()) return saved->appearance;
    const auto &d = icon->getAdaptiveDescriptor();
    return {icon->originalPreview(), d.monochromeMask, d.layers, {}, d.monochromeDeclared};
}

void IconsModel::acceptChanges()
{
    // Keep Revert relative to the opened APK, but compare against the last
    // successful pack. Unedited variants already own their original artwork.
    packed.clear();
    for (Icon *icon : std::as_const(icons)) {
        if (icon->isModified()) packed.insert(icon, {appearance(icon), icon->editState()});
        if (added.contains(icon)) {
            icon->originalPixmap = icon->getPixmap();
            savedFiles.remove(icon->getFilename());
        }
    }
    for (Icon *icon : removed.keys()) {
        savedFiles.remove(icon->getFilename());
        legacyBeforeReplacement.remove(icon);
        delete icon;
    }
    added.clear();
    removed.clear();
    packedLegacy = legacyBeforeReplacement;
    pendingLegacy.clear();
}

QList<IconsModel::Change> IconsModel::changes() const
{
    QList<Change> result;
    for (const Icon *icon : icons) {
        if (icon->isReadOnly() || (!icon->isModified() && !added.contains(icon) && !packed.contains(icon))) continue;
        Change change;
        change.icon = icon;
        change.path = icon->getFilename();
        change.density = icon->getTitle();
        change.title = icon->getEntryRoleTitle();
        change.legacy = icon->isLegacyIcon();
        change.before = baseline(icon);
        change.after = appearance(icon);
        bool changedLayer = false;
        if (icon->isAdaptiveIcon()) {
            for (auto layer : layers) {
                // A reference replaced by a PNG matters even if its pixels match.
                if (sameLayer(change.before, change.after, layer)) continue;
                change.layer = layer;
                result.append(change);
                changedLayer = true;
            }
        }
        if (!changedLayer && (change.before.redirected != change.after.redirected
                || change.before.foregroundOnly != change.after.foregroundOnly
                || !sameImage(change.before.preview, change.after.preview))) result.append(change);
    }
    for (auto *icon : removed.keys()) {
        if (added.contains(icon)) continue;
        result.append({nullptr, icon->getFilename(), icon->getTitle(), icon->getEntryRoleTitle(),
                       icon->isLegacyIcon(), baseline(icon), {}});
    }
    return result;
}

Icon::EditState IconsModel::savedEdit(const Icon *icon) const
{
    const auto it = packed.constFind(icon);
    if (it != packed.cend()) return it->state;
    Icon::EditState original;
    original.image = original.rendered = icon->originalPreview();
    original.previewSize = icon->launcherSize();
    return original;
}

void IconsModel::restoreLayers(Icon *icon, const QSet<IconLayer> &targets)
{
    const auto saved = savedEdit(icon);
    if (targets.contains(IconLayer::Composite)) {
        icon->restoreEditState(saved);
        return;
    }

    auto state = icon->editState();
    const bool fg = targets.contains(IconLayer::Foreground);
    const bool bg = targets.contains(IconLayer::Background);
    if (fg || bg) {
        const auto before = baseline(icon);
        const auto current = appearance(icon);
        if ((fg || sameLayer(before, current, IconLayer::Foreground))
                && (bg || sameLayer(before, current, IconLayer::Background))) {
            // All colour edits are back at the checkpoint. Preserve the exact
            // write strategy, effects and editable transforms from that pack.
            state = saved;
        } else {
            // A quick replacement and a layer edit can have different write
            // strategies. Mix their full-size layers, never cropped previews.
            const auto &front = fg ? before : current;
            const auto &back = bg ? before : current;
            // Keep the editable effects and their unfiltered source together.
            // A full replacement, unlike a layer edit, has already fitted the
            // artwork to its own background, so use its prepared layer instead.
            if (fg) state = saved;
            const bool fitted = state.background.isValid();
            if (fitted) {
                state = {};
                state.edits.foreground = front.adjustments.value(IconLayer::Foreground);
            }
            state.edits.background = back.adjustments.value(IconLayer::Background);
            if (front.foregroundOnly && state.edits.background.changed()) {
                state.edits.foreground.kind = LayerEdit::Image;
                state.edits.foreground.image = state.image.toImage();
            }
            state.modified = state.edits.hasColor() || front.adjustments.contains(IconLayer::Foreground);
            if (state.previewSize.isEmpty()) state.previewSize = icon->launcherSize();
            const auto frontImage = front.layers.value(IconLayer::Foreground).image;
            const auto backImage = back.layers.value(IconLayer::Background).image;
            state.layers.foreground = QPixmap::fromImage(frontImage);
            if (fitted || !front.adjustments.contains(IconLayer::Foreground))
                state.image = state.rendered = state.modified ? state.layers.foreground : icon->originalPreview();
            state.layers.background = QPixmap::fromImage(backImage);
            state.layers.preview = AdaptiveIcon::composeLayers(frontImage, backImage, state.previewSize);
        }
    }
    const auto mask = targets.contains(IconLayer::Monochrome) ? saved : icon->editState();
    state.edits.monochrome = mask.edits.monochrome;
    state.monochromeEdited = mask.monochromeEdited;
    state.monochrome = mask.monochrome;
    icon->restoreEditState(state);
}

IconsModel::ReviewState IconsModel::restoreChanges(const QList<Change> &changes, bool allIcons)
{
    ReviewState previous;
    previous.hidden = removed;
    previous.linked = legacyBeforeReplacement;
    previous.pendingLegacy = pendingLegacy;
    QMap<Icon *, QSet<IconLayer>> targets;
    for (const auto &change : changes) {
        if (!change.icon) {
            for (auto *icon : removed.keys())
                if (icon->getFilename() == change.path) targets[icon].insert(IconLayer::Composite);
        } else {
            for (auto *icon : std::as_const(icons)) {
                if (!icon->isReadOnly() && (icon == change.icon || change.icon->sameXmlFamily(icon)))
                    targets[icon].insert(change.layer);
            }
        }
    }
    // A linked bitmap can look identical to the checkpoint and have no row.
    // Restoring the entire group must not revive an earlier manual replacement.
    if (allIcons) {
        for (auto *icon : pendingLegacy.keys()) {
            if (icon->isLinkedLegacy() && !removed.contains(icon)) targets[icon].insert(IconLayer::Composite);
        }
    }
    QMap<QString, Icon *> affected;
    for (auto it = targets.cbegin(); it != targets.cend(); ++it) {
        auto *icon = it.key();
        previous.edits.insert(icon, icon->editState());
        if (added.contains(icon)) {
            hide(icon, {});
            continue;
        }
        restoreLayers(icon, it.value());
        if (removed.remove(icon)) addIcons({icon});
        if (icon->isLegacyIcon()) {
            pendingLegacy.remove(icon);
            if (packedLegacy.contains(icon)) legacyBeforeReplacement[icon] = packedLegacy.value(icon);
            else legacyBeforeReplacement.remove(icon);
        }
        if (!icon->isAdaptiveIcon() || (it->size() == 1 && it->contains(IconLayer::Monochrome))) continue;
        auto &largest = affected[icon->getFamilyPath()];
        if (!largest || largest->launcherSize().width() < icon->launcherSize().width()) largest = icon;
    }
    // Only linked sizes follow a colour restore. A separate manual edit, even
    // to just one Legacy density, must survive the operation.
    for (auto *icon : pendingLegacy.keys()) {
        auto *source = affected.value(icon->getFamilyPath());
        if (!source || !icon->isLinkedLegacy() || removed.contains(icon)) continue;
        previous.edits.insert(icon, icon->editState());
        const auto current = appearance(source);
        const auto before = baseline(source);
        if (sameLayer(current, before, IconLayer::Foreground) && sameLayer(current, before, IconLayer::Background)) {
            icon->restoreEditState(pendingLegacy.take(icon));
            if (!icon->isLinkedLegacy()) legacyBeforeReplacement.remove(icon);
        } else {
            icon->replace(source->getPixmap().scaled(icon->width(), icon->height(),
                                                    Qt::IgnoreAspectRatio, Qt::SmoothTransformation), true);
        }
    }
    return previous;
}

void IconsModel::exchange(ReviewState &state)
{
    // Undo and redo exchange the same implicitly shared data. No files are
    // read, written or decoded while traversing the review history.
    state.linked.swap(legacyBeforeReplacement);
    state.pendingLegacy.swap(pendingLegacy);
    const auto hidden = removed;
    for (auto it = state.edits.begin(); it != state.edits.end(); ++it) {
        auto *icon = it.key();
        const auto current = icon->editState();
        icon->restoreEditState(it.value());
        it.value() = current;
        if (state.hidden.contains(icon) && !hidden.contains(icon)) hide(icon, state.hidden.value(icon));
        if (!state.hidden.contains(icon) && removed.remove(icon)) addIcons({icon});
    }
    state.hidden = hidden;
}

IconsModel::~IconsModel()
{
    qDeleteAll(icons);
    qDeleteAll(removed.keys());
}

void IconsModel::add(const QString &filename, Icon::Type type, Icon::Scope scope, Icon::EntryRole entryRole)
{
    for (auto *icon : removed.keys()) {
        if (icon->getFilename() != filename) continue;
        removed.remove(icon);
        if (added.contains(icon)) icon->revert();
        else icon->restoreEditState(savedEdit(icon));
        addIcons({icon});
        return;
    }
    auto *icon = new Icon(filename, type, scope, entryRole);
    added.insert(icon);
    addIcons({ icon });
}

bool IconsModel::addBitmap(const QString &path, Icon::Type type, const QImage &image)
{
    if (image.isNull()) return false;
    for (auto *icon : removed.keys()) {
        if (icon->getFilename() != path) continue;
        add(path, type);
        return icon->replace(QPixmap::fromImage(image));
    }
    if (QFileInfo::exists(path)) return false;
    auto *icon = new Icon(path, image, {}, type, Icon::ScopeApplication, Icon::EntryApplicationIcon);
    added.insert(icon);
    addIcons({icon});
    return true;
}

bool IconsModel::hasAddition(bool banner) const
{
    for (auto *icon : icons)
        if (added.contains(icon) && (icon->getType() == Icon::TvBanner) == banner) return true;
    return false;
}

void IconsModel::addIcons(const QList<Icon *> &items)
{
    if (items.isEmpty()) return;
    beginInsertRows(QModelIndex(), icons.count(), icons.count() + items.count() - 1);
    for (Icon *icon : items) {
        icons.append(icon);
        if (icon->parent() == this) continue;
        icon->setParent(this);
        connect(icon, &Icon::updated, this, [this, icon]() {
            const QModelIndex changed = index(icons.indexOf(icon), 0);
            if (changed.isValid()) emit dataChanged(changed, changed);
        });
    }
    qDebug() << "Added icon variants:" << items.size();
    endInsertRows();
    sortIcons();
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
    if (!icons.contains(icon) || icon->isReadOnly()) return false;
    QByteArray original;
    if (!added.contains(icon)) {
        QFile input(icon->getFilename());
        if (!input.open(QIODevice::ReadOnly)) return false;
        original = input.readAll();
        if (input.error() != QFile::NoError) return false;
    }
    hide(icon, original);
    return true;
}

void IconsModel::hide(Icon *icon, const QByteArray &bytes)
{
    const int row = icons.indexOf(icon);
    beginRemoveRows({}, row, row);
    icons.removeAt(row);
    removed.insert(icon, bytes);
    endRemoveRows();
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
            const QSize size = icon->getType() == source->getType() && !selectedSize.isEmpty()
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

bool IconsModel::applyLayers(Icon *source, const LayerEdits &edits, bool updateLegacy)
{
    if (!source || !source->isAdaptiveIcon() || source->isReadOnly()) return false;
    const auto family = xmlFamily(source);
    if (!family.contains(source)) return false;
    const auto legacy = updateLegacy ? legacyAlternatives(source) : QList<Icon *>();
    if (edits.foreground.kind == LayerEdit::Removed || edits.foreground.kind == LayerEdit::Solid
            || edits.background.kind == LayerEdit::Removed || edits.monochrome.kind == LayerEdit::Solid
            || (edits.background.kind == LayerEdit::Solid && !edits.background.color.isValid())) return false;

    // Nothing in the model changes until all densities and legacy targets have passed validation.
    struct Prepared {
        AdaptiveLayers layers;
        MonochromeLayer mask;
    };
    QMap<Icon *, Prepared> pending;
    QPixmap largest;
    for (Icon *icon : family) {
        const auto &d = icon->getAdaptiveDescriptor();
        if (icon->isReadOnly() || (edits.foreground.changed() && d.fullForegroundPath.isEmpty())
                || (edits.background.changed() && d.fullBackgroundPath.isEmpty())
                || (edits.monochrome.changed() && d.customMonochromePath.isEmpty())) return false;
        auto &item = pending[icon];
        auto &layers = item.layers;
        if (edits.hasColor()) {
            const auto fg = edits.source(*icon, IconLayer::Foreground).image;
            const auto bg = edits.source(*icon, IconLayer::Background).image;
            if (fg.isNull() || (bg.isNull() && edits.background.changed())) return false;
            layers.foreground = QPixmap::fromImage(fg);
            layers.background = QPixmap::fromImage(bg);
            layers.preview = AdaptiveIcon::composeLayers(fg, bg, icon->launcherSize());
        } else {
            layers.preview = icon->originalPreview();
        }
        if (layers.preview.isNull()) return false;
        if (largest.width() < layers.preview.width()) largest = layers.preview;
        if (edits.monochrome.changed() && edits.monochrome.kind != LayerEdit::Removed) {
            item.mask = AdaptiveIcon::prepareMonochrome(edits.source(*icon, IconLayer::Monochrome).image,
                                                       icon->launcherSize());
            if (item.mask.status != MonochromeLayer::Ready) return false;
        }
    }
    QMap<Icon *, QPixmap> bitmaps;
    for (Icon *icon : legacy) {
        if (icon->isReadOnly()) return false;
        const auto image = largest.scaled(icon->width(), icon->height(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (image.isNull()) return false;
        bitmaps.insert(icon, image);
    }
    for (Icon *icon : family) {
        const auto &item = pending[icon];
        icon->resetEffects();
        icon->edits = edits;
        icon->replacementBackground = {};
        icon->previewSize = icon->launcherSize();
        icon->replacementLayers = item.layers;
        icon->pixmap = icon->pixmapFx = edits.hasColor() ? item.layers.foreground : icon->originalPreview();
        icon->modified = edits.hasColor();
        icon->replacementMonochrome = item.mask;
        icon->monochromeEdited = edits.monochrome.changed()
                && (!item.mask.image.isNull() || icon->getAdaptiveDescriptor().monochromeDeclared);
    }
    for (Icon *icon : legacy) replaceLegacy(icon, bitmaps.value(icon));
    for (Icon *icon : family) emit icon->updated();
    qDebug().noquote() << "Applied adaptive layers:" << Path::display(source->getAdaptiveXmlPath())
                       << "densities:" << family.size() << "legacy:" << legacy.size()
                       << "foreground:" << edits.foreground.changed() << "background:" << edits.background.changed()
                       << "monochrome:" << edits.monochrome.changed();
    return true;
}

bool IconsModel::replaceLegacy(Icon *icon, const QPixmap &image)
{
    if (!icon->isLinkedLegacy() || !pendingLegacy.contains(icon)) pendingLegacy.insert(icon, icon->editState());
    if (!icon->isLinkedLegacy()) legacyBeforeReplacement.insert(icon, icon->editState());
    return icon->replace(image, true);
}

bool IconsModel::revertMonochrome(Icon *source)
{
    if (!source || !source->isAdaptiveIcon() || !source->hasMonochromeEdit()) return false;
    const auto family = xmlFamily(source);
    if (family.isEmpty() || std::any_of(family.cbegin(), family.cend(), [](const Icon *icon) {
            return icon->isReadOnly();
        })) return false;
    for (Icon *icon : family) {
        icon->replacementMonochrome = {};
        icon->edits.monochrome = {};
        icon->monochromeEdited = false;
        emit icon->updated();
    }
    return true;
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
        pendingLegacy.remove(icon);
        legacyBeforeReplacement.erase(it);
    }
    return ok;
}

void IconsModel::updateXmlFamily(Icon *source, bool updateLegacy)
{
    if (!source || source->isReadOnly() || (!source->isAdaptiveIcon() && !source->isXmlDrawableIcon())) {
        return;
    }

    if (source->edits.hasColor()) {
        applyLayers(source, source->layerEdits(), updateLegacy);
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

bool IconsModel::save(const QSet<QString> &modifiedDrawables, QString *failedPath,
                      const std::function<bool()> &saveManifest, bool checkOnly)
{
    IconFiles files(savedFiles, failedPath, checkOnly);
    for (auto it = removed.cbegin(); it != removed.cend(); ++it) {
        const auto *icon = it.key();
        if (!added.contains(icon) && !files.stageRemoval(icon->getFilename(), it.value(),
                icon->virtualIcon ? QPixmap() : icon->originalPreview())) return false;
    }
    // One adaptive XML controls all densities. Never switch it to an incomplete set.
    QMap<QString, const Icon *> families, editedBindings;
    QSet<QString> removedMasks, foregrounds;
    for (const Icon *icon : icons) {
        if (!icon->isAdaptiveIcon()) continue;
        const auto family = icon->getFamilyPath();
        const auto path = icon->getAdaptiveDescriptor().writePath();
        const auto *other = families.value(family, icon);
        if (other->hasReplacementBackground() != icon->hasReplacementBackground()
                || other->edits.background.changed() != icon->edits.background.changed()
                // With a shared edited background every density stages both
                // layers if any one density needs a new foreground reference.
                || (!icon->edits.background.changed() && other->edits.foreground.changed() != icon->edits.foreground.changed())
                || other->replacementMonochrome.image.isNull() != icon->replacementMonochrome.image.isNull())
            return files.fail(path);
        families.insert(family, icon);
        if (icon->hasMonochromeEdit() && !icon->hasMonochromeLayer()) removedMasks.insert(family);
        if (icon->modified && (!icon->edits.hasColor() || icon->edits.foreground.changed()
                              || icon->hasForegroundEffect())) foregrounds.insert(path);
        if (icon->isModified()) editedBindings.insert(path, icon);
    }
    for (const Icon *icon : icons) {
        if (added.contains(icon)) {
            if (!files.stageImage(icon->getFilename(), icon->getPixmap(), true)) return false;
            continue;
        }
        const QString path = icon->getAdaptiveDescriptor().writePath();
        if (icon->isAdaptiveIcon()) {
            // Two families can overlap at just one density. Do not change an unedited neighbour.
            const auto *owner = editedBindings.value(path);
            if (owner && (icon->isReadOnly() || !icon->sameXmlFamily(owner))) return files.fail(path);
            // Removal is a no-op for XML variants that never declared a mask.
            if (removedMasks.contains(icon->getFamilyPath()) && icon->hasMonochromeLayer()) return files.fail(path);
        }
        if (!icon->stageFiles(files, modifiedDrawables.contains(icon->drawableReplacement()), foregrounds.contains(path)))
            return false;
    }
    return files.commit(saveManifest);
}

bool IconsModel::restoreFiles(const IconFiles::History &previous, QString *failedPath,
                              const std::function<bool()> &restoreManifest)
{
    return IconFiles(savedFiles, failedPath).restore(previous, restoreManifest);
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
