#include "iconfiles.h"
#include "icon.h"
#include "globals.h"
#include <QBuffer>
#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <QSaveFile>

static bool readFile(const QString &path, QByteArray &bytes)
{
    QFile file(path);
    if (!file.open(QFile::ReadOnly)) return false;
    bytes = file.readAll();
    return file.error() == QFile::NoError;
}

static bool writeFile(const QString &path, const QByteArray &bytes)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QSaveFile file(path);
    return file.open(QFile::WriteOnly) && file.write(bytes) == bytes.size() && file.commit();
}

static bool restoreOriginal(const QString &path, const IconFiles::Edit &edit)
{
    return edit.generated ? QFile::remove(path) : writeFile(path, edit.original);
}

bool IconFiles::fail(const QString &path)
{
    if (failedPath) *failedPath = path;
    return false;
}

bool IconFiles::prepare(const QString &path, bool generated)
{
    if (path.isEmpty()) return fail(path);
    if (pending.contains(path)) return pending.value(path).generated == generated || fail(path);
    if (history.contains(path)) {
        if (history.value(path).generated != generated) return fail(path);
        pending.insert(path, history.value(path));
        return true;
    }
    QByteArray original;
    const QFileInfo target(path);
    if (target.isSymLink() || (generated ? target.exists() : !readFile(path, original))) return fail(path);
    pending.insert(path, { original, {}, generated });
    return true;
}

bool IconFiles::stageImage(const QString &path, const QPixmap &image, bool generated)
{
    if (image.isNull()) return fail(path);
    if (!prepare(path, generated)) return false;
    // Missing densities can resolve to the same bitmap (e.g. TVDPI and HDPI).
    if (widths.value(path) >= image.width()) return true;
    QByteArray bytes;
    QBuffer buffer(&bytes);
    QByteArray format = QFileInfo(path).suffix().toLatin1();
    if (format.isEmpty()) format = "PNG";
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, format.constData(), generated ? -1 : 100))
        return fail(path);
    pending[path].applied = bytes;
    widths.insert(path, image.width());
    return true;
}

bool IconFiles::stageXml(const Icon &icon)
{
    const QString path = icon.getAdaptiveXmlPath();
    if (pending.contains(path)) return true;
    if (!prepare(path, false)) return false;
    Edit &edit = pending[path];
    edit.applied = icon.patchedAdaptiveXml(edit.original);
    return !edit.applied.isEmpty() || fail(path);
}

bool IconFiles::commit(const std::function<bool()> &saveManifest)
{
    // Never overwrite or remove a file edited outside the current session.
    for (auto it = history.cbegin(); it != history.cend(); ++it) {
        QByteArray current;
        if (QFileInfo(it.key()).isSymLink() || !readFile(it.key(), current) || current != it->applied)
            return fail(it.key());
    }

    QStringList written;
    const auto rollback = [&]() {
        for (auto it = written.crbegin(); it != written.crend(); ++it) {
            const QString &path = *it;
            const auto prior = history.constFind(path);
            const bool restored = prior != history.cend() ? writeFile(path, prior->applied)
                                                           : restoreOriginal(path, pending.value(path));
            if (!restored) qCritical().noquote() << "Could not roll back icon file:" << Path::display(path);
        }
    };
    // Install new layers before changing XML. Restore obsolete targets from
    // their original bytes; only files created by this session may be deleted.
    QStringList images, bindings;
    for (auto it = pending.cbegin(); it != pending.cend(); ++it) {
        if (history.contains(it.key()) && history.value(it.key()).applied == it->applied) continue;
        if (widths.contains(it.key())) images << it.key();
        else bindings << it.key();
    }
    for (const QString &path : images + bindings) {
        if (!writeFile(path, pending.value(path).applied)) {
            rollback();
            return fail(path);
        }
        written << path;
    }
    for (auto it = history.cbegin(); it != history.cend(); ++it) {
        if (pending.contains(it.key())) continue;
        if (!restoreOriginal(it.key(), it.value())) {
            rollback();
            return fail(it.key());
        }
        written << it.key();
    }
    if (!saveManifest()) {
        rollback();
        return false;
    }
    history = pending;
    return true;
}
