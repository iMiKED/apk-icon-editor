#ifndef RESOURCERESOLVER_H
#define RESOURCERESOLVER_H

#include "icon.h"
#include "resourceref.h"
#include <QColor>
#include <QCache>
#include <QDomElement>
#include <QFileInfo>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QStringList>

struct ResourceConfiguration
{
    struct AndroidVersion {
        int api;
        const char *release;
    };
    static constexpr AndroidVersion versions[] = {
        {37, "17"}, {36, "16"}, {35, "15"}, {34, "14"}, {33, "13"},
        {32, "12L"}, {31, "12"}, {30, "11"}, {29, "10"}, {28, "9"},
        {27, "8.1"}, {26, "8.0"}, {25, "7.1"}, {24, "7.0"},
        {23, "6.0"}, {22, "5.1"}, {21, "5.0"}
    };
    static constexpr int highestApi = versions[0].api;
    int api = 0; // Zero keeps the editor's complete set of editable resources.
    bool night = false;
    bool isPreview() const { return api > 0; }
};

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

    explicit ResourceResolver(const QString &contentsPath, const QStringList &extraContentsPaths = {},
                              const QString &labelKey = {}, Qt::LayoutDirection direction = Qt::LayoutDirectionAuto,
                              ResourceConfiguration configuration = {});

    QDomElement xmlRoot(const QString &path) const;
    QImage image(const QString &path) const;
    Qt::LayoutDirection layoutDirection() const;
    const QList<QPair<QString, QString>> &titles() const { return appTitles; }
    const QStringList &baseBitmaps() const { return bitmaps; }
    QString arrayFile(const QString &name) const { return arrayFiles.value(name); }

    QList<Candidate> candidates(const ResourceRef &ref, Icon::Type preferredType = Icon::Unknown) const;
    QList<Candidate> bitmapCandidatesByName(const QString &name) const;
    QList<Candidate> bitmapVariants(const ResourceRef &ref) const;
    bool hasDrawable(const QString &name) const;
    void resetSplitUsage() const { usedSplit = false; }
    bool usedSplitResources() const { return usedSplit; }
    void setTheme(const QString &style) { theme = style; }
    QString styledAttribute(const QDomElement &node, const QString &name, Icon::Type type) const;
    Value resolveBest(const ResourceRef &ref, Icon::Type preferredType) const;
    Value resolveXml(const ResourceRef &ref, Icon::Type preferredType = Icon::Unknown) const;
    Value resolveBitmap(const ResourceRef &ref, Icon::Type preferredType) const;
    Value resolveColor(const ResourceRef &ref, Icon::Type preferredType = Icon::Unknown) const;
    ResourceRef resolveAlias(const ResourceRef &ref, Icon::Type preferredType = Icon::Unknown,
                             bool *viaTheme = nullptr) const;

    static bool isBitmapExtension(const QString &extension);
    static Icon::Type typeFromQualifiers(const QStringList &qualifiers);
    static QString qualifierForType(Icon::Type type);

private:
    struct Style {
        QString filePath;
        QStringList qualifiers;
        QString parent;
        QHash<QString, QString> items;
    };
    void loadStyles() const;
    QString styleItem(QString style, const QString &name, Icon::Type type) const;
    QString bestAlias(const ResourceRef &ref, Icon::Type type) const;
    Value colorValue(const ResourceRef &ref, Icon::Type type) const;
    static QColor literalColor(QString text);
    void indexResources(const QString &labelKey);
    void trackResource(const QString &path) const;
    void loadResourceTableAliases();
    void parseValuesFile(const QString &filePath, const QString &labelKey);
    QList<Candidate> fileCandidates(const ResourceRef &ref) const;
    QList<ColorCandidate> colorCandidates(const ResourceRef &ref) const;
    QList<AliasCandidate> aliasCandidates(const ResourceRef &ref) const;
    enum class FileKind { Xml, Bitmap, Drawable };
    Value resolveFile(const ResourceRef &ref, Icon::Type preferredType, FileKind kind) const;
    int score(const Candidate &candidate, Icon::Type preferredType) const;
    int valueScore(const QStringList &qualifiers, Icon::Type preferredType = Icon::Unknown) const;
    int qualifierPenalty(const QStringList &qualifiers) const;
    bool compatible(const QStringList &qualifiers) const;
    int rankForType(Icon::Type type) const;
    QString sourceLabelForPath(const QString &filePath) const;
    void logFileResolution(const ResourceRef &ref, const QString &kind, const QList<Candidate> &candidates, const Candidate &selected, Icon::Type preferredType) const;
    void logValueResolution(const ResourceRef &ref, const QString &kind, const QStringList &candidates, const QString &selected) const;
    void logUnsupportedRef(const ResourceRef &ref, const QString &context) const;

    QString contentsPath;
    QStringList contentsPaths;
    Qt::LayoutDirection direction;
    const ResourceConfiguration configuration;
    QString theme;
    QStringList styleFiles;
    mutable bool stylesLoaded = false;
    mutable QHash<QString, QList<Style>> styles;
    QList<QPair<QString, QString>> appTitles;
    QStringList bitmaps;
    QHash<QString, QStringList> paths;
    mutable QCache<QString, QImage> images{32 * 1024};
    mutable QCache<QString, QDomDocument> documents{128};
    QMap<QString, QList<ColorCandidate> > colors;
    QMap<QString, QList<AliasCandidate> > aliases;
    QMap<QString, QList<Candidate> > tableFiles;
    QSet<QString> declaredDrawables;
    QHash<QString, QString> arrayFiles;
    QHash<QString, int> arrayScores;
    mutable QHash<QString, QList<Candidate>> fileCache;
    mutable QSet<QString> loggedUnsupportedRefs;
    mutable bool usedSplit = false;
};

#endif // RESOURCERESOLVER_H
