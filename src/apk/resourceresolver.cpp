#include "resourceresolver.h"
#include "resourcearsc.h"
#include <QDir>
#include <QDirIterator>
#include <QDomDocument>
#include <QFile>
#include <QImageReader>
#include <QLocale>
#include <QRegularExpression>
#include <QScopedValueRollback>
#include <QSettings>
#include <QDebug>
#include <QGuiApplication>
#include <QThread>
#include <QXmlStreamReader>
#include <utility>

QMap<int, QString> ResourceConfiguration::apiLevels(const QString &path)
{
    const auto readLevels = [](const QString &file) {
        QMap<int, QString> levels;
        QSettings settings(file, QSettings::IniFormat);
        settings.beginGroup("Android");
        for (const QString &key : settings.childKeys()) {
            const int api = key.toInt();
            const QString version = settings.value(key).toString().trimmed();
            if (api > 0 && api <= maxApi && key == QString::number(api) && !version.isEmpty())
                levels.insert(api, version);
        }
        return levels;
    };
    const auto levels = readLevels(path);
    if (!levels.isEmpty()) return levels;
    qWarning().noquote() << "No Android API levels in" << QDir::toNativeSeparators(path)
                         << "- using bundled defaults.";
    return readLevels(":/android-api.ini");
}

Qt::LayoutDirection ResourceConfiguration::effectiveDirection(Qt::LayoutDirection fallback) const
{
    if (!isPreview()) return fallback;
    if (direction != Qt::LayoutDirectionAuto) return direction;
    if (locale.isEmpty()) return fallback;
    return QLocale(locale).textDirection();
}

// Keep the APK's explicit locale ahead of less specific alternatives. Only infer
// a script, never a country: selecting en must not select en-US or en-GB.
static QHash<QString, int> previewLocales(const QString &tag)
{
    QHash<QString, int> ranks;
    const auto add = [&](const QString &key) {
        if (!ranks.contains(key)) ranks.insert(key, int(ranks.size()));
    };
    if (!tag.isEmpty()) {
        add(tag);
        const auto parts = tag.split('-');
        const auto language = parts.first();
        const bool hasScript = parts.value(1).size() == 4 && parts.value(1).at(0).isLetter();
        const auto region = parts.value(hasScript ? 2 : 1);
        const QLocale locale(tag);
        QString script;
        if (hasScript) script = parts.at(1);
        else if (locale.language() != QLocale::C) script = QLocale::scriptToCode(locale.script());
        if (region.size() == 2 || region.size() == 3) {
            if (!script.isEmpty()) add(language + "-" + script + "-" + region);
            const auto regional = language + "-" + region;
            // A regional default (e.g. zh-TW) can imply a different script.
            if (!hasScript || QLocale::scriptToCode(QLocale(regional).script()) == script)
                add(regional);
        }
        if (!script.isEmpty()) add(language + "-" + script);
        add(language);
    }
    add(QString());
    return ranks;
}

static QString keyForRef(const ResourceRef &ref)
{
    return ref.type() + "/" + ref.name();
}

void ResourceDiagnostics::add(Reason reason, const QString &reference, const QString &source, int score)
{
    // Repeated paths in a vector often use the same style, selector and color.
    for (const auto &entry : std::as_const(entries)) {
        if (entry.reason == reason && entry.reference == reference && entry.source == source && entry.score == score)
            return;
    }
    if (entries.size() >= 128) {
        truncated = true;
        return;
    }
    entries.append({reason, reference, source, score});
}

void ResourceDiagnostics::append(const ResourceDiagnostics &other)
{
    for (const auto &entry : other.entries) add(entry.reason, entry.reference, entry.source, entry.score);
    truncated |= other.truncated;
}

void ResourceResolver::beginDiagnostics() const
{
    diagnostics = {};
    tracing = true;
}

ResourceDiagnostics ResourceResolver::takeDiagnostics() const
{
    tracing = false;
    return std::exchange(diagnostics, {});
}

void ResourceResolver::record(const ResourceRef &ref, ResourceDiagnostics::Reason reason, const QString &source, int score) const
{
    if (tracing && !ref.original().isEmpty()) diagnostics.add(reason, ref.original(), source, score);
}

void ResourceResolver::unresolved(const QString &reference, const QString &detail) const
{
    if (tracing && !reference.isEmpty()) diagnostics.add(ResourceDiagnostics::Unresolved, reference, detail);
}

ResourceResolver::ResourceResolver(const QString &contentsPath, const QStringList &extraContentsPaths,
                                   const QString &labelKey, Qt::LayoutDirection direction, ResourceConfiguration configuration)
    : contentsPath(QDir::cleanPath(QDir::fromNativeSeparators(contentsPath))),
      direction(configuration.effectiveDirection(direction)), configuration(configuration),
      localeRanks(previewLocales(configuration.locale))
{
    contentsPaths << this->contentsPath;
    foreach (const QString &path, extraContentsPaths) {
        const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
        if (!clean.isEmpty() && !contentsPaths.contains(clean)) {
            contentsPaths << clean;
        }
    }
    indexResources(labelKey);
    if (!QThread::currentThread()->isInterruptionRequested()) loadResourceTableAliases();
}

// Share the indexed Qt containers, but not the decoder thread's mutable
// image, XML or diagnostic caches. The editor must not rescan the APK.
ResourceResolver::ResourceResolver(const ResourceResolver &source, PreviewIndex)
    : contentsPath(source.contentsPath), contentsPaths(source.contentsPaths), direction(source.direction),
      configuration(source.configuration), localeRanks(source.localeRanks), theme(source.theme),
      styleFiles(source.styleFiles), stylesLoaded(source.stylesLoaded), styles(source.styles),
      paths(source.paths), colors(source.colors), aliases(source.aliases), tableFiles(source.tableFiles)
{}

std::shared_ptr<const ResourceResolver> ResourceResolver::previewResources() const
{
    if (auto existing = previewIndex.lock()) return existing;
    std::shared_ptr<const ResourceResolver> index(new ResourceResolver(*this, PreviewIndex{}));
    previewIndex = index;
    return index;
}

QList<ResourceResolver::Candidate> ResourceResolver::candidates(const ResourceRef &ref, Icon::Type preferredType) const
{
    if (!ref.isAttribute() && !ref.isValid() && !ref.original().startsWith('#')
            && !(ref.isFramework() && ref.type() == "color")) record(ref, ResourceDiagnostics::Unresolved);
    QList<Candidate> result = fileCandidates(ref);
    ResourceRef resolved = resolveAlias(ref, preferredType);
    if (!resolved.original().isEmpty() && !resolved.isValid()) return {};
    if (resolved.isValid()) {
        const QList<Candidate> aliasFiles = fileCandidates(resolved);
        if (configuration.isPreview()) return aliasFiles;
        foreach (const Candidate &candidate, aliasFiles) {
            bool exists = false;
            foreach (const Candidate &existing, result) {
                if (existing.filePath == candidate.filePath) {
                    exists = true;
                    break;
                }
            }
            if (!exists) {
                result.append(candidate);
            }
        }
    }
    return result;
}

bool ResourceResolver::hasDrawable(const QString &name) const
{
    return declaredDrawables.contains(name) || aliases.contains("drawable/" + name)
            || !fileCandidates(ResourceRef("@drawable/" + name)).isEmpty();
}

void ResourceResolver::trackResource(const QString &path) const
{
    // Include nested XML layers, values aliases and vector colors in the read-only policy.
    for (qsizetype i = 1; !usedSplit && i < contentsPaths.size(); ++i) {
        usedSplit = path.startsWith(contentsPaths.at(i) + '/');
    }
}

QList<ResourceResolver::Candidate> ResourceResolver::bitmapCandidatesByName(const QString &name) const
{
    QList<Candidate> result;
    if (name.isEmpty()) {
        return result;
    }

    for (const auto &prefix : {QString("@drawable/"), QString("@mipmap/")}) {
        for (const auto &candidate : fileCandidates(ResourceRef(prefix + name))) {
            if (candidate.isBitmap && paths.value(prefix.mid(1) + name).contains(candidate.filePath))
                result.append(candidate);
        }
    }

    std::sort(result.begin(), result.end(), [=](const Candidate &a, const Candidate &b) {
        const int rankA = rankForType(a.type);
        const int rankB = rankForType(b.type);
        if (rankA != rankB) {
            return rankA < rankB;
        }
        return a.filePath < b.filePath;
    });
    return result;
}

ResourceResolver::Value ResourceResolver::resolveBest(const ResourceRef &ref, Icon::Type preferredType) const
{
    if (ref.type() == "color" || ref.isAttribute()) {
        const auto color = resolveColor(ref, preferredType);
        if (color.found) return color;
    }
    const auto file = resolveFile(ref, preferredType, FileKind::Drawable);
    return file.found ? file : resolveColor(ref, preferredType);
}

QList<ResourceResolver::Candidate> ResourceResolver::bitmapVariants(const ResourceRef &ref) const
{
    auto files = candidates(ref);
    files.removeIf([](const Candidate &file) { return !file.isBitmap; });
    if (!configuration.isPreview()) return files;

    // Keep distinct legacy densities, not every API and night variant of each.
    QMap<Icon::Type, Candidate> selected;
    for (const auto &file : std::as_const(files)) {
        const auto density = file.type == Icon::Unknown ? Icon::Mdpi : file.type;
        const auto previous = selected.constFind(density);
        if (previous == selected.cend() || score(file, density) < score(previous.value(), density)
                || (score(file, density) == score(previous.value(), density) && file.filePath < previous->filePath))
            selected.insert(density, file);
    }
    return selected.values();
}

ResourceResolver::Value ResourceResolver::resolveXml(const ResourceRef &ref, Icon::Type preferredType) const
{
    return resolveFile(ref, preferredType, FileKind::Xml);
}

ResourceResolver::Value ResourceResolver::resolveBitmap(const ResourceRef &ref, Icon::Type preferredType) const
{
    return resolveFile(ref, preferredType, FileKind::Bitmap);
}

ResourceResolver::Value ResourceResolver::resolveFile(const ResourceRef &ref, Icon::Type preferredType, FileKind kind) const
{
    auto matches = candidates(ref, preferredType);
    const auto all = tracing ? matches : QList<Candidate>();
    matches.removeIf([kind](const Candidate &candidate) {
        if (kind == FileKind::Xml) return !candidate.isXml;
        if (kind == FileKind::Bitmap) return !candidate.isBitmap;
        return !candidate.isXml && !candidate.isBitmap;
    });
    if (matches.isEmpty()) return {};

    std::sort(matches.begin(), matches.end(), [this, preferredType](const Candidate &a, const Candidate &b) {
        const int scoreA = score(a, preferredType);
        const int scoreB = score(b, preferredType);
        if (scoreA != scoreB) return scoreA < scoreB;
        return a.filePath < b.filePath;
    });

    const auto &selected = matches.first();
    trackResource(selected.filePath);
    if (tracing) recordFiles(ref, all, selected.filePath, preferredType, kind);
    Value value;
    value.found = true;
    value.isXml = selected.isXml;
    value.isBitmap = selected.isBitmap;
    value.filePath = selected.filePath;
    value.type = selected.type;
    return value;
}

ResourceResolver::Value ResourceResolver::colorValue(const ResourceRef &ref, Icon::Type preferredType) const
{
    const auto matches = colorCandidates(ref);
    if (matches.isEmpty()) return {};
    const auto selected = std::min_element(matches.cbegin(), matches.cend(), [&](const ColorCandidate &a, const ColorCandidate &b) {
        const int aScore = valueScore(a.qualifiers, preferredType);
        const int bScore = valueScore(b.qualifiers, preferredType);
        return aScore == bScore ? a.filePath < b.filePath : aScore < bScore;
    });
    if (configuration.isPreview()) {
        for (const auto &file : fileCandidates(ref))
            if (file.isXml && score(file, preferredType) < valueScore(selected->qualifiers, preferredType)) return {};
    }
    Value value;
    value.found = true;
    value.color = selected->color;
    trackResource(selected->filePath);
    if (tracing) {
        for (const auto &candidate : matches)
            record(ref, &candidate == &*selected ? ResourceDiagnostics::Selected : ResourceDiagnostics::Alternative,
                   sourcePath(candidate.filePath, candidate.qualifiers) + " -> " + candidate.color.name(QColor::HexArgb),
                   valueScore(candidate.qualifiers, preferredType));
    }
    return value;
}

QString ResourceResolver::bestAlias(const ResourceRef &ref, Icon::Type preferredType) const
{
    if (tracing && !excludedValues.isEmpty()) {
        for (const auto &excluded : excludedValues.value(keyForRef(ref)))
            record(ref, excluded.first, excluded.second);
    }
    QList<AliasCandidate> matches = aliasCandidates(ref);
    if (matches.isEmpty()) {
        return {};
    }

    std::sort(matches.begin(), matches.end(), [=](const AliasCandidate &a, const AliasCandidate &b) {
        const int scoreA = valueScore(a.qualifiers, preferredType);
        const int scoreB = valueScore(b.qualifiers, preferredType);
        if (scoreA != scoreB) {
            return scoreA < scoreB;
        }
        return a.filePath < b.filePath;
    });
    const auto reportAliases = [&](bool selected) {
        if (!tracing) return;
        for (const auto &candidate : std::as_const(matches))
            record(ref, selected && &candidate == &matches.constFirst() ? ResourceDiagnostics::Selected : ResourceDiagnostics::Alternative,
                   sourcePath(candidate.filePath, candidate.qualifiers) + " -> " + candidate.value,
                   valueScore(candidate.qualifiers, preferredType));
    };
    // An alias and a literal value/file can be different configurations of the same id.
    bool useAlias = true;
    const int best = valueScore(matches.first().qualifiers, preferredType);
    if (ref.type() == "style") {
        loadStyles();
        for (const auto &style : styles.value(ref.name()))
            if (valueScore(style.qualifiers, preferredType) <= best) useAlias = false;
    } else if (configuration.isPreview() || ref.type() == "color") {
        const auto literals = colorCandidates(ref);
        for (const auto &color : literals)
            if (valueScore(color.qualifiers, preferredType) <= best) useAlias = false;
        if (useAlias) {
            const auto files = fileCandidates(ref);
            for (const auto &file : files)
                if (score(file, preferredType) <= best) useAlias = false;
            if (useAlias && tracing) {
                for (const auto &color : literals)
                    record(ref, ResourceDiagnostics::Alternative,
                           sourcePath(color.filePath, color.qualifiers) + " -> " + color.color.name(QColor::HexArgb),
                           valueScore(color.qualifiers, preferredType));
                for (const auto &file : files)
                    record(ref, ResourceDiagnostics::Alternative, sourcePath(file.filePath, file.qualifiers), score(file, preferredType));
            }
        }
    }
    reportAliases(useAlias);
    if (!useAlias) return {};

    trackResource(matches.first().filePath);
    return matches.first().value;
}

bool ResourceResolver::isBitmapExtension(const QString &extension)
{
    const QString ext = extension.toLower();
    return ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "gif" || ext == "webp";
}

Icon::Type ResourceResolver::typeFromQualifiers(const QStringList &qualifiers)
{
    if (qualifiers.contains("ldpi")) return Icon::Ldpi;
    if (qualifiers.contains("mdpi")) return Icon::Mdpi;
    if (qualifiers.contains("hdpi")) return Icon::Hdpi;
    if (qualifiers.contains("tvdpi")) return Icon::Tvdpi;
    if (qualifiers.contains("xhdpi")) return Icon::Xhdpi;
    if (qualifiers.contains("xxhdpi")) return Icon::Xxhdpi;
    if (qualifiers.contains("xxxhdpi")) return Icon::Xxxhdpi;
    return Icon::Unknown;
}

QString ResourceResolver::qualifierForType(Icon::Type type)
{
    switch (type) {
        case Icon::Ldpi: return "ldpi";
        case Icon::Mdpi: return "mdpi";
        case Icon::Hdpi: return "hdpi";
        case Icon::Tvdpi: return "tvdpi";
        case Icon::Xhdpi: return "xhdpi";
        case Icon::Xxhdpi: return "xxhdpi";
        case Icon::Xxxhdpi: return "xxxhdpi";
        default: return QString();
    }
}

Qt::LayoutDirection ResourceResolver::layoutDirection() const
{
    return direction == Qt::LayoutDirectionAuto ? QGuiApplication::layoutDirection() : direction;
}

QStringList ResourceResolver::availableLocales() const
{
    auto result = locales.values();
    result.sort();
    return result;
}

QDomElement ResourceResolver::xmlRoot(const QString &path, QByteArray *adaptiveSource) const
{
    if (path.isEmpty()) return {};
    trackResource(path);
    auto *cached = documents.object(path);
    if (!cached) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) return {};
        const QByteArray bytes = file.readAll();
        QDomDocument doc;
        if (file.error() != QFile::NoError || !doc.setContent(bytes)) return {};
        // Share the exact bytes used for preview across densities, even after cache eviction.
        cached = new ParsedXml{doc, doc.documentElement().tagName() == "adaptive-icon" ? bytes : QByteArray()};
        documents.insert(path, cached);
    }
    if (adaptiveSource) *adaptiveSource = cached->adaptiveSource;
    return cached->document.documentElement();
}

QImage ResourceResolver::image(const QString &path) const
{
    if (path.isEmpty()) return {};
    trackResource(path);
    if (auto *cached = images.object(path)) return *cached;
    const QImage result = QImage(path).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    images.insert(path, new QImage(result), 1 + result.sizeInBytes() / 1024);
    return result;
}

void ResourceResolver::indexResources(const QString &labelKey)
{
    for (const QString &root : std::as_const(contentsPaths)) {
        QDirIterator dirs(root + "/res", QDir::Dirs | QDir::NoDotAndDotDot);
        while (dirs.hasNext()) {
            if (QThread::currentThread()->isInterruptionRequested()) return;
            const QString dir = dirs.next();
            const QString type = dirs.fileName().section('-', 0, 0);
            const auto tag = ResourceArsc::localeTag(dirs.fileName().split('-').mid(1));
            if (!tag.isEmpty()) locales.insert(tag);
            QDirIterator files(dir, QDir::Files);
            while (files.hasNext()) {
                if (QThread::currentThread()->isInterruptionRequested()) return;
                const QString path = files.next();
                const QFileInfo file = files.fileInfo();
                if (type == "values") {
                    if (file.suffix() == "xml") parseValuesFile(path, root == contentsPath ? labelKey : QString());
                    continue;
                }
                paths[type + "/" + file.completeBaseName()].append(path);
                if (root == contentsPath && isBitmapExtension(file.suffix())) bitmaps.append(path);
            }
        }
    }
}

void ResourceResolver::parseValuesFile(const QString &filePath, const QString &labelKey)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) return;

    // Most values files are translations or styles. Read only the entries
    // relevant to drawable aliases, colors and the application label.
    QXmlStreamReader xml(&file);
    if (!xml.readNextStartElement() || xml.name() != QLatin1String("resources")) return;
    const QStringList qualifiers = QFileInfo(filePath).dir().dirName().split('-').mid(1);
    const auto excluded = exclusion(qualifiers);
    while (xml.readNextStartElement()) {
        if (QThread::currentThread()->isInterruptionRequested()) return;
        const auto tag = xml.name();
        const bool item = tag == QLatin1String("item");
        const auto attributes = xml.attributes();
        const auto type = item ? attributes.value("type") : tag;
        if (excluded) {
            // Remember only where the excluded resource lives, not the contents of its style or value.
            if (type == QLatin1String("style") || type == QLatin1String("color")
                    || type == QLatin1String("drawable") || type == QLatin1String("mipmap"))
                excludeValue(type.toString() + "/" + attributes.value("name").toString(), filePath, qualifiers, *excluded);
            xml.skipCurrentElement();
            continue;
        }
        // Most APKs need no theme lookup. Defer indexing the style bodies until first use.
        if (tag == QLatin1String("style") && (styleFiles.isEmpty() || styleFiles.last() != filePath))
            styleFiles.append(filePath);
        if (tag == QLatin1String("array") && (qualifiers.isEmpty() || configuration.isPreview())
                && filePath.startsWith(contentsPath + "/res/")) {
            const auto name = attributes.value("name").toString();
            const int rank = valueScore(qualifiers);
            if (!arrayScores.contains(name) || rank < arrayScores.value(name)) {
                arrayScores.insert(name, rank);
                arrayFiles.insert(name, filePath);
            } else if (rank == arrayScores.value(name)) {
                arrayFiles.insert(name, QString());
            }
        }
        if (tag == QLatin1String("drawable") || attributes.value("type") == QLatin1String("drawable")) {
            const QString name = attributes.value("name").toString();
            if (!name.isEmpty()) declaredDrawables.insert(name);
        }
        if (!labelKey.isEmpty() && tag == QLatin1String("string") && attributes.value("name") == labelKey) {
            xml.readNext();
            const QString value = xml.isCharacters() ? xml.text().toString() : QString();
            appTitles.append({filePath, value});
            while (!xml.atEnd() && !(xml.isEndElement() && xml.name() == QLatin1String("string"))) xml.readNext();
            continue;
        }
        if (type.isEmpty() || (!item && type != QLatin1String("color") && type != QLatin1String("drawable")
                && type != QLatin1String("mipmap"))) {
            xml.skipCurrentElement();
            continue;
        }
        const QString name = attributes.value("name").toString();
        const QString key = type.toString() + "/" + name;
        const bool colorEntry = type == QLatin1String("color") || type == QLatin1String("drawable");
        const QString text = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
        if (name.isEmpty()) continue;
        if (text.startsWith('@') || text.startsWith('?')) {
            aliases[key].append({text, qualifiers, filePath});
        } else if (colorEntry) {
            const QColor color = literalColor(text);
            if (color.isValid()) colors[key].append({color, qualifiers, filePath});
        }
    }
}

void ResourceResolver::loadResourceTableAliases()
{
    foreach (const QString &root, contentsPaths) {
        const QString tablePath = QDir::cleanPath(root + "/resources.arsc");
        if (QThread::currentThread()->isInterruptionRequested()) return;
        const ResourceArsc::Table table = ResourceArsc::readTable(tablePath);
        locales.unite(table.locales);
        foreach (const ResourceArsc::Alias &tableAlias, table.aliases) {
            AliasCandidate alias;
            alias.value = tableAlias.value;
            alias.qualifiers = tableAlias.qualifiers;
            if (const auto reason = exclusion(alias.qualifiers)) {
                excludeValue(tableAlias.key, tablePath, alias.qualifiers, *reason);
                continue;
            }
            alias.filePath = tablePath;
            aliases[tableAlias.key].append(alias);
        }
        foreach (const ResourceArsc::Color &tableColor, table.colors) {
            ColorCandidate color;
            color.color = tableColor.color;
            color.qualifiers = tableColor.qualifiers;
            if (const auto reason = exclusion(color.qualifiers)) {
                excludeValue(tableColor.key, tablePath, color.qualifiers, *reason);
                continue;
            }
            color.filePath = tablePath;
            colors[tableColor.key].append(color);
        }
        foreach (const ResourceArsc::File &tableFile, table.files) {
            const QString resolvedPath = QDir::cleanPath(root + "/" + tableFile.path);
            if (!QFileInfo::exists(resolvedPath)) {
                continue;
            }

            const QFileInfo info(resolvedPath);
            const QString dirName = info.dir().dirName();
            const QStringList dirQualifiers = dirName.split('-').mid(1);
            Candidate candidate;
            candidate.filePath = resolvedPath;
            candidate.dirName = dirName;
            candidate.qualifiers = tableFile.qualifiers.isEmpty() ? dirQualifiers : tableFile.qualifiers;
            candidate.extension = info.suffix().toLower();
            candidate.type = typeFromQualifiers(candidate.qualifiers);
            candidate.isBitmap = isBitmapExtension(candidate.extension) || QImageReader(candidate.filePath).canRead();
            candidate.isXml = candidate.extension == "xml";
            tableFiles[tableFile.key].append(candidate);
        }
        if (!table.aliases.isEmpty() || !table.colors.isEmpty() || !table.files.isEmpty()) {
            qDebug().noquote() << QString("Loaded resources.arsc entries from %1: %2 aliases, %3 colors, %4 file values")
                                  .arg(QDir::toNativeSeparators(tablePath))
                                  .arg(table.aliases.count())
                                  .arg(table.colors.count())
                                  .arg(table.files.count());
        }
    }
}

QList<ResourceResolver::ColorCandidate> ResourceResolver::colorCandidates(const ResourceRef &ref) const
{
    return colors.value(keyForRef(ref));
}

QList<ResourceResolver::AliasCandidate> ResourceResolver::aliasCandidates(const ResourceRef &ref) const
{
    return aliases.value(keyForRef(ref));
}

int ResourceResolver::requiredApi(const QStringList &qualifiers)
{
    for (const QString &q : qualifiers) {
        if (q.startsWith('v') && q.size() > 1 && q.at(1).isDigit())
            return QStringView(q).mid(1).toInt();
    }
    return 0;
}

void ResourceResolver::excludeValue(const QString &key, const QString &path, const QStringList &qualifiers,
                                    ResourceDiagnostics::Reason reason)
{
    excludedValues[key].append({reason, sourcePath(path, qualifiers)});
}

QList<ResourceResolver::Candidate> ResourceResolver::fileCandidates(const ResourceRef &ref) const
{
    if (!ref.isValid()) return {};
    // Files are fixed for the duration of a load; density scoring still runs per preview.
    const QString key = keyForRef(ref);
    const auto cached = fileCache.constFind(key);
    if (cached != fileCache.cend()) {
        if (tracing) diagnostics.append(excludedFiles.value(key));
        return cached.value();
    }
    QList<Candidate> result = tableFiles.value(key);

    for (const QString &path : paths.value(key)) {
        const auto matches = [&path](const Candidate &entry) { return entry.filePath == path; };
        if (std::any_of(result.cbegin(), result.cend(), matches)) continue;
        const QFileInfo file(path);
        Candidate candidate;
        candidate.filePath = path;
        candidate.dirName = file.dir().dirName();
        candidate.qualifiers = candidate.dirName.split('-').mid(1);
        candidate.extension = file.suffix().toLower();
        candidate.type = typeFromQualifiers(candidate.qualifiers);
        candidate.isXml = candidate.extension == "xml";
        candidate.isBitmap = isBitmapExtension(candidate.extension)
                || (!candidate.isXml && QImageReader(path).canRead());
        result.append(candidate);
    }
    if (configuration.isPreview()) {
        ResourceDiagnostics excluded;
        result.removeIf([&](const Candidate &file) {
            if (const auto reason = exclusion(file.qualifiers)) {
                excluded.add(*reason, ref.original(), sourcePath(file.filePath, file.qualifiers));
                return true;
            }
            // Some high-minSdk APKs omit the v26 qualifier entirely.
            if (!configuration.api || configuration.api >= 26 || !file.isXml
                    || xmlRoot(file.filePath).tagName() != "adaptive-icon") return false;
            excluded.add(ResourceDiagnostics::NeedsApi26, ref.original(), sourcePath(file.filePath));
            return true;
        });
        // Choose the configuration before splitting XML and bitmap branches.
        // A qualified PNG can supersede an otherwise valid default XML.
        const auto prefer = [&](auto rank, ResourceDiagnostics::Reason reason) {
            if (result.size() < 2) return;
            int best = rank(result.constFirst().qualifiers);
            for (const auto &file : std::as_const(result))
                best = qMin(best, rank(file.qualifiers));
            result.removeIf([&](const Candidate &file) {
                if (rank(file.qualifiers) == best) return false;
                excluded.add(reason, ref.original(), sourcePath(file.filePath, file.qualifiers));
                return true;
            });
        };
        prefer([this](const auto &q) { return localeRank(q); }, ResourceDiagnostics::PreferLocale);
        // Auto RTL must not pick a night-only file over neutral artwork in the same language.
        const auto mode = [this](const auto &q) { return modeRank(q); };
        if (configuration.mode == ResourceConfiguration::Mode::Default)
            prefer(mode, ResourceDiagnostics::Alternative);
        prefer([this](const auto &q) { return directionRank(q); }, ResourceDiagnostics::PreferDirection);
        if (configuration.mode != ResourceConfiguration::Mode::Default)
            prefer(mode, ResourceDiagnostics::PreferMode);
        if (!excluded.entries.isEmpty()) {
            excludedFiles.insert(key, excluded);
            if (tracing) diagnostics.append(excluded);
        }
    }
    fileCache.insert(key, result);
    return result;
}

int ResourceResolver::score(const Candidate &candidate, Icon::Type preferredType) const
{
    const int density = valueScore(candidate.qualifiers, preferredType);
    if (configuration.isPreview()) return density;
    // Keep the existing v26 preference between otherwise equivalent XML variants.
    return density + (candidate.isXml && !candidate.qualifiers.contains("v26") ? 1 : 0);
}

int ResourceResolver::localeRank(const QStringList &qualifiers) const
{
    return localeRanks.value(ResourceArsc::localeTag(qualifiers), -1);
}

int ResourceResolver::directionRank(const QStringList &qualifiers) const
{
    return qualifiers.contains("ldrtl") || qualifiers.contains("ldltr") ? 0 : 1;
}

int ResourceResolver::modeRank(const QStringList &qualifiers) const
{
    // With no explicit mode, prefer neutral artwork, then day, then night.
    if (configuration.mode == ResourceConfiguration::Mode::Default) {
        if (qualifiers.contains("night")) return 2;
        return qualifiers.contains("notnight") ? 1 : 0;
    }
    return qualifiers.contains(configuration.mode == ResourceConfiguration::Mode::Night ? "night" : "notnight") ? 0 : 1;
}

std::optional<ResourceDiagnostics::Reason> ResourceResolver::exclusion(const QStringList &qualifiers) const
{
    if (!configuration.isPreview()) return {};
    if (configuration.api && requiredApi(qualifiers) > configuration.api) return ResourceDiagnostics::NewerApi;
    if (localeRank(qualifiers) < 0) return ResourceDiagnostics::OtherLocale;
    if (qualifiers.contains(layoutDirection() == Qt::RightToLeft ? "ldltr" : "ldrtl"))
        return ResourceDiagnostics::OtherDirection;
    if ((configuration.mode == ResourceConfiguration::Mode::Day && qualifiers.contains("night"))
            || (configuration.mode == ResourceConfiguration::Mode::Night && qualifiers.contains("notnight")))
        return ResourceDiagnostics::OtherMode;
    return {};
}

int ResourceResolver::valueScore(const QStringList &qualifiers, Icon::Type preferredType) const
{
    const int penalty = qualifierPenalty(qualifiers);
    // Keep aliases, colors and styles in the same order as file candidates.
    const auto rank = [&](int density) {
        if (!configuration.isPreview()) return penalty + density;
        const int locale = localeRank(qualifiers);
        const int direction = directionRank(qualifiers);
        const int mode = modeRank(qualifiers);
        const int configRank = configuration.mode == ResourceConfiguration::Mode::Default
                ? (locale * 3 + mode) * 2 + direction
                : (locale * 2 + direction) * 2 + mode;
        // Even without a ceiling, API is only a tie-breaker after density.
        const int limit = configuration.api ? configuration.api : ResourceConfiguration::maxApi;
        return (penalty + configRank * 400 + density) * (limit + 1)
                + limit - qMin(limit, requiredApi(qualifiers));
    };
    if (qualifiers.contains("anydpi")) return rank(0);

    // Android prefers downscaling to upscaling. Unqualified assets act as mdpi;
    // nodpi (0xffff) follows the highest concrete density in this comparison.
    const auto type = typeFromQualifiers(qualifiers);
    const int highest = rankForType(Icon::Xxxhdpi);
    const int requested = preferredType == Icon::Unknown ? rankForType(Icon::Mdpi) : rankForType(preferredType);
    const int actual = qualifiers.contains("nodpi") ? highest + 1
                     : rankForType(type == Icon::Unknown ? Icon::Mdpi : type);
    const int order = actual >= requested ? actual - requested : highest + 1 + requested - actual;
    return rank(20 * (1 + order) + (type == Icon::Unknown ? 1 : 0));
}

int ResourceResolver::qualifierPenalty(const QStringList &qualifiers) const
{
    int penalty = 0;
    foreach (const QString &qualifier, qualifiers) {
        if (!configuration.isPreview() && qualifier == "night") {
            penalty += 1000;
        } else if (qualifier.startsWith("mcc") || qualifier.startsWith("mnc")) {
            penalty += configuration.isPreview() ? 10000 : 600;
        } else if (!configuration.isPreview() && (qualifier.length() == 2 || qualifier.startsWith("b+"))) {
            penalty += 500;
        } else if (!configuration.isPreview() && qualifier.startsWith('v')) {
            bool ok = false;
            const int api = qualifier.mid(1).toInt(&ok);
            if (ok && api > 0) {
                penalty += qMax(0, api - 26);
            }
        }
    }
    return penalty;
}

int ResourceResolver::rankForType(Icon::Type type) const
{
    return type >= Icon::Ldpi && type <= Icon::Xxxhdpi ? int(type) - int(Icon::Ldpi) : -1;
}

QString ResourceResolver::sourcePath(const QString &filePath, const QStringList &qualifiers) const
{
    // A decoded split can itself be inside the base directory.
    for (qsizetype i = contentsPaths.size(); i > 0; --i) {
        const auto &root = contentsPaths.at(i - 1);
        if (!filePath.startsWith(root + '/')) continue;
        const QString label = i == 1 ? "base" : "split:" + QFileInfo(root).fileName();
        auto source = "[" + label + "] " + QDir::toNativeSeparators(filePath.mid(root.size() + 1));
        // A table entry can point to an obfuscated path that carries no qualifiers.
        if (!qualifiers.isEmpty() && !filePath.section('/', -2, -2).endsWith("-" + qualifiers.join('-')))
            source += " [" + qualifiers.join(',') + "]";
        return source;
    }
    return QDir::toNativeSeparators(filePath);
}

void ResourceResolver::recordFiles(const ResourceRef &ref, const QList<Candidate> &files, const QString &selected,
                                   Icon::Type type, FileKind kind) const
{
    const auto chosen = std::find_if(files.cbegin(), files.cend(), [&](const Candidate &file) {
        return file.filePath == selected;
    });
    if (chosen == files.cend()) {
        record(ref, ResourceDiagnostics::Selected, sourcePath(selected));
        return;
    }
    // Bitmap branches enumerate one item per file (or per density in a preview).
    const auto density = [](const Candidate &file) { return file.type == Icon::Unknown ? Icon::Mdpi : file.type; };
    const bool separate = kind == FileKind::Variant;
    if (separate) type = density(*chosen);
    const bool ranked = !separate || configuration.isPreview();
    record(ref, ResourceDiagnostics::Selected, sourcePath(selected, chosen->qualifiers), ranked ? score(*chosen, type) : -1);
    for (const auto &file : files) {
        if (file.filePath == selected) continue;
        if ((!file.isXml && !file.isBitmap) || (kind != FileKind::Drawable && file.isXml != chosen->isXml))
            record(ref, ResourceDiagnostics::OtherFormat, sourcePath(file.filePath));
        else if (separate && (!ranked || density(file) != type))
            record(ref, ResourceDiagnostics::Separate, sourcePath(file.filePath));
        else
            record(ref, ResourceDiagnostics::Alternative, sourcePath(file.filePath, file.qualifiers), score(file, type));
    }
}

ResourceDiagnostics ResourceResolver::bitmapDiagnostics(const ResourceRef &ref, const QString &path, Icon::Type type) const
{
    const QScopedValueRollback<bool> preserveSplitUsage(usedSplit);
    beginDiagnostics();
    const auto files = candidates(ref);
    recordFiles(ref, files, path, type, FileKind::Variant);
    return takeDiagnostics();
}
