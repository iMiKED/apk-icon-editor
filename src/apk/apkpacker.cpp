#include "apkpacker.h"
#include "globals.h"
#include <QDebug>
#include <QDir>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>
#include <QtXml/QDomDocument>

using Apk::Packer;

Packer::Packer(QObject *parent) : QObject(parent)
{
    connect(&process, &QProcess::finished, this, &Packer::toolFinished);
    connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError reason) {
        if (reason != QProcess::FailedToStart) return; // Other failures report finished().
        if (cancelled) reset();
        else fail(tr("%1 failed. APK was not saved.").arg(stepName), process.errorString());
    });
    connect(&writeTimer, &QTimer::timeout, this, &Packer::writeNext);
}

Packer::~Packer()
{
    process.disconnect(this);
    if (process.state() != QProcess::NotRunning) {
        process.kill();
        process.waitForFinished();
    }
    reset();
}

void Packer::pack(Apk::File *file, const QString &temp, const QString &destination)
{
    if (apk) {
        emit error(tr("Another packing operation is still running."));
        return;
    }
    apk = file;
    cancelled = false;
    retriedMissingManifestAttributes = false;
    outputPath = destination;
    const QDir root(QDir::fromNativeSeparators(temp));
    frameworks = root.filePath("framework");
    if (!root.mkpath(".")) {
        fail(tr("Could not create output APK file."), Path::display(temp));
        return;
    }
    work.reset(new QTemporaryDir(root.filePath("pack-XXXXXX")));
    if (!work->isValid()) {
        fail(tr("Could not create output APK file."), work->errorString());
        return;
    }

    emit loading(20, tr("Saving PNG icons..."));
    if (cancelled) return;
    QString failedPath;
    if (!apk->saveIcons(&failedPath, &checkpoint)) {
        fail(tr("Could not save icon changes."), Path::display(failedPath));
        return;
    }
    stagedIcons = &apk->iconsModel;

    const QString contents = apk->getContentsPath();
    QDir metadata(contents + "/META-INF");
    if (metadata.exists() && !metadata.removeRecursively()) {
        fail(tr("Could not remove old signature files."), Path::display(metadata.path()));
        return;
    }
    emit loading(30, tr("Saving string resources..."));
    if (cancelled) return;
    if (!apk->saveTitles(&failedPath)) {
        fail(tr("Could not save string resources."), Path::display(failedPath));
        return;
    }
    removeAndroidManifestAttributes(contents + "/AndroidManifest.xml",
                                    { "zygotePreloadNativeLib", "nativeService" },
                                    "pre-build compatibility cleanup");

    // v2/v3 signatures must be applied after alignment. Check the final bytes
    // for both signing workflows, never an intermediate package.
    steps << Build;
    if (apk->getSign() && !apk->getApksigner()) steps << Sign;
    if (apk->getZipalign()) steps << Align;
    if (apk->getSign() && apk->getApksigner()) steps << Sign;
    if (apk->getSign()) steps << VerifySignature;
    if (apk->getZipalign()) steps << VerifyAlignment;
    runNext();
}

QString Packer::reset()
{
    writeTimer.stop();
    process.setProcessEnvironment(QProcessEnvironment());
    output.reset();
    work.reset();
    steps.clear();
    packagePath.clear();
    // Cancellation may finish asynchronously after the APK window has closed.
    QString failedPath;
    if (stagedIcons && !apk->rollbackIcons(checkpoint, &failedPath))
        qCritical().noquote() << "Could not roll back packed icons:" << Path::display(failedPath);
    stagedIcons.clear();
    checkpoint = {};
    apk = nullptr;
    return failedPath;
}

void Packer::fail(const QString &message, const QString &details)
{
    qWarning().noquote() << message << Path::display(outputPath);
    const auto conflict = reset();
    emit error(message, conflict.isEmpty() ? details : details + "\n" + tr("Could not save icon changes.")
               + "\n" + Path::display(conflict));
}

void Packer::cancel()
{
    if (!apk) return;
    cancelled = true;
    qDebug() << "Packing cancelled by user.";
    if (process.state() == QProcess::NotRunning) reset();
    else process.kill();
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

void Packer::runNext()
{
    if (steps.isEmpty()) {
        output.reset(new OutputFile(packagePath, outputPath));
        writeTimer.start(0);
        emit loading(95, tr("Saving APK..."));
        return;
    }

    QString program = getJavaPath(JRE);
    if (program.isEmpty()) program = "java";
    QStringList args;
    const QString signer = Path::Data::shared() + "signer/apksigner.jar";
    const QString zipalign = QStandardPaths::findExecutable("zipalign", { Path::App::dir() });
    nextPath.clear();
    short progress = 0;
    QString label;
    auto environment = QProcessEnvironment::systemEnvironment();
    switch (steps.first()) {
    case Build:
        stepName = "Apktool";
        label = tr("Packing APK...");
        progress = 40;
        nextPath = work->filePath(retriedMissingManifestAttributes ? "rebuilt.apk" : "built.apk");
        args << "-jar" << QDir::fromNativeSeparators(apk->getApktool()) << "b" << apk->getContentsPath()
             << "-f" << "-o" << nextPath << "-p" << frameworks;
        break;
    case Align:
    case VerifyAlignment:
        program = zipalign.isEmpty() ? "zipalign" : zipalign;
        if (steps.first() == Align) {
            stepName = "zipalign";
            label = tr("Optimizing APK...");
            progress = apk->getApksigner() ? 60 : 80;
            nextPath = work->filePath("aligned.apk");
            args << "-f" << "4" << packagePath << nextPath;
        } else {
            stepName = "zipalign -c";
            label = tr("Checking APK alignment...");
            progress = 90;
            args << "-c" << "4" << packagePath;
        }
        break;
    case Sign:
        progress = apk->getApksigner() ? 80 : 60;
        label = tr("Signing APK...");
        nextPath = work->filePath("signed.apk");
        if (apk->getKeystore()) {
            environment.insert("AIE_STORE_PASSWORD", apk->getPassKeystore());
            environment.insert("AIE_KEY_PASSWORD", apk->getPassAlias());
        }
        if (apk->getApksigner()) {
            stepName = "apksigner";
            args << "-jar" << signer << "sign" << "--v1-signing-enabled" << "true"
                 << "--v2-signing-enabled" << "true" << "--v3-signing-enabled" << "true";
            if (apk->getKeystore()) {
                args << "--ks" << apk->getFileKeystore() << "--ks-key-alias" << apk->getAlias()
                     << "--ks-pass" << "env:AIE_STORE_PASSWORD" << "--key-pass" << "env:AIE_KEY_PASSWORD";
            } else {
                args << "--key" << apk->getFilePk8() << "--cert" << apk->getFilePem();
            }
            args << "--out" << nextPath << packagePath;
        } else if (apk->getKeystore()) {
            program = stepName = "jarsigner";
            args << "-keystore" << apk->getFileKeystore()
                 << "-storepass:env" << "AIE_STORE_PASSWORD" << "-keypass:env" << "AIE_KEY_PASSWORD"
                 << "-signedjar" << nextPath << packagePath << apk->getAlias();
        } else {
            stepName = "signapk";
            args << "-jar" << Path::Data::shared() + "signer/signapk.jar"
                 << apk->getFilePem() << apk->getFilePk8() << packagePath << nextPath;
        }
        break;
    case VerifySignature:
        stepName = "apksigner verify";
        label = tr("Verifying APK signature...");
        progress = 85;
        args << "-jar" << signer << "verify" << packagePath;
        break;
    }

    qDebug().noquote() << "Packing:" << stepName;
    emit loading(progress, label);
    if (cancelled) return;
    process.setProcessEnvironment(environment);
    process.start(program, args);
}

void Packer::toolFinished(int code, QProcess::ExitStatus status)
{
    const QByteArray stderrBytes = process.readAllStandardError();
    const QByteArray stdoutBytes = process.readAllStandardOutput();
    if (cancelled) {
        reset();
        return;
    }
    if (status != QProcess::NormalExit || code != 0) {
        const QString errorText = QString::fromUtf8(stderrBytes.isEmpty() ? stdoutBytes : stderrBytes)
                                      .replace("\r\n", "\n").trimmed();
        if (steps.first() == Build && status == QProcess::NormalExit && !retriedMissingManifestAttributes
                && removeMissingAndroidManifestAttributes(apk->getContentsPath() + "/AndroidManifest.xml", errorText)) {
            retriedMissingManifestAttributes = true;
            qDebug() << "Retrying Apktool build after removing unsupported Android manifest attributes.";
            runNext();
            return;
        }
        qWarning().noquote() << stepName << "exit code:" << code;
        const bool legacySigner = (steps.first() == VerifySignature || steps.first() == Sign)
                                  && !apk->getApksigner();
        const QString message = legacySigner
            ? tr("%1 failed. APK was not saved. Select apksigner in Repacking and try again.").arg(stepName)
            : tr("%1 failed. APK was not saved.").arg(stepName);
        fail(message, errorText.isEmpty() ? process.errorString() : errorText);
        return;
    }

    if (!nextPath.isEmpty()) {
        if (!OutputFile::isPackage(nextPath)) {
            fail(tr("%1 did not produce a valid APK.").arg(stepName), Path::display(nextPath));
            return;
        }
        if (!packagePath.isEmpty()) QFile::remove(packagePath);
        packagePath = nextPath;
    }
    steps.removeFirst();
    runNext();
}

void Packer::writeNext()
{
    switch (output->writeNext()) {
    case OutputFile::More:
        return;
    case OutputFile::Failed:
        fail(tr("Could not create output APK file."), Path::display(outputPath) + "\n" + output->errorString());
        return;
    case OutputFile::Saved:
        break;
    }

    auto *saved = apk;
    saved->setFilePath(outputPath);
    stagedIcons.clear();
    reset();
    emit loading(100, tr("APK successfully packed!"));
    qDebug() << "Done.\n";
    emit packed(saved, tr("APK successfully packed!"));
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
