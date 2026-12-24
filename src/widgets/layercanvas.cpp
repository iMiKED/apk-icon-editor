#include "layercanvas.h"
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>
#include <cmath>

QPointF LayerSnap::position(QPointF raw, qreal pixelsPerDp, bool guides, int grid)
{
    // Test the unsnapped pointer delta. A wider release threshold prevents jitter.
    const auto axis = [&](qreal value, bool &latched) {
        latched = guides && qAbs(value) * pixelsPerDp <= (latched ? 10 : 6);
        if (latched) return 0.;
        const qreal step = grid > 0 ? grid : 0.1;
        return qBound(-108., std::round(value / step) * step, 108.);
    };
    return {axis(raw.x(), vertical), axis(raw.y(), horizontal)};
}

LayerCanvas::LayerCanvas(QWidget *parent) : QWidget(parent)
{
    setObjectName("layerCanvas");
    setFocusPolicy(Qt::StrongFocus);
    setMinimumSize(180, 160);
}

QRectF LayerCanvas::artworkRect() const
{
    const int side = qMax(1, qMin(width() - 36, height() - 66));
    return QRectF((width() - side) / 2., (height() - side) / 2., side, side);
}

static QPainterPath shapePath(const QRectF &rect, DrawArea::PreviewShape shape)
{
    QTransform map;
    map.translate(rect.x(), rect.y());
    map.scale(rect.width(), rect.height());
    return map.map(DrawArea::maskPath(shape));
}

QPixmap LayerCanvas::masked(const QPixmap &image, DrawArea::PreviewShape shape)
{
    if (image.isNull() || shape == DrawArea::PreviewShapeNone) return image;
    QPixmap result(image.size());
    result.fill(Qt::transparent);
    QPainter p(&result);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillPath(shapePath(result.rect(), shape), QBrush(image));
    return result;
}

void LayerCanvas::display(const QPixmap &a, const QPixmap &b, QPointF offset, bool canMove)
{
    before = a;
    after = b;
    current = offset;
    movable = canMove && !original && !compare;
    setCursor(compare ? Qt::SplitHCursor : moving ? Qt::ClosedHandCursor
              : movable ? Qt::OpenHandCursor : Qt::ArrowCursor);
    update();
}

void LayerCanvas::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    const auto box = artworkRect();
    const auto center = box.center();
    const qreal unit = box.width() / (view == Single ? 108 : 72);
    p.fillRect(rect(), palette().base());
    const bool dark = palette().window().color().lightness() < 128;
    const QColor tile = dark ? QColor(255,255,255,9) : QColor(0,0,0,12);
    for (int y = 0; y < height(); y += 12)
        for (int x = y % 24; x < width(); x += 24) p.fillRect(x, y, 12, 12, tile);
    if (view == Single) p.fillRect(box, QBrush(DrawArea::transparencyGrid(10)));
    p.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::Antialiasing);
    const auto boundary = box.left() + divider * box.width();
    const auto paint = [&](const QPixmap &img, bool left) {
        if (img.isNull()) return;
        p.save();
        if (compare) {
            QRectF part = box;
            if (left) part.setRight(boundary); else part.setLeft(boundary);
            p.setClipRect(part);
        }
        if (view != Single && shape != DrawArea::PreviewShapeNone)
            p.setClipPath(shapePath(box, shape), Qt::IntersectClip);
        p.drawPixmap(box, img, img.rect());
        p.restore();
    };
    if (original || compare) paint(before, true);
    if (!original) paint(after, false);

    if (grid) {
        const int half = view == Single ? 54 : 36;
        for (int pos = -half; pos <= half; pos += grid) {
            const qreal d = pos * unit;
            for (int pass = 0; pass < 2; ++pass) {
                p.setPen(pass ? QColor(255,255,255,80) : QColor(0,0,0,65));
                const auto point = center + QPointF(d+pass, d+pass);
                p.drawLine(QPointF(point.x(), box.top()), QPointF(point.x(), box.bottom()));
                p.drawLine(QPointF(box.left(), point.y()), QPointF(box.right(), point.y()));
            }
        }
    }
    if (safe) {
        QPainterPath path;
        path.addEllipse(center, 33 * unit, 33 * unit);
        if (view == Single) path.addRect(box.adjusted(18*unit, 18*unit, -18*unit, -18*unit));
        p.strokePath(path, QPen(QColor(0,0,0,160), 1.5));
        p.strokePath(path, QPen(QColor(185,246,255), 1.5, Qt::DashLine));
    }
    if (moving) {
        for (auto pen : {QPen(QColor(0,0,0,155), 3), QPen(QColor(57,218,255), 1.5)}) {
            p.setPen(pen);
            if (snap.vertical) p.drawLine(QPointF(center.x(), 0), QPointF(center.x(), height()));
            if (snap.horizontal) p.drawLine(QPointF(0, center.y()), QPointF(width(), center.y()));
        }
    }
    p.setPen(palette().text().color());
    const auto inner = rect().adjusted(9, 7, -9, -7);
    if (compare || original) p.drawText(inner, Qt::AlignLeft | Qt::AlignTop, tr("Original"));
    if (compare) {
        p.drawText(inner, Qt::AlignRight | Qt::AlignTop, tr("Result"));
        const QPointF handle(boundary, center.y());
        p.setPen(QPen(Qt::white, 2));
        p.drawLine(QPointF(boundary, box.top()), QPointF(boundary, box.bottom()));
        p.setBrush(Qt::white);
        p.setPen(QColor(0,0,0,100));
        p.drawEllipse(handle, 13, 13);
        p.setPen(QPen(Qt::black, 1.2));
        for (int sign : {-1,1}) {
            p.drawPolyline(QPolygonF{handle + QPointF(3*sign, -4), handle + QPointF(7*sign, 0), handle + QPointF(3*sign, 4)});
        }
    }
    const auto size = (original ? before : after).size();
    p.setPen(palette().text().color());
    p.drawText(inner, Qt::AlignBottom | Qt::AlignLeft,
               QStringLiteral("%1 \u00d7 %2 px").arg(size.width()).arg(size.height())
               + (safe ? QStringLiteral("   \u00b7   \u00d8 66 dp") : QString()));
}

void LayerCanvas::mousePressEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton || !artworkRect().contains(e->position())) return;
    if (compare) {
        sliding = true;
        drag(e->position(), e->modifiers());
    } else if (movable) {
        anchor = e->position();
        start = current;
        moving = true;
        setCursor(Qt::ClosedHandCursor);
        emit gestureStarted();
    }
}

void LayerCanvas::drag(const QPointF &pos, Qt::KeyboardModifiers modifiers)
{
    const auto box = artworkRect();
    if (sliding) {
        divider = qBound(0., (pos.x() - box.left()) / box.width(), 1.);
        update();
    } else if (moving) {
        const auto scale = box.width() / (view == Single ? 108 : 72);
        const bool free = modifiers.testFlag(Qt::AltModifier);
        const auto raw = start + (pos - anchor) / scale;
        emit moved(snap.position(raw, scale, guides && !free, free ? 0 : grid));
        update();
    }
}

void LayerCanvas::mouseMoveEvent(QMouseEvent *e)
{
    drag(e->position(), e->modifiers());
}

void LayerCanvas::finish()
{
    sliding = false;
    if (!moving) return;
    moving = false;
    snap = {};
    setCursor(Qt::OpenHandCursor);
    emit gestureEnded();
    update();
}

void LayerCanvas::mouseReleaseEvent(QMouseEvent *e)
{
    if (e->button() != Qt::LeftButton) return;
    if (sliding || (moving && (e->position() != anchor || current != start)))
        drag(e->position(), e->modifiers());
    finish();
}

void LayerCanvas::wheelEvent(QWheelEvent *e)
{
    if (!movable || moving || !e->angleDelta().y()) return e->ignore();
    emit zoom(e->angleDelta().y() > 0 ? 2 : -2);
    e->accept();
}

void LayerCanvas::keyPressEvent(QKeyEvent *e)
{
    if (moving || sliding) return;
    const auto step = e->modifiers().testFlag(Qt::ShiftModifier) ? 5. : 0.5;
    QPointF delta;
    switch (e->key()) {
    case Qt::Key_Left: delta.setX(-step); break;
    case Qt::Key_Right: delta.setX(step); break;
    case Qt::Key_Up: delta.setY(-step); break;
    case Qt::Key_Down: delta.setY(step); break;
    default: return QWidget::keyPressEvent(e);
    }
    if (compare) {
        divider = qBound(0., divider + delta.x() / 25, 1.);
        update();
    } else if (movable) {
        emit moved(current + delta);
    }
}
