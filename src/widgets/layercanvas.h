#ifndef LAYERCANVAS_H
#define LAYERCANVAS_H

#include "drawarea.h"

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
    void display(const QPixmap &before, const QPixmap &after, QPointF offset, bool movable);
    static QPixmap masked(const QPixmap &image, DrawArea::PreviewShape shape);
    QRectF artworkRect() const;

signals:
    void moved(QPointF position);
    void zoom(int steps);
    void gestureStarted();
    void gestureEnded();

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    QPixmap before, after;
    bool movable = false;
    bool moving = false;
    bool sliding = false;
    QPointF current, start, anchor;
    LayerSnap snap;
    void drag(const QPointF &pos, Qt::KeyboardModifiers modifiers);
    void finish();
};

#endif
