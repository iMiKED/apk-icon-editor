#ifndef RESOURCERESOLVER_H
#define RESOURCERESOLVER_H

#include "icon.h"
#include "resourceref.h"
#include <QColor>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QStringList>

class ResourceResolver
{
public:
    struct Candidate {
        QString filePath;
        QString dirName;
        QStringList qualifiers;
        QString extension;
        Icon::Type type = Icon::Unknown;
        bool isBitmap = false;
        bool isXml = false;
    };

    struct Value {
        QString filePath;
        QColor color;
        bool found = false;
        bool isBitmap = false;
        bool isXml = false;
        Icon::Type type = Icon::Unknown;
    };

    struct ColorCandidate {
        QColor color;
        QStringList qualifiers;
        QString filePath;
    };

    struct AliasCandidate {
        QString value;
        QStringList qualifiers;
        QString filePath;
    };

    explicit ResourceResolver(const QString &contentsPath, const QStringList &extraContentsPaths = QStringList());

    QList<Candidate> candidates(const ResourceRef &ref, Icon::Type preferredType = Icon::Unknown) const;
    QList<Candidate> bitmapCandidatesByName(const QString &name) const;
    bool hasDrawable(const QString &name) const;
    void resetSplitUsage() const { usedSplit = false; }
    bool usedSplitResources() const { return usedSplit; }
    Value resolveBest(const ResourceRef &ref, Icon::Type preferredType) const;
    Value resolveXml(const ResourceRef &ref) const;
    Value resolveBitmap(const ResourceRef &ref, Icon::Type preferredType) const;
    Value resolveColor(const ResourceRef &ref) const;
    ResourceRef resolveAlias(const ResourceRef &ref, Icon::Type preferredType = Icon::Unknown, int depth = 0) const;

    static bool isBitmapExtension(const QString &extension);
    static Icon::Type typeFromQualifiers(const QStringList &qualifiers);
    static QString qualifierForType(Icon::Type type);

private:
    void loadValues();
    void trackResource(const QString &path) const;
    void loadResourceTableAliases();
    void parseValuesFile(const QString &filePath);
    QList<Candidate> fileCandidates(const ResourceRef &ref) const;
    QList<ColorCandidate> colorCandidates(const ResourceRef &ref) const;
    QList<AliasCandidate> aliasCandidates(const ResourceRef &ref) const;
    int score(const Candidate &candidate, Icon::Type preferredType) const;
    int xmlScore(const Candidate &candidate) const;
    int valueScore(const QStringList &qualifiers, Icon::Type preferredType = Icon::Unknown) const;
    int qualifierPenalty(const QStringList &qualifiers) const;
    int rankForType(Icon::Type type) const;
    QString sourceLabelForPath(const QString &filePath) const;
    void logFileResolution(const ResourceRef &ref, const QString &kind, const QList<Candidate> &candidates, const Candidate &selected, Icon::Type preferredType) const;
    void logValueResolution(const ResourceRef &ref, const QString &kind, const QStringList &candidates, const QString &selected) const;
    void logUnsupportedRef(const ResourceRef &ref, const QString &context) const;

    QString contentsPath;
    QStringList contentsPaths;
    QMap<QString, QList<ColorCandidate> > colors;
    QMap<QString, QList<AliasCandidate> > aliases;
    QMap<QString, QList<Candidate> > tableFiles;
    QSet<QString> declaredDrawables;
    mutable QHash<QString, QList<Candidate>> fileCache;
    mutable QSet<QString> loggedUnsupportedRefs;
    mutable bool usedSplit = false;
};

#endif // RESOURCERESOLVER_H
