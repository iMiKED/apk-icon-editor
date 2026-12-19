#include "manifest.h"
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
    regexMinSdk.setPattern("(^\\s*minSdkVersion:\\s*'?)\\d+('?$)");
    regexTargetSdk.setPattern("(^\\s*targetSdkVersion:\\s*'?)\\d+('?$)");
    regexVersionCode.setPattern("(^\\s*versionCode:\\s*'?)\\d+('?$)");
    regexVersionName.setPattern("(?<=^  versionName: ).+(?=$)");

    QFile ymlFile(ymlPath);
    if (ymlFile.open(QFile::ReadOnly | QFile::Text)) {
        QTextStream stream(&ymlFile);
        setUtf8Encoding(stream);
        yml = stream.readAll();
        minSdk = regexMinSdk.match(yml).captured(0).split(':').last().remove('\'').trimmed().toInt();
        targetSdk = regexTargetSdk.match(yml).captured(0).split(':').last().remove('\'').trimmed().toInt();
        versionCode = regexVersionCode.match(yml).captured(0).split(':').last().remove('\'').trimmed().toInt();
        versionName = regexVersionName.match(yml).captured();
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

bool Manifest::saveLauncherIcons(const QList<IconChange> &changes)
{
    if (changes.isEmpty()) return true;

    // The decoded manifest can also be edited outside the Properties tab.
    QFile input(xmlPath);
    QDomDocument doc;
    if (!input.open(QFile::ReadOnly) || !doc.setContent(input.readAll())) return false;
    input.close();
    const QDomElement app = doc.firstChildElement("manifest").firstChildElement("application");
    bool changed = false;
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
    if (!changed) return true;
    QSaveFile output(xmlPath);
    const QByteArray bytes = doc.toByteArray(4);
    if (!output.open(QFile::WriteOnly) || output.write(bytes) != bytes.size() || !output.commit()) return false;
    xml = doc;
    parseApplication();
    return true;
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
    return applicationLabel.value();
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
    applicationLabel.setValue(value);
    saveXml();
}

void Manifest::setMinSdk(int value)
{
    value = qMax(0, value);
    minSdk = value;
    yml.replace(regexMinSdk, QString("\\1%1\\2").arg(value));
    saveYml();
}

void Manifest::setTargetSdk(int value)
{
    value = qMax(1, value);
    targetSdk = value;
    yml.replace(regexTargetSdk, QString("\\1%1\\2").arg(value));
    saveYml();
}

void Manifest::setVersionCode(int value)
{
    value = qMax(0, value);
    versionCode = value;
    yml.replace(regexVersionCode, QString("\\1%1\\2").arg(value));
    saveYml();
}

void Manifest::setVersionName(const QString &value)
{
    versionName = value;
    yml.replace(regexVersionName, value);
    saveYml();
}

bool Manifest::addApplicationIcon()
{
    if (!applicationIcon.value().isEmpty()) {
        return false;
    }
    QDomElement application = xml.firstChildElement("manifest").firstChildElement("application");
    application.setAttribute("android:icon", "@drawable/icon_custom");
    applicationIcon = application.attributeNode("android:icon");
    return saveXml();
}

bool Manifest::addApplicationBanner()
{
    // TODO Refactor:

    QDomElement application = xml.firstChildElement("manifest").firstChildElement("application");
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

    if (!intent.isNull()) {
        // Add intent:
        QDomElement tvlauncher = xml.createElement("category");
        tvlauncher.setTagName("category");
        tvlauncher.setAttribute("android:name", "android.intent.category.LEANBACK_LAUNCHER");
        intent.appendChild(tvlauncher);
        // Add application attribute:
        application.setAttribute("android:banner", "@drawable/banner_custom");
        applicationBanner = attributeByName(application, "android:banner");
        return saveXml();
    }
    return true;
}

bool Manifest::saveXml()
{
    QFile xmlFile(xmlPath);
    if (xmlFile.open(QFile::WriteOnly | QFile::Text | QFile::Truncate)) {
        QTextStream stream(&xmlFile);
        setUtf8Encoding(stream);
        xml.save(stream, 4);
        return true;
    } else {
        qWarning() << "Error: Could not save AndroidManifest.xml";
        return false;
    }
}

bool Manifest::saveYml()
{
    QFile ymlFile(ymlPath);
    if (ymlFile.open(QFile::WriteOnly | QFile::Text | QFile::Truncate)) {
        QTextStream stream(&ymlFile);
        setUtf8Encoding(stream);
        stream << yml;
        return true;
    } else {
        qWarning() << "Error: Could not save apktool.yml";
        return false;
    }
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
