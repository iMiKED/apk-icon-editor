#include "apkfile.h"
#include "adaptiveicon.h"
#include "globals.h"
#include <QApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QEventLoop>
#include <QFileInfo>
#include <QTextStream>
#include <QDebug>

static void keepIconListUiResponsive()
{
    QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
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

QString Apk::File::replacementName(const ResourceResolver &resolver, const QString &xmlPath, const QString &suffix)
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

static QString xmlRootTag(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QFile::ReadOnly | QFile::Text)) {
        return QString();
    }

    QDomDocument doc;
    if (!doc.setContent(file.readAll())) {
        return QString();
    }
    return doc.documentElement().tagName();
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

Apk::File::File(const QString &contentsPath, const QStringList &splitContentsPaths)
{
    // Be careful with the "contentsPath" variable: this directory is recursively removed in the destructor.

    this->contentsPath = QDir::cleanPath(QDir::fromNativeSeparators(contentsPath));
    foreach (const QString &path, splitContentsPaths) {
        const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
        if (!clean.isEmpty() && !this->splitContentsPaths.contains(clean)) {
            this->splitContentsPaths << clean;
        }
    }

    // Parse application manifest:

    manifest = new Manifest(QDir::cleanPath(this->contentsPath + "/AndroidManifest.xml"),
                            QDir::cleanPath(this->contentsPath + "/apktool.yml"));
    manifestModel.initialize(manifest);
    const QString appIconAttribute = manifest->getApplicationIcon();
    const QString appRoundIconAttribute = manifest->getApplicationRoundIcon();
    const QString appIconCategory = appIconAttribute.split('/').value(0).mid(1);
    const QString appIconFilename = appIconAttribute.split('/').value(1);
    const QString appBannerAttribute = manifest->getApplicationBanner();
    const QString appBannerCategory = appBannerAttribute.split('/').value(0).mid(1);
    const QString appBannerFilename = appBannerAttribute.split('/').value(1);
    QStringList activityBanners = manifest->getActivityBanners();
    const QString appLabelAttribute = manifest->getApplicationLabel();
    const QString appLabelKey = appLabelAttribute.startsWith("@string/") ? appLabelAttribute.mid(QString("@string/").length()) : QString();

    // Parse resource directories:

    ResourceResolver resolver(this->contentsPath, this->splitContentsPaths);
    // A standalone drawable is replaced per manifest attribute, even when the
    // application, its round icon and launcher aliases originally share one id.
    QSet<QString> separateRefs;
    const auto sharedRefs = manifest->sharedLauncherRefs();
    for (const QString &ref : sharedRefs) {
        const auto xml = resolver.resolveXml(ResourceRef(ref));
        if (xml.found && isRenderableStandaloneDrawableRoot(xmlRootTag(xml.filePath))) separateRefs.insert(ref);
    }
    const auto launcherIconEntries = manifest->getLauncherIconEntries(false, separateRefs);
    disabledLaunchers = manifest->getLauncherIconEntries(true, separateRefs);
    foreach (const Manifest::IconEntry &entry, launcherIconEntries) {
        const auto icons = loadXmlIcons(resolver, ResourceRef(entry.value), Icon::ScopeActivity, entryRoleFor(entry));
        for (Icon *icon : icons) {
            if (icon->isXmlDrawableIcon()) icon->setLauncherDetails(entry.component, entry.value);
        }
        iconsModel.addIcons(icons);
        keepIconListUiResponsive();
    }
    const auto appIcons = loadXmlIcons(resolver, ResourceRef(appIconAttribute), Icon::ScopeApplication, Icon::EntryApplicationIcon);
    iconsModel.addIcons(appIcons);
    keepIconListUiResponsive();
    const bool distinctRoundIcon = !appRoundIconAttribute.isEmpty()
            && (appRoundIconAttribute != appIconAttribute || separateRefs.contains(appRoundIconAttribute));
    bool appAdaptiveRoundIcon = false;
    if (distinctRoundIcon) {
        const auto roundIcons = loadXmlIcons(resolver, ResourceRef(appRoundIconAttribute), Icon::ScopeApplication, Icon::EntryApplicationRoundIcon);
        iconsModel.addIcons(roundIcons);
        appAdaptiveRoundIcon = !roundIcons.isEmpty();
        keepIconListUiResponsive();
    }

    const QStringList drawableExtensions = QStringList() << "png" << "jpg" << "jpeg" << "gif" << "webp";
    QDirIterator categories(QDir::cleanPath(this->contentsPath + "/res"), QDir::Dirs | QDir::NoDotAndDotDot);
    while (categories.hasNext()) {

        const QFileInfo category(categories.next());
        const QString categoryTitle = category.fileName().split('-').first(); // E.g., "drawable", "values"...

        QDirIterator resources(category.filePath(), QDir::Files);
        while (resources.hasNext()) {

            const QFileInfo resource(resources.next());

            if (drawableExtensions.contains(resource.suffix())) {
                const bool isAdaptiveLayer = isAdaptiveLayerResource(categoryTitle, resource.baseName());

                // Parse application icons:

                if (appIcons.isEmpty() && categoryTitle == appIconCategory) {
                    if (resource.baseName() == appIconFilename) {
                        if (isAdaptiveLayer) {
                            qDebug().noquote() << "Skipping adaptive layer fallback resource:" << Path::display(resource.filePath());
                            continue;
                        }
                        const QString icon = resource.filePath();
                        thumbnail.addFile(icon);
                        iconsModel.add(icon, Icon::Unknown, Icon::ScopeApplication, Icon::EntryApplicationIcon);
                    }
                }

                // Parse classic application round icons:

                if (!appAdaptiveRoundIcon && distinctRoundIcon
                        && categoryTitle == ResourceRef(appRoundIconAttribute).type()
                        && resource.baseName() == ResourceRef(appRoundIconAttribute).name() && !isAdaptiveLayer) {
                    iconsModel.add(resource.filePath(), Icon::Unknown, Icon::ScopeApplication, Icon::EntryApplicationRoundIcon);
                }

                // Parse application banners:

                if (!appBannerFilename.isEmpty()) {
                    if (categoryTitle == appBannerCategory) {
                        if (resource.baseName() == appBannerFilename) {
                            iconsModel.add(resource.filePath(), Icon::TvBanner, Icon::ScopeApplication, Icon::EntryApplicationIcon);
                        }
                    }
                }

                // Parse activity icons:

                foreach (const Manifest::IconEntry &activityIconEntry, launcherIconEntries) {
                    const QString activityIconAttribute = activityIconEntry.value;
                    const QString activityIconCategory = activityIconAttribute.split('/').value(0).mid(1);
                    if (activityIconCategory == categoryTitle) {
                        const QString activityIconFilename = activityIconAttribute.split('/').value(1);
                        if (resource.baseName() == activityIconFilename) {
                            if (isAdaptiveLayer) {
                                qDebug().noquote() << "Skipping adaptive layer activity fallback resource:" << Path::display(resource.filePath());
                                continue;
                            }
                            iconsModel.add(resource.filePath(), Icon::Unknown, Icon::ScopeActivity, entryRoleFor(activityIconEntry));
                        }
                    }
                }

                // Parse activity banners:

                foreach (const QString &activityBannerAttribute, activityBanners) {
                    const QString activityBannerCategory = activityBannerAttribute.split('/').value(0).mid(1);
                    if (activityBannerCategory == categoryTitle) {
                        const QString activityBannerFilename = activityBannerAttribute.split('/').value(1);
                        if (resource.baseName() == activityBannerFilename) {
                            iconsModel.add(resource.filePath(), Icon::TvBanner, Icon::ScopeActivity);
                        }
                    }
                }
            }

            // Parse application titles:

            if (!appLabelKey.isEmpty()) {
                if (categoryTitle == "values") {
                    titlesModel.add(resource.filePath(), appLabelKey);
                }
            }
            keepIconListUiResponsive();
        }
    }
}

Apk::File::~File()
{
    delete manifest;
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

    if (!iconsModel.save(modified, failedPath)) return false;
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
    if (!manifest->saveLauncherIcons(changes)) {
        if (failedPath) *failedPath = contentsPath + "/AndroidManifest.xml";
        return false;
    }
    appliedDrawableRefs = modified;
    for (const auto &change : changes) {
        qDebug().noquote() << "Launcher XML replacement:" << change.tag << change.component
                           << change.attribute << change.from << "->" << change.to;
    }
    return true;
}

void Apk::File::loadDisabledLaunchers()
{
    if (disabledLaunchers.isEmpty()) return;

    ResourceResolver resolver(contentsPath, splitContentsPaths);
    QList<Icon *> additions;
    QSet<QString> claimed;
    for (int row = 0; row < iconsModel.rowCount(); ++row) {
        const auto *icon = static_cast<Icon *>(iconsModel.index(row, 0).internalPointer());
        claimed.insert(icon->getFilename());
    }

    for (const auto &entry : disabledLaunchers) {
        const ResourceRef ref(entry.value);
        if (!ref.isValid()) continue;
        const Icon::EntryRole role = entryRoleFor(entry);
        auto variants = loadXmlIcons(resolver, ref, Icon::ScopeDisabledLauncher, role);
        if (variants.isEmpty()) {
            for (const auto &candidate : resolver.candidates(ref)) {
                if (!candidate.isBitmap || QPixmap(candidate.filePath).isNull()) continue;
                LegacyIconDescriptor bitmap;
                bitmap.resourceRef = entry.value;
                bitmap.readOnly = !isBaseResourcePath(candidate.filePath);
                variants.append(new Icon(candidate.filePath, bitmap, candidate.type, Icon::ScopeDisabledLauncher, role));
            }
        }

        // A values alias can resolve to the very same file as a visible launcher.
        QSet<QString> paths;
        for (Icon *icon : variants) {
            if (!icon->isXmlDrawableIcon() && claimed.contains(icon->getFilename())) {
                delete icon;
                continue;
            }
            icon->setLauncherDetails(entry.component, entry.value);
            paths.insert(icon->getFilename());
            additions.append(icon);
        }
        claimed.unite(paths);
        keepIconListUiResponsive();
    }
    disabledLaunchers.clear();
    iconsModel.addIcons(additions);
}

void Apk::File::saveTitles()
{
    titlesModel.save();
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
    iconsModel.remove(icon);
}

QList<Icon *> Apk::File::loadXmlIcons(const ResourceResolver &resolver, const ResourceRef &iconRef, Icon::Scope scope, Icon::EntryRole entryRole)
{
    if (!iconRef.isValid()) {
        return {};
    }

    resolver.resetSplitUsage();
    const ResourceResolver::Value xml = resolver.resolveXml(iconRef);
    if (!xml.found) {
        return {};
    }

    const QString rootTag = xmlRootTag(xml.filePath);
    if (isRenderableStandaloneDrawableRoot(rootTag)) {
        const auto drawables = loadXmlDrawableIcons(resolver, iconRef, xml, rootTag, scope, entryRole);
        if (!drawables.isEmpty()) return drawables;
    }

    QList<Icon *> icons;
    if (rootTag == "adaptive-icon") {
        const QString disabledForeground = scope == Icon::ScopeDisabledLauncher
                ? replacementName(resolver, xml.filePath) : QString();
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
                    && !QPixmap(candidate.filePath).isNull()) {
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
            const QPixmap previewPixmap = result.pixmap;
            descriptor.previewSource = "composed XML layers with AOSP-style layer inset";
            // Disabled launchers may share their foreground with another launcher.
            if (scope != Icon::ScopeDisabledLauncher && !descriptor.foregroundPath.isEmpty()
                    && !legacyPaths.contains(descriptor.foregroundPath)) {
                if (isBaseResourcePath(descriptor.foregroundPath)) {
                    saveTargets.append(descriptor.foregroundPath);
                } else if (isSplitResourcePath(descriptor.foregroundPath)) {
                    qDebug().noquote() << "Adaptive icon foreground is from a read-only split resource:" << Path::display(descriptor.foregroundPath);
                }
            } else {
                const QString qualifier = ResourceResolver::qualifierForType(type);
                const int resIndex = result.xmlPath.indexOf("/res/");
                if (!qualifier.isEmpty() && resIndex >= 0 && isBaseResourcePath(result.xmlPath)) {
                    const QString contentsRoot = result.xmlPath.left(resIndex);
                    const QString customName = disabledForeground.isEmpty() ? iconRef.name() + "_foreground_custom" : disabledForeground;
                    const QString resourceType = disabledForeground.isEmpty() ? iconRef.type() : "drawable";
                    saveTargets.append(QDir::cleanPath(QString("%1/res/%2-%3/%4.png").arg(contentsRoot, resourceType, qualifier, customName)));
                    descriptor.customForegroundRef = QString("@%1/%2").arg(resourceType, customName);
                } else if (isSplitResourcePath(result.xmlPath)) {
                    qDebug().noquote() << "Adaptive icon XML is from a read-only split resource:" << Path::display(result.xmlPath);
                }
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
            if (scope == Icon::ScopeApplication && (entryRole == Icon::EntryApplicationIcon || thumbnail.isNull())) {
                thumbnail.addPixmap(previewPixmap);
            }
            icons.append(new Icon(result.xmlPath, previewPixmap, saveTargets, descriptor, type, scope, entryRole));
            keepIconListUiResponsive();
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
            icons.append(new Icon(candidate.filePath, descriptor, candidate.type, scope, entryRole));
            if (!hasAdaptive && scope == Icon::ScopeApplication) thumbnail.addFile(candidate.filePath);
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

            if (scope == Icon::ScopeApplication) {
                thumbnail.addFile(fallback.filePath);
            }

            icons.append(new Icon(fallback.filePath, fallback.type, scope, entryRole));
            addedFiles.append(fallback.filePath);
            keepIconListUiResponsive();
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

QList<Icon *> Apk::File::loadXmlDrawableIcons(const ResourceResolver &resolver, const ResourceRef &iconRef, const ResourceResolver::Value &xml, const QString &rootTag, Icon::Scope scope, Icon::EntryRole entryRole)
{
    QList<Icon *> icons;
    const QList<Icon::Type> types = QList<Icon::Type>()
            << Icon::Ldpi
            << Icon::Mdpi
            << Icon::Hdpi
            << Icon::Tvdpi
            << Icon::Xhdpi
            << Icon::Xxhdpi
            << Icon::Xxxhdpi;

    Device device;
    QMap<Icon::Type, QPixmap> previews;
    for (Icon::Type type : types) {
        const auto preview = AdaptiveIcon::renderDrawableXml(resolver, xml.filePath, type, device.getIconSize(type).size);
        if (!preview.isNull()) previews.insert(type, preview);
        keepIconListUiResponsive();
    }
    if (previews.isEmpty()) return {};

    const QString bitmap = isBaseResourcePath(xml.filePath) && !resolver.usedSplitResources()
            ? replacementName(resolver, xml.filePath) : QString();
    for (auto it = previews.cbegin(); it != previews.cend(); ++it) {
        const auto type = it.key();
        const QPixmap &preview = it.value();
        XmlDrawableIconDescriptor descriptor;
        descriptor.xmlPath = xml.filePath;
        descriptor.resourceRef = iconRef.original();
        descriptor.rootTag = rootTag;
        QStringList targets;
        if (!bitmap.isEmpty()) {
            descriptor.replacementRef = "@drawable/" + bitmap;
            targets << QString("%1/res/drawable-%2/%3.png").arg(contentsPath, ResourceResolver::qualifierForType(type), bitmap);
        }

        if (scope == Icon::ScopeApplication) {
            thumbnail.addPixmap(preview);
        }
        icons.append(new Icon(xml.filePath, preview, targets, descriptor, type, scope, entryRole));
    }

    return icons;
}

bool Apk::File::isAdaptiveLayerResource(const QString &resourceType, const QString &resourceName) const
{
    return adaptiveLayerRefs.contains(resourceKey(resourceType, resourceName));
}

bool Apk::File::isBaseResourcePath(const QString &path) const
{
    const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
    if (isSplitResourcePath(clean)) {
        return false;
    }
    return clean == contentsPath || clean.startsWith(contentsPath + "/");
}

bool Apk::File::isSplitResourcePath(const QString &path) const
{
    const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
    foreach (const QString &splitPath, splitContentsPaths) {
        if (clean == splitPath || clean.startsWith(splitPath + "/")) {
            return true;
        }
    }
    return false;
}

void Apk::File::applySplitResourcePolicy(AdaptiveIconDescriptor *descriptor) const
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
