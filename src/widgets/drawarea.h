///
/// \file
/// This file contains the icon preview widget declaration.
///

#ifndef DRAWAREA_H
#define DRAWAREA_H

#include "icon.h"
#include <QLabel>

class LayerButton;
class QToolButton;

///
/// Icon preview widget.
/// This widget draws the specified icon in the preview area.
///

class DrawArea : public QLabel {
    Q_OBJECT

public:
    enum PreviewShape {
        PreviewShapeNone,
        PreviewShapeCircle,
        PreviewShapeRoundedSquare,
        PreviewShapeSquircle,
        PreviewShapeTeardrop,
        PreviewShapeHexagon,
        PreviewShapeOctagon
    };

    enum AdaptivePreviewMode {
        AdaptivePreviewNormal,
        AdaptivePreviewThemed
    };

    enum MonochromePalette {
        PaletteAutomatic,
        PaletteLight,
        PaletteDark,
        PaletteCustom
    };

    explicit DrawArea(QWidget *parent = 0);

    /// Draws the specified \c icon in the preview area.
    void setIcon(Icon *icon);
    void setLayer(IconLayer layer);
    IconLayer layer() const { return activeLayer; }
    LayerButton *layerButton() const { return layers; }
    static QPixmap transparencyGrid(int cell);
    static QPainterPath maskPath(PreviewShape shape);
    MonochromeColors previewColors() const;
    PreviewShape shape() const { return previewShape; }

    /// Sets the size of the border which will represent the default icon size.
    /// \param bounds Size of the template border.
    void setBounds(QSize bounds) { this->bounds = bounds; }

    /// Sets the size of the border which will represent the default icon size.
    /// \param w Width of the template border.
    /// \param h Height of the template border.
    void setBounds(int w, int h) { bounds = QSize(w, h); }

    /// Sets the background color to \c color.
    /// If the \c color differs from the default one, grid dots are not painted.
    void setBackground(QColor color) { if (color != QColor::Invalid) { background = color; customBackground = true; } }

    /// Resets the preview background to the current application palette.
    void resetBackground();

    /// Updates the preview background after palette changes unless the user selected a custom color.
    void syncPaletteBackground();

    /// Clips adaptive icon previews to the specified launcher shape.
    void setPreviewShape(PreviewShape shape) { customMask = {}; previewShape = shape; update(); }
    void setPreviewMask(const QImage &mask) { customMask = mask; previewShape = PreviewShapeNone; update(); }

    /// Sets the adaptive icon preview mode.
    void setAdaptivePreviewMode(AdaptivePreviewMode mode) { adaptivePreviewMode = mode; update(); }
    void setMonochromePalette(MonochromePalette value) { monochromePalette = value; update(); }
    void setCustomColors(const MonochromeColors &colors) { customColors = colors; update(); }
    MonochromeColors customMonochromeColors() const { return customColors; }

    /// The displayed icon at its own resolution, without the workspace grid or guides.
    QPixmap previewPixmap() const;
    QPixmap applyPreviewMask(const QPixmap &preview, PreviewShape fallback = PreviewShapeNone) const;
    QPixmap previewFor(const Icon &source, bool themed, const QTime &time, const QDate &date) const;
    void setClockTime(const QTime &time) { clockTime = time; update(); }
    void setCalendarDate(const QDate &date) { calendarDate = date; update(); }
    bool usesThemedPreview() const;

    /// Returns the current icon.
    Icon *getIcon() const { return icon; }

signals:
    /// This signal is emitted when this widget is clicked.
    void clicked() const;

protected:
    void mousePressEvent(QMouseEvent *event);
    void paintEvent(QPaintEvent *event);
    void changeEvent(QEvent *event);

private:
    LayerButton *layers;
    QToolButton *editLayer = nullptr;
    void paintLayerInfo(QPainter &painter) const;
    Icon *icon;        ///< Currently previewed icon.
    IconLayer activeLayer = IconLayer::Composite;
    QColor background; ///< Preview area background color.
    bool customBackground; ///< Whether the preview background was selected by the user.
    QSize bounds;      ///< Size of the template border.
    PreviewShape previewShape; ///< Optional adaptive icon preview clipping shape.
    QImage customMask;
    AdaptivePreviewMode adaptivePreviewMode; ///< Normal or themed adaptive icon preview mode.
    MonochromePalette monochromePalette = PaletteAutomatic;
    MonochromeColors customColors;
    QTime clockTime;
    QDate calendarDate;

    /// Enables or disables the mouse hover widget styling.
    void setAllowHover(bool allow);
};

#endif // DRAWAREA_H
