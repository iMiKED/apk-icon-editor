#ifndef ICONSMODEL_H
#define ICONSMODEL_H

#include "icon.h"
#include "iconfiles.h"
#include <QAbstractListModel>
#include <QMap>
#include <QSet>

class IconsModel : public QAbstractListModel
{
    Q_OBJECT

public:
    explicit IconsModel(QObject *parent = 0) : QAbstractListModel(parent) {}
    ~IconsModel();

    void add(const QString &filename, Icon::Type type = Icon::Unknown, Icon::Scope scope = Icon::ScopeApplication, Icon::EntryRole entryRole = Icon::EntryApplicationIcon);
    bool addBitmap(const QString &path, Icon::Type type, const QImage &image);
    bool hasAddition(bool banner) const;
    void addIcons(const QList<Icon *> &items); ///< Takes ownership of all items in the batch.
    struct Appearance {
        QPixmap preview;
        QImage mask;
        QMap<IconLayer, LayerSource> layers;
        QMap<IconLayer, LayerEdit> adjustments;
        bool monochrome = false;
        bool redirected = false;
        bool foregroundOnly = false;
    };
    struct Change {
        const Icon *icon = nullptr; // Null for a removed bitmap.
        QString path;
        QString density;
        QString title;
        bool legacy = false;
        Appearance before, after;
        IconLayer layer = IconLayer::Composite;
    };
    QList<Change> changes() const;
    class ReviewState {
        friend class IconsModel;
        QMap<Icon *, Icon::EditState> edits;
        QMap<Icon *, Icon::EditState> linked, pendingLegacy;
        QMap<Icon *, QByteArray> hidden;
    };
    ReviewState restoreChanges(const QList<Change> &changes, bool allIcons = false);
    void exchange(ReviewState &state);
    void acceptChanges();
    const ResourceDiagnostics &resourceIssues() const { return issues; }
    void addResourceIssues(const ResourceDiagnostics &value) { issues.append(value); }
    bool remove(Icon *icon);
    void clone(Icon *source);
    void updateXmlFamily(Icon *source, bool updateLegacy = false);
    QList<Icon *> legacyAlternatives(const Icon *source) const;
    bool save(const QSet<QString> &modifiedDrawables, QString *failedPath,
              const std::function<bool()> &saveManifest, bool checkOnly);
    IconFiles::History savedState() const { return savedFiles; }
    bool restoreFiles(const IconFiles::History &previous, QString *failedPath, const std::function<bool()> &restoreManifest);
    QList<Icon *> xmlFamily(const Icon *source) const;
    bool replaceDrawable(Icon *source, const QPixmap &image);
    bool applyLayers(Icon *source, const LayerEdits &edits, bool updateLegacy);
    bool replaceAdaptive(Icon *source, const QPixmap &image, const AdaptiveBackground &background,
                         bool updateLegacy, const QSize &selectedSize = {}, const MonochromeEdit &monochrome = {});
    bool revert(Icon *source);
    bool revertMonochrome(Icon *source);
    bool hasIcon(Icon::Type type, Icon::Scope scope = Icon::ScopeApplication) const;

    Icon *first();
    Icon *last();
    Icon *getLargestIcon();

    bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) Q_DECL_OVERRIDE;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const Q_DECL_OVERRIDE;
    QModelIndex index(int row, int column, const QModelIndex &parent = QModelIndex()) const Q_DECL_OVERRIDE;
    int rowCount(const QModelIndex &parent = QModelIndex()) const Q_DECL_OVERRIDE;

private:
    static Appearance appearance(const Icon *icon);
    Appearance baseline(const Icon *icon) const;
    struct SavedIcon {
        Appearance appearance;
        Icon::EditState state;
    };
    Icon::EditState savedEdit(const Icon *icon) const;
    void restoreLayers(Icon *icon, const QSet<IconLayer> &targets);
    QMap<const Icon *, SavedIcon> packed;
    QSet<const Icon *> added;
    QMap<Icon *, QByteArray> removed;
    void hide(Icon *icon, const QByteArray &bytes);
    ResourceDiagnostics issues;
    QMap<Icon *, Icon::EditState> legacyBeforeReplacement;
    QMap<Icon *, Icon::EditState> pendingLegacy, packedLegacy;
    bool replaceLegacy(Icon *icon, const QPixmap &image);
    IconFiles::History savedFiles;
    void sortIcons();
    QList<Icon *> icons;
};

#endif // ICONSMODEL_H
