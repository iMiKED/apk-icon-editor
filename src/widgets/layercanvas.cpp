#include "layercanvas.h"
#include "adaptiveicon.h"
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

int LayerCanvas::nativeSide() const
{
    return qMax(1, (original ? before : after).width());
}

QRectF LayerCanvas::artworkRect() const
{
    const qreal ratio = devicePixelRatioF();
    const qreal side = zoom ? nativeSide() * zoom / (100. * ratio)
                            : qMax(1, qMin(width() - 36, height() - 66));
    // Keep pixel centres aligned at actual size, even on a fractional-DPI monitor.
    const auto align = [ratio](qreal x) { return qRound(x * ratio) / ratio; };
    return QRectF(align((width() - side) / 2. + pan.x()), align((height() - side) / 2. + pan.y()), side, side);
}

QRectF LayerCanvas::visibleBox() const
{
    return artworkRect().intersected(rect());
}

int LayerCanvas::zoomPercent() const
{
    return zoom ? zoom : qMax(1, qRound(artworkRect().width() * devicePixelRatioF() * 100 / nativeSide()));
}

void LayerCanvas::updateView()
{
    const auto side = artworkRect().width();
    const auto limit = [side](qreal value, int extent) {
        const auto half = qMax(0., (side - extent) / 2.);
        return qBound(-half, value, half);
    };
    pan = {limit(pan.x(), width()), limit(pan.y(), height())};
    if (!before.isNull() || !after.isNull()) emit zoomChanged(zoomPercent(), zoom == 0);
    update();
}

void LayerCanvas::resizeEvent(QResizeEvent *)
{
    updateView();
}

void LayerCanvas::fitView()
{
    wheelRemainder = 0;
    zoom = 0;
    pan = {};
    updateView();
}

void LayerCanvas::setZoom(int percent)
{
    wheelRemainder = 0;
    zoomAt(percent, QRectF(rect()).center());
}

static int steppedZoom(int value, int steps)
{
    // Leave a fitted or manually entered percentage at the next round stop.
    const int step = 10;
    const int base = steps > 0 ? value / step : (value + step - 1) / step;
    return (base + steps) * step;
}

void LayerCanvas::zoomBy(int steps)
{
    if (steps) setZoom(steppedZoom(zoomPercent(), steps));
}

void LayerCanvas::zoomAt(int percent, QPointF point)
{
    if (moving || sliding || panning) return;
    const auto previous = artworkRect();
    zoom = qBound(1, percent, maxZoom);
    const auto factor = artworkRect().width() / previous.width();
    pan = point - QRectF(rect()).center() + (previous.center() - point) * factor;
    updateView();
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

void LayerCanvas::display(const Icon &icon, IconLayer layer, const LayerEdits &edits, const MonochromeColors &palette,
                          const QPixmap &a, const QPixmap &b, bool canMove)
{
    const auto &descriptor = icon.getAdaptiveDescriptor();
    if (selected != layer || density != icon.getType()) wheelRemainder = 0;
    launcherSize = icon.launcherSize();
    if (!sources.isSharedWith(descriptor.layers) || density != icon.getType()) {
        rendered.clear();
        resources = descriptor.previewResources;
        sources = descriptor.layers;
        density = icon.getType();
    }
    selected = layer;
    draft = edits;
    colors = palette;
    before = a;
    after = b;
    current = draft.at(selected).offset;
    movable = canMove && !original && !compare;
    updateCursor();
    updateView();
}

void LayerCanvas::updateCursor()
{
    setCursor(panning || moving ? Qt::ClosedHandCursor : compare ? Qt::SplitHCursor
              : movable ? Qt::OpenHandCursor : Qt::ArrowCursor);
}

void LayerCanvas::paintLayer(QPainter &p, IconLayer layer, const LayerEdit &edit, const QRectF &bounds)
{
    if (edit.kind == LayerEdit::Removed) return;
    if (layer == IconLayer::Background && edit.color.isValid()) p.fillRect(bounds, edit.color);
    if (edit.kind == LayerEdit::Solid) return;
    const auto source = sources.value(layer);
    auto image = edit.kind == LayerEdit::Image ? edit.image : source.image;
    if (image.isNull()) return;
    auto target = edit.changed() ? edit.targetRect(image.size(), bounds) : bounds;
    if (!target.intersects(rect())) return;

    // Draw the full 108 dp resource directly. The launcher's small, cropped
    // bitmap is only a reference for 1:1, reduction and the inspector tiles.
    if (edit.kind == LayerEdit::Original && source.hasXml() && resources) {
        const auto ratio = devicePixelRatioF();
        const int side = qBound(1, qRound(target.width() * ratio), 2048);
        // Qt 6.4 cannot hash a scoped enum inside a QPair.
        const auto key = qMakePair(int(layer), side);
        if (const auto cached = rendered.object(key)) {
            image = *cached;
        } else {
            auto result = AdaptiveIcon::previewLayer(source, *resources, density, side);
            if (!result.isNull()) image = result;
            rendered.insert(key, new QImage(image), 1 + int(image.sizeInBytes() / 1024));
        }
        // Avoid a second interpolation when placing a freshly rendered XML layer.
        if (image.width() == side && target.width() * ratio <= 2048) {
            target = QRectF(QPointF((target.topLeft() * ratio).toPoint()) / ratio, QSizeF(image.size()) / ratio);
        }
    }
    if (layer == IconLayer::Monochrome) {
        const QColor ink = view == Themed ? colors.foreground : QColor(Qt::black);
        image = image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QPainter tint(&image);
        tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tint.fillRect(image.rect(), ink);
    }
    p.drawImage(target, image, image.rect());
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
    const auto visible = visibleBox();
    const auto boundary = visible.left() + divider * visible.width();
    const auto paint = [&](const QPixmap &img, bool left) {
        if (img.isNull()) return;
        p.save();
        p.setClipRect(box);
        if (compare) {
            QRectF part = visible;
            if (left) part.setRight(boundary); else part.setLeft(boundary);
            p.setClipRect(part);
        }
        if (view != Single && shape != DrawArea::PreviewShapeNone)
            p.setClipPath(shapePath(box, shape), Qt::IntersectClip);
        if (box.width() * devicePixelRatioF() <= img.width() + .01 || sources.isEmpty()) {
            p.drawPixmap(box, img, img.rect());
        } else {
            const auto full = box.adjusted(-18*unit, -18*unit, 18*unit, 18*unit);
            if (view == Single) {
                paintLayer(p, selected, left ? LayerEdit{} : draft.at(selected), box);
            } else if (view == Themed) {
                p.fillRect(box, colors.background);
                paintLayer(p, IconLayer::Monochrome, left ? LayerEdit{} : draft.monochrome, full);
            } else {
                paintLayer(p, IconLayer::Background, left ? LayerEdit{} : draft.background, full);
                paintLayer(p, IconLayer::Foreground, left ? LayerEdit{} : draft.foreground, full);
            }
        }
        p.restore();
    };
    if (original || compare) paint(before, true);
    if (!original) paint(after, false);

    p.save();
    p.setRenderHint(QPainter::Antialiasing, false);
    const auto cross = [&](const QRectF &bounds, QPointF point, bool vertical, bool horizontal) {
        if (vertical) p.drawLine(QPointF(point.x(), bounds.top()), QPointF(point.x(), bounds.bottom()));
        if (horizontal) p.drawLine(QPointF(bounds.left(), point.y()), QPointF(bounds.right(), point.y()));
    };
    if (grid) {
        p.setPen(QPen(QColor(119, 142, 159, 76), 0));
        const int half = view == Single ? 54 : 36;
        for (int pos = -half; pos <= half; pos += grid) {
            const qreal d = pos * unit;
            cross(box, center + QPointF(d, d), true, true);
        }
    }
    if (moving) {
        p.setPen(QPen(QColor(30, 176, 236, 195), 0));
        cross(rect(), center, snap.vertical, snap.horizontal);
    }
    p.restore();
    if (safe) {
        QPainterPath path;
        path.addEllipse(center, 33 * unit, 33 * unit);
        if (view == Single) path.addRect(box.adjusted(18*unit, 18*unit, -18*unit, -18*unit));
        p.strokePath(path, QPen(QColor(46, 167, 213, 150), 0, Qt::DashLine));
    }
    const auto inner = rect().adjusted(9, 7, -9, -7);
    const auto caption = [&](Qt::Alignment flags, const QString &text) {
        const auto area = p.boundingRect(inner, flags, text).adjusted(-4, -2, 4, 2);
        if (box.intersects(area)) p.fillRect(area, palette().base());
        p.setPen(palette().text().color());
        p.drawText(inner, flags, text);
    };
    if (compare || original) caption(Qt::AlignLeft | Qt::AlignTop, tr("Original"));
    if (compare) {
        caption(Qt::AlignRight | Qt::AlignTop, tr("Result"));
        const QPointF handle(boundary, visible.center().y());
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
    const auto dimensions = [](QSize size) {
        return QStringLiteral("%1 \u00d7 %2 px").arg(size.width()).arg(size.height());
    };
    auto label = dimensions((original ? before : after).size());
    const auto zone = safe ? QStringLiteral("   \u00b7   \u00d8 66 dp") : QString();
    if (view == Single) {
        const auto layer = Icon::layerName(selected) + ": " + label;
        const auto both = layer + QStringLiteral("   \u00b7   ") + Icon::layerName(IconLayer::Composite)
                + ": " + dimensions(launcherSize);
        const int space = inner.width() - 40; // Keep the comparison button clear.
        if (fontMetrics().horizontalAdvance(both + zone) <= space) label = both;
        else if (fontMetrics().horizontalAdvance(layer + zone) <= space) label = layer;
    }
    caption(Qt::AlignBottom | Qt::AlignLeft, label + zone);
}

void LayerCanvas::mousePressEvent(QMouseEvent *e)
{
    if (panning || moving || sliding) return;
    if (e->button() == Qt::MiddleButton) {
        panning = true;
        anchor = e->position() - pan;
        updateCursor();
        return;
    }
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
    const auto box = sliding ? visibleBox() : artworkRect();
    if (panning) {
        pan = pos - anchor;
        updateView();
    } else if (sliding) {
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
    if (panning && e->button() == Qt::MiddleButton) {
        drag(e->position(), e->modifiers());
        panning = false;
        updateCursor();
        return;
    }
    if (e->button() != Qt::LeftButton) return;
    if (sliding || (moving && (e->position() != anchor || current != start)))
        drag(e->position(), e->modifiers());
    finish();
}

void LayerCanvas::wheelEvent(QWheelEvent *e)
{
    const bool scale = e->modifiers().testFlag(Qt::AltModifier);
    int delta = e->angleDelta().y();
#ifdef Q_OS_WIN
    // Qt's Windows plugin maps vertical wheel input to X while Alt is held.
    if (scale && !delta) delta = e->angleDelta().x();
#endif
    if (e->phase() == Qt::ScrollBegin || scale != wheelScalesLayer) wheelRemainder = 0;
    wheelScalesLayer = scale;
    if (moving || panning || sliding || !delta) return e->ignore();
    if (scale && !movable) {
        wheelRemainder = 0;
        return e->accept();
    }
    if ((delta > 0) != (wheelRemainder > 0)) wheelRemainder = 0;
    wheelRemainder += delta;
    const int steps = wheelRemainder / QWheelEvent::DefaultDeltasPerStep;
    wheelRemainder %= QWheelEvent::DefaultDeltasPerStep;
    if (steps) {
        if (scale) emit scaleRequested(steps);
        else zoomAt(steppedZoom(zoomPercent(), steps), e->position());
    }
    e->accept();
}

void LayerCanvas::keyPressEvent(QKeyEvent *e)
{
    if (moving || sliding || panning) return;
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
