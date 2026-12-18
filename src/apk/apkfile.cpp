#include "apkfile.h"
#include "adaptiveicon.h"
#include "globals.h"
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QThread>

// A preparation contains no widgets, models or platform pixmaps. The worker
// owns it until the GUI thread consumes the completed batch.
struct Apk::File::Preparation
{
    struct Preview {
        QString path;
        QImage image;
        Icon::Type type;
        Icon::Scope scope;
        Icon::EntryRole role;
        LegacyIconDescriptor legacy;
        AdaptiveIconDescriptor adaptive;
        XmlDrawableIconDescriptor drawable;
        QStringList targets;
        QString component;
        QString resource;
        bool thumbnail = false;

        Preview(const QString &path, const QImage &image, Icon::Type type, Icon::Scope scope,
                Icon::EntryRole role = Icon::EntryApplicationIcon)
            : path(path), image(image), type(type), scope(scope), role(role) {}
    };

    QString contentsPath;
    QStringList splitContentsPaths;
    std::shared_ptr<ResourceResolver> resources;
    Qt::LayoutDirection direction = Qt::LeftToRight;
    std::unique_ptr<Manifest> manifest;
    QString labelKey;
    QSet<QString> adaptiveLayerRefs;
    QSet<QString> reservedDrawableNames;
    QMap<QString, QPair<QString, QString>> adaptiveLayerNames;
    QList<Manifest::IconEntry> disabledLaunchers;
    QSet<QString> claimed;
    QList<Preview> previews;
    bool hasThumbnail = false;

    void read(bool includeDisabled);
    void readDisabled();
    QString replacementName(const ResourceResolver &resolver, const QString &xmlPath, const QString &suffix = {});
    QList<Preview> loadXmlIcons(const ResourceResolver &resolver, const ResourceRef &iconRef, Icon::Scope scope, Icon::EntryRole entryRole);
    QList<Preview> loadXmlDrawableIcons(const ResourceResolver &resolver, const ResourceRef &iconRef, const ResourceResolver::Value &xml, const QString &rootTag, Icon::Scope scope, Icon::EntryRole entryRole);
    bool isAdaptiveLayerResource(const QString &resourceType, const QString &resourceName) const;
    bool isBaseResourcePath(const QString &path) const;
    bool isSplitResourcePath(const QString &path) const;
    void applySplitResourcePolicy(AdaptiveIconDescriptor *descriptor) const;
};

static bool interrupted()
{
    return QThread::currentThread()->isInterruptionRequested();
}

static QString resourceKey(const QString &type, const QString &name)
{
    return type + "/" + name;
}

static QString resourceKey(const ResourceRef &ref)
{
    return ref.isValid() ? resourceKey(ref.type(), ref.name()) : QString();
}

static Icon::EntryRole entryRoleFor(const Manifest::IconEntry &entry)
{
    if (entry.alias && entry.round) {
        return Icon::EntryActivityAliasRoundIcon;
    }
    if (entry.alias) {
        return Icon::EntryActivityAliasIcon;
    }
    if (entry.round) {
        return Icon::EntryActivityRoundIcon;
    }
    return Icon::EntryActivityIcon;
}

QString Apk::File::Preparation::replacementName(const ResourceResolver &resolver, const QString &xmlPath, const QString &suffix)
{
    const QFileInfo file(xmlPath);
    QString base = "aie_" + file.dir().dirName().section('-', 0, 0) + "_" + file.completeBaseName().toLower() + suffix;
    base.replace(QRegularExpression("[^a-z0-9_]"), "_");
    QString name = base;
    for (int n = 1; ; ++n) {
        if (!reservedDrawableNames.contains(name) && !resolver.hasDrawable(name)) {
            reservedDrawableNames.insert(name);
            return name;
        }
        name = base + "_" + QString::number(n);
    }
}

static bool isRenderableStandaloneDrawableRoot(const QString &tag)
{
    return tag == "vector"
            || tag == "layer-list"
            || tag == "shape"
            || tag == "bitmap"
            || tag == "inset"
            || tag == "rotate"
            || tag == "item";
}

Apk::File::Prepared Apk::File::prepare(const QString &path, const QStringList &splits,
                                       Qt::LayoutDirection direction, bool disabled)
{
    auto data = std::make_shared<Preparation>();
    data->contentsPath = QDir::cleanPath(QDir::fromNativeSeparators(path));
    for (const QString &split : splits) {
        const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(split));
        if (!clean.isEmpty() && !data->splitContentsPaths.contains(clean)) data->splitContentsPaths << clean;
    }
    data->direction = direction;
    data->read(disabled);
    return data;
}

Apk::File::File(const QString &path, const QStringList &splits)
    : File(prepare(path, splits, QGuiApplication::layoutDirection(), false))
{
}

Apk::File::File(Prepared data)
    : contentsPath(data->contentsPath), manifest(std::move(data->manifest))
{
    manifestModel.initialize(manifest.get());
    for (const auto &title : data->resources->titles())
        titlesModel.add(title.first, data->labelKey, title.second);
    addPreparedIcons(data);
    if (!data->disabledLaunchers.isEmpty()) pending = std::move(data);
}

Apk::File::~File() = default;

void Apk::File::addPreparedIcons(const Prepared &data)
{
    QList<Icon *> additions;
    for (const auto &item : std::as_const(data->previews)) {
        Icon *icon;
        if (item.adaptive.isValid() || item.drawable.isValid()) {
            const auto pixmap = QPixmap::fromImage(item.image);
            if (item.adaptive.isValid())
                icon = new Icon(item.path, pixmap, item.targets, item.adaptive, item.type, item.scope, item.role);
            else
                icon = new Icon(item.path, pixmap, item.targets, item.drawable, item.type, item.scope, item.role);
        } else {
            icon = new Icon(item.path, item.image, item.legacy, item.type, item.scope, item.role);
        }
        if (item.thumbnail) thumbnail.addPixmap(icon->getPixmap());
        if (!item.resource.isEmpty()) icon->setLauncherDetails(item.component, item.resource);
        additions.append(icon);
    }
    data->previews.clear();
    iconsModel.addIcons(additions);
    iconsModel.protectSharedForegrounds();
}

void Apk::File::Preparation::read(bool includeDisabled)
{
    QElapsedTimer timer;
    timer.start();
    manifest = std::make_unique<Manifest>(contentsPath + "/AndroidManifest.xml", contentsPath + "/apktool.yml");
    const QString appIconAttribute = manifest->getApplicationIcon();
    const QString appRoundIconAttribute = manifest->getApplicationRoundIcon();
    const QString appIconCategory = appIconAttribute.split('/').value(0).mid(1);
    const QString appIconFilename = appIconAttribute.split('/').value(1);
    const QString appBannerAttribute = manifest->getApplicationBanner();
    const QString appBannerCategory = appBannerAttribute.split('/').value(0).mid(1);
    const QString appBannerFilename = appBannerAttribute.split('/').value(1);
    QStringList activityBanners = manifest->getActivityBanners();
    const QString appLabelAttribute = manifest->getApplicationLabel();
    labelKey = appLabelAttribute.startsWith("@string/") ? appLabelAttribute.mid(QString("@string/").length()) : QString();

    // Parse resource directories:

    resources = std::make_shared<ResourceResolver>(contentsPath, splitContentsPaths, labelKey, direction);
    if (interrupted()) return;
    const auto &resolver = *resources;
    qDebug() << "APK resources and manifest (ms):" << timer.restart();
    // A standalone drawable is replaced per manifest attribute, even when the
    // application, its round icon and launcher aliases originally share one id.
    QSet<QString> separateRefs;
    const auto sharedRefs = manifest->sharedLauncherRefs();
    for (const QString &ref : sharedRefs) {
        const auto xml = resolver.resolveXml(ResourceRef(ref));
        if (xml.found && isRenderableStandaloneDrawableRoot(resolver.xmlRoot(xml.filePath).tagName())) separateRefs.insert(ref);
    }
    const auto launcherIconEntries = manifest->getLauncherIconEntries(false, separateRefs);
    disabledLaunchers = manifest->getLauncherIconEntries(true, separateRefs);
    foreach (const Manifest::IconEntry &entry, launcherIconEntries) {
        if (interrupted()) return;
        auto icons = loadXmlIcons(resolver, ResourceRef(entry.value), Icon::ScopeActivity, entryRoleFor(entry));
        for (auto &item : icons) {
            if (item.drawable.isValid()) {
                item.component = entry.component;
                item.resource = entry.value;
            }
        }
        previews.append(icons);
    }
    const auto appIcons = loadXmlIcons(resolver, ResourceRef(appIconAttribute), Icon::ScopeApplication, Icon::EntryApplicationIcon);
    previews.append(appIcons);

    const bool distinctRoundIcon = !appRoundIconAttribute.isEmpty()
            && (appRoundIconAttribute != appIconAttribute || separateRefs.contains(appRoundIconAttribute));
    bool appAdaptiveRoundIcon = false;
    if (distinctRoundIcon) {
        const auto roundIcons = loadXmlIcons(resolver, ResourceRef(appRoundIconAttribute), Icon::ScopeApplication, Icon::EntryApplicationRoundIcon);
        previews.append(roundIcons);
        appAdaptiveRoundIcon = !roundIcons.isEmpty();
    }

    QHash<QString, QList<Icon::EntryRole>> activityRoles;
    for (const auto &entry : launcherIconEntries)
        activityRoles[resourceKey(ResourceRef(entry.value))].append(entryRoleFor(entry));

    const ResourceRef roundRef(appRoundIconAttribute);
    for (const QString &path : resolver.baseBitmaps()) {
        if (interrupted()) return;
        const QFileInfo file(path);
        const QString type = file.dir().dirName().section('-', 0, 0);
        const QString name = file.baseName();
        const QString key = resourceKey(type, name);
        const bool layer = adaptiveLayerRefs.contains(key);
        if (appIcons.isEmpty() && type == appIconCategory && name == appIconFilename) {
            if (layer) continue;
            previews.append(Preview(path, resolver.image(path), Icon::Unknown, Icon::ScopeApplication));
            previews.last().thumbnail = true;
        }
        if (!appAdaptiveRoundIcon && distinctRoundIcon && type == roundRef.type() && name == roundRef.name() && !layer)
            previews.append(Preview(path, resolver.image(path), Icon::Unknown, Icon::ScopeApplication, Icon::EntryApplicationRoundIcon));
        if (!appBannerFilename.isEmpty() && type == appBannerCategory && name == appBannerFilename)
            previews.append(Preview(path, resolver.image(path), Icon::TvBanner, Icon::ScopeApplication));
        if (!layer) {
            for (auto role : activityRoles.value(key))
                previews.append(Preview(path, resolver.image(path), Icon::Unknown, Icon::ScopeActivity, role));
        }
        if (activityBanners.contains("@" + key))
            previews.append(Preview(path, resolver.image(path), Icon::TvBanner, Icon::ScopeActivity));
    }
    qDebug() << "APK icon rendering (ms):" << timer.elapsed();
    if (includeDisabled && !disabledLaunchers.isEmpty()) {
        for (const auto &item : std::as_const(previews)) claimed.insert(item.path);
        readDisabled();
    }
}

bool Apk::File::saveIcons(QString *failedPath)
{
    if (failedPath) failedPath->clear();
    // Redirect only the selected launcher attribute, never the shared source XML.
    // Keep the previous binding so a second pack after Revert restores it.
    QMap<QString, Icon *> drawables;
    QSet<QString> modified;
    for (int row = 0; row < iconsModel.rowCount(); ++row) {
        auto *icon = static_cast<Icon *>(iconsModel.index(row, 0).internalPointer());
        const QString ref = icon->drawableReplacement();
        if (ref.isEmpty()) continue;
        drawables.insert(ref, icon);
        if (icon->isModified()) modified.insert(ref);
    }

    QList<Manifest::IconChange> changes;
    for (auto it = drawables.cbegin(); it != drawables.cend(); ++it) {
        const bool replace = modified.contains(it.key());
        const bool applied = appliedDrawableRefs.contains(it.key());
        if (!replace && !applied) continue;
        const Icon *icon = it.value();
        const auto role = icon->getEntryRole();
        const bool alias = role == Icon::EntryActivityAliasIcon || role == Icon::EntryActivityAliasRoundIcon;
        const bool round = role == Icon::EntryApplicationRoundIcon || role == Icon::EntryActivityRoundIcon
                || role == Icon::EntryActivityAliasRoundIcon;
        const QString tag = icon->getScope() == Icon::ScopeApplication ? "application"
                : alias ? "activity-alias" : "activity";
        const QString original = icon->getResourceRef();
        changes.append({ tag, icon->getLauncherComponent(), round ? "android:roundIcon" : "android:icon",
                         applied ? it.key() : original, replace ? it.key() : original });
    }
    const auto saveManifest = [&]() {
        if (manifest->saveLauncherIcons(changes)) return true;
        if (failedPath) *failedPath = contentsPath + "/AndroidManifest.xml";
        return false;
    };
    if (!iconsModel.save(modified, failedPath, saveManifest)) return false;
    if (pending) pending->resources.reset();
    appliedDrawableRefs = modified;
    for (const auto &change : changes) {
        qDebug().noquote() << "Launcher XML replacement:" << change.tag << change.component
                           << change.attribute << change.from << "->" << change.to;
    }
    return true;
}

Apk::File::Prepared Apk::File::disabledRequest() const
{
    if (!pending) return {};
    auto request = std::make_shared<Preparation>();
    request->contentsPath = contentsPath;
    request->splitContentsPaths = pending->splitContentsPaths;
    request->resources = pending->resources;
    request->direction = pending->direction;
    request->disabledLaunchers = pending->disabledLaunchers;
    request->reservedDrawableNames = pending->reservedDrawableNames;
    request->adaptiveLayerNames = pending->adaptiveLayerNames;
    request->adaptiveLayerRefs = pending->adaptiveLayerRefs;
    for (int row = 0; row < iconsModel.rowCount(); ++row) {
        const auto *icon = static_cast<Icon *>(iconsModel.index(row, 0).internalPointer());
        request->claimed.insert(icon->getFilename());
    }
    return request;
}

void Apk::File::prepareDisabled(const Prepared &request)
{
    if (request) request->readDisabled();
}

void Apk::File::applyDisabled(const Prepared &request)
{
    if (!pending || !request || request->resources != pending->resources || !request->disabledLaunchers.isEmpty()) return;
    pending.reset();
    addPreparedIcons(request);
}

void Apk::File::loadDisabledLaunchers()
{
    const auto request = disabledRequest();
    prepareDisabled(request);
    applyDisabled(request);
}

void Apk::File::Preparation::readDisabled()
{
    QElapsedTimer timer;
    timer.start();
    // Saving or adding/removing icons invalidates the original file index.
    // Rebuild it here, not on the GUI thread which changed the files.
    const auto index = resources ? resources
            : std::make_shared<ResourceResolver>(contentsPath, splitContentsPaths, QString(), direction);
    const auto &resolver = *index;
    for (const auto &entry : std::as_const(disabledLaunchers)) {
        if (interrupted()) return;
        const ResourceRef ref(entry.value);
        if (!ref.isValid()) continue;
        const Icon::EntryRole role = entryRoleFor(entry);
        auto variants = loadXmlIcons(resolver, ref, Icon::ScopeDisabledLauncher, role);
        if (variants.isEmpty()) {
            for (const auto &candidate : resolver.candidates(ref)) {
                if (!candidate.isBitmap) continue;
                const auto image = resolver.image(candidate.filePath);
                if (image.isNull()) continue;
                Preview bitmap(candidate.filePath, image, candidate.type, Icon::ScopeDisabledLauncher, role);
                bitmap.legacy.resourceRef = entry.value;
                bitmap.legacy.readOnly = !isBaseResourcePath(candidate.filePath);
                variants.append(bitmap);
            }
        }

        // A values alias can resolve to the very same file as a visible launcher.
        QSet<QString> paths;
        for (auto &item : variants) {
            if (!item.drawable.isValid() && claimed.contains(item.path)) continue;
            item.component = entry.component;
            item.resource = entry.value;
            paths.insert(item.path);
            previews.append(item);
        }
        claimed.unite(paths);
    }
    disabledLaunchers.clear();
    qDebug() << "Disabled launchers (ms):" << timer.elapsed();
}

bool Apk::File::saveTitles(QString *failedPath)
{
    return titlesModel.save(failedPath);
}

void Apk::File::removeFiles()
{
    QFileInfo fi(contentsPath);
    if (!contentsPath.isEmpty() && fi.exists() && !fi.isRoot()) {
        QDir(contentsPath).removeRecursively();
    }
}

bool Apk::File::addIcon(Icon::Type type)
{
    // TODO Mark APK as modified
    if (!iconsModel.hasIcon(type)) {
        if (type != Icon::TvBanner) {
            if (manifest->getApplicationIcon().isEmpty()) {
                manifest->addApplicationIcon();
            }
            QString filePath = getIconPath(type);
            if (!filePath.isEmpty()) {
                filePath.append(".png");
                QString directory = QFileInfo(filePath).path();
                QDir().mkdir(directory);
                Icon *icon = iconsModel.getLargestIcon();
                QPixmap pixmap = icon
                        ? icon->getPixmap()
                        : QPixmap(":/gfx/icon/256.png").scaled(
                              Device().getIconSize(type).size,
                              Qt::KeepAspectRatio,
                              Qt::SmoothTransformation
                        );
                if (pixmap.save(filePath)) {
                    if (pending) pending->resources.reset();
                    iconsModel.add(filePath);
                    return true;
                }
            }
        } else {
            if (!manifest->addApplicationBanner()) {
                return false;
            }
            const QString filePath = contentsPath + "/res/drawable-xhdpi/banner_custom.png";
            QString directory = QFileInfo(filePath).path();
            QDir().mkdir(directory);
            QPixmap pixmap(":/gfx/blank/tv.png");
            if (pixmap.save(filePath)) {
                if (pending) pending->resources.reset();
                iconsModel.add(filePath, Icon::TvBanner);
                return true;
            }
        }
    }
    return false;
}

void Apk::File::removeIcon(Icon *icon)
{
    QFileInfo fi(icon->getFilename());
    QString filePath = fi.path() + "/" + fi.baseName();
    QStringList icons;
    icons << filePath + ".png" << filePath + ".jpg" << filePath + ".jpeg" << filePath + ".gif" << filePath + ".webp";
    foreach (const QString &icon, icons) {
        QFile::remove(icon);
    }
    if (pending) pending->resources.reset();
    iconsModel.remove(icon);
}

QList<Apk::File::Preparation::Preview> Apk::File::Preparation::loadXmlIcons(const ResourceResolver &resolver, const ResourceRef &iconRef, Icon::Scope scope, Icon::EntryRole entryRole)
{
    if (!iconRef.isValid()) {
        return {};
    }

    resolver.resetSplitUsage();
    const ResourceResolver::Value xml = resolver.resolveXml(iconRef);
    if (!xml.found) {
        return {};
    }

    const QString rootTag = resolver.xmlRoot(xml.filePath).tagName();
    if (isRenderableStandaloneDrawableRoot(rootTag)) {
        const auto drawables = loadXmlDrawableIcons(resolver, iconRef, xml, rootTag, scope, entryRole);
        if (!drawables.isEmpty()) return drawables;
    }

    QList<Preview> icons;
    if (rootTag == "adaptive-icon") {
        // Different values aliases may still share a single adaptive XML.
        auto &names = adaptiveLayerNames[xml.filePath];
        if (names.first.isEmpty()) {
            names.first = replacementName(resolver, xml.filePath, "_fg");
            names.second = replacementName(resolver, xml.filePath, "_bg");
        }
        QList<ResourceResolver::Candidate> legacyCandidates;
        QStringList legacyPaths;
        for (const ResourceResolver::Candidate &candidate : resolver.candidates(iconRef)) {
            if (candidate.isBitmap && !legacyPaths.contains(candidate.filePath)
                    && !resolver.image(candidate.filePath).isNull()) {
                legacyCandidates << candidate;
                legacyPaths << candidate.filePath;
            }
        }
        const QList<Icon::Type> types = QList<Icon::Type>()
                << Icon::Ldpi
                << Icon::Mdpi
                << Icon::Hdpi
                << Icon::Tvdpi
                << Icon::Xhdpi
                << Icon::Xxhdpi
                << Icon::Xxxhdpi;

        Device device;
        foreach (Icon::Type type, types) {
            if (interrupted()) return {};
            const QSize size = device.getIconSize(type).size;
            resolver.resetSplitUsage();
            const AdaptiveIcon::Result result = AdaptiveIcon::resolve(resolver, iconRef, type, size);
            if (!result.valid) {
                continue;
            }

            adaptiveLayerRefs.insert(resourceKey(iconRef));

            QStringList saveTargets;
            AdaptiveIconDescriptor descriptor = result.descriptor;
            descriptor.resourceRef = iconRef.original();
            descriptor.usesReadOnlySplitResources = resolver.usedSplitResources();
            applySplitResourcePolicy(&descriptor);
            if (!descriptor.usesReadOnlySplitResources && isBaseResourcePath(result.xmlPath)) {
                const QString dir = contentsPath + "/res/drawable-" + ResourceResolver::qualifierForType(type) + "/";
                descriptor.fullForegroundPath = dir + names.first + ".png";
                descriptor.fullBackgroundPath = dir + names.second + ".png";
            }
            descriptor.previewSource = "composed XML layers with AOSP-style layer inset";
            // Disabled launchers may share their foreground with another launcher.
            if (scope != Icon::ScopeDisabledLauncher && !descriptor.foregroundPath.isEmpty()
                    && !legacyPaths.contains(descriptor.foregroundPath)) {
                if (isBaseResourcePath(descriptor.foregroundPath)) {
                    saveTargets.append(descriptor.foregroundPath);
                } else if (isSplitResourcePath(descriptor.foregroundPath)) {
                    qDebug().noquote() << "Adaptive icon foreground is from a read-only split resource:" << Path::display(descriptor.foregroundPath);
                }
            } else if (!descriptor.fullForegroundPath.isEmpty()) {
                // Both modes use the same collision-free name reserved for this XML.
                saveTargets.append(descriptor.fullForegroundPath);
                descriptor.customForegroundRef = "@drawable/" + names.first;
            }
            applySplitResourcePolicy(&descriptor);
            const QString foregroundKey = resourceKey(ResourceRef(descriptor.foregroundRef));
            const QString backgroundKey = resourceKey(ResourceRef(descriptor.backgroundRef));
            const QString monochromeKey = resourceKey(ResourceRef(descriptor.monochromeRef));
            if (!foregroundKey.isEmpty()) {
                adaptiveLayerRefs.insert(foregroundKey);
            }
            if (!backgroundKey.isEmpty()) {
                adaptiveLayerRefs.insert(backgroundKey);
            }
            if (!monochromeKey.isEmpty()) {
                adaptiveLayerRefs.insert(monochromeKey);
            }
            saveTargets.removeDuplicates();
            Preview item(result.xmlPath, result.image, type, scope, entryRole);
            item.adaptive = descriptor;
            item.targets = saveTargets;
            item.thumbnail = scope == Icon::ScopeApplication && (entryRole == Icon::EntryApplicationIcon || !hasThumbnail);
            hasThumbnail |= item.thumbnail;
            icons.append(item);
        }
        const bool hasAdaptive = !icons.isEmpty();
        if (!hasAdaptive && !legacyCandidates.isEmpty()) {
            qWarning().noquote() << "Adaptive preview unavailable; showing legacy alternatives for" << iconRef.original();
        }
        for (const ResourceResolver::Candidate &candidate : legacyCandidates) {
            LegacyIconDescriptor descriptor;
            descriptor.resourceRef = iconRef.original();
            descriptor.adaptiveXmlPath = xml.filePath;
            descriptor.readOnly = !isBaseResourcePath(candidate.filePath);
            Preview item(candidate.filePath, resolver.image(candidate.filePath), candidate.type, scope, entryRole);
            item.legacy = descriptor;
            item.thumbnail = !hasAdaptive && scope == Icon::ScopeApplication;
            hasThumbnail |= item.thumbnail;
            icons.append(item);
        }
        if (!legacyCandidates.isEmpty()) {
            adaptiveLayerRefs.insert(resourceKey(iconRef));
        }
    }

    if (icons.isEmpty() && scope != Icon::ScopeDisabledLauncher) {
        QStringList addedFiles;
        const QList<ResourceResolver::Candidate> bitmapFallbacks = resolver.bitmapCandidatesByName(iconRef.name());
        foreach (const ResourceResolver::Candidate &fallback, bitmapFallbacks) {
            if (addedFiles.contains(fallback.filePath)) {
                continue;
            }
            if (isAdaptiveLayerResource(fallback.dirName.split('-').first(), QFileInfo(fallback.filePath).completeBaseName())) {
                qDebug().noquote() << "Skipping adaptive layer bitmap fallback:" << Path::display(fallback.filePath);
                continue;
            }

            Preview item(fallback.filePath, resolver.image(fallback.filePath), fallback.type, scope, entryRole);
            item.thumbnail = scope == Icon::ScopeApplication;
            hasThumbnail |= item.thumbnail;
            icons.append(item);
            addedFiles.append(fallback.filePath);
        }
    }

    if (icons.isEmpty()) {
        if (rootTag == "adaptive-icon") {
            qDebug() << "Adaptive icon was found but could not be rendered:" << iconRef.original();
        } else {
            qDebug() << "XML drawable icon was found but could not be rendered:" << iconRef.original() << "root tag:" << rootTag;
        }
    }
    return icons;
}

QList<Apk::File::Preparation::Preview> Apk::File::Preparation::loadXmlDrawableIcons(const ResourceResolver &resolver, const ResourceRef &iconRef, const ResourceResolver::Value &xml, const QString &rootTag, Icon::Scope scope, Icon::EntryRole entryRole)
{
    QList<Preview> icons;
    const QList<Icon::Type> types = QList<Icon::Type>()
            << Icon::Ldpi
            << Icon::Mdpi
            << Icon::Hdpi
            << Icon::Tvdpi
            << Icon::Xhdpi
            << Icon::Xxhdpi
            << Icon::Xxxhdpi;

    Device device;
    QMap<Icon::Type, QImage> rendered;
    for (Icon::Type type : types) {
        if (interrupted()) return {};
        const auto preview = AdaptiveIcon::renderDrawableXml(resolver, xml.filePath, type, device.getIconSize(type).size);
        if (!preview.isNull()) rendered.insert(type, preview);
    }
    if (rendered.isEmpty()) return {};

    const QString bitmap = isBaseResourcePath(xml.filePath) && !resolver.usedSplitResources()
            ? replacementName(resolver, xml.filePath) : QString();
    for (auto it = rendered.cbegin(); it != rendered.cend(); ++it) {
        const auto type = it.key();
        const QImage &preview = it.value();
        XmlDrawableIconDescriptor descriptor;
        descriptor.xmlPath = xml.filePath;
        descriptor.resourceRef = iconRef.original();
        descriptor.rootTag = rootTag;
        QStringList targets;
        if (!bitmap.isEmpty()) {
            descriptor.replacementRef = "@drawable/" + bitmap;
            targets << QString("%1/res/drawable-%2/%3.png").arg(contentsPath, ResourceResolver::qualifierForType(type), bitmap);
        }

        Preview item(xml.filePath, preview, type, scope, entryRole);
        item.drawable = descriptor;
        item.targets = targets;
        item.thumbnail = scope == Icon::ScopeApplication;
        hasThumbnail |= item.thumbnail;
        icons.append(item);
    }

    return icons;
}

bool Apk::File::Preparation::isAdaptiveLayerResource(const QString &resourceType, const QString &resourceName) const
{
    return adaptiveLayerRefs.contains(resourceKey(resourceType, resourceName));
}

bool Apk::File::Preparation::isBaseResourcePath(const QString &path) const
{
    const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
    if (isSplitResourcePath(clean)) {
        return false;
    }
    return clean == contentsPath || clean.startsWith(contentsPath + "/");
}

bool Apk::File::Preparation::isSplitResourcePath(const QString &path) const
{
    const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
    foreach (const QString &splitPath, splitContentsPaths) {
        if (clean == splitPath || clean.startsWith(splitPath + "/")) {
            return true;
        }
    }
    return false;
}

void Apk::File::Preparation::applySplitResourcePolicy(AdaptiveIconDescriptor *descriptor) const
{
    if (!descriptor) {
        return;
    }

    descriptor->splitResourcesAvailable = !splitContentsPaths.isEmpty();
    QStringList paths;
    paths << descriptor->xmlPath
          << descriptor->foregroundPath
          << descriptor->backgroundPath
          << descriptor->monochromePath
          << descriptor->previewPath;
    paths.removeAll(QString());
    foreach (const QString &path, paths) {
        if (isSplitResourcePath(path)) {
            descriptor->usesReadOnlySplitResources = true;
            descriptor->splitResourcePaths << QDir::cleanPath(QDir::fromNativeSeparators(path));
        }
    }
    descriptor->splitResourcePaths.removeDuplicates();
}

// Getters:

QString Apk::File::getFilePath() const { return filePath; }
QString Apk::File::getContentsPath() const { return contentsPath; }
QIcon Apk::File::getThumbnail() const { return thumbnail; }

bool Apk::File::getApksigner() const { return isApksigner; }
bool Apk::File::getSmali() const { return isSmali; }
bool Apk::File::getSign() const { return isSign; }
bool Apk::File::getZipalign() const { return isZipalign; }
bool Apk::File::getKeystore() const { return isKeystore; }

QString Apk::File::getApktool() const { return apktool; }
QString Apk::File::getFilePem() const { return filePem; }
QString Apk::File::getFilePk8() const { return filePk8; }
QString Apk::File::getFileKeystore() const { return fileKeystore; }
QString Apk::File::getPassKeystore() const { return passKeystore; }
QString Apk::File::getAlias() const { return alias; }
QString Apk::File::getPassAlias() const { return passAlias; }

// Setters:

void Apk::File::setFilePath(QString filepath) { this->filePath = filepath; }
void Apk::File::setApksigner(bool value) { isApksigner = value; }
void Apk::File::setSmali(bool value) { isSmali = value; }
void Apk::File::setZipalign(bool value) { isZipalign = value; }
void Apk::File::setSign(bool value) { isSign = value; }
void Apk::File::setKeystore(bool value) { isKeystore = value; }

void Apk::File::setApktool(QString path) { apktool = path; }
void Apk::File::setFilePemPk8(QString pem, QString pk8) { filePem = pem; filePk8 = pk8; }
void Apk::File::setFileKeystore(QString filename, QString alias, QString passKeystore, QString passAlias)
{
    fileKeystore = filename;
    this->alias = alias;
    this->passKeystore = passKeystore;
    this->passAlias = passAlias;
}

QString Apk::File::getIconPath(Icon::Type type)
{
    const QString iconAttribute = manifest->getApplicationIcon();
    const QString iconCategory = iconAttribute.split('/').value(0).mid(1);
    const QString iconFilename = iconAttribute.split('/').value(1);

    QString qualifier;
    switch (type) {
        case Icon::Ldpi: qualifier = "ldpi"; break;
        case Icon::Mdpi: qualifier = "mdpi"; break;
        case Icon::Hdpi: qualifier = "hdpi"; break;
        case Icon::Tvdpi: qualifier = "tvdpi"; break;
        case Icon::Xhdpi: qualifier = "xhdpi"; break;
        case Icon::Xxhdpi: qualifier = "xxhdpi"; break;
        case Icon::Xxxhdpi: qualifier = "xxxhdpi"; break;
        case Icon::TvBanner: qualifier = "xhdpi"; break;
        default: return QString();
    }

    if (!iconFilename.isEmpty() && !qualifier.isEmpty()) {
        return QString("%1/res/%2-%3/%4").arg(contentsPath, iconCategory, qualifier, iconFilename);
    }
    return QString();
}
