#include "resourceresolver.h"
#include "resourcearsc.h"
#include <QDir>
#include <QDirIterator>
#include <QDomDocument>
#include <QFile>
#include <QImageReader>
#include <QRegularExpression>
#include <QDebug>
#include <QGuiApplication>
#include <QThread>
#include <QXmlStreamReader>

static QString keyForRef(const ResourceRef &ref)
{
    return ref.type() + "/" + ref.name();
}

ResourceResolver::ResourceResolver(const QString &contentsPath, const QStringList &extraContentsPaths,
                                   const QString &labelKey, Qt::LayoutDirection direction)
    : contentsPath(QDir::cleanPath(QDir::fromNativeSeparators(contentsPath))), direction(direction)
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

QList<ResourceResolver::Candidate> ResourceResolver::candidates(const ResourceRef &ref, Icon::Type preferredType) const
{
    logUnsupportedRef(ref, "resolve resource");
    QList<Candidate> result = fileCandidates(ref);
    ResourceRef resolved = resolveAlias(ref, preferredType);
    if (resolved.isValid()) {
        const QList<Candidate> aliasFiles = fileCandidates(resolved);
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
    Value bitmap = resolveBitmap(ref, preferredType);
    if (bitmap.found) {
        return bitmap;
    }

    Value xml = resolveXml(ref);
    if (xml.found) {
        return xml;
    }

    return resolveColor(ref);
}

ResourceResolver::Value ResourceResolver::resolveXml(const ResourceRef &ref) const
{
    QList<Candidate> matches = candidates(ref);
    std::sort(matches.begin(), matches.end(), [=](const Candidate &a, const Candidate &b) {
        const int scoreA = xmlScore(a);
        const int scoreB = xmlScore(b);
        if (scoreA != scoreB) {
            return scoreA < scoreB;
        }
        return a.filePath < b.filePath;
    });

    foreach (const Candidate &candidate, matches) {
        if (candidate.isXml) {
            Value value;
            value.found = true;
            value.isXml = true;
            value.filePath = candidate.filePath;
            value.type = candidate.type;
            trackResource(candidate.filePath);
            logFileResolution(ref, "xml", matches, candidate, Icon::Unknown);
            return value;
        }
    }
    return Value();
}

ResourceResolver::Value ResourceResolver::resolveBitmap(const ResourceRef &ref, Icon::Type preferredType) const
{
    QList<Candidate> matches = candidates(ref, preferredType);
    QList<Candidate> bitmaps;
    foreach (const Candidate &candidate, matches) {
        if (candidate.isBitmap) {
            bitmaps.append(candidate);
        }
    }
    if (bitmaps.isEmpty()) {
        return Value();
    }

    std::sort(bitmaps.begin(), bitmaps.end(), [=](const Candidate &a, const Candidate &b) {
        const int scoreA = score(a, preferredType);
        const int scoreB = score(b, preferredType);
        if (scoreA != scoreB) {
            return scoreA < scoreB;
        }
        return rankForType(a.type) > rankForType(b.type);
    });

    Value value;
    value.found = true;
    value.isBitmap = true;
    value.filePath = bitmaps.first().filePath;
    trackResource(value.filePath);
    value.type = bitmaps.first().type;
    logFileResolution(ref, "bitmap", bitmaps, bitmaps.first(), preferredType);
    return value;
}

ResourceResolver::Value ResourceResolver::resolveColor(const ResourceRef &ref) const
{
    ResourceRef resolved = resolveAlias(ref);
    if (!resolved.isValid()) {
        resolved = ref;
    }

    QList<ColorCandidate> matches = colorCandidates(resolved);
    if (!matches.isEmpty()) {
        std::sort(matches.begin(), matches.end(), [=](const ColorCandidate &a, const ColorCandidate &b) {
            const int scoreA = valueScore(a.qualifiers);
            const int scoreB = valueScore(b.qualifiers);
            if (scoreA != scoreB) {
                return scoreA < scoreB;
            }
            return a.filePath < b.filePath;
        });
        Value value;
        value.found = true;
        value.color = matches.first().color;
        trackResource(matches.first().filePath);
        QStringList candidateFiles;
        foreach (const ColorCandidate &candidate, matches) {
            candidateFiles << candidate.filePath;
        }
        logValueResolution(resolved, "color", candidateFiles, matches.first().filePath);
        return value;
    }
    return Value();
}

ResourceRef ResourceResolver::resolveAlias(const ResourceRef &ref, Icon::Type preferredType, int depth) const
{
    logUnsupportedRef(ref, "resolve alias");
    if (!ref.isValid() || depth > 8) {
        return ResourceRef();
    }

    QList<AliasCandidate> matches = aliasCandidates(ref);
    if (matches.isEmpty()) {
        return ResourceRef();
    }

    std::sort(matches.begin(), matches.end(), [=](const AliasCandidate &a, const AliasCandidate &b) {
        const int scoreA = valueScore(a.qualifiers, preferredType);
        const int scoreB = valueScore(b.qualifiers, preferredType);
        if (scoreA != scoreB) {
            return scoreA < scoreB;
        }
        return a.filePath < b.filePath;
    });
    QStringList candidateFiles;
    foreach (const AliasCandidate &candidate, matches) {
        candidateFiles << QString("%1 [%2] score=%3 -> %4").arg(candidate.filePath,
                                                                 candidate.qualifiers.join(','),
                                                                 QString::number(valueScore(candidate.qualifiers, preferredType)),
                                                                 candidate.value);
    }
    logValueResolution(ref, "alias", candidateFiles, QString("%1 [%2] -> %3").arg(matches.first().filePath,
                                                                                  matches.first().qualifiers.join(','),
                                                                                  matches.first().value));

    trackResource(matches.first().filePath);
    ResourceRef alias(matches.first().value);
    ResourceRef next = resolveAlias(alias, preferredType, depth + 1);
    return next.isValid() ? next : alias;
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

QDomElement ResourceResolver::xmlRoot(const QString &path) const
{
    if (path.isEmpty()) return {};
    trackResource(path);
    if (auto *cached = documents.object(path)) return cached->documentElement();
    QFile file(path);
    QDomDocument doc;
    if (!file.open(QIODevice::ReadOnly) || !doc.setContent(&file)) return {};
    documents.insert(path, new QDomDocument(doc));
    return doc.documentElement();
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
    while (xml.readNextStartElement()) {
        if (QThread::currentThread()->isInterruptionRequested()) return;
        const auto tag = xml.name();
        const bool item = tag == QLatin1String("item");
        const auto attributes = xml.attributes();
        const auto type = item ? attributes.value("type") : tag;
        if (tag == QLatin1String("array") && qualifiers.isEmpty() && filePath.startsWith(contentsPath + "/res/")) {
            const auto name = attributes.value("name").toString();
            arrayFiles.insert(name, arrayFiles.contains(name) ? QString() : filePath);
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
        const bool colorEntry = type == QLatin1String("color");
        const QString text = xml.readElementText(QXmlStreamReader::IncludeChildElements).trimmed();
        if (name.isEmpty()) continue;
        if (text.startsWith('@')) {
            aliases[key].append({text, qualifiers, filePath});
        } else if (colorEntry) {
            const QColor color(text);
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
        foreach (const ResourceArsc::Alias &tableAlias, table.aliases) {
            AliasCandidate alias;
            alias.value = tableAlias.value;
            alias.qualifiers = tableAlias.qualifiers;
            alias.filePath = tablePath;
            aliases[tableAlias.key].append(alias);
        }
        foreach (const ResourceArsc::Color &tableColor, table.colors) {
            ColorCandidate color;
            color.color = tableColor.color;
            color.qualifiers = tableColor.qualifiers;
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

QList<ResourceResolver::Candidate> ResourceResolver::fileCandidates(const ResourceRef &ref) const
{
    if (!ref.isValid()) return {};
    // Files are fixed for the duration of a load; density scoring still runs per preview.
    const QString key = keyForRef(ref);
    const auto cached = fileCache.constFind(key);
    if (cached != fileCache.cend()) return cached.value();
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
    fileCache.insert(key, result);
    return result;
}

int ResourceResolver::score(const Candidate &candidate, Icon::Type preferredType) const
{
    int result = qualifierPenalty(candidate.qualifiers);
    const bool nodpi = candidate.qualifiers.contains("nodpi");
    const bool anydpi = candidate.qualifiers.contains("anydpi");

    if (preferredType == Icon::Unknown) {
        if (candidate.type == Icon::Unknown) {
            return result;
        }
        return result + 100 + rankForType(candidate.type);
    }

    if (candidate.type == preferredType) {
        return result;
    }
    if (candidate.type == Icon::Unknown) {
        return result + (nodpi ? 35 : anydpi ? 45 : 100);
    }
    return result + qAbs(rankForType(candidate.type) - rankForType(preferredType)) * 10;
}

int ResourceResolver::xmlScore(const Candidate &candidate) const
{
    int result = qualifierPenalty(candidate.qualifiers);
    if (!candidate.qualifiers.contains("anydpi")) {
        result += 30;
    }
    if (!candidate.qualifiers.contains("v26")) {
        result += 10;
    }
    return result;
}

int ResourceResolver::valueScore(const QStringList &qualifiers, Icon::Type preferredType) const
{
    int result = qualifierPenalty(qualifiers);
    const Icon::Type type = typeFromQualifiers(qualifiers);
    const bool nodpi = qualifiers.contains("nodpi");
    const bool anydpi = qualifiers.contains("anydpi");

    if (preferredType == Icon::Unknown) {
        return type == Icon::Unknown ? result : result + 100 + rankForType(type);
    }

    if (type == preferredType) {
        return result;
    }
    if (type == Icon::Unknown) {
        return result + (nodpi ? 35 : anydpi ? 45 : 100);
    }
    return result + qAbs(rankForType(type) - rankForType(preferredType)) * 10;
}

int ResourceResolver::qualifierPenalty(const QStringList &qualifiers) const
{
    int penalty = 0;
    foreach (const QString &qualifier, qualifiers) {
        if (qualifier == "night") {
            penalty += 1000;
        } else if (qualifier.startsWith("mcc") || qualifier.startsWith("mnc")) {
            penalty += 600;
        } else if (qualifier.length() == 2 || qualifier.startsWith("b+")) {
            penalty += 500;
        } else if (qualifier.startsWith('v')) {
            bool ok = false;
            const int api = qualifier.mid(1).toInt(&ok);
            if (ok && api > 0) {
                penalty += qMax(0, api - 26);
            }
        }
    }
    return penalty;
}

void ResourceResolver::logFileResolution(const ResourceRef &ref, const QString &kind, const QList<Candidate> &candidates, const Candidate &selected, Icon::Type preferredType) const
{
    if (candidates.count() < 2) {
        return;
    }
    const QString key = QString("file|%1|%2|%3|%4").arg(kind, ref.original(), QString::number(preferredType), selected.filePath);
    if (loggedUnsupportedRefs.contains(key)) {
        return;
    }
    loggedUnsupportedRefs.insert(key);

    QStringList lines;
    foreach (const Candidate &candidate, candidates) {
        lines << QString("  - %1 [%2] source=%3 score=%4").arg(candidate.dirName + "/" + QFileInfo(candidate.filePath).fileName(),
                                                              candidate.qualifiers.join(','),
                                                              sourceLabelForPath(candidate.filePath),
                                                              QString::number(kind == "xml" ? xmlScore(candidate) : score(candidate, preferredType)));
    }
    qDebug().noquote() << QString("Resource %1 candidates for %2:\n%3\nSelected: %4 [%5]")
                          .arg(kind,
                               ref.original(),
                               lines.join("\n"),
                               selected.dirName + "/" + QFileInfo(selected.filePath).fileName(),
                               sourceLabelForPath(selected.filePath));
}

void ResourceResolver::logValueResolution(const ResourceRef &ref, const QString &kind, const QStringList &candidates, const QString &selected) const
{
    if (candidates.count() < 2) {
        return;
    }
    const QString key = QString("value|%1|%2|%3").arg(kind, ref.original(), selected);
    if (loggedUnsupportedRefs.contains(key)) {
        return;
    }
    loggedUnsupportedRefs.insert(key);
    qDebug().noquote() << QString("Resource %1 candidates for %2:\n  - %3\nSelected: %4")
                          .arg(kind, ref.original(), candidates.join("\n  - "), selected);
}

int ResourceResolver::rankForType(Icon::Type type) const
{
    switch (type) {
        case Icon::Ldpi: return 0;
        case Icon::Mdpi: return 1;
        case Icon::Hdpi: return 2;
        case Icon::Tvdpi: return 3;
        case Icon::Xhdpi: return 4;
        case Icon::Xxhdpi: return 5;
        case Icon::Xxxhdpi: return 6;
        default: return -1;
    }
}

QString ResourceResolver::sourceLabelForPath(const QString &filePath) const
{
    const QString clean = QDir::cleanPath(QDir::fromNativeSeparators(filePath));
    const QString marker = "/_splits/";
    const int splitIndex = clean.indexOf(marker);
    if (splitIndex >= 0) {
        const QString tail = clean.mid(splitIndex + marker.length());
        const QString splitName = tail.section('/', 0, 0);
        if (!splitName.isEmpty()) {
            return "split:" + splitName;
        }
    }
    if (clean == contentsPath || clean.startsWith(contentsPath + "/")) {
        return "base";
    }
    return "external";
}

void ResourceResolver::logUnsupportedRef(const ResourceRef &ref, const QString &context) const
{
    if (ref.original().isEmpty() || ref.isValid()) {
        return;
    }
    const QString key = context + "|" + ref.original();
    if (loggedUnsupportedRefs.contains(key)) {
        return;
    }
    loggedUnsupportedRefs.insert(key);
    if (ref.isRawId()) {
        qDebug().noquote() << "Unsupported raw resource id while trying to" << context + ":" << ref.original();
    } else if (ref.isFramework()) {
        qDebug().noquote() << "Unsupported Android framework resource while trying to" << context + ":" << ref.original();
    } else if (ref.isAttribute()) {
        qDebug().noquote() << "Unsupported theme attribute resource while trying to" << context + ":" << ref.original();
    } else {
        qDebug().noquote() << "Unsupported resource reference while trying to" << context + ":" << ref.original();
    }
}
