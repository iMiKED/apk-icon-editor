#include "titlenode.h"
#include <QSaveFile>

String::String(const QString &filename, const QDomNode &node)
{
    this->filename = filename;
    this->node = node;
    this->document = node.ownerDocument();
    modified = false;
}

void String::setValue(const QString &value)
{
    node.firstChild().setNodeValue(value);
    modified = true;
}

QString String::getValue() const
{
    return node.firstChild().nodeValue();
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
    QSaveFile xml(filename);
    const QByteArray bytes = document.toByteArray(4);
    return xml.open(QIODevice::WriteOnly) && xml.write(bytes) == bytes.size() && xml.commit();
}
