#ifndef APKMANAGER_H
#define APKMANAGER_H

#include "apkpacker.h"
#include "apkunpacker.h"

class ApkManager : public QObject
{
    Q_OBJECT

public:
    explicit ApkManager(QObject *parent = 0);
    ~ApkManager();
    void setConfirmCleanup(const Apk::Packer::ConfirmCleanup &confirm) { packer->confirmCleanup = confirm; }

public slots:
    void unpack(QString filename, QString temp, QString apktool, bool smali, bool disabled = false);
    void loadDisabled();
    void preview(ResourceConfiguration configuration, bool disabled);
    void pack(Apk::File *apk, const QString &temp, const QString &output);
    void cancel();
    void close();

signals:
    void unpacked(Apk::File *apk) const;
    void disabledLoaded() const;
    void previewReady(Apk::File::Prepared data) const;
    void packed(Apk::File *apk, QString message) const;
    void loading(short percentage, QString text = QString()) const;
    void error(QString title, QString text, QString details);

private slots:
    void catchApk(Apk::File *apk);
    void catchError(QString message, QString details);

private:
    Apk::Packer *packer;
    Apk::Unpacker *unpacker;
    Apk::File *apk;
    QList<Apk::File*> apks; // For future needs
};

#endif // APKMANAGER_H
