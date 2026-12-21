#ifndef RESOURCEARSC_H
#define RESOURCEARSC_H

#include <QColor>
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

class ResourceArsc
{
public:
    struct Alias {
        QString key;
        QString value;
        QStringList qualifiers;
    };

    struct Color {
        QString key;
        QColor color;
        QStringList qualifiers;
    };

    struct File {
        QString key;
        QString path;
        QStringList qualifiers;
    };

    struct Table {
        QSet<QString> locales;
        QList<Alias> aliases;
        QList<Color> colors;
        QList<File> files;
    };

    static QString densityQualifier(quint16 density);
    static QString localeTag(const QStringList &qualifiers);
    static Table readTable(const QString &filePath);
    static QList<Alias> readReferenceAliases(const QString &filePath);
};

#endif // RESOURCEARSC_H
