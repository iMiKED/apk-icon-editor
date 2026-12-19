#include "apkmanager.h"
#include "globals.h"
#include <QDir>
#include <QFile>
#include <QDebug>

ApkManager::ApkManager(QObject *parent) : QObject(parent)
{
    apk = NULL;

    unpacker = new Apk::Unpacker(this);
    connect(unpacker, SIGNAL(error(QString, QString)), this, SLOT(catchError(QString, QString)));
    connect(unpacker, SIGNAL(loading(short, QString)), this, SIGNAL(loading(short, QString)));
    connect(unpacker, SIGNAL(unpacked(Apk::File*)), this, SLOT(catchApk(Apk::File*)));
    connect(unpacker, &Apk::Unpacker::unpacked, this, &ApkManager::unpacked);
    connect(unpacker, &Apk::Unpacker::disabledLoaded, this, &ApkManager::disabledLoaded);
    connect(unpacker, &Apk::Unpacker::previewReady, this, &ApkManager::previewReady);

    packer = new Apk::Packer(this);
    connect(packer, SIGNAL(error(QString, QString)), this, SLOT(catchError(QString, QString)));
    connect(packer, SIGNAL(loading(short, QString)), this, SIGNAL(loading(short, QString)));
    connect(packer, &Apk::Packer::packed, this, &ApkManager::packed);
}

void ApkManager::unpack(QString filename, QString temp, QString apktool, bool smali, bool disabled)
{
    const QString tempPath = QDir::cleanPath(QDir::fromNativeSeparators(temp));

    qDebug().noquote() << "Unpacking" << Path::display(filename);
    qDebug().noquote() << "Output directory:" << Path::display(tempPath);
    unpacker->unpack(filename,
                     QDir::cleanPath(tempPath + "/apk"),
                     apktool,
                     QDir::cleanPath(tempPath + "/framework"),
                     smali, disabled);
}

void ApkManager::preview(ResourceConfiguration configuration, bool disabled)
{
    if (apk) unpacker->preview(apk, configuration, disabled);
}

void ApkManager::loadDisabled()
{
    if (apk) unpacker->loadDisabled(apk);
}

void ApkManager::pack(Apk::File *apk, const QString &temp, const QString &output)
{
    qDebug() << "\n--- Packing APK ---";
    qDebug().noquote() << "Output file:" << Path::display(output);
    qDebug().noquote() << "Contents directory:" << Path::display(apk->getContentsPath());

    qDebug() << "Sign:" << apk->getSign();
    qDebug() << "Zipalign:" << apk->getZipalign();
    qDebug() << "Using Apksigner:" << apk->getApksigner();
    qDebug() << "Using KeyStore:" << apk->getKeystore();
    if (!apk->getKeystore()) {
        qDebug() << "PEM" << (QFile::exists(apk->getFilePem()) ? "found;" : "NOT found;");
        qDebug() << "PK8" << (QFile::exists(apk->getFilePk8()) ? "found;" : "NOT found;");
    }
    else {
        qDebug() << "KeyStore" << (QFile::exists(apk->getFileKeystore()) ? "found;" : "NOT found;");
        qDebug() << "KeyStore Password:" << (!apk->getPassKeystore().isEmpty() ? "present;" : "NOT present;");
        qDebug() << "Alias:" << apk->getAlias();
        qDebug() << "Alias Password:" << (!apk->getPassAlias().isEmpty() ? "present;" : "NOT present;");
    }

    packer->pack(apk, temp, output);
}

void ApkManager::cancel()
{
    unpacker->cancel();
    packer->cancel();
}

void ApkManager::close()
{
    unpacker->cancel();
    packer->cancel();
    if (apk) {
        delete apk;
        apk = NULL;
    }
}

void ApkManager::catchApk(Apk::File *apk)
{
    delete this->apk;
    this->apk = apk;
}

void ApkManager::catchError(QString message, QString details)
{
    emit error(QString(), message, details);
}

ApkManager::~ApkManager()
{
    delete unpacker;
    delete packer;
    if (apk) {
        apk->removeFiles();
        delete apk;
    }
}
