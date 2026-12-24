#ifndef LAYERCANVAS_H
#define LAYERCANVAS_H

#include "drawarea.h"
#include <QCache>

struct LayerSnap {
    bool vertical = false;
    bool horizontal = false;

    QPointF position(QPointF raw, qreal pixelsPerDp, bool guides, int grid);
};

class LayerCanvas : public QWidget
{
    Q_OBJECT

public:
    explicit LayerCanvas(QWidget *parent);
    enum View { Combined, Single, Themed };
    View view = Combined;
    DrawArea::PreviewShape shape = DrawArea::PreviewShapeRoundedSquare;
    bool safe = false;
    bool guides = true;
    int grid = 0;
    bool compare = false;
    bool original = false;
    qreal divider = 0.5;
    void display(const Icon &icon, IconLayer layer, const LayerEdits &edits, const MonochromeColors &colors,
                 const QPixmap &before, const QPixmap &after, bool movable);
    static QPixmap masked(const QPixmap &image, DrawArea::PreviewShape shape);
    QRectF artworkRect() const;
    int zoomPercent() const;
    void setZoom(int percent);
    void zoomBy(int steps);
    void fitView();
    static constexpr int maxZoom = 6400;

signals:
    void moved(QPointF position);
    void scaleRequested(int steps);
    void zoomChanged(int percent, bool fit);
    void gestureStarted();
    void gestureEnded();

protected:
    void paintEvent(QPaintEvent *) override;
    void resizeEvent(QResizeEvent *) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    QPixmap before, after;
    QSize launcherSize;
    QMap<IconLayer, LayerSource> sources;
    std::shared_ptr<const ResourceResolver> resources;
    QCache<QPair<IconLayer, int>, QImage> rendered{34 * 1024}; // Two 2048 px layers.
    Icon::Type density = Icon::Unknown;
    IconLayer selected = IconLayer::Foreground;
    LayerEdits draft;
    MonochromeColors colors;
    int zoom = 100; // Zero is reserved for explicit fit-to-window mode.
    int wheelRemainder = 0;
    bool wheelScalesLayer = false;
    QPointF pan;
    bool panning = false;
    bool movable = false;
    bool moving = false;
    bool sliding = false;
    QPointF current, start, anchor;
    LayerSnap snap;
    int nativeSide() const;
    QRectF visibleBox() const;
    void updateView();
    void zoomAt(int percent, QPointF point);
    void updateCursor();
    void paintLayer(QPainter &painter, IconLayer layer, const LayerEdit &edit, const QRectF &bounds);
    void drag(const QPointF &pos, Qt::KeyboardModifiers modifiers);
    void finish();
};

#endif
