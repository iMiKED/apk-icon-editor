#ifndef MANIFEST_H
#define MANIFEST_H

#include "clockicon.h"
#include "oemicon.h"

#include <QFile>
#include <QDomDocument>
#include <QRegularExpression>
#include <QSet>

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

    bool addApplicationIcon();
    bool addApplicationBanner();
    bool saveLauncherIcons(const QList<IconChange> &changes);

private:
    void parseApplication();
    bool saveXml();
    bool saveYml();

    QDomElement findIntentByCategory(QDomElement activity, QString category);

    QString xmlPath;
    QString ymlPath;

    QDomDocument xml;
    QString yml;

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

    int minSdk;
    int targetSdk;
    int versionCode;
    QString versionName;

    QRegularExpression regexMinSdk;
    QRegularExpression regexTargetSdk;
    QRegularExpression regexVersionCode;
    QRegularExpression regexVersionName;
};

#endif // MANIFEST_H
