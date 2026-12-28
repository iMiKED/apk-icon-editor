#include "iconfiles.h"
#include "icon.h"
#include "globals.h"
#include <QBuffer>
#include <QDebug>
#include <QDir>
#include <QDomDocument>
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

static bool applyEdit(const QString &path, const IconFiles::Edit &edit)
{
    return edit.removed ? QFile::remove(path) : writeFile(path, edit.applied);
}

bool IconFiles::fail(const QString &path)
{
    if (failedPath) *failedPath = path;
    return false;
}

bool IconFiles::prepare(const QString &path, bool generated)
{
    if (path.isEmpty()) return fail(path);
    if (pending.contains(path))
        return (!pending.value(path).removed && pending.value(path).generated == generated) || fail(path);
    const QFileInfo target(path);
    // AAPT2 identifies resources by name, not extension. A new PNG must not
    // collide with an existing WebP or XML in the same configuration.
    if (generated) {
        const auto dir = target.dir();
        const auto name = target.completeBaseName();
        for (const auto &other : dir.entryList({name, name + ".*"}, QDir::Files)) {
            if (other != target.fileName() && (QFileInfo(other).completeBaseName() == name || other == name + ".9.png"))
                return fail(dir.filePath(other));
        }
    }
    if (history.contains(path)) {
        if (history.value(path).generated != generated) return fail(path);
        pending.insert(path, { history.value(path).original, {}, generated });
        return true;
    }
    QByteArray original;
    if (target.isSymLink() || (generated ? target.exists() : !readFile(path, original))) return fail(path);
    pending.insert(path, { original, {}, generated });
    return true;
}

bool IconFiles::matchesBitmap(const QString &path, const QPixmap &original)
{
    // After the first pack, commit() compares file bytes with the last successful write.
    if (original.isNull() || history.contains(path)) return true;
    const auto pixels = QImage::fromData(pending.value(path).original);
    return pixels.convertToFormat(QImage::Format_ARGB32_Premultiplied)
            == original.toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied) || fail(path);
}

bool IconFiles::stageRemoval(const QString &path, const QByteArray &expected, const QPixmap &original)
{
    if (pending.contains(path) || expected.isEmpty() || !prepare(path, false)) return fail(path);
    if (!matchesBitmap(path, original)) return false;
    auto &edit = pending[path];
    if ((history.contains(path) ? history.value(path).applied : edit.original) != expected) return fail(path);
    edit.removed = true;
    return true;
}

bool IconFiles::stageImage(const QString &path, const QPixmap &image, bool generated, const QPixmap &original)
{
    if (image.isNull()) return fail(path);
    if (!prepare(path, generated) || !matchesBitmap(path, original)) return false;
    // Missing densities can resolve to the same bitmap (e.g. TVDPI and HDPI).
    if (!generated && widths.value(path) >= image.width()) return true;
    QByteArray bytes;
    QBuffer buffer(&bytes);
    QByteArray format = QFileInfo(path).suffix().toLatin1();
    if (format.isEmpty()) format = "PNG";
    if (!buffer.open(QIODevice::WriteOnly) || !image.save(&buffer, format.constData(), generated ? -1 : 100))
        return fail(path);
    if (generated && widths.contains(path) && pending.value(path).applied != bytes) return fail(path);
    pending[path].applied = bytes;
    widths.insert(path, image.width());
    return true;
}

bool IconFiles::stageXml(const Icon &icon, bool writeForeground)
{
    const QString path = icon.getAdaptiveDescriptor().writePath();
    const bool copy = path != icon.getAdaptiveXmlPath();
    if (!prepare(path, copy)) return false;
    Edit &edit = pending[path];
    QByteArray source = edit.original;
    const auto &original = icon.getAdaptiveDescriptor().originalXml;
    if (copy && !readFile(icon.getAdaptiveXmlPath(), source)) return fail(icon.getAdaptiveXmlPath());
    if (source != original) return fail(icon.getAdaptiveXmlPath());
    // Densities sharing one XML must agree on every layer, regardless of iteration order.
    const QByteArray patched = icon.patchedAdaptiveXml(source, writeForeground);
    if (patched.isEmpty() || (!edit.applied.isEmpty() && edit.applied != patched)) return fail(path);
    edit.applied = patched;
    return true;
}

bool IconFiles::stageDay(const Icon &icon)
{
    const auto &day = icon.calendarDay();
    const QString ref = icon.drawableReplacement();
    if (ref.isEmpty() || day.arrays.isEmpty()) return fail(icon.getFilename());
    if (stagedDays.contains(ref)) return true;

    // Rebuild each values file from the original plus this save's edits only.
    for (auto it = day.arrays.cbegin(); it != day.arrays.cend(); ++it) {
        const QString path = it.value();
        if (!prepare(path, false)) return false;
        auto &edit = pending[path];
        QDomDocument doc;
        if (!doc.setContent(edit.applied.isEmpty() ? edit.original : edit.applied)) return fail(path);
        auto array = doc.documentElement().firstChildElement("array");
        while (!array.isNull() && array.attribute("name") != it.key()) array = array.nextSiblingElement("array");
        auto item = array.firstChildElement("item");
        for (int i = 1; i < day.number; ++i) item = item.nextSiblingElement("item");
        if (!item.firstChild().isText() || !item.firstChild().nextSibling().isNull()
                || item.text().trimmed() != icon.getResourceRef()) return fail(path);
        item.firstChild().setNodeValue(ref);
        edit.applied = doc.toByteArray(4);
    }
    stagedDays.insert(ref);
    return true;
}

bool IconFiles::restore(const History &previous, const std::function<bool()> &restoreManifest)
{
    pending = previous;
    return commit(restoreManifest);
}

bool IconFiles::commit(const std::function<bool()> &saveManifest)
{
    // Never overwrite or remove a file edited outside the current session.
    for (auto it = history.cbegin(); it != history.cend(); ++it) {
        QByteArray current;
        const QFileInfo target(it.key());
        if (target.isSymLink() || (it->removed ? target.exists() : !readFile(it.key(), current) || current != it->applied))
            return fail(it.key());
    }

    // A previous save may have released a target that a rollback now needs again.
    for (auto it = pending.cbegin(); it != pending.cend(); ++it) {
        if (history.contains(it.key())) continue;
        const QFileInfo target(it.key());
        QByteArray current;
        if (target.isSymLink() || (it->generated ? target.exists()
                : !readFile(it.key(), current) || current != it->original)) return fail(it.key());
    }

    if (checking()) return saveManifest();
    QStringList written;
    const auto rollback = [&]() {
        for (auto it = written.crbegin(); it != written.crend(); ++it) {
            const QString &path = *it;
            const auto prior = history.constFind(path);
            const bool restored = prior != history.cend() ? applyEdit(path, prior.value())
                                                           : restoreOriginal(path, pending.value(path));
            if (!restored) qCritical().noquote() << "Could not roll back icon file:" << Path::display(path);
        }
    };
    // Install new layers before changing XML. Restore obsolete targets from
    // their original bytes; only files created by this session may be deleted.
    QStringList images, bindings;
    for (auto it = pending.cbegin(); it != pending.cend(); ++it) {
        if (history.contains(it.key()) && history.value(it.key()).applied == it->applied) continue;
        if (it.key().endsWith(".xml", Qt::CaseInsensitive)) bindings << it.key();
        else images << it.key();
    }
    for (const QString &path : images + bindings) {
        if (!applyEdit(path, pending.value(path))) {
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
