#include "titlenode.h"
#include "packfiles.h"
#include <QDomDocument>

String::String(const QString &filename, const QString &key, const QString &value)
    : filename(filename), key(key), value(value), savedValue(value)
{
}

void String::setValue(const QString &value)
{
    this->value = value;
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
    return value != savedValue;
}

bool String::stage(Apk::PackFiles &files) const
{
    // Load the full document only for edited titles and keep unrelated entries.
    QByteArray input;
    QDomDocument document;
    if (!files.read(filename, input) || !document.setContent(input)) return false;
    auto node = document.documentElement().firstChildElement("string");
    while (!node.isNull() && node.attribute("name") != key) node = node.nextSiblingElement("string");
    if (node.isNull() || node.text() != savedValue || !node.firstChildElement().isNull()) return false;
    while (!node.firstChild().isNull()) node.removeChild(node.firstChild());
    node.appendChild(document.createTextNode(value));
    return files.replace(filename, input, document.toByteArray(4));
}
