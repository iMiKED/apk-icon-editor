#include "icon.h"
#include "adaptiveicon.h"
#include "globals.h"
#include <QDir>
#include <QDomDocument>
#include <QFile>
#include <QFileInfo>
#include <QPainter>
#include <QSaveFile>
#include <QLabel>
#include <QTextStream>
#include <QDebug>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QStringConverter>
#endif

static void setUtf8Encoding(QTextStream &stream)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    stream.setEncoding(QStringConverter::Utf8);
#else
    stream.setCodec("UTF-8");
#endif
}

static QString drawableRef(const QString &path)
{
    return "@drawable/" + QFileInfo(path).completeBaseName();
}

static bool savePng(const QPixmap &pixmap, const QString &path)
{
    QSaveFile file(path);
    return QDir().mkpath(QFileInfo(path).absolutePath()) && file.open(QIODevice::WriteOnly)
            && pixmap.save(&file, "PNG") && file.commit();
}

Icon::Icon(QString filename, Type type, Scope scope, EntryRole entryRole)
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

    load(filename);
}

Icon::Icon(QString filename, const QPixmap &pixmap, const QStringList &saveTargets, Type type, Scope scope, EntryRole entryRole)
    : Icon(filename, type, scope, entryRole)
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
    return revert();
}

Icon::Icon(QString filename, const LegacyIconDescriptor &descriptor, Type type, Scope scope, EntryRole entryRole)
    : Icon(filename, type, scope, entryRole)
{
    legacyDescriptor = descriptor;
}

bool Icon::isReadOnly() const
{
    return (isXmlDrawableIcon() && xmlDrawableDescriptor.replacementRef.isEmpty()) || legacyDescriptor.readOnly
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
    return isAdaptiveIcon() ? adaptiveDescriptor.xmlPath : legacyDescriptor.adaptiveXmlPath;
}

bool Icon::sameXmlFamily(const Icon *other) const
{
    if (!other || filePath != other->filePath) return false;
    if (isAdaptiveIcon()) return other->isAdaptiveIcon();
    // Two manifest entries (including values aliases) can resolve to the same XML.
    return isXmlDrawableIcon() && other->isXmlDrawableIcon()
            && entryRole == other->entryRole && launcherComponent == other->launcherComponent
            && getResourceRef() == other->getResourceRef();
}

bool Icon::save(QString filename, QString *failedPath, bool saveFamily)
{
    if (pixmap.isNull()) {
        // Don't save an empty icon (but don't throw error).
        return true;
    }

    const bool explicitExport = !filename.isEmpty();
    if (explicitExport) {
        const bool needsFormatHint = QFileInfo(filename).suffix().isEmpty();
        const char *format = needsFormatHint ? "PNG" : NULL;
        if (isAdaptiveIcon()) {
            qDebug().noquote() << "Exporting adaptive icon preview:\n" + getToolTip();
            qDebug().noquote() << "Export file:" << Path::display(filename);
        } else if (isXmlDrawableIcon()) {
            qDebug().noquote() << "Exporting XML drawable icon preview:\n" + getToolTip();
            qDebug().noquote() << "Export file:" << Path::display(filename);
        }
        QDir().mkpath(QFileInfo(filename).absolutePath());
        return getPixmap().save(filename, format, 100);
    }

    if (isReadOnly() || (!modified && !saveFamily)) {
        return true;
    }
    if (hasReplacementBackground()) {
        // IconsModel switches the XML only after all densities have been written.
        const QString &fg = adaptiveDescriptor.fullForegroundPath;
        const QString &bg = adaptiveDescriptor.fullBackgroundPath;
        qDebug().noquote() << "Saving adaptive icon layers:\n" + getToolTip();
        const bool foregroundSaved = savePng(replacementLayers.foreground, fg);
        if (!foregroundSaved || !savePng(replacementLayers.background, bg)) {
            if (failedPath) *failedPath = foregroundSaved ? bg : fg;
            return false;
        }
        return true;
    }
    if (virtualIcon && saveTargets.isEmpty()) {
        if (isAdaptiveIcon() && adaptiveDescriptor.usesReadOnlySplitResources) {
            qWarning().noquote() << "Adaptive icon write-back skipped because it uses read-only split APK resources:\n" + getToolTip();
        }
        return true;
    }
    QStringList targets = saveTargets;
    if (targets.isEmpty()) {
        targets.append(filePath);
    }
    if (isAdaptiveIcon()) {
        qDebug().noquote() << "Saving adaptive icon write-back:\n" + getToolTip();
    }
    foreach (const QString &target, targets) {
        const bool needsFormatHint = QFileInfo(target).suffix().isEmpty();
        const char *format = needsFormatHint ? "PNG" : NULL;
        bool saved;
        if (isXmlDrawableIcon()) {
            saved = savePng(getPixmap(), target);
        } else {
            QDir().mkpath(QFileInfo(target).absolutePath());
            saved = getPixmap().save(target, format, 100);
        }
        if (isAdaptiveIcon()) {
            qDebug().noquote() << "Adaptive icon save target:" << Path::display(target)
                               << (needsFormatHint ? "(PNG)" : "")
                               << (saved ? "OK" : "FAILED");
        } else if (!saved) {
            qWarning().noquote() << "Could not save icon:" << Path::display(target);
        }
        if (!saved) {
            if (failedPath) *failedPath = target;
            return false;
        }
    }
    if (adaptiveDescriptor.needsXmlPatch() && !patchAdaptiveForeground()) {
        if (failedPath) *failedPath = adaptiveDescriptor.xmlPath;
        return false;
    }
    return true;
}

bool Icon::replace(QPixmap pixmap)
{
    if (hasReplacementBackground()) return replaceAdaptive(pixmap, replacementBackground);
    if (pixmap.isNull() || legacyDescriptor.readOnly) {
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
                           << (adaptiveDescriptor.usesCustomForeground()
                               ? "custom foreground XML patch will be used"
                               : "existing foreground bitmap will be overwritten")
                           << (adaptiveDescriptor.usesReadOnlySplitResources
                               ? "split APK resources are read-only and will not be repacked"
                               : "");
    }
    setPixmap(pixmap);
    modified = true;
    emit updated();
    return true;
}

bool Icon::replaceAdaptive(const QPixmap &image, const AdaptiveBackground &background)
{
    if (!isAdaptiveIcon() || isReadOnly() || !background.isValid() || image.isNull()
            || adaptiveDescriptor.fullForegroundPath.isEmpty() || adaptiveDescriptor.fullBackgroundPath.isEmpty()) return false;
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
    if (hasReplacementBackground()) {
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
    resetEffects();
    replacementBackground = {};
    replacementLayers = {};
    setPixmap(virtualIcon ? originalPixmap : QPixmap(filePath));
    modified = false;
    emit updated();
    return !pixmap.isNull();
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

QString Icon::getToolTip() const
{
    QString entry = getEntryRoleTitle();
    if (!launcherComponent.isEmpty()) entry += "\n" + launcherComponent;
    if (isXmlDrawableIcon()) {
        QStringList lines;
        lines << tr("XML drawable launcher icon");
        lines << "";
        lines << tr("Launcher entry:") << entry;
        lines << "";
        lines << tr("XML:") << Path::display(xmlDrawableDescriptor.xmlPath);
        if (!xmlDrawableDescriptor.resourceRef.isEmpty()) {
            lines << tr("Resource:") << xmlDrawableDescriptor.resourceRef;
        }
        if (!xmlDrawableDescriptor.rootTag.isEmpty()) {
            lines << tr("Root tag:") << xmlDrawableDescriptor.rootTag;
        }
        lines << "";
        lines << tr("Preview source:") << tr("Rendered XML drawable");
        lines << "";
        lines << tr("Write-back:");
        if (isReadOnly()) {
            lines << tr("Mode: preview/export only");
            lines << tr("Read-only split APK resource");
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
                + (legacyDescriptor.readOnly ? "\n\n" + tr("Read-only split APK resource") : QString());
    }

    QStringList lines;
    lines << tr("Adaptive XML icon");
    lines << "";
    lines << tr("Launcher entry:") << entry;
    lines << "";
    lines << tr("XML:") << Path::display(adaptiveDescriptor.xmlPath);
    if (!adaptiveDescriptor.previewSource.isEmpty()) {
        lines << "";
        lines << tr("Preview source:") << adaptiveDescriptor.previewSource;
        if (!adaptiveDescriptor.previewPath.isEmpty()) {
            lines << Path::display(adaptiveDescriptor.previewPath);
        }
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
    if (hasReplacementBackground()) {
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
    if (!adaptiveDescriptor.monochromeRef.isEmpty() || adaptiveDescriptor.monochromeRenderable) {
        lines << "";
        lines << tr("Monochrome:") << (adaptiveDescriptor.monochromeRef.isEmpty() ? tr("inline layer") : adaptiveDescriptor.monochromeRef);
        if (!adaptiveDescriptor.monochromePath.isEmpty()) {
            lines << Path::display(adaptiveDescriptor.monochromePath);
        } else if (adaptiveDescriptor.monochromeColor.isValid()) {
            lines << adaptiveDescriptor.monochromeColor.name(QColor::HexArgb).toUpper();
        } else if (adaptiveDescriptor.monochromeRenderable) {
            lines << tr("Vector/XML monochrome layer");
        } else {
            lines << tr("Not resolved");
        }
        lines << tr("Used by Android themed icons; not used for the normal preview.");
    }
    lines << "";
    lines << tr("Write-back:");
    if (hasReplacementBackground()) {
        lines << tr("Mode: replace foreground and background")
              << Path::display(adaptiveDescriptor.fullForegroundPath)
              << Path::display(adaptiveDescriptor.fullBackgroundPath);
        return lines.join("\n");
    }
    lines << tr("Mode: foreground-only replacement");
    if (!adaptiveDescriptor.usesCustomForeground() && !adaptiveDescriptor.foregroundPath.isEmpty()) {
        lines << tr("Target: existing bitmap foreground");
    } else {
        lines << tr("Target: custom bitmap foreground");
    }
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
    return hasReplacementBackground() ? replacementLayers.preview : pixmapFx;
}

QPixmap Icon::getThemedPixmap() const
{
    return adaptiveDescriptor.monochromePreview.isNull()
            ? getPixmap()
            : adaptiveDescriptor.monochromePreview;
}

bool Icon::hasThemedPixmap() const
{
    return !adaptiveDescriptor.monochromePreview.isNull();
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
    if (hasReplacementBackground()) {
        replacementLayers = AdaptiveIcon::composeReplacement(pixmapFx, replacementBackground, previewSize);
    }
}

QByteArray Icon::fullAdaptiveXml(const QByteArray &original) const
{
    QDomDocument doc;
    if (!hasReplacementBackground() || !doc.setContent(original)) return {};
    auto root = doc.documentElement();
    if (root.tagName() != "adaptive-icon") return {};

    // Replace entire nodes: old inset/bitmap children must not compete with the new layers.
    const auto setLayer = [&](const QString &tag, const QString &path) {
        auto layer = doc.createElement(tag);
        layer.setAttribute("android:drawable", drawableRef(path));
        auto old = root.firstChildElement(tag);
        if (old.isNull()) root.appendChild(layer);
        else root.replaceChild(layer, old);
    };
    if (!root.hasAttribute("xmlns:android")) {
        root.setAttribute("xmlns:android", "http://schemas.android.com/apk/res/android");
    }
    setLayer("background", adaptiveDescriptor.fullBackgroundPath);
    setLayer("foreground", adaptiveDescriptor.fullForegroundPath);
    return doc.toByteArray(4);
}

bool Icon::patchAdaptiveForeground() const
{
    QFile file(adaptiveDescriptor.xmlPath);
    if (!file.open(QFile::ReadOnly | QFile::Text)) {
        qWarning().noquote() << "Error: Could not open adaptive icon XML:" << Path::display(adaptiveDescriptor.xmlPath);
        return false;
    }

    QTextStream in(&file);
    setUtf8Encoding(in);
    QDomDocument doc;
    if (!doc.setContent(in.readAll())) {
        qWarning().noquote() << "Error: Could not parse adaptive icon XML:" << Path::display(adaptiveDescriptor.xmlPath);
        return false;
    }
    file.close();

    QDomElement root = doc.documentElement();
    if (root.tagName() != "adaptive-icon") {
        return false;
    }

    QDomElement foreground = root.firstChildElement("foreground");
    if (foreground.isNull()) {
        foreground = doc.createElement("foreground");
        root.appendChild(foreground);
    }
    // Keep an inline inset's geometry, but never leave a second drawable inside the replaced layer.
    QDomElement target = foreground;
    while (target.firstChildElement().tagName() == "inset") {
        target.removeAttribute("android:drawable");
        target = target.firstChildElement();
    }
    while (!target.firstChild().isNull()) target.removeChild(target.firstChild());
    target.setAttribute("android:drawable", adaptiveDescriptor.customForegroundRef);
    qDebug().noquote() << "Adaptive icon XML foreground patched:" << Path::display(adaptiveDescriptor.xmlPath) << "->" << adaptiveDescriptor.customForegroundRef;

    QSaveFile output(adaptiveDescriptor.xmlPath);
    if (!output.open(QFile::WriteOnly)) {
        qWarning().noquote() << "Error: Could not save adaptive icon XML:" << Path::display(adaptiveDescriptor.xmlPath);
        return false;
    }

    const QByteArray xml = doc.toByteArray(4);
    return output.write(xml) == xml.size() && output.commit();
}
