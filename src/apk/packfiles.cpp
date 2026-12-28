#include "packfiles.h"
#include <QDir>
#include <QDomDocument>
#include <QFileInfo>
#include <QSaveFile>

namespace {

bool readBytes(const QString &path, QByteArray &bytes)
{
    const QFileInfo info(path);
    QFile input(path);
    if (info.isSymLink() || !info.isFile() || !input.open(QFile::ReadOnly)) return false;
    bytes = input.readAll();
    return input.error() == QFile::NoError;
}

bool writeIfUnchanged(const QString &path, const QByteArray &expected, const QByteArray &replacement)
{
    QSaveFile output(path);
    QByteArray current;
    return output.open(QIODevice::WriteOnly)
        && output.write(replacement) == replacement.size()
        && readBytes(path, current) && current == expected && output.commit();
}

}

bool Apk::PackFiles::read(const QString &path, QByteArray &bytes) const
{
    const auto edit = edits.constFind(path);
    if (checking() && edit != edits.cend()) {
        bytes = edit->after;
        return true;
    }
    return readBytes(path, bytes) && (edit == edits.cend() || bytes == edit->after);
}

bool Apk::PackFiles::replace(const QString &path, const QByteArray &before, const QByteArray &after)
{
    auto edit = edits.find(path);
    if (edit != edits.end() && edit->after != before) return false;
    if (before != after && !checking() && !writeIfUnchanged(path, before, after)) return false;
    // Launcher bindings and both compatibility passes can touch the same XML.
    if (edit == edits.end()) edits.insert(path, {before, after});
    else edit->after = after;
    return true;
}

QByteArray Apk::PackFiles::applied(const QString &path) const
{
    return edits.value(path).after;
}

bool Apk::PackFiles::recoverManifest(const QString &path) const
{
    const auto backup = path + ".orig";
    QByteArray saved, current;
    if (!readBytes(backup, saved) || saved != applied(path) || !readBytes(path, current)) return false;
    if (current == saved) return QFile::remove(backup);

    // On a failed link Apktool can leave two kinds of @string substitutions
    // in the manifest. Reproduce only those changes, never assume that the
    // mere presence of .orig makes an unrelated external edit safe to undo.
    QDomDocument expected, actual, strings;
    QFile values(QFileInfo(path).dir().filePath("res/values/strings.xml"));
    if (!expected.setContent(saved) || !actual.setContent(current)
            || !values.open(QFile::ReadOnly) || !strings.setContent(&values)) return false;
    QHash<QString, QString> names;
    for (auto node = strings.documentElement().firstChildElement("string"); !node.isNull();
         node = node.nextSiblingElement("string"))
        names.insert("@string/" + node.attribute("name"), node.text());
    bool expanded = false;
    const auto expand = [&](QDomElement node, const QString &key) {
        const auto value = names.constFind(node.attribute(key));
        if (value == names.cend()) return;
        node.setAttribute(key, *value);
        expanded = true;
    };
    const auto app = expected.documentElement().firstChildElement("application");
    for (auto node = app.firstChildElement(); !node.isNull(); node = node.nextSiblingElement()) {
        if (node.tagName() == "provider") expand(node, "android:authorities");
        if (node.tagName() != "activity") continue;
        for (auto filter = node.firstChildElement("intent-filter"); !filter.isNull(); filter = filter.nextSiblingElement("intent-filter"))
            for (auto data = filter.firstChildElement("data"); !data.isNull(); data = data.nextSiblingElement("data"))
                expand(data, "android:scheme");
    }
    // Ignore only the generated XML declaration and formatting.
    for (auto *doc : {&expected, &actual}) {
        if (doc->firstChild().isProcessingInstruction() && doc->firstChild().nodeName() == "xml")
            doc->removeChild(doc->firstChild());
    }
    return expanded && expected.toByteArray(0) == actual.toByteArray(0)
        && writeIfUnchanged(path, current, saved) && QFile::remove(backup);
}

QString Apk::PackFiles::conflict() const
{
    QByteArray current;
    for (auto it = edits.cbegin(); it != edits.cend(); ++it)
        if (!read(it.key(), current)) return it.key();
    return {};
}

QStringList Apk::PackFiles::rollback() const
{
    if (checking()) return {};
    QStringList failed;
    for (auto it = edits.cbegin(); it != edits.cend(); ++it) {
        QByteArray current;
        if (readBytes(it.key(), current)) {
            if (current == it->before) continue;
            if (current == it->after && writeIfUnchanged(it.key(), current, it->before)) continue;
        }
        failed << it.key();
    }
    return failed;
}
