#include "apkpacker.h"
#include "globals.h"
#include <QDebug>
#include <QDir>
#include <QRegularExpression>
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

QString Packer::adaptiveSdkMessage(int minimum)
{
    return tr("Minimum SDK is %1. This APK contains adaptive icons that require API 26 or higher.").arg(minimum);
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
    staged = &apk->iconsModel;

    const QString contents = apk->getContentsPath();
    manifestPath = contents + "/AndroidManifest.xml";
    const QFileInfo metadata(contents + "/META-INF");
    if (metadata.exists() || metadata.isSymLink()) {
        if (metadata.isSymLink() || !metadata.isDir()
                || !QDir().rename(metadata.filePath(), work->filePath("META-INF"))) {
            fail(tr("Could not remove old signature files."), Path::display(metadata.filePath()));
            return;
        }
        signatureDir = metadata.filePath();
    }
    emit loading(30, tr("Saving string resources..."));
    if (cancelled) return;
    if (!apk->stageVersion(checkpoint.metadata)) {
        fail(tr("Could not save APK properties. Check for external changes."), Path::display(contents + "/apktool.yml"));
        return;
    }
    if (!apk->titlesModel.stage(checkpoint.metadata, &failedPath)) {
        fail(tr("Could not save string resources."), Path::display(failedPath));
        return;
    }
    if (!cleanManifest(compatibilityAttributes(), "pre-build compatibility cleanup", false)) {
        fail(tr("Could not save APK properties. Check for external changes."), Path::display(manifestPath));
        return;
    }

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
    steps.clear();
    packagePath.clear();
    QStringList conflicts;
    // Cancellation may finish asynchronously after the APK window has closed.
    if (staged) {
        const auto backup = finishManifestBuild();
        if (!backup.isEmpty()) conflicts << backup;
        conflicts << checkpoint.metadata.rollback();
        QString failedPath;
        if (!apk->rollbackIcons(checkpoint, &failedPath)) conflicts << failedPath;
        if (!signatureDir.isEmpty() && !QDir().rename(work->filePath("META-INF"), signatureDir)) {
            // A new directory may have appeared while Apktool was running.
            work->setAutoRemove(false);
            conflicts << signatureDir << work->filePath("META-INF");
        }
    }
    staged.clear();
    signatureDir.clear();
    building = false;
    work.reset();
    checkpoint = {};
    apk = nullptr;
    conflicts.removeDuplicates();
    if (conflicts.isEmpty()) return {};
    for (auto &path : conflicts) path = Path::display(path);
    const auto details = conflicts.join('\n');
    qCritical().noquote() << "Could not restore working files:" << details;
    if (cancelled) emit error(tr("Some working files could not be restored."), details);
    return details;
}

void Packer::fail(const QString &message, const QString &details)
{
    qWarning().noquote() << message << Path::display(outputPath);
    const auto conflict = reset();
    emit error(message, conflict.isEmpty() ? details : details + "\n" + tr("Some working files could not be restored.")
               + "\n" + conflict);
}

void Packer::cancel()
{
    if (!apk) return;
    cancelled = true;
    qDebug() << "Packing cancelled by user.";
    if (process.state() == QProcess::NotRunning) reset();
    else process.kill();
}

void Packer::runNext()
{
    if (steps.isEmpty()) {
        emit loading(95, tr("Saving APK..."));
        if (cancelled) return;
        const auto conflict = checkpoint.metadata.conflict();
        if (!conflict.isEmpty()) {
            fail(tr("Could not save APK properties. Check for external changes."), Path::display(conflict));
            return;
        }
        output.reset(new OutputFile(packagePath, outputPath));
        writeTimer.start(0);
        return;
    }

    QString program = getJavaPath(JRE);
    if (program.isEmpty()) program = "java";
    QStringList args;
    const QString signer = Path::Data::shared() + "signer/apksigner.jar";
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
        program = zipalignPath();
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
    if (steps.first() == Build) {
        const QFileInfo backup(manifestPath + ".orig");
        const auto conflict = checkpoint.metadata.conflict();
        if (!conflict.isEmpty() || backup.exists() || backup.isSymLink()) {
            fail(tr("Could not save APK properties. Check for external changes."),
                 Path::display(conflict.isEmpty() ? backup.filePath() : conflict));
            return;
        }
        building = true;
    }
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
    const auto backup = finishManifestBuild();
    if (!backup.isEmpty()) {
        fail(tr("Could not save APK properties. Check for external changes."), Path::display(backup));
        return;
    }
    if (status != QProcess::NormalExit || code != 0) {
        const QString errorText = QString::fromUtf8(stderrBytes.isEmpty() ? stdoutBytes : stderrBytes)
                                      .replace("\r\n", "\n").trimmed();
        if (steps.first() == Build && errorText.contains("<adaptive-icon> elements require a sdk version of at least 26",
                                                       Qt::CaseInsensitive)) {
            fail(adaptiveSdkMessage(apk->manifestModel.index(ManifestModel::MinimumSdk, 0).data().toInt()), errorText);
            return;
        }
        if (steps.first() == Build && status == QProcess::NormalExit && !retriedMissingManifestAttributes
                && removeMissingAndroidManifestAttributes(errorText)) {
            retriedMissingManifestAttributes = true;
            qDebug() << "Retrying Apktool build after removing unsupported Android manifest attributes.";
            runNext();
            return;
        }
        if (cancelled) return;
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
    saved->acceptPack(checkpoint);
    staged.clear();
    reset();
    emit loading(100, tr("APK successfully packed!"));
    qDebug() << "Done.\n";
    emit packed(saved, tr("APK successfully packed!"));
}

bool Packer::removeMissingAndroidManifestAttributes(const QString &errorText)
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
    return cleanManifest(names, "aapt2 missing-attribute retry", true);
}

bool Packer::cleanManifest(const QStringList &names, const QString &reason, bool requireMatch)
{
    if (names.isEmpty()) return false;
    QByteArray bytes;
    if (!checkpoint.metadata.read(manifestPath, bytes)) return false;
    QDomDocument doc;
    if (!doc.setContent(bytes)) return false;

    const auto removed = manifestAttributes(doc, names, true);
    if (removed.isEmpty()) return !requireMatch;
    // Only the first link can reveal additional attributes missing from this framework.
    if (requireMatch && confirmCleanup && !confirmCleanup(cleanupWarning(removed))) {
        cancel();
        return false;
    }
    if (!checkpoint.metadata.replace(manifestPath, bytes, doc.toByteArray(4))) return false;
    qDebug().noquote() << QString("Removed unsupported Android manifest attributes (%1): %2").arg(reason, removed.join(", "));
    return true;
}

QStringList Packer::manifestAttributes(QDomDocument &doc, const QStringList &names, bool remove)
{
    QStringList found;
    QList<QDomElement> nodes { doc.documentElement() };
    while (!nodes.isEmpty()) {
        auto element = nodes.takeLast();
        for (auto child = element.firstChildElement(); !child.isNull(); child = child.nextSiblingElement())
            nodes.append(child);
        for (const auto &name : names) {
            const auto key = "android:" + name;
            if (!element.hasAttribute(key)) continue;
            if (remove) element.removeAttribute(key);
            if (!found.contains(key)) found << key;
        }
    }
    return found;
}

QString Packer::finishManifestBuild()
{
    if (!building) return {};
    building = false;
    // Apktool normally moves this back itself. A failed link can leave the
    // backup behind. Only remove a backup created by this invocation.
    const QString path = manifestPath + ".orig";
    if (!QFileInfo::exists(path)) return {};
    return checkpoint.metadata.recoverManifest(manifestPath) ? QString() : path;
}
