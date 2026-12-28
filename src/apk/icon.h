#ifndef ICON_H
#define ICON_H

#include "clockicon.h"
#include "oemicon.h"
#include "resourcediagnostics.h"
#include <memory>

#include <QColor>
#include <QGraphicsEffect>
#include <QMap>
#include <QPixmap>
#include <QString>
#include <QStringList>

class IconFiles;
class ResourceResolver;

struct AdaptiveBackground {
    QColor color;
    QPixmap image;

    bool isValid() const { return color.isValid(); }
};

struct AdaptiveLayers {
    QPixmap foreground;
    QPixmap background;
    QPixmap preview;
};

struct MonochromeColors {
    QColor foreground = QColor(60, 64, 67);
    QColor background = QColor(232, 234, 237);
};

struct MonochromeEdit {
    enum Mode { Keep, Foreground, Image, Remove };
    Mode mode = Keep;
    QImage image;
};

struct MonochromeLayer {
    enum Status { Empty, Solid, Ready };
    Status status = Empty;
    QImage image;   // Full layer, including the launcher margin.
    QImage mask;    // Visible coverage at the preview density.
};

enum class IconLayer { Composite, Foreground, Background, Monochrome };

struct LayerSource {
    enum Kind { Bitmap, Xml, InlineXml, Color, Replacement };
    Kind kind = Bitmap;
    QImage image;
    QString path;
    QColor color;
    QByteArray inlineXml;

    bool hasXml() const { return kind == Xml || kind == InlineXml; }
    QByteArray xmlData() const;
    QImage pngImage() const;
};

// Coordinates are in the full 108 dp adaptive layer, not preview pixels.
struct LayerEdit {
    enum Kind { Original, Image, Solid, Removed };
    Kind kind = Original;
    QImage image;
    QString name;
    QColor color;
    qreal scale = 100;
    QPointF offset;

    bool changed() const { return kind != Original || scale != 100 || !offset.isNull(); }
    bool operator==(const LayerEdit &other) const;
    void fit(const QImage &source, bool background, bool fill);
    QRectF targetRect(QSize source, const QRectF &layer) const;
    LayerSource render(const LayerSource &original, IconLayer layer, QSize launcherSize) const;
};

struct LayerEdits {
    LayerEdit foreground, background, monochrome;
    bool hasColor() const { return foreground.changed() || background.changed(); }
    bool operator==(const LayerEdits &other) const;
    LayerEdit &at(IconLayer layer);
    LayerSource source(const class Icon &icon, IconLayer layer) const;
    QPixmap preview(const class Icon &icon) const;
};

struct AdaptiveIconDescriptor {
    // Keep visual sources separate from the paths eligible for bitmap write-back.
    QMap<IconLayer, LayerSource> layers;
    std::shared_ptr<const ResourceResolver> previewResources;
    QByteArray originalXml;
    QString resourceRef;
    QString xmlPath;
    QString familyXmlPath; // Stable across density-specific source files and legacy siblings.
    QString detachedXmlPath;
    QString foregroundRef;
    QString foregroundPath;
    QString backgroundRef;
    QString backgroundPath;
    QColor backgroundColor;
    QString monochromeRef;
    QString monochromePath;
    QColor monochromeColor;
    QImage monochromeMask;
    bool monochromeDeclared = false;
    std::shared_ptr<const ClockIcon> clock;
    std::shared_ptr<const SamsungCalendar> calendar;
    QString previewPath;
    QString customForegroundRef;
    QString fullForegroundPath;
    QString fullBackgroundPath;
    QString customMonochromePath;
    bool splitResourcesAvailable = false;
    bool usesReadOnlySplitResources = false;
    QStringList splitResourcePaths;

    bool isValid() const { return !xmlPath.isEmpty(); }
    QString writePath() const { return detachedXmlPath.isEmpty() ? xmlPath : detachedXmlPath; }
    bool needsXmlPatch() const { return !xmlPath.isEmpty() && !customForegroundRef.isEmpty(); }
};

struct CalendarDay {
    int number = 0;
    QMap<QString, QString> arrays; // Array name to decoded values file.
    QString label() const { return QString("%1").arg(number, 2, 10, QChar('0')); }
};

struct LegacyIconDescriptor {
    QString resourceRef;
    QString adaptiveXmlPath;
    bool readOnly = false;
    bool isValid() const { return !adaptiveXmlPath.isEmpty(); }
};

struct XmlDrawableIconDescriptor {
    QString xmlPath;
    QString resourceRef;
    QString rootTag;
    QString replacementRef;

    bool isValid() const { return !xmlPath.isEmpty(); }
};

class Icon : public QObject
{
    Q_OBJECT

public:
    enum Type {
        Unknown,
        Ldpi,
        Mdpi,
        Tvdpi,
        Hdpi,
        Xhdpi,
        Xxhdpi,
        Xxxhdpi,
        TvBanner
    };

    enum Scope {
        ScopeApplication,
        ScopeActivity,
        ScopeDisabledLauncher,
        ScopeCalendar
    };

    enum EntryRole {
        EntryApplicationIcon,
        EntryApplicationRoundIcon,
        EntryActivityIcon,
        EntryActivityRoundIcon,
        EntryActivityAliasIcon,
        EntryActivityAliasRoundIcon
    };

    struct EditState {
        QPixmap image;
        bool modified = false;
        bool linkedLegacy = false;
        bool colorize = false;
        bool flipX = false;
        bool flipY = false;
        short angle = 0;
        QColor color = Qt::black;
        qreal depth = 1;
        qreal blur = 1;
        qreal corners = 0;
        QPixmap rendered;
        LayerEdits edits;
        AdaptiveBackground background;
        AdaptiveLayers layers;
        QSize previewSize;
        bool monochromeEdited = false;
        MonochromeLayer monochrome;
    };

    explicit Icon(QString filename, Type type = Unknown, Scope scope = ScopeApplication, EntryRole entryRole = EntryApplicationIcon);
    Icon(QString filename, const QImage &image, const LegacyIconDescriptor &descriptor, Type type, Scope scope, EntryRole entryRole);
    explicit Icon(QString filename, const QPixmap &pixmap, const QStringList &saveTargets, Type type = Unknown, Scope scope = ScopeApplication, EntryRole entryRole = EntryApplicationIcon);
    explicit Icon(QString filename, const QPixmap &pixmap, const QStringList &saveTargets, const AdaptiveIconDescriptor &adaptiveDescriptor, Type type = Unknown, Scope scope = ScopeApplication, EntryRole entryRole = EntryApplicationIcon);
    explicit Icon(QString filename, const QPixmap &pixmap, const QStringList &saveTargets, const XmlDrawableIconDescriptor &xmlDrawableDescriptor, Type type = Unknown, Scope scope = ScopeApplication, EntryRole entryRole = EntryApplicationIcon);
    explicit Icon(QString filename, const LegacyIconDescriptor &descriptor, Type type = Unknown, Scope scope = ScopeApplication, EntryRole entryRole = EntryApplicationIcon);
    bool load(QString filename);
    bool save(const QString &filename) const;
    bool stageFiles(IconFiles &files, bool saveFamily, bool writeForeground = false) const;
    bool replace(QPixmap pixmap, bool linkLegacy = false);
    bool isLinkedLegacy() const { return linkedLegacy; }
    EditState editState() const;
    void restoreEditState(const EditState &state);
    bool replaceAdaptive(const QPixmap &image, const AdaptiveBackground &background);
    bool hasReplacementBackground() const { return replacementBackground.isValid(); }
    const AdaptiveBackground &getReplacementBackground() const { return replacementBackground; }
    QPixmap getForeground() const { return pixmapFx; }
    QByteArray patchedAdaptiveXml(const QByteArray &original, bool writeForeground) const;
    bool resize(QSize size);
    bool resize(int w, int h);

    QString getTitle() const;                       ///< Returns the user-friendly icon title.
    QString getToolTip() const;
    QPixmap getPixmap() const;                      ///< Returns the icon with the applied visual effects.
    static QString layerName(IconLayer layer);
    static QString layerKey(IconLayer layer);
    LayerSource layerSource(IconLayer layer) const;
    LayerEdits layerEdits() const;
    QPixmap originalPreview() const { return originalPixmap; }
    QPixmap getThemedPixmap(const MonochromeColors &colors = {}, const QImage &mask = {}) const;
    static QPixmap colorizeMask(const QImage &mask, const MonochromeColors &colors);
    bool hasClockPreview() const { return !modified && adaptiveDescriptor.clock != nullptr; }
    bool hasCalendarPreview() const { return !modified && adaptiveDescriptor.calendar != nullptr; }
    void setOemIcon(OemIcon value) { oem = value; }
    QString oemToolTip() const;
    bool hasThemedPixmap() const;                   ///< Returns whether themed monochrome preview is available.
    bool hasMonochromeLayer() const;
    MonochromeLayer prepareMonochrome(const MonochromeEdit &edit, const QPixmap &incoming, bool full) const;
    bool hasMonochromeEdit() const { return monochromeEdited; }
    const QImage &themedMask() const;
    QSize launcherSize() const { return originalPixmap.size(); }
    QString getFilename() const;                    ///< Returns the icon filename.
    QString getAdaptiveXmlPath() const;
    const AdaptiveIconDescriptor &getAdaptiveDescriptor() const;
    QString getXmlDrawablePath() const;
    QString drawableReplacement() const;
    void setCalendarDay(const CalendarDay &value) { day = value; }
    const CalendarDay &calendarDay() const { return day; }
    bool isCalendarDay() const { return day.number > 0 && !day.arrays.isEmpty(); }
    bool isModified() const { return modified || monochromeEdited; }
    bool sameXmlFamily(const Icon *other) const;
    Type getType() const;
    Scope getScope() const;
    EntryRole getEntryRole() const;
    QString getEntryRoleTitle() const;
    void setLauncherDetails(const QString &component, const QString &resource);
    QString getLauncherComponent() const { return launcherComponent; }
    bool isDisabledLauncher() const { return scope == ScopeDisabledLauncher; }
    int getEntryPriority() const;
    bool isAdaptiveIcon() const;
    bool isXmlDrawableIcon() const;
    bool isLegacyIcon() const { return legacyDescriptor.isValid(); }
    bool isReadOnly() const;
    void setPreviewOnly() { previewOnly = true; }
    QString getResourceRef() const;
    const ResourceDiagnostics &resourceDiagnostics() const { return diagnostics; }
    void setResourceDiagnostics(const ResourceDiagnostics &value) { diagnostics = value; }
    QString getFamilyPath() const;

    bool revert();                                  ///< Reverts to the image loaded when the APK was opened.
    int width() const { return (hasReplacementBackground() || edits.hasColor()) ? previewSize.width() : pixmap.width(); }
    int height() const { return (hasReplacementBackground() || edits.hasColor()) ? previewSize.height() : pixmap.height(); }
    const QStringList &getQualifiers() const;

    bool getColorEnabled() { return isColorize; }   ///< Returns \c true if the "Colorize" effect is enabled.
    int getAngle() { return angle; }                ///< Returns the rotation angle (in degrees).
    bool getFlipX() { return isFlipX; }             ///< Returns \c true if the pixmap is flipped horizontally.
    bool getFlipY() { return isFlipY; }             ///< Returns \c true if the pixmap is flipped vertically.
    QColor getColor() { return color; }             ///< Returns the "Colorize" effect color.
    qreal getDepth() { return depth; }              ///< Returns the "Colorize" effect depth.
    qreal getBlur() { return blur; }                ///< Returns the "Blur" effect \c radius.
    qreal getCorners() { return corners; }          ///< Returns the radius of the rounded corners.

public slots:
    void setPixmap(const QPixmap &pixmap);
    void setAngle(int value);                       ///< Sets the rotation angle to the specified \c value (in degrees).
    void setColorize(bool enable);                  ///< Turns the "Colorize" effect on/off.
    void setFlipX(bool value);                      ///< Turns the horizontal flipping on/off.
    void setFlipY(bool value);                      ///< Turns the vertical flipping on/off.
    void setColor(QColor value);                    ///< Sets the "Colorize" effect color to the specified \c value.
    void setDepth(qreal value);                     ///< Sets the "Colorize" effect depth to the specified \c value.
    void setBlur(qreal radius);                     ///< Sets the "Blur" effect radius to the specified \c radius.
    void setCorners(qreal radius);                  ///< Sets the radius of the rounded corners to the specified \c radius.

signals:
    void updated() const;

private:
    friend class IconsModel;
    void setMonochrome(const MonochromeLayer &layer);
    void resetEffects();
    void applyEffects();
    bool hasForegroundEffect() const;

    QPixmap pixmap;   ///< Stores the pixmap itself.
    QPixmap originalPixmap;
    QPixmap pixmapFx; ///< Stores the pixmap with effects applied.
    QString filePath;
    QStringList saveTargets;
    AdaptiveIconDescriptor adaptiveDescriptor;
    AdaptiveBackground replacementBackground;
    AdaptiveLayers replacementLayers;
    LayerEdits edits;
    bool monochromeEdited = false;
    MonochromeLayer replacementMonochrome;
    QSize previewSize;
    XmlDrawableIconDescriptor xmlDrawableDescriptor;
    LegacyIconDescriptor legacyDescriptor;
    QStringList qualifiers;
    Type type;
    Scope scope;
    EntryRole entryRole;
    QString launcherComponent;
    QString launcherResource;
    ResourceDiagnostics diagnostics;
    CalendarDay day;
    OemIcon oem = OemIcon::None;
    bool modified;
    bool previewOnly = false;
    bool linkedLegacy = false;
    bool virtualIcon;

    bool isColorize;  ///< Stores the "Colorize" effect state.
    bool isFlipX;     ///< Stores the horizontal flipping state.
    bool isFlipY;     ///< Stores the vertical flipping state.
    short angle;      ///< Stores the rotation angle (in degrees).
    QColor color;     ///< Stores the "Colorize" effect color.
    qreal depth;      ///< Stores the "Colorize" effect depth.
    qreal blur;       ///< Stores the "Blur" effect radius.
    qreal corners;    ///< Stores the rounded corners radius.
};

#endif // ICON_H
