#include "apkpacker.h"
#include "apkunpacker.h"
#include "globals.h"
#include <QApplication>
#include <QDir>
#include <QDebug>
#include <QRegularExpression>
#include <QTextStream>
#include <QtXml/QDomDocument>

using Apk::Packer;

Packer::Packer(QObject *parent) : QObject(parent)
{
    apktool = new QProcess(this);
    zipaligner = new QProcess(this);
    signer = new QProcess(this);
}

void Packer::pack(Apk::File *apk, QString temp)
{
    apktool->disconnect();
    zipaligner->disconnect();
    signer->disconnect();

    signError.clear();
    alignError.clear();
    retriedMissingManifestAttributes = false;

    const QString APKTOOL = QDir::fromNativeSeparators(apk->getApktool());
    const QString TEMPAPK = temp + "/packed/temp.zip";
    const QString CONTENTS = QDir::fromNativeSeparators(apk->getContentsPath());
    // Save icons:

    emit loading(20, tr("Saving PNG icons..."));
    QString failedPath;
    if (!apk->saveIcons(&failedPath)) {
        qWarning().noquote() << "Packing stopped: could not save" << Path::display(failedPath);
        emit error(tr("Could not save icon changes."), Path::display(failedPath));
        return;
    }

    // Clear temporary intermediate files:

    QDir(CONTENTS + "/META-INF").removeRecursively();
    QFile::remove(temp + "/packed/temp.zip");
    QFile::remove(temp + "/packed/temp.zip.signed");
    QFile::remove(temp + "/packed/temp.zip.aligned");

    // Save application name, version and strings:

    emit loading(30, tr("Saving string resources..."));
    apk->saveTitles();
    removeAndroidManifestAttributes(
                CONTENTS + "/AndroidManifest.xml",
                QStringList() << "zygotePreloadNativeLib" << "nativeService",
                "pre-build compatibility cleanup");

    // Pack APK (Apktool):

    emit loading(40, tr("Packing APK..."));

    connect(apktool, static_cast<void(QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished), [=](int code, QProcess::ExitStatus) {
        const int QPROCESS_KILL_CODE = 62097;
        switch (code) {
            case 0: {
                apk->getApksigner() ? zipalign(apk, TEMPAPK) : sign(apk, TEMPAPK);
                break;
            }
#ifdef Q_OS_OSX
            case 9:
#endif
            case QPROCESS_KILL_CODE:
                qDebug() << "Packing cancelled by user.";
                return;
            default: {
                const QString errorText = apktool->readAllStandardError().replace("\r\n", "\n");
                if (!retriedMissingManifestAttributes && removeMissingAndroidManifestAttributes(CONTENTS + "/AndroidManifest.xml", errorText)) {
                    retriedMissingManifestAttributes = true;
                    qDebug() << "Retrying Apktool build after removing unsupported Android manifest attributes.";
                    startApktoolBuild(APKTOOL, CONTENTS, TEMPAPK, temp + "/framework/");
                    return;
                }
                qDebug() << errorText;
                emit error(Apk::ERROR.arg("Apktool"), errorText);
                break;
            }
        }
    });

    connect(apktool, static_cast<void(QProcess::*)(QProcess::ProcessError)>(&QProcess::errorOccurred), [=](QProcess::ProcessError processError) {
        if (processError == QProcess::FailedToStart) {
            if (isJavaInstalled()) {
                const QString errorText = apktool->errorString();
                qDebug() << "Error starting Apktool";
                qDebug() << "Error:" << errorText;
                emit error(Apk::ERRORSTART.arg("Apktool"), errorText);
            } else {
                emit error(Apk::NOJAVA + "<br>" + Apk::GETJAVA);
            }
        }
    });

    startApktoolBuild(APKTOOL, CONTENTS, TEMPAPK, temp + "/framework/");
}

void Packer::cancel()
{
    apktool->kill();
    signer->kill();
    zipaligner->kill();
}

void Packer::saveAppTitle(QString contents, QString title) const
{
    QFile f(contents + "/AndroidManifest.xml");
    if (f.open(QFile::ReadWrite | QFile::Text)) {
        QTextStream in(&f);
        QString xml = in.readAll();
        f.resize(0);

        QDomDocument dom;
        dom.setContent(xml);
        dom.firstChildElement("manifest")
           .firstChildElement("application")
           .setAttribute("android:label", title);

        QTextStream out(&f);
        dom.save(out, 4);
        f.close();
    }
}

void Packer::saveAppVersion(QString contents, QString code, QString name) const
{
    QFile f(contents + "/apktool.yml");
    if (f.open(QFile::ReadWrite | QFile::Text)) {
        QString yml = f.readAll();
        QRegularExpression rxCode, rxName;
        rxCode.setPattern("versionCode: [^\n]+");
        rxName.setPattern("versionName: [^\n]+");
        yml.replace(rxCode, QString("versionCode: '%1'").arg(code));
        yml.replace(rxName, QString("versionName: %1").arg(QString("'%1'").arg(name)));
        f.resize(0);
        QTextStream out(&f);
        out << yml;
        f.close();
    }
}

bool Packer::saveStrings(QList<Apk::String> strings) const
{
    bool result = true;

    for (int i = 0; i < strings.size(); ++i) {

        const QString KEY = strings[i].getKey();
        const QString VALUE = strings[i].getValue();
        const QString FILENAME = strings[i].getFilename();

        QFileInfo fi(FILENAME);
        qDebug() << qPrintable(QString("String in '%1/%2': %3 = '%4'")
                               .arg(fi.dir().dirName(),
                                    fi.fileName(),
                                    strings[i].getKey(),
                                    strings[i].getValue()));

        QFile f(FILENAME);
        if (f.open(QFile::ReadWrite | QFile::Text)) {
            const QString LINE = QString("<string name=\"%1\">%2</string>").arg(KEY);
            QTextStream in(&f);
            QString xml = in.readAll();
            QRegularExpression rx;
            rx.setPattern(LINE.arg(".*"));
            xml.replace(rx, QString(LINE).arg(VALUE));
            f.resize(0);
            QTextStream out(&f);
            out << xml;
            f.close();
        }
        else {
            result = false;
        }
    }

    return result;
}

void Packer::sign(Apk::File *apk, QString apkPath)
{
    if (!apk->getSign()) {
        apk->getApksigner() ? finalize(apk, apkPath) : zipalign(apk, apkPath);
        return;
    }

    qDebug() << "Signing...";
    emit loading(apk->getApksigner() ? 80 : 60, tr("Signing APK..."));

    apk->getKeystore()
        ? signWithKeystore(apk, apkPath)
        : signWithPem(apk, apkPath);
}

void Packer::signWithPem(Apk::File *apk, QString apkPath)
{
    const QString pem = apk->getFilePem();
    const QString pk8 = apk->getFilePk8();
    const bool isApksigner = apk->getApksigner();
    const QString apkDest = apkPath + ".signed"; // Separate output file for signapk.jar

    connect(signer, static_cast<void(QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished), [=](int code, QProcess::ExitStatus) {
        const int QPROCESS_KILL_CODE = 62097;
        switch (code) {
            case 0: {
                if (!isApksigner) {
                    QFile::remove(apkPath);
                    QFile::rename(apkDest, apkPath);
                }
                break;
            }
#ifdef Q_OS_OSX
            case 9:
#endif
            case QPROCESS_KILL_CODE:
                qDebug() << "Signing cancelled by user.";
                return;
            default: {
                signError = signer->readAllStandardError().replace("\r\n", "\n");
                if (signError.isEmpty()) signError = signer->readAllStandardOutput().replace("\r\n", "\n");
                qDebug() << "Signer exit code:" << signer->exitCode();
                qDebug() << signError;
                break;
            }
        }
        isApksigner ? finalize(apk, apkPath) : zipalign(apk, apkPath);
    });

    connect(signer, static_cast<void(QProcess::*)(QProcess::ProcessError)>(&QProcess::errorOccurred), [=](QProcess::ProcessError processError) {
        if (processError == QProcess::FailedToStart) {
            signError = signer->errorString();
            qDebug() << "Error starting signer";
            qDebug() << "Error:" << signError;
            QFile::remove(apkDest);
            isApksigner ? finalize(apk, apkPath) : zipalign(apk, apkPath);
        }
    });

    const QString java = getJavaPath(JRE);
    QStringList args;
    if (isApksigner) {
        args << "-jar" << Path::Data::shared() + "signer/apksigner.jar"
             << "sign"
             << "--v1-signing-enabled" << "true"
             << "--v2-signing-enabled" << "true"
             << "--v3-signing-enabled" << "true"
             << "--key" << pk8 << "--cert" << pem << apkPath;
    } else {
        args << "-jar" << Path::Data::shared() + "signer/signapk.jar"
             << pem << pk8 << apkPath << apkDest;
    }
    signer->start(java.isEmpty() ? "java" : java, args);
}

void Packer::startApktoolBuild(const QString &apktoolPath, const QString &contents, const QString &output, const QString &frameworks)
{
    apktool->start("java", QStringList() << "-jar" << apktoolPath << "b" << contents << "-f" << "-o" << output << "-p" << frameworks);
}

bool Packer::removeMissingAndroidManifestAttributes(const QString &manifestPath, const QString &errorText) const
{
    QRegularExpression rx("attribute android:([A-Za-z0-9_]+) not found");
    QRegularExpressionMatchIterator matches = rx.globalMatch(errorText);
    QStringList names;
    while (matches.hasNext()) {
        const QString name = matches.next().captured(1);
        if (!name.isEmpty() && !names.contains(name)) {
            names.append(name);
        }
    }
    return removeAndroidManifestAttributes(manifestPath, names, "aapt2 missing-attribute retry");
}

bool Packer::removeAndroidManifestAttributes(const QString &manifestPath, const QStringList &names, const QString &reason) const
{
    if (names.isEmpty()) {
        return false;
    }

    QFile textFile(manifestPath);
    if (textFile.open(QFile::ReadOnly | QFile::Text)) {
        QString xmlText = QString::fromUtf8(textFile.readAll());
        textFile.close();

        int removed = 0;
        foreach (const QString &name, names) {
            QRegularExpression attrRx(QString("\\s+(?:[A-Za-z_][A-Za-z0-9_.-]*:)?%1=\"[^\"]*\"").arg(QRegularExpression::escape(name)));
            QRegularExpressionMatchIterator it = attrRx.globalMatch(xmlText);
            while (it.hasNext()) {
                it.next();
                ++removed;
            }
            xmlText.replace(attrRx, QString());
        }

        if (removed > 0 && textFile.open(QFile::WriteOnly | QFile::Text | QFile::Truncate)) {
            QTextStream out(&textFile);
            out << xmlText;
            qDebug().noquote() << QString("Removed unsupported Android manifest attributes (%1): %2").arg(reason, names.join(", "));
            return true;
        }
    }

    QFile file(manifestPath);
    if (!file.open(QFile::ReadOnly | QFile::Text)) {
        return false;
    }
    QDomDocument doc;
    if (!doc.setContent(file.readAll())) {
        return false;
    }
    file.close();

    int removed = 0;
    QDomNodeList nodes = doc.elementsByTagName("*");
    for (int i = 0; i < nodes.count(); ++i) {
        QDomElement element = nodes.at(i).toElement();
        QDomNamedNodeMap attrs = element.attributes();
        for (int j = attrs.count() - 1; j >= 0; --j) {
            const QDomAttr attr = attrs.item(j).toAttr();
            const QString localName = attr.name().section(':', -1);
            if (names.contains(localName)) {
                element.removeAttribute(attr.name());
                ++removed;
            }
        }
    }
    if (!removed) {
        return false;
    }

    if (!file.open(QFile::WriteOnly | QFile::Text | QFile::Truncate)) {
        return false;
    }
    QTextStream out(&file);
    doc.save(out, 4);

    qDebug().noquote() << QString("Removed unsupported Android manifest attributes (%1): %2").arg(reason, names.join(", "));
    return true;
}

void Packer::signWithKeystore(Apk::File *apk, QString apkPath)
{
    const QString keystore = apk->getFileKeystore();
    const QString alias = apk->getAlias();
    const QString passKeystore = apk->getPassKeystore();
    const QString passAlias = apk->getPassAlias();
    const bool isApksigner = apk->getApksigner();

    connect(signer, static_cast<void(QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished), [=](int code, QProcess::ExitStatus) {
        const int QPROCESS_KILL_CODE = 62097;
        switch (code) {
            case 0: {
                break;
            }
#ifdef Q_OS_OSX
            case 9:
#endif
            case QPROCESS_KILL_CODE:
                qDebug() << "Signing cancelled by user.";
                return;
            default: {
                signError = signer->readAllStandardError().replace("\r\n", "\n");
                if (signError.isEmpty()) signError = signer->readAllStandardOutput().replace("\r\n", "\n");
                qDebug() << "Signer exit code:" << signer->exitCode();
                qDebug() << signError;
                break;
            }
        }
        isApksigner ? finalize(apk, apkPath) : zipalign(apk, apkPath);
    });

    connect(signer, static_cast<void(QProcess::*)(QProcess::ProcessError)>(&QProcess::errorOccurred), [=](QProcess::ProcessError processError) {
        if (processError == QProcess::FailedToStart) {
            signError = signer->errorString();
            qDebug() << "Error starting signer";
            qDebug() << "Error:" << signError;
            isApksigner ? finalize(apk, apkPath) : zipalign(apk, apkPath);
        }
    });

    qDebug() << "Packing...";
    QStringList args;
    if (isApksigner) {
        args << "-jar" << Path::Data::shared() + "signer/apksigner.jar"
             << "sign"
             << "--v1-signing-enabled" << "true"
             << "--v2-signing-enabled" << "true"
             << "--v3-signing-enabled" << "true"
             << "--ks" << keystore << "--ks-key-alias" << alias
             << "--ks-pass" << QString("pass:%1").arg(passKeystore)
             << "--key-pass" << QString("pass:%1").arg(passAlias)
             << apkPath;
        const QString java = getJavaPath(JRE);
        signer->start(java.isEmpty() ? "java" : java, args);
    } else {
        args << "-verbose" << "-sigalg" << "SHA1withRSA" << "-digestalg" << "SHA1"
             << "-keystore" << keystore << apkPath << "-storepass" << passKeystore
             << "-keypass" << passAlias << alias;
        signer->start("jarsigner", args);
    }
}

void Packer::zipalign(Apk::File *apk, QString apkPath)
{
    if (!apk->getZipalign()) {
        apk->getApksigner() ? sign(apk, apkPath) : finalize(apk, apkPath);
        return;
    }

    qDebug() << "Optimizing...";
    emit loading(apk->getApksigner() ? 60 : 80, tr("Optimizing APK..."));

    const QString apkDest(apkPath + ".aligned");

    connect(zipaligner, static_cast<void(QProcess::*)(int, QProcess::ExitStatus)>(&QProcess::finished), [=](int code, QProcess::ExitStatus) {
        const int QPROCESS_KILL_CODE = 62097;
        switch (code) {
            case 0: {
                QFile::remove(apkPath);
                QFile::rename(apkDest, apkPath);
                break;
            }
#ifdef Q_OS_OSX
            case 9:
#endif
            case QPROCESS_KILL_CODE:
                qDebug() << "Alignment cancelled by user.";
                QFile::remove(apkDest);
                return;
            default: {
                alignError = zipaligner->readAllStandardError().replace("\r\n", "\n");
                qDebug() << "Zipalign exit code:" << zipaligner->exitCode();
                qDebug() << alignError;
                QFile::remove(apkDest);
                break;
            }
        }
        apk->getApksigner() ? sign(apk, apkPath) : finalize(apk, apkPath);
    });

    connect(zipaligner, static_cast<void(QProcess::*)(QProcess::ProcessError)>(&QProcess::errorOccurred), [=](QProcess::ProcessError processError) {
        if (processError == QProcess::FailedToStart) {
            alignError = zipaligner->errorString();
            qDebug() << "Error starting Zipalign";
            qDebug() << "Error:" << alignError;
            apk->getApksigner() ? sign(apk, apkPath) : finalize(apk, apkPath);
        }
    });

    zipaligner->start("zipalign", QStringList() << "-f" << "4" << apkPath << apkDest);
}

void Packer::finalize(Apk::File *apk, QString apkPath) const
{
    // Move APK to destination:

    QString output = apk->getFilePath();
    QFileInfo fi(apk->getFilePath());
    QString suffix = fi.suffix();
    if (suffix.toLower() != "apk") {
        output += ".apk";
    }
    QFile::remove(output);
    if (!QFile::rename(apkPath, output)) {
        emit error(tr("Could not create output APK file."));
        return;
    }

    // Done:

    emit loading(100, tr("APK successfully packed!"));
    qDebug() << "Done.\n";

    if (signError.isNull() && alignError.isNull()) {
        emit packed(apk, true, tr("APK successfully packed!"));
    } else {
        QString brief(tr("APK packed with following warnings:"));
        QString descriptive;
        if (!signError.isNull()) {
            brief += "<br>&bull; " + tr("APK is <b>not signed</b>;");
            descriptive += "----- APK not signed -----\n";
            descriptive += signError + "\n\n";
        }
        if (!alignError.isNull()) {
            brief += "<br>&bull; " + tr("APK is <b>not optimized</b>;");
            descriptive += "----- APK not optimized -----\n";
            descriptive += alignError + "\n\n";
        }
        if (!isJavaInstalled()) {
            brief += "<hr>" + tr("Signing APK requires Java Runtime Environment.") + "<br>" + Apk::GETJAVA;
        }
        emit packed(apk, false, brief, descriptive);
    }
}
