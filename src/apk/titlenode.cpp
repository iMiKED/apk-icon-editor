#include "titlenode.h"
#include <QDomDocument>
#include <QFile>
#include <QSaveFile>

String::String(const QString &filename, const QString &key, const QString &value)
    : filename(filename), key(key), value(value), modified(false)
{
}

void String::setValue(const QString &value)
{
    this->value = value;
    modified = true;
}

QString String::getValue() const
{
    return value;
}

QString String::getFilePath() const
{
    return filename;
}

bool String::wasModified() const
{
    return modified;
}

bool String::save() const
{
    // Load the full document only for edited titles and keep unrelated entries.
    QFile input(filename);
    QDomDocument document;
    if (!input.open(QIODevice::ReadOnly) || !document.setContent(&input)) return false;
    input.close();
    auto node = document.documentElement().firstChildElement("string");
    while (!node.isNull() && node.attribute("name") != key) node = node.nextSiblingElement("string");
    if (node.isNull()) return false;
    if (node.firstChild().isNull()) node.appendChild(document.createTextNode(value));
    else node.firstChild().setNodeValue(value);
    QSaveFile xml(filename);
    const QByteArray bytes = document.toByteArray(4);
    return xml.open(QIODevice::WriteOnly) && xml.write(bytes) == bytes.size() && xml.commit();
}
