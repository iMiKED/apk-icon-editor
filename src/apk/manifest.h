#ifndef MANIFEST_H
#define MANIFEST_H

#include "clockicon.h"
#include "oemicon.h"

#include <QFile>
#include <QDomDocument>
#include <QRegularExpression>
#include <QSet>

namespace Apk { class PackFiles; }

class Manifest {

public:
    struct IconEntry {
        QString value;
        QString component;
        QString theme;
        bool round = false;
        bool alias = false;
        bool disabled = false;
    };
    struct IconChange {
        QString tag;
        QString component;
        QString attribute;
        QString from;
        QString to;
    };

    Manifest(const QString &xmlPath, const QString &ymlPath);
    ~Manifest();

    QString getApplicationIcon() const;
    QString getApplicationRoundIcon() const;
    QString getApplicationBanner() const;
    QString getApplicationLabel() const;
    QString applicationTheme() const { return theme; }
    QStringList calendarIconArrays() const { return calendarArrays; }
    const ClockMetadata &clockIcon() const { return clock; }
    OemIcon oemIcon() const { return oem; }
    QSet<QString> sharedLauncherRefs() const;
    QList<IconEntry> getLauncherIconEntries(bool disabled = false, const QSet<QString> &separateRefs = {}) const;
    QStringList getActivityBanners() const;
    int getMinSdk() const;
    int getTargetSdk() const;
    int getVersionCode() const;
    QString getVersionName() const;

    void setApplicationIcon(const QString &value);
    void setApplicationLabel(const QString &value);
    void setMinSdk(int value);
    void setTargetSdk(int value);
    void setVersionCode(int value);
    void setVersionName(const QString &value);

    bool stageManifest(const QList<IconChange> &changes, Apk::PackFiles &files, bool addIcon, bool addBanner);
    bool stageVersion(Apk::PackFiles &files);
    bool readSdk(const Apk::PackFiles &files, int &minimum, int &target) const;
    void accept(const Apk::PackFiles &files);

private:
    bool addApplicationBanner(QDomElement application);
    void parseApplication();
    void parseVersion(const QString &yaml);
    bool saveXml();

    QDomElement findIntentByCategory(QDomElement activity, QString category);

    QString xmlPath;
    QString ymlPath;

    QDomDocument xml;
    QString savedYml;
    QString label;

    QDomAttr applicationIcon;
    QDomAttr applicationRoundIcon;
    QDomAttr applicationBanner;
    QDomAttr applicationLabel;
    QString theme;
    QList<IconEntry> activityIcons;
    QStringList calendarArrays;
    ClockMetadata clock;
    OemIcon oem = OemIcon::None;
    QList<QDomAttr> activityBanners;

    int minSdk = 0;
    int targetSdk = 0;
    int versionCode = 0;
    QString versionName;

    QRegularExpression regexMinSdk;
    QRegularExpression regexTargetSdk;
    QRegularExpression regexVersionCode;
    QRegularExpression regexVersionName;
};

#endif // MANIFEST_H
