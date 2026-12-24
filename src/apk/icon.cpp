#include "icon.h"
#include "adaptiveicon.h"
#include "globals.h"
#include "iconfiles.h"
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QLabel>
#include <QDebug>

static QString drawableRef(const QString &path)
{
    return "@drawable/" + QFileInfo(path).completeBaseName();
}

QByteArray LayerSource::xmlData() const
{
    if (kind == InlineXml) return inlineXml;
    if (kind != Xml) return {};
    QFile file(path);
    if (!file.open(QFile::ReadOnly)) return {};
    const auto data = file.readAll();
    return file.error() == QFile::NoError ? data : QByteArray();
}

QImage LayerSource::pngImage() const
{
    return image.format() == QImage::Format_Alpha8 ? image.convertToFormat(QImage::Format_ARGB32) : image;
}

Icon::Icon(QString filename, Type type, Scope scope, EntryRole entryRole)
    : Icon(filename, QImage(filename), {}, type, scope, entryRole)
{
}

Icon::Icon(QString filename, const QImage &image, const LegacyIconDescriptor &descriptor, Type type, Scope scope, EntryRole entryRole)
    : filePath(filename), legacyDescriptor(descriptor)
{
    this->type = type;
    this->scope = scope;
    this->entryRole = entryRole;
    modified = false;
    virtualIcon = false;

    qualifiers = QFileInfo(filename).path().split('/').last().split('-').mid(1);

    // Guess qualifier from icon type:
    if (qualifiers.isEmpty() && type != Unknown) {
        QString dpi;
        switch (type) {
            case Ldpi: dpi = "ldpi"; break;
            case Mdpi: dpi = "mdpi"; break;
            case Hdpi: dpi = "hdpi"; break;
            case Tvdpi: dpi = "tvdpi"; break;
            case Xhdpi: dpi = "xhdpi"; break;
            case Xxhdpi: dpi = "xxhdpi"; break;
            case Xxxhdpi: dpi = "xxxhdpi"; break;
        }
        if (!dpi.isEmpty()) {
            qualifiers.append(dpi);
        }
    }
    // Guess icon type from qualifiers:
    if (type == Unknown && !qualifiers.isEmpty()) {
        foreach (const QString &qualifier, qualifiers) {
            if (qualifier == "ldpi") { this->type = Ldpi; break; }
            else if (qualifier == "mdpi") { this->type = Mdpi; break; }
            else if (qualifier == "hdpi") { this->type = Hdpi; break; }
            else if (qualifier == "tvdpi") { this->type = Tvdpi; break; }
            else if (qualifier == "xhdpi") { this->type = Xhdpi; break; }
            else if (qualifier == "xxhdpi") { this->type = Xxhdpi; break; }
            else if (qualifier == "xxxhdpi") { this->type = Xxxhdpi; break; }
        }
    }

    originalPixmap = QPixmap::fromImage(image);
    revert();
}

Icon::Icon(QString filename, const QPixmap &pixmap, const QStringList &saveTargets, Type type, Scope scope, EntryRole entryRole)
    : Icon(filename, QImage(), {}, type, scope, entryRole)
{
    qualifiers.clear();
    QString dpi;
    switch (type) {
        case Ldpi: dpi = "ldpi"; break;
        case Mdpi: dpi = "mdpi"; break;
        case Hdpi: dpi = "hdpi"; break;
        case Tvdpi: dpi = "tvdpi"; break;
        case Xhdpi: dpi = "xhdpi"; break;
        case Xxhdpi: dpi = "xxhdpi"; break;
        case Xxxhdpi: dpi = "xxxhdpi"; break;
        default: break;
    }
    if (!dpi.isEmpty()) {
        qualifiers.append(dpi);
    }
    this->saveTargets = saveTargets;
    virtualIcon = true;
    originalPixmap = pixmap;
    setPixmap(pixmap);
}

Icon::Icon(QString filename, const QPixmap &pixmap, const QStringList &saveTargets, const AdaptiveIconDescriptor &adaptiveDescriptor, Type type, Scope scope, EntryRole entryRole)
    : Icon(filename, pixmap, saveTargets, type, scope, entryRole)
{
    this->adaptiveDescriptor = adaptiveDescriptor;
}

Icon::Icon(QString filename, const QPixmap &pixmap, const QStringList &saveTargets, const XmlDrawableIconDescriptor &xmlDrawableDescriptor, Type type, Scope scope, EntryRole entryRole)
    : Icon(filename, pixmap, saveTargets, type, scope, entryRole)
{
    this->xmlDrawableDescriptor = xmlDrawableDescriptor;
}

bool Icon::load(QString filename)
{
    filePath = filename;
    originalPixmap = QPixmap(filename);
    return revert();
}

Icon::Icon(QString filename, const LegacyIconDescriptor &descriptor, Type type, Scope scope, EntryRole entryRole)
    : Icon(filename, type, scope, entryRole)
{
    legacyDescriptor = descriptor;
}

bool Icon::isReadOnly() const
{
    return previewOnly || (isXmlDrawableIcon() && xmlDrawableDescriptor.replacementRef.isEmpty()) || legacyDescriptor.readOnly
            || (isAdaptiveIcon() && adaptiveDescriptor.usesReadOnlySplitResources);
}

QString Icon::getResourceRef() const
{
    if (!launcherResource.isEmpty()) return launcherResource;
    if (isAdaptiveIcon()) return adaptiveDescriptor.resourceRef;
    if (isLegacyIcon()) return legacyDescriptor.resourceRef;
    return xmlDrawableDescriptor.resourceRef;
}

QString Icon::getFamilyPath() const
{
    if (!adaptiveDescriptor.familyXmlPath.isEmpty()) return adaptiveDescriptor.familyXmlPath;
    return isAdaptiveIcon() ? adaptiveDescriptor.xmlPath : legacyDescriptor.adaptiveXmlPath;
}

QString Icon::drawableReplacement() const
{
    if (!adaptiveDescriptor.detachedXmlPath.isEmpty() && !isReadOnly())
        return drawableRef(adaptiveDescriptor.detachedXmlPath);
    return xmlDrawableDescriptor.replacementRef;
}

bool Icon::sameXmlFamily(const Icon *other) const
{
    if (!other) return false;
    if (isCalendarDay() || other->isCalendarDay())
        return isCalendarDay() && other->isCalendarDay() && day.number == other->day.number && day.arrays == other->day.arrays;
    if (isAdaptiveIcon()) return other->isAdaptiveIcon() && getFamilyPath() == other->getFamilyPath();
    // Two manifest entries (including values aliases) can resolve to the same XML.
    return isXmlDrawableIcon() && other->isXmlDrawableIcon()
            && entryRole == other->entryRole && launcherComponent == other->launcherComponent
            && getResourceRef() == other->getResourceRef();
}

bool Icon::save(const QString &filename) const
{
    if (filename.isEmpty() || getPixmap().isNull()) return false;
    const char *format = QFileInfo(filename).suffix().isEmpty() ? "PNG" : nullptr;
    if (isAdaptiveIcon() || isXmlDrawableIcon()) {
        qDebug().noquote() << "Exporting icon preview:\n" + getToolTip();
        qDebug().noquote() << "Export file:" << Path::display(filename);
    }
    return QDir().mkpath(QFileInfo(filename).absolutePath()) && getPixmap().save(filename, format, 100);
}

bool Icon::stageFiles(IconFiles &files, bool saveFamily, bool writeForeground) const
{
    if (isReadOnly() || (!isModified() && !saveFamily && !writeForeground)) return true;
    if (isCalendarDay() && !files.stageDay(*this)) return false;
    if (monochromeEdited) {
        if (!replacementMonochrome.image.isNull()
                && !files.stageImage(adaptiveDescriptor.customMonochromePath,
                                     QPixmap::fromImage(replacementMonochrome.image.convertToFormat(QImage::Format_ARGB32)), true))
            return false;
    }
    if (edits.hasColor()) {
        if (writeForeground && !files.stageImage(adaptiveDescriptor.fullForegroundPath, pixmapFx, true)) return false;
        if (edits.background.changed()
                && !files.stageImage(adaptiveDescriptor.fullBackgroundPath, replacementLayers.background, true)) return false;
        return files.stageXml(*this, writeForeground);
    }
    if (hasReplacementBackground()) {
        if (!files.checking()) qDebug().noquote() << "Saving adaptive icon layers:\n" + getToolTip();
        return files.stageImage(adaptiveDescriptor.fullForegroundPath, replacementLayers.foreground, true)
                && files.stageImage(adaptiveDescriptor.fullBackgroundPath, replacementLayers.background, true)
                && files.stageXml(*this, true);
    }
    if (isAdaptiveIcon() && !modified && !writeForeground) return files.stageXml(*this, false);
    if (!virtualIcon) return files.stageImage(filePath, getPixmap(), false, originalPixmap);
    if (saveTargets.isEmpty()) return files.fail(filePath);
    if (isAdaptiveIcon() && !files.checking()) qDebug().noquote() << "Saving adaptive icon write-back:\n" + getToolTip();
    // Resize and effects can modify just one density. Keep the others' original layers,
    // not their flattened previews, when switching a shared XML to the new reference.
    const auto bitmap = isAdaptiveIcon() && !modified
            ? QPixmap::fromImage(layerSource(IconLayer::Foreground).image) : getPixmap();
    for (const QString &target : saveTargets) {
        if (!files.stageImage(target, bitmap, isXmlDrawableIcon() || adaptiveDescriptor.needsXmlPatch()))
            return false;
    }
    return !isAdaptiveIcon() || files.stageXml(*this, true);
}

bool Icon::replace(QPixmap pixmap, bool linkLegacy)
{
    if (edits.hasColor()) return false;
    if (hasReplacementBackground()) return replaceAdaptive(pixmap, replacementBackground);
    if (pixmap.isNull() || legacyDescriptor.readOnly || previewOnly) {
        return false;
    }
    if (isAdaptiveIcon() && adaptiveDescriptor.usesReadOnlySplitResources) {
        qWarning().noquote() << "Adaptive icon replacement blocked because it uses read-only split APK resources:\n" + getToolTip();
        return false;
    }
    if (isXmlDrawableIcon() && isReadOnly()) {
        qWarning().noquote() << "XML drawable icon replacement blocked because write-back is not supported yet:\n" + getToolTip();
        return false;
    }
    if (isAdaptiveIcon()) {
        qDebug().noquote() << "Replacing adaptive icon:\n" + getToolTip();
        qDebug().noquote() << "Adaptive icon replacement policy:"
                           << "foreground-only;"
                           << "background layer is preserved;"
                           << "custom foreground XML patch will be used"
                           << (adaptiveDescriptor.usesReadOnlySplitResources
                               ? "split APK resources are read-only and will not be repacked"
                               : "");
    }
    if (linkLegacy) resetEffects();
    setPixmap(pixmap);
    modified = true;
    linkedLegacy = linkLegacy && isLegacyIcon();
    emit updated();
    return true;
}

bool Icon::replaceAdaptive(const QPixmap &image, const AdaptiveBackground &background)
{
    if (!isAdaptiveIcon() || isReadOnly() || !background.isValid() || image.isNull()
            || adaptiveDescriptor.fullForegroundPath.isEmpty() || adaptiveDescriptor.fullBackgroundPath.isEmpty()) return false;
    edits = {};
    resetEffects();
    previewSize = originalPixmap.size();
    replacementBackground = background;
    setPixmap(image);
    modified = true;
    emit updated();
    return !replacementLayers.preview.isNull();
}

bool Icon::resize(QSize size)
{
    if (isReadOnly() || size.isEmpty()) return false;
    if (edits.hasColor() || hasReplacementBackground()) {
        previewSize = size;
        applyEffects();
    } else {
        setPixmap(pixmap.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    }
    modified = true;
    emit updated();
    return !pixmap.isNull();
}

bool Icon::resize(int w, int h)
{
    return resize(QSize(w, h));
}

void Icon::resetEffects()
{
    angle      = 0;
    isColorize = false;
    isFlipX    = false;
    isFlipY    = false;
    color      = Qt::black;
    depth      = 1.0;
    blur       = 1.0;
    corners    = 0;
}

bool Icon::revert()
{
    edits = {};
    resetEffects();
    monochromeEdited = false;
    replacementMonochrome = {};
    replacementBackground = {};
    replacementLayers = {};
    setPixmap(originalPixmap);
    modified = false;
    emit updated();
    return !pixmap.isNull();
}

Icon::EditState Icon::editState() const
{
    return { pixmap, modified, linkedLegacy, isColorize, isFlipX, isFlipY, angle, color, depth, blur, corners,
             pixmapFx, edits, replacementBackground, replacementLayers, previewSize, monochromeEdited, replacementMonochrome };
}

void Icon::restoreEditState(const EditState &state)
{
    isColorize = state.colorize;
    isFlipX = state.flipX;
    isFlipY = state.flipY;
    angle = state.angle;
    color = state.color;
    depth = state.depth;
    blur = state.blur;
    corners = state.corners;
    pixmap = state.image;
    pixmapFx = state.rendered;
    edits = state.edits;
    replacementBackground = state.background;
    replacementLayers = state.layers;
    previewSize = state.previewSize;
    monochromeEdited = state.monochromeEdited;
    replacementMonochrome = state.monochrome;
    modified = state.modified;
    linkedLegacy = state.linkedLegacy;
    emit updated();
}

QString Icon::getFilename() const
{
    return filePath;
}

QString Icon::getAdaptiveXmlPath() const
{
    return adaptiveDescriptor.xmlPath;
}

const AdaptiveIconDescriptor &Icon::getAdaptiveDescriptor() const
{
    return adaptiveDescriptor;
}

QString Icon::getXmlDrawablePath() const
{
    return xmlDrawableDescriptor.xmlPath;
}

Icon::Type Icon::getType() const
{
    return type;
}

Icon::Scope Icon::getScope() const
{
    return scope;
}

Icon::EntryRole Icon::getEntryRole() const
{
    return entryRole;
}

void Icon::setLauncherDetails(const QString &component, const QString &resource)
{
    launcherComponent = component;
    launcherResource = resource;
}

QString Icon::getEntryRoleTitle() const
{
    if (isCalendarDay()) return tr("Day %1").arg(day.label());
    if (isDisabledLauncher()) {
        QString name = launcherComponent.section('.', -1);
        if (name.isEmpty()) name = getResourceRef().section('/', -1);
        const bool round = entryRole == EntryActivityRoundIcon || entryRole == EntryActivityAliasRoundIcon;
        return round ? tr("%1 (disabled, round)").arg(name) : tr("%1 (disabled)").arg(name);
    }
    switch (entryRole) {
        case EntryApplicationIcon: return tr("Application icon");
        case EntryApplicationRoundIcon: return tr("Application roundIcon");
        case EntryActivityIcon: return tr("Launcher activity icon");
        case EntryActivityRoundIcon: return tr("Launcher activity roundIcon");
        case EntryActivityAliasIcon: return tr("Launcher activity-alias icon");
        case EntryActivityAliasRoundIcon: return tr("Launcher activity-alias roundIcon");
    }
    return tr("Launcher icon");
}

int Icon::getEntryPriority() const
{
    switch (entryRole) {
        case EntryApplicationIcon: return 0;
        case EntryApplicationRoundIcon: return 1;
        case EntryActivityIcon: return 2;
        case EntryActivityRoundIcon: return 3;
        case EntryActivityAliasIcon: return 4;
        case EntryActivityAliasRoundIcon: return 5;
    }
    return 10;
}

bool Icon::isAdaptiveIcon() const
{
    return adaptiveDescriptor.isValid();
}

bool Icon::isXmlDrawableIcon() const
{
    return xmlDrawableDescriptor.isValid();
}

QString Icon::getTitle() const
{
    if (type == TvBanner) {
        return getQualifiers().isEmpty()
            ? tr("TV Banner")
            : tr("TV Banner") + " - " + getQualifiers().join(" - ").toUpper();
    }
    return getQualifiers().join(" - ").toUpper();
}

QString Icon::oemToolTip() const
{
    switch (oem) {
    case OemIcon::LiveIcon: {
        const QString label = "Samsung LiveIconSupport";
        if (adaptiveDescriptor.clock && !adaptiveDescriptor.clock->bitmapHands) return {};
        if (adaptiveDescriptor.clock || adaptiveDescriptor.calendar) {
            const auto mode = adaptiveDescriptor.clock ? tr("Hour and minute hands") : tr("Date and weekday");
            return label + ": " + mode + "\n" + tr("Edits affect only the static icon.");
        }
        return "LiveIconSupport: " + tr("No compatible live layers found.");
    }
    case OemIcon::FancyIcon:
    case OemIcon::MiuiTheme:
        return (oem == OemIcon::FancyIcon ? QString("support_fancy_icon") : QString("MIUI"))
               + ": " + tr("The launcher or system theme may change this icon.");
    case OemIcon::None:
        return {};
    }
    return {};
}

QString Icon::getToolTip() const
{
    QString entry = getEntryRoleTitle();
    if (isCalendarDay()) entry += "\n@array/" + day.arrays.keys().join("\n@array/");
    if (!launcherComponent.isEmpty()) entry += "\n" + launcherComponent;
    const auto oemInfo = oemToolTip();
    if (!oemInfo.isEmpty()) entry += "\n\n" + oemInfo;
    if (isXmlDrawableIcon()) {
        QStringList lines;
        const bool bitmap = isCalendarDay() && xmlDrawableDescriptor.rootTag == "bitmap";
        lines << (bitmap ? tr("Bitmap icon") : tr("XML drawable launcher icon"));
        lines << "";
        lines << tr("Launcher entry:") << entry;
        lines << "";
        if (!bitmap) lines << tr("XML:");
        lines << Path::display(xmlDrawableDescriptor.xmlPath);
        if (!xmlDrawableDescriptor.resourceRef.isEmpty()) {
            lines << tr("Resource:") << xmlDrawableDescriptor.resourceRef;
        }
        if (!bitmap && !xmlDrawableDescriptor.rootTag.isEmpty()) {
            lines << tr("Root tag:") << xmlDrawableDescriptor.rootTag;
        }
        lines << "";
        lines << tr("Preview source:") << (bitmap ? tr("Bitmap icon") : tr("Rendered XML drawable"));
        lines << "";
        lines << tr("Write-back:");
        if (isReadOnly()) {
            lines << tr("Mode: preview/export only");
            if (!previewOnly) lines << tr("Read-only split APK resource");
        } else {
            lines << tr("Bitmap icon") << xmlDrawableDescriptor.replacementRef;
            for (const QString &target : saveTargets) lines << Path::display(target);
        }
        return lines.join("\n");
    }

    if (!isAdaptiveIcon()) {
        return (isLegacyIcon() ? tr("Legacy bitmap alternative") : tr("Bitmap icon"))
                + "\n\n" + tr("Launcher entry:") + "\n" + entry
                + (getResourceRef().isEmpty() ? QString() : "\n" + getResourceRef())
                + "\n\n" + Path::display(filePath)
                + (previewOnly ? "\n\n" + tr("Mode: preview/export only") : QString())
                + (legacyDescriptor.readOnly ? "\n\n" + tr("Read-only split APK resource") : QString());
    }

    QStringList lines;
    lines << tr("Adaptive XML icon");
    lines << "";
    lines << tr("Launcher entry:") << entry;
    lines << "";
    lines << tr("XML:") << Path::display(adaptiveDescriptor.xmlPath);
    lines << "";
    lines << tr("Preview source:") << tr("composed XML layers with AOSP-style layer inset");
    if (!adaptiveDescriptor.previewPath.isEmpty()) {
        lines << Path::display(adaptiveDescriptor.previewPath);
    }
    if (adaptiveDescriptor.splitResourcesAvailable) {
        lines << "";
        lines << tr("Split APK resources:");
        if (adaptiveDescriptor.usesReadOnlySplitResources) {
            lines << tr("Used for preview only; split APK repacking is not supported yet.");
            QStringList displaySplitPaths;
            foreach (const QString &path, adaptiveDescriptor.splitResourcePaths) {
                displaySplitPaths << Path::display(path);
            }
            if (!displaySplitPaths.isEmpty()) {
                lines << displaySplitPaths.join("\n");
            }
        } else {
            lines << tr("Loaded read-only; this icon resolves from base APK resources.");
        }
    }
    lines << "";
    if (edits.hasColor()) {
        const auto &fg = adaptiveDescriptor.foregroundRef;
        const auto &bg = adaptiveDescriptor.backgroundRef;
        lines << tr("Foreground:") << (edits.foreground.changed() || hasForegroundEffect()
                     ? drawableRef(adaptiveDescriptor.fullForegroundPath) : fg.isEmpty() ? tr("inline XML/vector layer") : fg);
        lines << "" << tr("Background:") << (edits.background.changed()
                     ? drawableRef(adaptiveDescriptor.fullBackgroundPath) : bg.isEmpty() ? tr("inline XML/vector layer") : bg);
    } else if (hasReplacementBackground()) {
        lines << tr("Foreground:") << drawableRef(adaptiveDescriptor.fullForegroundPath);
        lines << "" << tr("Background:") << drawableRef(adaptiveDescriptor.fullBackgroundPath);
        if (replacementBackground.image.isNull()) lines << replacementBackground.color.name().toUpper();
    } else {
        lines << tr("Foreground:") << (adaptiveDescriptor.foregroundRef.isEmpty() ? tr("inline XML/vector layer") : adaptiveDescriptor.foregroundRef);
        if (!adaptiveDescriptor.foregroundPath.isEmpty()) {
            lines << Path::display(adaptiveDescriptor.foregroundPath);
        } else {
            lines << tr("Vector/XML foreground");
        }
        lines << "";
        lines << tr("Background:") << adaptiveDescriptor.backgroundRef;
        if (!adaptiveDescriptor.backgroundPath.isEmpty()) {
            lines << Path::display(adaptiveDescriptor.backgroundPath);
        } else if (adaptiveDescriptor.backgroundColor.isValid()) {
            lines << adaptiveDescriptor.backgroundColor.name(QColor::HexArgb).toUpper();
        } else {
            lines << tr("Not resolved");
        }
    }
    if (monochromeEdited) {
        lines << "" << tr("Monochrome:") << (hasThemedPixmap()
                ? Path::display(adaptiveDescriptor.customMonochromePath) : tr("Removed"));
    } else if (!adaptiveDescriptor.monochromeRef.isEmpty() || hasThemedPixmap()) {
        lines << "";
        lines << tr("Monochrome:") << (adaptiveDescriptor.monochromeRef.isEmpty() ? tr("inline layer") : adaptiveDescriptor.monochromeRef);
        if (!adaptiveDescriptor.monochromePath.isEmpty()) {
            lines << Path::display(adaptiveDescriptor.monochromePath);
        } else if (adaptiveDescriptor.monochromeColor.isValid()) {
            lines << adaptiveDescriptor.monochromeColor.name(QColor::HexArgb).toUpper();
        } else if (hasThemedPixmap()) {
            lines << tr("Vector/XML monochrome layer");
        } else {
            lines << tr("Not resolved");
        }
        lines << tr("Used by Android themed icons; not used for the normal preview.");
    }
    lines << "";
    lines << tr("Write-back:");
    if (previewOnly) {
        lines << tr("Mode: preview/export only");
        return lines.join("\n");
    }
    if (edits.hasColor()) {
        if (edits.foreground.changed() || hasForegroundEffect()) lines << Path::display(adaptiveDescriptor.fullForegroundPath);
        if (edits.background.changed()) lines << Path::display(adaptiveDescriptor.fullBackgroundPath);
        return lines.join("\n");
    }
    if (monochromeEdited && !modified) {
        lines << tr("Mode: monochrome only");
        return lines.join("\n");
    }
    if (hasReplacementBackground()) {
        lines << tr("Mode: replace foreground and background")
              << Path::display(adaptiveDescriptor.fullForegroundPath)
              << Path::display(adaptiveDescriptor.fullBackgroundPath);
        return lines.join("\n");
    }
    lines << tr("Mode: foreground-only replacement");
    lines << tr("Target: custom bitmap foreground");
    if (!adaptiveDescriptor.customForegroundRef.isEmpty()) {
        lines << adaptiveDescriptor.customForegroundRef;
    }
    if (!saveTargets.isEmpty()) {
        QStringList displayTargets;
        foreach (const QString &target, saveTargets) {
            displayTargets << Path::display(target);
        }
        lines << displayTargets.join("\n");
    }
    return lines.join("\n");
}

QPixmap Icon::getPixmap() const
{
    return edits.hasColor() || hasReplacementBackground() ? replacementLayers.preview : pixmapFx;
}

bool Icon::hasForegroundEffect() const
{
    return isColorize || isFlipX || isFlipY || angle || !qFuzzyIsNull(corners) || blur > 1.;
}

LayerEdits Icon::layerEdits() const
{
    LayerEdits result = edits;
    // Older commands (effects, mask-only editing) may have no editable transform.
    const auto copy = [this](LayerEdit &edit, IconLayer id) {
        edit = {};
        edit.image = layerSource(id).image;
        edit.kind = edit.image.isNull() ? LayerEdit::Removed : LayerEdit::Image;
    };
    if (modified && (!edits.hasColor() || hasForegroundEffect())) copy(result.foreground, IconLayer::Foreground);
    if (hasReplacementBackground()) copy(result.background, IconLayer::Background);
    if (monochromeEdited && !result.monochrome.changed()) copy(result.monochrome, IconLayer::Monochrome);
    return result;
}

QString Icon::layerName(IconLayer layer)
{
    switch (layer) {
        case IconLayer::Foreground: return tr("Foreground");
        case IconLayer::Background: return tr("Background");
        case IconLayer::Monochrome: return tr("Monochrome");
        default: return tr("Combined icon");
    }
}

QString Icon::layerKey(IconLayer layer)
{
    switch (layer) {
        case IconLayer::Foreground: return "foreground";
        case IconLayer::Background: return "background";
        case IconLayer::Monochrome: return "monochrome";
        default: return {};
    }
}

LayerSource Icon::layerSource(IconLayer layer) const
{
    if (!isAdaptiveIcon()) return {};
    if (layer == IconLayer::Composite) {
        LayerSource source;
        source.image = getPixmap().toImage();
        return source;
    }
    if (layer == IconLayer::Monochrome && monochromeEdited) {
        LayerSource source;
        source.kind = LayerSource::Replacement;
        source.image = replacementMonochrome.image;
        return source;
    }
    if (edits.hasColor()) {
        if (layer == IconLayer::Foreground && (edits.foreground.changed() || hasForegroundEffect())) {
            LayerSource source;
            source.kind = LayerSource::Replacement;
            source.image = pixmapFx.toImage();
            return source;
        }
        if (layer == IconLayer::Background && edits.background.changed()) {
            LayerSource source;
            source.kind = LayerSource::Replacement;
            source.image = replacementLayers.background.toImage();
            return source;
        }
        return adaptiveDescriptor.layers.value(layer);
    }
    if (modified && (layer == IconLayer::Foreground || (layer == IconLayer::Background && hasReplacementBackground()))) {
        LayerSource source;
        source.kind = LayerSource::Replacement;
        if (!hasReplacementBackground()) source.image = pixmapFx.toImage();
        else source.image = (layer == IconLayer::Foreground ? replacementLayers.foreground : replacementLayers.background).toImage();
        return source;
    }
    return adaptiveDescriptor.layers.value(layer);
}

QPixmap Icon::getThemedPixmap(const MonochromeColors &colors, const QImage &mask) const
{
    if (!hasThemedPixmap()) return getPixmap();

    return colorizeMask(mask.isNull() || monochromeEdited ? themedMask() : mask, colors);
}

QPixmap Icon::colorizeMask(const QImage &mask, const MonochromeColors &colors)
{
    QImage image = mask.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&image);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(image.rect(), colors.foreground);
    painter.setCompositionMode(QPainter::CompositionMode_DestinationOver);
    painter.fillRect(image.rect(), colors.background);
    painter.end();
    return QPixmap::fromImage(image);
}

bool Icon::hasThemedPixmap() const
{
    return !themedMask().isNull();
}

bool Icon::hasMonochromeLayer() const
{
    return monochromeEdited ? !replacementMonochrome.image.isNull() : adaptiveDescriptor.monochromeDeclared;
}

MonochromeLayer Icon::prepareMonochrome(const MonochromeEdit &edit, const QPixmap &incoming, bool full) const
{
    if (edit.mode == MonochromeEdit::Image)
        return AdaptiveIcon::prepareMonochrome(edit.image, launcherSize());
    if (edit.mode != MonochromeEdit::Foreground) return {};
    if (incoming.isNull())
        return AdaptiveIcon::prepareMonochrome(layerSource(IconLayer::Foreground).image, launcherSize());
    return AdaptiveIcon::prepareMonochrome(incoming.toImage(), launcherSize(), full);
}

const QImage &Icon::themedMask() const
{
    return monochromeEdited ? replacementMonochrome.mask : adaptiveDescriptor.monochromeMask;
}

void Icon::setMonochrome(const MonochromeLayer &layer)
{
    edits.monochrome = {};
    replacementMonochrome = layer;
    monochromeEdited = !layer.image.isNull() || adaptiveDescriptor.monochromeDeclared;
    emit updated();
}

const QStringList &Icon::getQualifiers() const
{
    return qualifiers;
}

void Icon::setPixmap(const QPixmap &pixmap)
{
    this->pixmap = pixmap;
    this->pixmapFx = pixmap;
    applyEffects();
}

void Icon::setAngle(int value)
{
    angle = value;
    modified = true;
    applyEffects();
}

void Icon::setColorize(bool enable)
{
    isColorize = enable;
    modified = true;
    applyEffects();
}

void Icon::setFlipX(bool value)
{
    isFlipX = value;
    modified = true;
    applyEffects();
}

void Icon::setFlipY(bool value)
{
    isFlipY = value;
    modified = true;
    applyEffects();
}

void Icon::setColor(QColor value)
{
    color = value;
    modified = true;
    applyEffects();
}

void Icon::setDepth(qreal value)
{
    depth = value;
    modified = true;
    applyEffects();
}

void Icon::setBlur(qreal radius)
{
    blur = radius;
    modified = true;
    applyEffects();
}

void Icon::setCorners(qreal radius)
{
    corners = radius;
    modified = true;
    applyEffects();
}

void Icon::applyEffects()
{
    // A subsequent manual edit makes this Legacy size independent again.
    linkedLegacy = false;
    pixmapFx = pixmap;

    // Apply color overlay:

    if (isColorize && !qFuzzyIsNull(depth)) {
        QLabel canvas;
        QGraphicsColorizeEffect *effect = new QGraphicsColorizeEffect();
        effect->setColor(color);
        effect->setStrength(depth);
        canvas.setPixmap(pixmapFx);
        canvas.setGraphicsEffect(effect);
        pixmapFx = canvas.grab();
    }

    // Apply rounded corners:

    if (!qFuzzyIsNull(corners)) {
        QImage canvas(pixmapFx.size(), QImage::Format_ARGB32_Premultiplied);
        QPainter painter(&canvas);
        painter.setCompositionMode(QPainter::CompositionMode_Source);
        painter.fillRect(pixmapFx.rect(), Qt::transparent);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QBrush(pixmapFx));
        painter.setRenderHint(QPainter::Antialiasing);
        painter.drawRoundedRect(pixmapFx.rect(), corners, corners);
        painter.end();
        pixmapFx = QPixmap::fromImage(canvas);
    }

    // Apply blur:

    if (blur > 1.0) {
        QLabel canvas;
        QGraphicsBlurEffect *effect = new QGraphicsBlurEffect();
        effect->setBlurRadius(blur);
        effect->setBlurHints(QGraphicsBlurEffect::QualityHint);
        canvas.setPixmap(pixmapFx);
        canvas.setGraphicsEffect(effect);
        pixmapFx = canvas.grab();
    }

    // Apply flipping and rotation:

    if (isFlipX) { pixmapFx = pixmapFx.transformed(QTransform().scale(-1, 1)); }
    if (isFlipY) { pixmapFx = pixmapFx.transformed(QTransform().scale(1, -1)); }
    if (angle) { pixmapFx = pixmapFx.transformed(QTransform().rotate(angle)); }
    if (edits.hasColor()) {
        replacementLayers.preview = AdaptiveIcon::composeLayers(pixmapFx.toImage(), replacementLayers.background.toImage(), previewSize);
    } else if (hasReplacementBackground()) {
        replacementLayers = AdaptiveIcon::composeReplacement(pixmapFx, replacementBackground, previewSize);
    }
}

QByteArray Icon::patchedAdaptiveXml(const QByteArray &original, bool writeForeground) const
{
    if (!writeForeground && !edits.background.changed() && !monochromeEdited) return original;
    QDomDocument doc;
    if (!doc.setContent(original)) return {};
    auto root = doc.documentElement();
    if (root.tagName() != "adaptive-icon") return {};
    if (!root.hasAttribute("xmlns:android")) {
        root.setAttribute("xmlns:android", "http://schemas.android.com/apk/res/android");
    }

    // Replace entire nodes: old inset/bitmap children must not compete with the new layers.
    const auto setLayer = [&](const QString &tag, const QString &path) {
        auto layer = doc.createElement(tag);
        layer.setAttribute("android:drawable", drawableRef(path));
        auto old = root.firstChildElement(tag);
        if (old.isNull()) root.appendChild(layer);
        else root.replaceChild(layer, old);
    };
    if (monochromeEdited) {
        if (replacementMonochrome.image.isNull()) root.removeChild(root.firstChildElement("monochrome"));
        else setLayer("monochrome", adaptiveDescriptor.customMonochromePath);
    }
    if (edits.hasColor()) {
        if (edits.background.changed()) setLayer("background", adaptiveDescriptor.fullBackgroundPath);
        if (writeForeground) setLayer("foreground", adaptiveDescriptor.fullForegroundPath);
    } else if (hasReplacementBackground()) {
        setLayer("background", adaptiveDescriptor.fullBackgroundPath);
        setLayer("foreground", adaptiveDescriptor.fullForegroundPath);
    } else if (adaptiveDescriptor.needsXmlPatch() && writeForeground) {
        auto target = root.firstChildElement("foreground");
        if (target.isNull()) {
            target = doc.createElement("foreground");
            root.appendChild(target);
        }
        // Keep inline inset geometry without leaving a second drawable inside the layer.
        while (target.firstChildElement().tagName() == "inset") {
            target.removeAttribute("android:drawable");
            target = target.firstChildElement();
        }
        while (!target.firstChild().isNull()) target.removeChild(target.firstChild());
        target.setAttribute("android:drawable", adaptiveDescriptor.customForegroundRef);
    } else if (!monochromeEdited) return {};
    return doc.toByteArray(4);
}
