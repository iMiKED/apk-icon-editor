#include "apkpacker.h"
#include "apkunpacker.h"
#include <QDir>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryFile>

namespace {

bool readable(const QString &path)
{
    QFile input(path);
    return !path.isEmpty() && QFileInfo(path).isFile() && input.open(QIODevice::ReadOnly) && input.size() > 0;
}

bool writableDirectory(const QString &path)
{
    // The packer creates the working subdirectory on demand.
    QFileInfo info(path);
    if (path.isEmpty()) return false;
    while (!info.exists()) {
        const auto parent = info.absolutePath();
        if (info.isSymLink() || parent == info.absoluteFilePath()) return false;
        info.setFile(parent);
    }
    if (!info.isDir()) return false;
    QTemporaryFile probe(QDir(info.absoluteFilePath()).filePath(".aie-XXXXXX"));
    return probe.open();
}

bool canSave(const QString &destination)
{
    const QFileInfo target(destination);
    if (destination.isEmpty() || target.isSymLink() || (target.exists() && !target.isFile())) return false;
    // Exercise the same atomic write as OutputFile. Never commit the probe.
    QSaveFile probe(destination);
    probe.setDirectWriteFallback(false);
    if (!probe.open(QIODevice::WriteOnly)) return false;
    probe.cancelWriting();
    return true;
}

QStringList rasterizedIcons(const IconsModel &icons)
{
    QStringList names;
    for (const auto &change : icons.changes()) {
        if (!change.icon) continue;
        const bool drawable = !change.before.redirected && change.after.redirected;
        const auto layer = change.after.layers.value(change.layer);
        if (!drawable && !(change.before.layers.value(change.layer).hasXml()
                           && layer.kind == LayerSource::Replacement && !layer.image.isNull())) continue;
        const auto ref = change.icon->getResourceRef();
        names << (ref.isEmpty() ? QFileInfo(change.path).fileName() : ref);
    }
    names.removeDuplicates();
    return names;
}

}

QString Apk::Packer::zipalignPath()
{
    const auto local = QStandardPaths::findExecutable("zipalign", { Path::App::dir() });
    return local.isEmpty() ? QStandardPaths::findExecutable("zipalign") : local;
}

QStringList Apk::Packer::compatibilityAttributes()
{
    return {"zygotePreloadNativeLib", "nativeService"};
}

QString Apk::Packer::cleanupWarning(const QStringList &names)
{
    return tr("Unsupported attributes will be removed from AndroidManifest.xml: %1").arg(names.join(", "));
}

Apk::Packer::Check Apk::Packer::preflight(File &file, const QString &temp, const QString &destination)
{
    Check result;
    QStringList missing;
    if (getJavaPath(JRE).isEmpty()) missing << "Java";
    if (!readable(file.getApktool())) missing << "Apktool";
    if (file.getZipalign() && zipalignPath().isEmpty()) missing << "zipalign";
    if (file.getSign()) {
        const auto signer = Path::Data::shared() + "signer/";
        // Even signapk and jarsigner builds use apksigner for verification.
        if (!readable(signer + "apksigner.jar")) missing << "apksigner.jar";
        if (!file.getApksigner()) {
            if (file.getKeystore()) {
                if (QStandardPaths::findExecutable("jarsigner").isEmpty()) missing << "jarsigner";
            } else if (!readable(signer + "signapk.jar")) missing << "signapk.jar";
        }
        QStringList keys;
        if (file.getKeystore()) {
            if (!readable(file.getFileKeystore())) keys << "KeyStore";
        } else {
            if (!readable(file.getFilePem())) keys << "PEM";
            if (!readable(file.getFilePk8())) keys << "PK8";
        }
        if (!keys.isEmpty()) result.errors << tr("Check the signing files in Key Manager: %1").arg(keys.join(", "));
    }
    if (!missing.isEmpty()) result.errors << tr("Missing or unavailable tools: %1").arg(missing.join(", "));

    const QDir root(file.getContentsPath());
    const auto parent = QFileInfo(destination).dir().canonicalPath();
    const auto relative = QDir(root.canonicalPath()).relativeFilePath(parent);
    if (!parent.isEmpty() && !QDir::isAbsolutePath(relative) && relative != ".." && !relative.startsWith("../"))
        result.errors << tr("Save the APK outside the decoded project. This folder is temporary.");
    else if (!canSave(destination))
        result.errors << tr("Cannot write the APK to: %1").arg(Path::display(destination));
    if (!writableDirectory(temp))
        result.errors << tr("Cannot write to the temporary folder: %1").arg(Path::display(temp));

    const auto &model = file.manifestModel;
    auto [paths, minimum, target] = file.checkResources();
    if (minimum < 0 || target < 0 || (!minimum && model.savedValue(ManifestModel::MinimumSdk).toInt())
            || (!target && model.savedValue(ManifestModel::TargetSdk).toInt()) || (target && minimum > target))
        result.errors << tr("Check Properties: Minimum SDK (%1) must not exceed Target SDK (%2). Both must be positive.")
                         .arg(minimum).arg(target);
    const auto conflict = file.adaptiveSdkConflict(minimum);
    if (!conflict.isEmpty()) result.errors << adaptiveSdkMessage(minimum) + "\n" + Path::display(conflict);
    if (file.getSign() && !file.getApksigner() && target >= 30)
        result.errors << tr("Select apksigner in Repacking to sign an APK targeting API 30 or higher.");

    const auto manifestPath = root.filePath("AndroidManifest.xml");
    const QFileInfo backup(manifestPath + ".orig");
    if (backup.exists() || backup.isSymLink()) paths << backup.filePath();
    const QFileInfo metadata(root.filePath("META-INF"));
    if (metadata.isSymLink() || (metadata.exists() && !metadata.isDir())) paths << metadata.filePath();
    QFile input(manifestPath);
    QDomDocument doc;
    if (!input.open(QIODevice::ReadOnly) || !doc.setContent(&input) || doc.documentElement().tagName() != "manifest") {
        paths << manifestPath;
    } else {
        const auto manifest = doc.documentElement();
        if (!file.splitPaths().isEmpty() || !manifest.attribute("split").isEmpty()
                || !manifest.firstChildElement("uses-split").isNull()
                || Unpacker::requestsSplitResources(manifest, root.path()))
            result.warnings << tr("Only the open APK will be packed. Other splits are read-only and may be required for installation.");
        const auto attributes = manifestAttributes(doc, compatibilityAttributes(), false);
        if (!attributes.isEmpty()) result.warnings << cleanupWarning(attributes);
    }
    paths.removeDuplicates();
    for (const auto &path : paths)
        result.errors << tr("Missing, changed or conflicting resource: %1").arg(Path::display(root.relativeFilePath(path)));
    const auto images = rasterizedIcons(file.iconsModel);
    if (!images.isEmpty())
        result.warnings << tr("PNG images will replace XML or vector artwork for: %1").arg(images.join(", "));
    return result;
}
