#ifndef MANIFEST_H
#define MANIFEST_H

#include <QFile>
#include <QDomDocument>
#include <QRegularExpression>

class Manifest {

public:
    struct IconEntry {
        QString value;
        QString component;
        bool round = false;
        bool alias = false;
        bool disabled = false;
    };

    Manifest(const QString &xmlPath, const QString &ymlPath);
    ~Manifest();

    QDomAttr getXmlAttribute(QStringList &tree) const;

    QString getApplicationIcon() const;
    QString getApplicationRoundIcon() const;
    QString getApplicationBanner() const;
    QString getApplicationLabel() const;
    QList<IconEntry> getLauncherIconEntries(bool disabled = false) const;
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

private:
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
    QList<IconEntry> activityIcons;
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
