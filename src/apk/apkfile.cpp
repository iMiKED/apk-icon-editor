#include "apkfile.h"
#include "adaptiveicon.h"
#include "globals.h"
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QThread>
#include <QXmlStreamReader>
#include <algorithm>

static constexpr Icon::Type iconDensities[] = {
    Icon::Ldpi, Icon::Mdpi, Icon::Tvdpi, Icon::Hdpi, Icon::Xhdpi, Icon::Xxhdpi, Icon::Xxxhdpi
};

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
        CalendarDay day;
        QStringList targets;
        QString component;
        QString resource;
        ResourceDiagnostics diagnostics;
        bool thumbnail = false;

        Preview(const QString &path, const QImage &image, Icon::Type type, Icon::Scope scope,
                Icon::EntryRole role = Icon::EntryApplicationIcon)
            : path(path), image(image), type(type), scope(scope), role(role) {}
    };

    QString contentsPath;
    QStringList splitContentsPaths;
    ResourceConfiguration configuration;
    std::shared_ptr<ResourceResolver> resources;
    Qt::LayoutDirection direction = Qt::LeftToRight;
    std::unique_ptr<Manifest> manifest;
    QString labelKey;
    QSet<QString> adaptiveLayerRefs;
    QSet<QString> reservedDrawableNames;
    struct LayerNames {
        QString foreground, background, monochrome;
    };
    QMap<QString, LayerNames> adaptiveLayerNames;
    QList<Manifest::IconEntry> disabledLaunchers;
    QSet<QString> claimed;
    QList<Preview> previews;
    ResourceDiagnostics issues;
    bool hasThumbnail = false;

    void read(bool includeDisabled);
    void readDisabled();
    void readCalendar();
    void finishDiagnostics(const ResourceResolver &resolver, const ResourceRef &ref, Preview *item);
    QString replacementName(const ResourceResolver &resolver, const QString &xmlPath, const QString &suffix = {});
    QList<Preview> loadXmlIcons(const ResourceResolver &resolver, const ResourceRef &iconRef, Icon::Scope scope, Icon::EntryRole entryRole);
    QList<Preview> loadXmlDrawableIcons(const ResourceResolver &resolver, const ResourceRef &iconRef, Icon::Scope scope, Icon::EntryRole entryRole);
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
                                       Qt::LayoutDirection direction, bool disabled, ResourceConfiguration configuration)
{
    auto data = std::make_shared<Preparation>();
    data->contentsPath = QDir::cleanPath(QDir::fromNativeSeparators(path));
    for (const QString &split : splits) {
        const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(split));
        if (!clean.isEmpty() && !data->splitContentsPaths.contains(clean)) data->splitContentsPaths << clean;
    }
    data->direction = direction;
    data->configuration = configuration;
    data->read(disabled);
    return data;
}

Apk::File::File(const QString &path, const QStringList &splits)
    : File(prepare(path, splits, QGuiApplication::layoutDirection(), false))
{
}

Apk::File::File(Prepared data)
    : contentsPath(data->contentsPath), splits(data->splitContentsPaths),
      locales(data->resources->availableLocales()), manifest(std::move(data->manifest))
{
    manifestModel.initialize(manifest.get());
    for (const auto &title : data->resources->titles())
        titlesModel.add(title.first, data->labelKey, title.second);
    addPreparedIcons(data, iconsModel, manifest->oemIcon(), &thumbnail);
    if (!data->disabledLaunchers.isEmpty()) pending = std::move(data);
}

Apk::File::~File() = default;

std::unique_ptr<IconsModel> Apk::File::previewIcons(const Prepared &data)
{
    auto model = std::make_unique<IconsModel>();
    addPreparedIcons(data, *model, data->manifest->oemIcon(), nullptr);
    return model;
}

void Apk::File::addPreparedIcons(const Prepared &data, IconsModel &model, OemIcon oem, QIcon *thumbnail)
{
    model.addResourceIssues(data->issues);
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
        if (data->configuration.isPreview()) icon->setPreviewOnly();
        icon->setResourceDiagnostics(item.diagnostics);
        if (thumbnail && item.thumbnail) thumbnail->addPixmap(icon->getPixmap());
        if (item.scope == Icon::ScopeApplication && item.role == Icon::EntryApplicationIcon
                && item.type != Icon::TvBanner && !icon->isLegacyIcon())
            icon->setOemIcon(oem);
        if (item.day.number) icon->setCalendarDay(item.day);
        if (!item.resource.isEmpty()) icon->setLauncherDetails(item.component, item.resource);
        additions.append(icon);
    }
    data->previews.clear();
    model.addIcons(additions);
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

    resources = std::make_shared<ResourceResolver>(contentsPath, splitContentsPaths, labelKey, direction, configuration);
    if (interrupted()) return;
    const auto &resolver = *resources;
    qDebug() << "APK resources and manifest (ms):" << timer.restart();
    // A standalone drawable is replaced per manifest attribute, even when the
    // application, its round icon and launcher aliases originally share one id.
    QSet<QString> separateRefs;
    const bool calendar = !manifest->calendarIconArrays().isEmpty();
    const auto sharedRefs = manifest->sharedLauncherRefs();
    for (const QString &ref : sharedRefs) {
        const auto xml = resolver.resolveXml(ResourceRef(ref));
        if (xml.found && isRenderableStandaloneDrawableRoot(resolver.xmlRoot(xml.filePath).tagName())) separateRefs.insert(ref);
    }
    const auto launcherIconEntries = manifest->getLauncherIconEntries(false, separateRefs);
    QList<Manifest::IconEntry> bitmapActivities;
    disabledLaunchers = manifest->getLauncherIconEntries(true, separateRefs);
    foreach (const Manifest::IconEntry &entry, launcherIconEntries) {
        if (interrupted()) return;
        resources->setTheme(entry.theme);
        auto icons = loadXmlIcons(resolver, ResourceRef(entry.value), Icon::ScopeActivity, entryRoleFor(entry));
        if (configuration.isPreview() && icons.isEmpty()) bitmapActivities.append(entry);
        for (auto &item : icons) {
            if (item.drawable.isValid() || (item.adaptive.isValid() && calendar)) {
                item.component = entry.component;
                item.resource = entry.value;
            }
        }
        previews.append(icons);
    }
    resources->setTheme(manifest->applicationTheme());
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

    // Explicit previews must resolve bitmap-only entries (including aliases and
    // splits) by id, not by walking every version of the file in the base APK.
    if (configuration.isPreview()) {
        const auto append = [&](const QString &ref, Icon::Scope scope, Icon::EntryRole role, bool banner = false) {
            if (interrupted() || ref.isEmpty() || (!banner && adaptiveLayerRefs.contains(resourceKey(ResourceRef(ref))))) return;
            const ResourceRef resource(ref);
            for (const auto &file : resolver.bitmapVariants(resource)) {
                const auto image = resolver.image(file.filePath);
                if (image.isNull()) continue;
                Preview item(file.filePath, image, banner ? Icon::TvBanner : file.type, scope, role);
                item.diagnostics = resolver.bitmapDiagnostics(resource, file.filePath, file.type);
                previews.append(item);
            }
        };
        if (appIcons.isEmpty()) append(appIconAttribute, Icon::ScopeApplication, Icon::EntryApplicationIcon);
        if (!appAdaptiveRoundIcon && distinctRoundIcon)
            append(appRoundIconAttribute, Icon::ScopeApplication, Icon::EntryApplicationRoundIcon);
        append(appBannerAttribute, Icon::ScopeApplication, Icon::EntryApplicationIcon, true);
        for (const auto &entry : std::as_const(bitmapActivities)) {
            resources->setTheme(entry.theme);
            append(entry.value, Icon::ScopeActivity, entryRoleFor(entry));
        }
        resources->setTheme(manifest->applicationTheme());
        for (const auto &banner : std::as_const(activityBanners))
            append(banner, Icon::ScopeActivity, Icon::EntryApplicationIcon, true);
    } else {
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
            const auto first = previews.size();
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
            if (previews.size() > first) {
                const auto report = resolver.bitmapDiagnostics(ResourceRef("@" + key), path, Icon::Unknown);
                for (auto i = first; i < previews.size(); ++i) previews[i].diagnostics = report;
            }
        }
    }
    if (manifest->oemIcon() != OemIcon::None) {
        const auto live = std::find_if(appIcons.cbegin(), appIcons.cend(), [](const Preview &item) {
            return item.adaptive.calendar || (item.adaptive.clock && item.adaptive.clock->bitmapHands);
        });
        QString detail;
        if (live != appIcons.cend())
            detail = live->adaptive.calendar ? "Samsung LiveIconSupport: date and weekday template"
                                             : "Samsung LiveIconSupport: dial, hour and minute bitmaps";
        else if (manifest->oemIcon() == OemIcon::LiveIcon)
            detail = "LiveIconSupport: no compatible Samsung layers; keeping the original icon";
        else if (manifest->oemIcon() == OemIcon::FancyIcon)
            detail = "support_fancy_icon: launcher rendering not described by this flag";
        else
            detail = "MIUI: possible external theme; no dynamic rendering inferred";
        qDebug().noquote() << "OEM launcher icon:" << appIconAttribute << detail;
    }
    if (calendar) readCalendar();
    qDebug() << "APK icon rendering (ms):" << timer.elapsed();
    if (includeDisabled && !disabledLaunchers.isEmpty()) {
        for (const auto &item : std::as_const(previews)) claimed.insert(item.path);
        readDisabled();
    }
}

void Apk::File::Preparation::readCalendar()
{
    struct Series {
        QStringList items;
        QMap<QString, QString> arrays;
    };
    QList<Series> series;
    const auto &resolver = *resources;
    for (const QString &name : manifest->calendarIconArrays()) {
        const QString path = resolver.arrayFile(name);
        auto array = resolver.xmlRoot(path).firstChildElement("array");
        while (!array.isNull() && array.attribute("name") != name) array = array.nextSiblingElement("array");
        QStringList items;
        for (auto item = array.firstChildElement("item"); !item.isNull() && items.size() < 31; item = item.nextSiblingElement("item"))
            items << item.text().trimmed();
        if (items.isEmpty()) continue;
        // Standard and round calendars can have identical mappings.
        if (series.isEmpty() || series.last().items != items) series.append({ items, {} });
        series.last().arrays.insert(name, path);
    }

    if (series.isEmpty()) return;
    const auto copyPath = [this](const Preview &item, const QString &name, bool perDensity) {
        const QString suffix = perDensity ? "-" + ResourceResolver::qualifierForType(item.type) : QString();
        // A detached day or static launcher is still an adaptive drawable.
        const auto qualifiers = QFileInfo(item.path).dir().dirName().split('-').mid(1);
        const int api = qMax(26, ResourceResolver::requiredApi(qualifiers));
        return contentsPath + "/res/drawable" + suffix + "-v" + QString::number(api) + "/" + name + ".xml";
    };
    QSet<QString> shared;
    for (qsizetype group = 0; group < series.size(); ++group) {
        const auto &set = series.at(group);
        const auto role = group == 0 ? Icon::EntryApplicationIcon : Icon::EntryApplicationRoundIcon;
        for (qsizetype i = 0; i < set.items.size(); ++i) {
            if (interrupted()) return;
            const ResourceRef ref(set.items[i]);
            if (!ref.isValid() || (ref.type() != "drawable" && ref.type() != "mipmap")) continue;
            const CalendarDay day { int(i + 1), set.arrays };
            const auto xml = resolver.resolveXml(ref);
            QList<Preview> variants;
            if (xml.found) {
                variants = loadXmlIcons(resolver, ref, Icon::ScopeCalendar, role);
                for (const auto &item : std::as_const(variants)) shared.insert(item.path);
            } else {
                const auto bitmap = resolver.resolveBitmap(ref, Icon::Xxxhdpi);
                if (!bitmap.found || !bitmap.isBitmap) continue;
                const auto name = replacementName(resolver, bitmap.filePath, "_day" + day.label());
                Device device;
                for (const auto type : iconDensities) {
                    if (interrupted()) return;
                    resolver.resetSplitUsage();
                    resolver.beginDiagnostics();
                    const auto source = resolver.resolveBitmap(ref, type);
                    const auto image = resolver.image(source.filePath);
                    if (image.isNull()) {
                        finishDiagnostics(resolver, ref, nullptr);
                        continue;
                    }
                    Preview item(source.filePath, image.scaled(device.getIconSize(type).size, Qt::KeepAspectRatio,
                                                               Qt::SmoothTransformation), type, Icon::ScopeCalendar, role);
                    item.drawable.xmlPath = source.filePath;
                    item.drawable.resourceRef = ref.original();
                    item.drawable.rootTag = "bitmap";
                    finishDiagnostics(resolver, ref, &item);
                    if (isBaseResourcePath(source.filePath) && !resolver.usedSplitResources()) {
                        item.drawable.replacementRef = "@drawable/" + name;
                        item.targets << contentsPath + "/res/drawable-" + ResourceResolver::qualifierForType(type) + "/" + name + ".png";
                    }
                    variants.append(item);
                }
            }
            if (variants.isEmpty()) continue;
            QString clone;
            if (variants.first().adaptive.isValid()) {
                clone = replacementName(resolver, xml.filePath, "_day" + day.label());
            }
            const bool perDensity = std::any_of(variants.cbegin(), variants.cend(), [&](const Preview &item) {
                return item.path != xml.filePath;
            });
            // A single array entry covers the entire day, including densities resolved in splits.
            const bool readOnly = std::any_of(variants.cbegin(), variants.cend(), [](const Preview &item) {
                return item.adaptive.usesReadOnlySplitResources || (item.drawable.isValid() && item.drawable.replacementRef.isEmpty());
            });
            for (auto &item : variants) {
                item.day = day;
                if (item.adaptive.isValid()) {
                    item.adaptive.detachedXmlPath = copyPath(item, clone, perDensity);
                    item.adaptive.familyXmlPath = copyPath(variants.constFirst(), clone, perDensity);
                }
                if (readOnly) {
                    item.targets.clear();
                    item.drawable.replacementRef.clear();
                    if (item.adaptive.isValid()) item.adaptive.usesReadOnlySplitResources = true;
                }
                previews.append(item);
            }
        }
    }
    // The static launcher often points to day 31. Redirect it via its manifest
    // attribute instead of overwriting a drawable used by the calendar.
    QSet<QString> perDensity;
    QMap<QString, QString> copies;
    for (const auto &item : std::as_const(previews)) {
        if (item.day.number || !item.adaptive.isValid()) continue;
        const auto &family = item.adaptive.familyXmlPath;
        if (item.path != family) perDensity.insert(family);
        if (shared.contains(item.path) && !copies.contains(family))
            copies.insert(family, replacementName(resolver, family, "_static"));
    }
    for (auto &item : previews) {
        const auto &family = item.adaptive.familyXmlPath;
        if (item.day.number || !copies.contains(family)) continue;
        item.adaptive.detachedXmlPath = copyPath(item, copies.value(family), perDensity.contains(family));
        item.resource = item.adaptive.resourceRef;
    }
}

QString Apk::File::adaptiveSdkConflict() const
{
    return adaptiveSdkConflict(manifest->getMinSdk());
}

QString Apk::File::adaptiveSdkConflict(int minimum) const
{
    // Only lowering the minimum across API 26 exposes previously valid XML.
    if (minimum >= 26 || manifestModel.savedValue(ManifestModel::MinimumSdk).toInt() < 26)
        return {};
    const QDir root(contentsPath);
    const auto needs26 = [](const QString &dir) {
        return ResourceResolver::requiredApi(dir.split('-').mid(1)) < 26;
    };
    // Prefer a known launcher over opening every drawable in a large APK.
    for (int i = 0; i < iconsModel.rowCount(); ++i) {
        const auto *icon = static_cast<const Icon *>(iconsModel.index(i, 0).internalPointer());
        if (!icon->isAdaptiveIcon()) continue;
        const auto path = root.relativeFilePath(icon->getAdaptiveXmlPath());
        if (path.startsWith("res/") && needs26(path.section('/', 1, 1))) return path;
    }
    // AAPT2 also links shortcuts and other drawables outside the launcher list.
    const QDir res(root.filePath("res"));
    for (const auto &name : res.entryList({"drawable", "drawable-*", "mipmap", "mipmap-*"}, QDir::Dirs | QDir::NoSymLinks)) {
        if (!needs26(name)) continue;
        const QDir dir(res.filePath(name));
        for (const auto &file : dir.entryList({"*.xml"}, QDir::Files | QDir::NoSymLinks)) {
            QFile input(dir.filePath(file));
            if (!input.open(QIODevice::ReadOnly)) continue;
            QXmlStreamReader xml(&input);
            if (xml.readNextStartElement() && xml.name() == QLatin1String("adaptive-icon"))
                return root.relativeFilePath(input.fileName());
        }
    }
    return {};
}

bool Apk::File::saveIcons(QString *failedPath, PackCheckpoint *checkpoint)
{
    PackFiles metadata;
    return processIcons(metadata, failedPath, checkpoint);
}

Apk::File::ResourceCheck Apk::File::checkResources()
{
    PackFiles metadata(PackFiles::CheckOnly);
    ResourceCheck result {{}, manifest->getMinSdk(), manifest->getTargetSdk()};
    QString path;
    if (!processIcons(metadata, &path, nullptr))
        result.conflicts << (path.isEmpty() ? contentsPath + "/res" : path);
    if (!stageVersion(metadata) || !manifest->readSdk(metadata, result.minimum, result.target))
        result.conflicts << contentsPath + "/apktool.yml";
    if (!titlesModel.stage(metadata, &path)) result.conflicts << path;
    return result;
}

bool Apk::File::processIcons(PackFiles &metadata, QString *failedPath, PackCheckpoint *checkpoint)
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
        if (!icon->isCalendarDay())
            drawables.insert(ref + ':' + QString::number(icon->getEntryRole()) + ':' + icon->getLauncherComponent(), icon);
        if (icon->isModified()) modified.insert(ref);
    }

    QList<Manifest::IconChange> changes;
    for (auto it = drawables.cbegin(); it != drawables.cend(); ++it) {
        const QString ref = it.value()->drawableReplacement();
        const bool replace = modified.contains(ref);
        const bool applied = appliedDrawableRefs.contains(ref);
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
                         applied ? ref : original, replace ? ref : original });
        // Identical icon and roundIcon bindings share a single visible branch.
        if (icon->isAdaptiveIcon() && role == Icon::EntryApplicationIcon && tag == "application"
                && manifest->getApplicationRoundIcon() == manifest->getApplicationIcon()) {
            changes.append({ tag, {}, "android:roundIcon", applied ? ref : original, replace ? ref : original });
        }
    }
    const auto saveManifest = [&]() {
        const bool addIcon = manifest->getApplicationIcon().isEmpty() && iconsModel.hasAddition(false);
        if (manifest->stageManifest(changes, metadata, addIcon, iconsModel.hasAddition(true))) return true;
        if (failedPath) *failedPath = contentsPath + "/AndroidManifest.xml";
        return false;
    };
    const auto previous = iconsModel.savedState();
    if (!iconsModel.save(modified, failedPath, saveManifest, metadata.checking())) return false;
    if (metadata.checking()) return true;
    if (checkpoint) {
        *checkpoint = { previous, appliedDrawableRefs, std::move(metadata) };
    } else manifest->accept(metadata);
    if (pending) pending->resources.reset();
    appliedDrawableRefs = modified;
    for (const auto &change : changes) {
        qDebug().noquote() << "Launcher XML replacement:" << change.tag << change.component
                           << change.attribute << change.from << "->" << change.to;
    }
    return true;
}

void Apk::File::acceptPack(const PackCheckpoint &checkpoint)
{
    manifest->accept(checkpoint.metadata);
    manifestModel.initialize(manifest.get());
    titlesModel.accept();
    iconsModel.acceptChanges();
}

bool Apk::File::rollbackIcons(const PackCheckpoint &checkpoint, QString *failedPath)
{
    // The complete manifest (including bindings) is part of the metadata journal.
    if (!iconsModel.restoreFiles(checkpoint.files, failedPath, [] { return true; })) return false;
    appliedDrawableRefs = checkpoint.refs;
    if (pending) pending->resources.reset();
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
    addPreparedIcons(request, iconsModel, manifest->oemIcon(), &thumbnail);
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
        index->setTheme(entry.theme);
        const ResourceRef ref(entry.value);
        if (!ref.isValid()) continue;
        const Icon::EntryRole role = entryRoleFor(entry);
        auto variants = loadXmlIcons(resolver, ref, Icon::ScopeDisabledLauncher, role);
        if (variants.isEmpty()) {
            for (const auto &candidate : resolver.bitmapVariants(ref)) {
                const auto image = resolver.image(candidate.filePath);
                if (image.isNull()) continue;
                Preview bitmap(candidate.filePath, image, candidate.type, Icon::ScopeDisabledLauncher, role);
                bitmap.legacy.resourceRef = entry.value;
                bitmap.legacy.readOnly = !isBaseResourcePath(candidate.filePath);
                bitmap.diagnostics = resolver.bitmapDiagnostics(ref, candidate.filePath, candidate.type);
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

void Apk::File::removeFiles()
{
    QFileInfo fi(contentsPath);
    if (!contentsPath.isEmpty() && fi.exists() && !fi.isRoot()) {
        QDir(contentsPath).removeRecursively();
    }
}

bool Apk::File::addIcon(Icon::Type type)
{
    if (iconsModel.hasIcon(type)) return false;
    if (type == Icon::TvBanner)
        return iconsModel.addBitmap(contentsPath + "/res/drawable-xhdpi/banner_custom.png", type, QImage(":/gfx/blank/tv.png"));
    const auto path = getIconPath(type);
    if (path.isEmpty()) return false;
    const auto *icon = iconsModel.getLargestIcon();
    const auto image = icon ? icon->getPixmap().toImage()
            : QImage(":/gfx/icon/256.png").scaled(Device().getIconSize(type).size, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return iconsModel.addBitmap(path + ".png", type, image);
}

bool Apk::File::removeIcon(Icon *icon)
{
    return iconsModel.remove(icon);
}

void Apk::File::Preparation::finishDiagnostics(const ResourceResolver &resolver, const ResourceRef &ref, Preview *item)
{
    const auto report = resolver.takeDiagnostics();
    if (item) {
        item->diagnostics = report;
    } else {
        // The failure summary spans all densities. Per-density scores would
        // duplicate the same failed dependency and are not comparable here.
        issues.add(ResourceDiagnostics::NoMatch, ref.original(), {});
        for (const auto &entry : report.entries) issues.add(entry.reason, entry.reference, entry.source);
        issues.truncated |= report.truncated;
    }
}

QList<Apk::File::Preparation::Preview> Apk::File::Preparation::loadXmlIcons(const ResourceResolver &resolver, const ResourceRef &iconRef, Icon::Scope scope, Icon::EntryRole entryRole)
{
    if (!iconRef.isValid()) {
        if (!iconRef.original().isEmpty()) issues.add(ResourceDiagnostics::Unresolved, iconRef.original(), {});
        return {};
    }

    resolver.resetSplitUsage();
    resolver.beginDiagnostics();
    const ResourceResolver::Value xml = resolver.resolveXml(iconRef);
    if (!xml.found) {
        if (resolver.bitmapVariants(iconRef).isEmpty()) finishDiagnostics(resolver, iconRef, nullptr);
        else resolver.takeDiagnostics();
        return {};
    }
    const auto initial = resolver.takeDiagnostics();

    const QString rootTag = resolver.xmlRoot(xml.filePath).tagName();
    if (rootTag != "adaptive-icon" && !isRenderableStandaloneDrawableRoot(rootTag)) {
        issues.add(ResourceDiagnostics::NoMatch, iconRef.original(), rootTag);
        issues.append(initial);
    }
    if (isRenderableStandaloneDrawableRoot(rootTag)) {
        const auto drawables = loadXmlDrawableIcons(resolver, iconRef, scope, entryRole);
        if (!drawables.isEmpty()) return drawables;
    }

    QList<Preview> icons;
    if (rootTag == "adaptive-icon") {
        // Different values aliases may still share a single adaptive XML.
        const bool calendar = scope == Icon::ScopeCalendar;
        LayerNames dayNames;
        auto &names = calendar ? dayNames : adaptiveLayerNames[xml.filePath];
        if (names.foreground.isEmpty()) {
            names.foreground = replacementName(resolver, xml.filePath, "_fg");
            names.background = replacementName(resolver, xml.filePath, "_bg");
            names.monochrome = replacementName(resolver, xml.filePath, "_mono");
        }
        QList<ResourceResolver::Candidate> legacyCandidates;
        QStringList legacyPaths;
        for (const ResourceResolver::Candidate &candidate : resolver.bitmapVariants(iconRef)) {
            if (!calendar && !legacyPaths.contains(candidate.filePath)
                    && !resolver.image(candidate.filePath).isNull()) {
                legacyCandidates << candidate;
                legacyPaths << candidate.filePath;
            }
        }
        Device device;
        for (const auto type : iconDensities) {
            if (interrupted()) return {};
            const QSize size = device.getIconSize(type).size;
            resolver.resetSplitUsage();
            resolver.beginDiagnostics();
            const AdaptiveIcon::Result result = AdaptiveIcon::resolve(resolver, iconRef, type, size,
                    manifest ? manifest->clockIcon() : ClockMetadata(),
                    manifest && manifest->oemIcon() == OemIcon::LiveIcon
                            && scope == Icon::ScopeApplication && entryRole == Icon::EntryApplicationIcon);
            if (!result.valid) {
                finishDiagnostics(resolver, iconRef, nullptr);
                continue;
            }

            adaptiveLayerRefs.insert(resourceKey(iconRef));

            QStringList saveTargets;
            AdaptiveIconDescriptor descriptor = result.descriptor;
            descriptor.familyXmlPath = xml.filePath;
            descriptor.resourceRef = iconRef.original();
            descriptor.usesReadOnlySplitResources = resolver.usedSplitResources();
            applySplitResourcePolicy(&descriptor);
            if (!descriptor.usesReadOnlySplitResources && isBaseResourcePath(result.xmlPath)) {
                if (!configuration.isPreview()) descriptor.previewResources = resolver.previewResources();
                const QString dir = contentsPath + "/res/drawable-" + ResourceResolver::qualifierForType(type) + "/";
                descriptor.fullForegroundPath = dir + names.foreground + ".png";
                descriptor.fullBackgroundPath = dir + names.background + ".png";
                descriptor.customMonochromePath = dir + names.monochrome + ".png";
                // Other configurations and unloaded launchers can share even a plain PNG.
                // Patch only this XML family; never overwrite a source layer in place.
                saveTargets.append(descriptor.fullForegroundPath);
                descriptor.customForegroundRef = "@drawable/" + names.foreground;
            }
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
            Preview item(result.xmlPath, result.image, type, scope, entryRole);
            finishDiagnostics(resolver, iconRef, &item);
            item.adaptive = descriptor;
            item.targets = saveTargets;
            item.thumbnail = scope == Icon::ScopeApplication && (entryRole == Icon::EntryApplicationIcon || !hasThumbnail);
            hasThumbnail |= item.thumbnail;
            icons.append(item);
        }
        // A replacement covers the entire family, including variants supplied by splits.
        if (std::any_of(icons.cbegin(), icons.cend(), [](const Preview &item) {
            return item.adaptive.usesReadOnlySplitResources;
        })) {
            for (auto &item : icons) {
                item.adaptive.usesReadOnlySplitResources = true;
                item.targets.clear();
            }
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
            item.diagnostics = resolver.bitmapDiagnostics(iconRef, candidate.filePath, candidate.type);
            item.legacy = descriptor;
            item.thumbnail = !hasAdaptive && scope == Icon::ScopeApplication;
            hasThumbnail |= item.thumbnail;
            icons.append(item);
        }
        if (!legacyCandidates.isEmpty()) {
            adaptiveLayerRefs.insert(resourceKey(iconRef));
        }
    }

    if (icons.isEmpty() && scope != Icon::ScopeDisabledLauncher && scope != Icon::ScopeCalendar) {
        QStringList addedFiles;
        const auto bitmapFallbacks = configuration.isPreview() ? resolver.bitmapVariants(iconRef)
                                                               : resolver.bitmapCandidatesByName(iconRef.name());
        foreach (const ResourceResolver::Candidate &fallback, bitmapFallbacks) {
            if (addedFiles.contains(fallback.filePath)) {
                continue;
            }
            if (isAdaptiveLayerResource(fallback.dirName.split('-').first(), QFileInfo(fallback.filePath).completeBaseName())) {
                qDebug().noquote() << "Skipping adaptive layer bitmap fallback:" << Path::display(fallback.filePath);
                continue;
            }

            Preview item(fallback.filePath, resolver.image(fallback.filePath), fallback.type, scope, entryRole);
            item.diagnostics = resolver.bitmapDiagnostics(iconRef, fallback.filePath, fallback.type);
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

QList<Apk::File::Preparation::Preview> Apk::File::Preparation::loadXmlDrawableIcons(const ResourceResolver &resolver, const ResourceRef &iconRef, Icon::Scope scope, Icon::EntryRole entryRole)
{
    QList<Preview> icons;
    Device device;
    for (const auto type : iconDensities) {
        if (interrupted()) return {};
        resolver.beginDiagnostics();
        const auto xml = resolver.resolveXml(iconRef, type);
        const auto tag = resolver.xmlRoot(xml.filePath).tagName();
        const auto image = isRenderableStandaloneDrawableRoot(tag)
                ? AdaptiveIcon::renderDrawableXml(resolver, xml.filePath, type, device.getIconSize(type).size) : QImage();
        if (image.isNull()) {
            finishDiagnostics(resolver, iconRef, nullptr);
            continue;
        }

        Preview item(xml.filePath, image, type, scope, entryRole);
        finishDiagnostics(resolver, iconRef, &item);
        item.drawable.xmlPath = xml.filePath;
        item.drawable.resourceRef = iconRef.original();
        item.drawable.rootTag = tag;
        item.thumbnail = scope == Icon::ScopeApplication;
        hasThumbnail |= item.thumbnail;
        icons.append(item);
    }

    // One manifest attribute must reference the same replacement ID at every density.
    if (!icons.isEmpty() && !resolver.usedSplitResources() && isBaseResourcePath(icons.first().path)) {
        const auto bitmap = replacementName(resolver, icons.first().path);
        for (auto &item : icons) {
            item.drawable.replacementRef = "@drawable/" + bitmap;
            item.targets << QString("%1/res/drawable-%2/%3.png").arg(contentsPath, ResourceResolver::qualifierForType(item.type), bitmap);
        }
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
    const QString iconAttribute = manifest->getApplicationIcon().isEmpty()
            ? QStringLiteral("@drawable/icon_custom") : manifest->getApplicationIcon();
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
