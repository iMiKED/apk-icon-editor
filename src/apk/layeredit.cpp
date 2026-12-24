#include "icon.h"
#include "adaptiveicon.h"
#include <QPainter>
#include <cmath>

bool LayerEdit::operator==(const LayerEdit &other) const
{
    return kind == other.kind && image.cacheKey() == other.image.cacheKey()
            && color == other.color && scale == other.scale && offset == other.offset;
}

bool LayerEdits::operator==(const LayerEdits &other) const
{
    return foreground == other.foreground && background == other.background && monochrome == other.monochrome;
}

LayerEdit &LayerEdits::at(IconLayer layer)
{
    Q_ASSERT(layer != IconLayer::Composite);
    if (layer == IconLayer::Foreground) return foreground;
    if (layer == IconLayer::Background) return background;
    return monochrome;
}

void LayerEdit::fit(const QImage &source, bool background, bool fill)
{
    if (source.isNull()) return;
    QRect bounds = source.rect();
    if (!background && source.hasAlphaChannel()) {
        const auto alpha = source.convertToFormat(QImage::Format_Alpha8);
        bounds = {};
        for (int y = 0; y < alpha.height(); ++y) {
            const auto *line = alpha.constScanLine(y);
            int left = 0, right = alpha.width() - 1;
            while (left <= right && !line[left]) ++left;
            while (right >= left && !line[right]) --right;
            if (left <= right) bounds |= QRect(left, y, right - left + 1, 1);
        }
    }
    if (bounds.isEmpty()) return;
    const auto side = qMax(source.width(), source.height());
    const int extent = fill ? qMin(bounds.width(), bounds.height()) : qMax(bounds.width(), bounds.height());
    scale = qBound(10., (background ? 100. : 100. * 72 / 108) * side / extent, 300.);
    const auto delta = QRectF(source.rect()).center() - QRectF(bounds).center();
    offset = delta * (108 * scale / (100 * side));
    offset = QPointF(qBound(-108., offset.x(), 108.), qBound(-108., offset.y(), 108.));
}

QRectF LayerEdit::targetRect(QSize source, const QRectF &layer) const
{
    const int side = qMax(source.width(), source.height());
    if (side <= 0) return {};
    QRectF result(QPointF(), QSizeF(source) * (scale * layer.width() / (100. * side)));
    result.moveCenter(layer.center() + offset * (layer.width() / 108.));
    return result;
}

LayerSource LayerEdit::render(const LayerSource &original, IconLayer layer, QSize launcherSize) const
{
    if (!changed()) return original;
    if (kind == Removed || launcherSize.isEmpty()) return {};
    const auto size = (launcherSize * 1.5) * 1.5;
    QImage canvas(size, QImage::Format_ARGB32_Premultiplied);
    if (canvas.isNull()) return {};
    const bool bg = layer == IconLayer::Background;
    canvas.fill(bg && color.isValid() ? color : QColor(Qt::transparent));
    if (kind != Solid) {
        const auto &src = kind == Original ? original.image : image;
        if (src.isNull() || !std::isfinite(scale) || scale < 10 || scale > 300
                || !(qAbs(offset.x()) <= 108 && qAbs(offset.y()) <= 108)) return {};
        QPainter painter(&canvas);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(targetRect(src.size(), canvas.rect()), src, src.rect());
    }
    LayerSource result;
    result.kind = LayerSource::Replacement;
    result.image = layer == IconLayer::Monochrome ? canvas.convertToFormat(QImage::Format_Alpha8) : canvas;
    return result;
}

LayerSource LayerEdits::source(const Icon &icon, IconLayer layer) const
{
    const auto &edit = layer == IconLayer::Foreground ? foreground
            : layer == IconLayer::Background ? background : monochrome;
    return edit.render(icon.getAdaptiveDescriptor().layers.value(layer), layer, icon.launcherSize());
}

QPixmap LayerEdits::preview(const Icon &icon) const
{
    if (!hasColor()) return icon.originalPreview();
    return AdaptiveIcon::composeLayers(source(icon, IconLayer::Foreground).image,
                                       source(icon, IconLayer::Background).image, icon.launcherSize());
}
