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
#include <optional>

struct ResourceConfiguration
{
    enum class Mode { Default, Day, Night };
    static constexpr int maxApi = 999;
    static QMap<int, QString> apiLevels(const QString &path);

    int api = 0; // No API ceiling. Other filters may still request a preview.
    Mode mode = Mode::Default;
    QString locale;
    Qt::LayoutDirection direction = Qt::LayoutDirectionAuto;
    bool isPreview() const
    {
        return api > 0 || mode != Mode::Default || !locale.isEmpty() || direction != Qt::LayoutDirectionAuto;
    }
    Qt::LayoutDirection effectiveDirection(Qt::LayoutDirection fallback) const;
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

    // Standalone VectorDrawable masks have no APK or layout to resolve against.
    ResourceResolver() : direction(Qt::LeftToRight), configuration{} {}
    explicit ResourceResolver(const QString &contentsPath, const QStringList &extraContentsPaths = {},
                              const QString &labelKey = {}, Qt::LayoutDirection direction = Qt::LayoutDirectionAuto,
                              ResourceConfiguration configuration = {});

    QDomElement xmlRoot(const QString &path, QByteArray *adaptiveSource = nullptr) const;
    QImage image(const QString &path) const;
    Qt::LayoutDirection layoutDirection() const;
    QStringList availableLocales() const;
    const QList<QPair<QString, QString>> &titles() const { return appTitles; }
    const QStringList &baseBitmaps() const { return bitmaps; }
    QString arrayFile(const QString &name) const { return arrayFiles.value(name); }

    QList<Candidate> candidates(const ResourceRef &ref, Icon::Type preferredType = Icon::Unknown) const;
    QList<Candidate> bitmapCandidatesByName(const QString &name) const;
    QList<Candidate> bitmapVariants(const ResourceRef &ref) const;
    bool hasDrawable(const QString &name) const;
    void resetSplitUsage() const { usedSplit = false; }
    bool usedSplitResources() const { return usedSplit; }
    void beginDiagnostics() const;
    ResourceDiagnostics takeDiagnostics() const;
    void unresolved(const QString &reference, const QString &detail = {}) const;
    ResourceDiagnostics bitmapDiagnostics(const ResourceRef &ref, const QString &path, Icon::Type type) const;
    void setTheme(const QString &style) {
        if (style != theme) previewIndex.reset();
        theme = style;
    }
    std::shared_ptr<const ResourceResolver> previewResources() const;
    QString styledAttribute(const QDomElement &node, const QString &name, Icon::Type type) const;
    Value resolveBest(const ResourceRef &ref, Icon::Type preferredType) const;
    Value resolveXml(const ResourceRef &ref, Icon::Type preferredType = Icon::Unknown) const;
    Value resolveBitmap(const ResourceRef &ref, Icon::Type preferredType) const;
    Value resolveColor(const ResourceRef &ref, Icon::Type preferredType = Icon::Unknown) const;
    ResourceRef resolveAlias(const ResourceRef &ref, Icon::Type preferredType = Icon::Unknown) const;

    static bool isBitmapExtension(const QString &extension);
    static int requiredApi(const QStringList &qualifiers);
    static Icon::Type typeFromQualifiers(const QStringList &qualifiers);
    static QString qualifierForType(Icon::Type type);

private:
    struct PreviewIndex {};
    ResourceResolver(const ResourceResolver &source, PreviewIndex);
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
    enum class FileKind { Xml, Bitmap, Drawable, Variant };
    Value resolveFile(const ResourceRef &ref, Icon::Type preferredType, FileKind kind) const;
    int score(const Candidate &candidate, Icon::Type preferredType) const;
    int valueScore(const QStringList &qualifiers, Icon::Type preferredType = Icon::Unknown) const;
    int qualifierPenalty(const QStringList &qualifiers) const;
    int localeRank(const QStringList &qualifiers) const;
    int directionRank(const QStringList &qualifiers) const;
    int modeRank(const QStringList &qualifiers) const;
    std::optional<ResourceDiagnostics::Reason> exclusion(const QStringList &qualifiers) const;
    void excludeValue(const QString &key, const QString &path, const QStringList &qualifiers, ResourceDiagnostics::Reason reason);
    int rankForType(Icon::Type type) const;
    QString sourcePath(const QString &filePath, const QStringList &qualifiers = {}) const;
    void recordFiles(const ResourceRef &ref, const QList<Candidate> &matches, const QString &selected,
                     Icon::Type type, FileKind kind) const;
    void record(const ResourceRef &ref, ResourceDiagnostics::Reason reason, const QString &source = {}, int score = -1) const;

    QString contentsPath;
    QStringList contentsPaths;
    Qt::LayoutDirection direction;
    const ResourceConfiguration configuration;
    QSet<QString> locales;
    QHash<QString, int> localeRanks;
    QString theme;
    mutable std::weak_ptr<const ResourceResolver> previewIndex;
    QStringList styleFiles;
    mutable bool stylesLoaded = false;
    mutable QHash<QString, QList<Style>> styles;
    QList<QPair<QString, QString>> appTitles;
    QStringList bitmaps;
    QHash<QString, QStringList> paths;
    mutable QCache<QString, QImage> images{32 * 1024};
    struct ParsedXml {
        QDomDocument document;
        QByteArray adaptiveSource;
    };
    mutable QCache<QString, ParsedXml> documents{128};
    QMap<QString, QList<ColorCandidate> > colors;
    QMap<QString, QList<AliasCandidate> > aliases;
    QMap<QString, QList<Candidate> > tableFiles;
    QSet<QString> declaredDrawables;
    QHash<QString, QString> arrayFiles;
    QHash<QString, int> arrayScores;
    mutable QHash<QString, QList<Candidate>> fileCache;
    mutable QHash<QString, ResourceDiagnostics> excludedFiles;
    QHash<QString, QList<QPair<ResourceDiagnostics::Reason, QString>>> excludedValues;
    mutable ResourceDiagnostics diagnostics;
    mutable bool tracing = false;
    mutable bool usedSplit = false;
};

#endif // RESOURCERESOLVER_H
