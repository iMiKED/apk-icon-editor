#include "manifest.h"
#include "packfiles.h"
#include <QTextStream>
#include <QHash>
#include <QSet>
#include <QSaveFile>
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

static QDomAttr attributeByName(const QDomElement &node, const QString &name)
{
    QDomElement element = node;
    QDomAttr attr = element.attributeNode(name);
    if (!attr.isNull()) {
        return attr;
    }

    const QString localName = name.section(':', -1);
    const QDomNamedNodeMap attrs = node.attributes();
    for (int i = 0; i < attrs.count(); ++i) {
        const QDomAttr candidate = attrs.item(i).toAttr();
        if (candidate.name().section(':', -1) == localName) {
            return candidate;
        }
    }
    return QDomAttr();
}

static QString attributeValue(const QDomElement &node, const QString &name, const QString &fallback = QString())
{
    const QDomAttr attr = attributeByName(node, name);
    return attr.isNull() ? fallback : attr.value();
}

static QString versionString(QString value)
{
    if (value.size() >= 2 && value.front() == '\'' && value.back() == '\'')
        return value.mid(1, value.size() - 2).replace("''", "'");
    return value;
}

Manifest::Manifest(const QString &xmlPath, const QString &ymlPath)
{
    this->xmlPath = xmlPath;
    this->ymlPath = ymlPath;

    // XML:

    QFile xmlFile(xmlPath);
    if (xmlFile.open(QFile::ReadOnly | QFile::Text)) {
        QTextStream stream(&xmlFile);
        setUtf8Encoding(stream);
        xml.setContent(stream.readAll());

        parseApplication();
        label = applicationLabel.value();

#ifdef QT_DEBUG
        qDebug() << "Parsed app label:   " << applicationLabel.value();
        qDebug() << "Parsed app icon:    " << applicationIcon.value();
#endif
    }

    // YAML:

    regexMinSdk.setPatternOptions(QRegularExpression::MultilineOption);
    regexTargetSdk.setPatternOptions(QRegularExpression::MultilineOption);
    regexVersionCode.setPatternOptions(QRegularExpression::MultilineOption);
    regexVersionName.setPatternOptions(QRegularExpression::MultilineOption);
    regexMinSdk.setPattern("^[ \\t]*minSdkVersion:[ \\t]*'?(\\d+)'?[ \\t]*\\r?$");
    regexTargetSdk.setPattern("^[ \\t]*targetSdkVersion:[ \\t]*'?(\\d+)'?[ \\t]*\\r?$");
    regexVersionCode.setPattern("^[ \\t]*versionCode:[ \\t]*'?(\\d+)'?[ \\t]*\\r?$");
    regexVersionName.setPattern("^[ \\t]*versionName:[ \\t]*([^\\r\\n]*)\\r?$");

    QFile ymlFile(ymlPath);
    if (ymlFile.open(QFile::ReadOnly | QFile::Text)) {
        QTextStream stream(&ymlFile);
        setUtf8Encoding(stream);
        parseVersion(stream.readAll());
#ifdef QT_DEBUG
        qDebug() << "Parsed minumum SDK: " << minSdk;
        qDebug() << "Parsed target SDK:  " << targetSdk;
        qDebug() << "Parsed version code:" << versionCode;
        qDebug() << "Parsed version name:" << versionName;
#endif
    }
}

Manifest::~Manifest()
{
}

void Manifest::parseVersion(const QString &yaml)
{
    savedYml = yaml;
    minSdk = regexMinSdk.match(savedYml).captured(1).toInt();
    targetSdk = regexTargetSdk.match(savedYml).captured(1).toInt();
    versionCode = regexVersionCode.match(savedYml).captured(1).toInt();
    versionName = versionString(regexVersionName.match(savedYml).captured(1));
}

static ClockMetadata clockMetadata(const QDomElement &app)
{
    QHash<QString, QString> values;
    for (auto node = app.firstChildElement("meta-data"); !node.isNull(); node = node.nextSiblingElement("meta-data")) {
        const auto key = attributeValue(node, "android:name");
        if (key.startsWith("com.android.launcher3.") || key.startsWith("com.google.android.apps.nexuslauncher."))
            values.insert(key, attributeValue(node, "android:resource", attributeValue(node, "android:value")));
    }
    for (const QString &prefix : { QString("com.android.launcher3."), QString("com.google.android.apps.nexuslauncher.") }) {
        const auto ref = values.value(prefix + "LEVEL_PER_TICK_ICON_ROUND");
        if (ref.isEmpty()) continue;
        const auto number = [&](const QString &name, int fallback = -1) {
            if (!values.contains(prefix + name)) return fallback;
            bool ok;
            const int n = values.value(prefix + name).toInt(&ok);
            return ok ? n : -1;
        };
        ClockMetadata result;
        result.resource = ref;
        result.hour = number("HOUR_LAYER_INDEX");
        result.minute = number("MINUTE_LAYER_INDEX");
        result.second = number("SECOND_LAYER_INDEX");
        result.defaults = QTime(number("DEFAULT_HOUR", 0), number("DEFAULT_MINUTE", 0), number("DEFAULT_SECOND", 0));
        if (result.defaults.isValid() && result.hour >= 0 && result.minute >= 0 && result.hour != result.minute
                && result.second != result.hour && result.second != result.minute) return result;
    }
    return {};
}

void Manifest::parseApplication()
{
    const QDomElement app = xml.firstChildElement("manifest").firstChildElement("application");
    applicationLabel = attributeByName(app, "android:label");
    theme = attributeValue(app, "android:theme");
    applicationIcon = attributeByName(app, "android:icon");
    applicationRoundIcon = attributeByName(app, "android:roundIcon");
    applicationBanner = attributeByName(app, "android:banner");
    clock = clockMetadata(app);
    activityIcons.clear();
    activityBanners.clear();
    const QString package = xml.documentElement().attribute("package");
    const bool miuiCandidate = package == "com.android.calendar" || package == "com.android.deskclock";
    oem = OemIcon::None;
    for (auto meta = app.firstChildElement("meta-data"); !meta.isNull(); meta = meta.nextSiblingElement("meta-data")) {
        const auto value = attributeValue(meta, "android:value");
        if (value != "1" && value.compare("true", Qt::CaseInsensitive) != 0) continue;
        const auto key = attributeValue(meta, "android:name");
        if (key == "LiveIconSupport") {
            oem = OemIcon::LiveIcon;
            break;
        }
        if (key == "support_fancy_icon") oem = OemIcon::FancyIcon;
        // These MIUI hints identify a possible external theme, not a live resource.
        if (miuiCandidate && oem == OemIcon::None
                && (key == "com.miui.maml.sdk" || key == "com.android.thememanager.PRIV_PATH_RES"))
            oem = OemIcon::MiuiTheme;
    }
    const QStringList calendarKeys { package + ".dynamic_icons", package + ".dynamic_icons_nexus_round" };
    calendarArrays = { QString(), QString() };
    QHash<QString, QString> activityThemes;
    const auto fullName = [&](const QString &name) {
        if (name.startsWith('.')) return package + name;
        if (!name.isEmpty() && !name.contains('.')) return package + '.' + name;
        return name;
    };
    for (auto node = app.firstChildElement(); !node.isNull(); node = node.nextSiblingElement()) {
        const bool alias = node.tagName() == "activity-alias";
        if (node.tagName() == "activity")
            activityThemes.insert(fullName(attributeValue(node, "android:name")), attributeValue(node, "android:theme", theme));
        if ((!alias && node.tagName() != "activity") || findIntentByCategory(node, "LAUNCHER").isNull()) continue;

        IconEntry entry;
        entry.alias = alias;
        entry.component = attributeValue(node, "android:name");
        const auto activity = alias ? attributeValue(node, "android:targetActivity") : entry.component;
        entry.theme = activityThemes.value(fullName(activity), theme);
        const QString enabled = attributeValue(node, "android:enabled").trimmed();
        entry.disabled = enabled == "0" || enabled.compare("false", Qt::CaseInsensitive) == 0;
        if (!entry.disabled && !package.isEmpty()) {
            for (auto meta = node.firstChildElement("meta-data"); !meta.isNull(); meta = meta.nextSiblingElement("meta-data")) {
                const auto index = calendarKeys.indexOf(attributeValue(meta, "android:name"));
                const auto ref = attributeValue(meta, "android:resource");
                if (index >= 0 && ref.startsWith("@array/") && calendarArrays[index].isEmpty())
                    calendarArrays[index] = ref.mid(7);
            }
        }
        entry.value = attributeValue(node, "android:icon");
        if (!entry.value.isEmpty()) activityIcons.append(entry);
        entry.round = true;
        entry.value = attributeValue(node, "android:roundIcon");
        if (!entry.value.isEmpty()) activityIcons.append(entry);
        const QDomAttr banner = attributeByName(node, "android:banner");
        if (!entry.disabled && !banner.isNull()) activityBanners.append(banner);
    }
    calendarArrays.removeAll(QString());
    calendarArrays.removeDuplicates();
}

bool Manifest::stageManifest(const QList<IconChange> &changes, Apk::PackFiles &files, bool addIcon, bool addBanner)
{
    // The decoded manifest can also be edited outside the Properties tab.
    QByteArray input;
    if (!files.read(xmlPath, input)) return false;
    if (!addIcon && !addBanner && changes.isEmpty() && label == applicationLabel.value())
        return files.replace(xmlPath, input, input);
    QDomDocument doc;
    if (!doc.setContent(input)) return false;
    auto app = doc.firstChildElement("manifest").firstChildElement("application");
    if (app.isNull()) return false;
    bool changed = false;
    if (addIcon) {
        if (!attributeValue(app, "android:icon").isEmpty()) return false;
        app.setAttribute("android:icon", "@drawable/icon_custom");
        changed = true;
    }
    if (addBanner) {
        if (attributeValue(app, "android:banner") != getApplicationBanner() || !addApplicationBanner(app)) return false;
        changed = true;
    }
    if (label != applicationLabel.value()) {
        auto attr = attributeByName(app, "android:label");
        if (attr.value() != applicationLabel.value() || attr.isNull() != applicationLabel.isNull()) return false;
        if (attr.isNull()) app.setAttribute("android:label", label);
        else attr.setValue(label);
        changed = true;
    }
    for (const IconChange &change : changes) {
        QDomElement target;
        if (change.tag == "application") {
            target = app;
        } else {
            if (change.component.isEmpty()) return false;
            for (auto node = app.firstChildElement(change.tag); !node.isNull(); node = node.nextSiblingElement(change.tag)) {
                if (attributeValue(node, "android:name") != change.component) continue;
                if (!target.isNull() || findIntentByCategory(node, "LAUNCHER").isNull()) return false;
                target = node;
            }
        }
        QDomAttr attr = attributeByName(target, change.attribute);
        if (attr.isNull() || attr.value() != change.from) {
            qWarning() << "Launcher attribute missing or changed:" << change.component << change.attribute;
            return false;
        }
        if (change.from != change.to) {
            attr.setValue(change.to);
            changed = true;
        }
    }
    return files.replace(xmlPath, input, changed ? doc.toByteArray(4) : input);
}

void Manifest::accept(const Apk::PackFiles &files)
{
    const auto bytes = files.applied(xmlPath);
    if (!bytes.isEmpty() && xml.setContent(bytes)) {
        parseApplication();
        label = applicationLabel.value();
    }
    const auto yaml = files.applied(ymlPath);
    // Adopt external edits to untouched fields too. Otherwise the next pack
    // would treat stale values in Properties as fresh edits.
    if (!yaml.isEmpty()) parseVersion(QString::fromUtf8(yaml));
}

QString Manifest::getApplicationIcon() const
{
    return applicationIcon.value();
}

QString Manifest::getApplicationRoundIcon() const
{
    return applicationRoundIcon.value();
}

QString Manifest::getApplicationBanner() const
{
    return applicationBanner.value();
}

QString Manifest::getApplicationLabel() const
{
    return label;
}

QSet<QString> Manifest::sharedLauncherRefs() const
{
    QSet<QString> seen { getApplicationIcon(), getApplicationRoundIcon() };
    QSet<QString> shared;
    if (!getApplicationIcon().isEmpty() && getApplicationIcon() == getApplicationRoundIcon()) {
        shared.insert(getApplicationIcon());
    }
    for (const IconEntry &entry : activityIcons) {
        if (seen.contains(entry.value)) shared.insert(entry.value);
        seen.insert(entry.value);
    }
    return shared;
}

QList<Manifest::IconEntry> Manifest::getLauncherIconEntries(bool disabled, const QSet<QString> &separateRefs) const
{
    QList<IconEntry> entries;
    QSet<QString> seen { getApplicationIcon(), getApplicationRoundIcon() };
    // An enabled component owns a shared resource even if its alias is declared first.
    if (disabled) {
        for (const IconEntry &entry : activityIcons) {
            if (!entry.disabled) seen.insert(entry.value);
        }
    }
    for (const IconEntry &entry : activityIcons) {
        if (entry.disabled != disabled || (seen.contains(entry.value) && !separateRefs.contains(entry.value))) continue;
        entries.append(entry);
        seen.insert(entry.value);
    }
    return entries;
}

QStringList Manifest::getActivityBanners() const
{
    QStringList values;
    for (int i = 0; i < activityBanners.count(); ++i) {
        const QString value = activityBanners.at(i).value();
        if (value != getApplicationBanner()) {
            values.append(value);
        }
    }
    values.removeDuplicates();
    return values;
}

int Manifest::getMinSdk() const
{
    return minSdk;
}

int Manifest::getTargetSdk() const
{
    return targetSdk;
}

int Manifest::getVersionCode() const
{
    return versionCode;
}

QString Manifest::getVersionName() const
{
    return versionName;
}

void Manifest::setApplicationIcon(const QString &value)
{
    applicationIcon.setValue(value);
    saveXml();
}

void Manifest::setApplicationLabel(const QString &value)
{
    label = value;
}

void Manifest::setMinSdk(int value)
{
    minSdk = qMax(0, value);
}

void Manifest::setTargetSdk(int value)
{
    // An absent SDK is represented as zero. Review must be able to restore it.
    const bool absent = regexTargetSdk.match(savedYml).captured(1).toInt() == 0;
    targetSdk = qMax(absent ? 0 : 1, value);
}

void Manifest::setVersionCode(int value)
{
    versionCode = qMax(0, value);
}

void Manifest::setVersionName(const QString &value)
{
    versionName = value;
}

bool Manifest::addApplicationBanner(QDomElement application)
{
    QDomElement intent;

    QDomElement activity = application.firstChildElement("activity");
    while (!activity.isNull()) {
        intent = findIntentByCategory(activity, "LAUNCHER");
        if (!intent.isNull()) {
            break;
        }
        activity = activity.nextSiblingElement();
    }

    // If the "activity" tag was not found, try the "activity-alias" tag:

    if (intent.isNull()) {
        QDomElement activity = application.firstChildElement("activity-alias");
        while (!activity.isNull()) {
            intent = findIntentByCategory(activity, "LAUNCHER");
            if (!intent.isNull()) {
                break;
            }
            activity = activity.nextSiblingElement();
        }
    }

    if (intent.isNull()) return false;
    if (findIntentByCategory(intent.parentNode().toElement(), "LEANBACK_LAUNCHER").isNull()) {
        QDomElement tvlauncher = application.ownerDocument().createElement("category");
        tvlauncher.setAttribute("android:name", "android.intent.category.LEANBACK_LAUNCHER");
        intent.appendChild(tvlauncher);
    }
    application.setAttribute("android:banner", "@drawable/banner_custom");
    return true;
}

bool Manifest::saveXml()
{
    QSaveFile output(xmlPath);
    const auto bytes = xml.toByteArray(4);
    return output.open(QFile::WriteOnly) && output.write(bytes) == bytes.size() && output.commit();
}

bool Manifest::readSdk(const Apk::PackFiles &files, int &minimum, int &target) const
{
    // Read the merged YAML, including edits made outside the Properties tab.
    QByteArray bytes;
    if (!files.read(ymlPath, bytes) || bytes.isEmpty()) return false;
    const auto yaml = QString::fromUtf8(bytes);
    minimum = regexMinSdk.match(yaml).captured(1).toInt();
    target = regexTargetSdk.match(yaml).captured(1).toInt();
    return true;
}

bool Manifest::stageVersion(Apk::PackFiles &files)
{
    // Patch individual scalars in the current file, not a stale copy of the
    // whole YAML. Reject a competing edit to the very same field.
    QString yaml;
    QByteArray input;
    const auto patch = [&](const QRegularExpression &pattern, const QString &value, bool name = false) {
        const auto original = pattern.match(savedYml).captured(1);
        if (name ? versionString(original) == value : original.toInt() == value.toInt()) return true;
        if (value.contains('\n') || value.contains('\r')) return false;
        if (yaml.isNull()) {
            if (!files.read(ymlPath, input)) return false;
            yaml = QString::fromUtf8(input);
        }
        const auto match = pattern.match(yaml);
        if (!match.hasMatch() || match.captured(1) != original) return false;
        const auto scalar = name ? "'" + QString(value).replace("'", "''") + "'" : value;
        yaml.replace(match.capturedStart(1), match.capturedLength(1), scalar);
        return true;
    };
    return patch(regexMinSdk, QString::number(minSdk))
        && patch(regexTargetSdk, QString::number(targetSdk))
        && patch(regexVersionCode, QString::number(versionCode))
        && patch(regexVersionName, versionName, true)
        && (yaml.isNull() || files.replace(ymlPath, input, yaml.toUtf8()));
}

QDomElement Manifest::findIntentByCategory(QDomElement activity, QString category)
{
    QDomElement intent = activity.firstChildElement("intent-filter");
    while (!intent.isNull()) {
        QDomElement cat = intent.firstChildElement("category");
        while (!cat.isNull()) {
            if (attributeValue(cat, "android:name") == "android.intent.category." + category) {
                return intent;
            }
            cat = cat.nextSiblingElement();
        }
        intent = intent.nextSiblingElement();
    }
    return QDomElement();
}
