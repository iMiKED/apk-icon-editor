#include "adaptiveicon.h"
#include "androidvectorrenderer.h"
#include <QDomDocument>
#include <QLinearGradient>
#include <QPainter>
#include <QPen>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QDebug>
#include <algorithm>

static QSize scaledSize(const QSize &size, int scale)
{
    return QSize(size.width() * scale, size.height() * scale);
}

static const int previewOversample = 2;

static QImage monochromeMask(const QImage &layer, const QColor &color, const QRectF &layerRect,
                             const QSize &renderSize, const QSize &finalSize)
{
    if (layer.isNull() && !color.isValid()) return {};

    // Keep only coverage: the preview palette can change after the APK is decoded.
    QImage mask(renderSize, QImage::Format_ARGB32_Premultiplied);
    if (layer.isNull()) {
        mask.fill(color);
    } else {
        mask.fill(Qt::transparent);
        QPainter painter(&mask);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(layerRect, layer, layer.rect());
    }
    mask = mask.scaled(finalSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
               .convertToFormat(QImage::Format_Alpha8);
    for (int y = 0; y < mask.height(); ++y) {
        const uchar *row = mask.constScanLine(y);
        if (std::any_of(row, row + mask.width(), [](uchar alpha) { return alpha != 0; })) return mask;
    }
    return {};
}

static qreal dimensionAttrForSize(const QString &value, qreal reference, qreal fallback = 0.0)
{
    QString text = value.trimmed();
    if (text.isEmpty()) {
        return fallback;
    }

    static const QRegularExpression number("^(-?\\d+(?:\\.\\d+)?)");
    const QRegularExpressionMatch match = number.match(text);
    if (!match.hasMatch()) {
        return fallback;
    }

    bool ok = false;
    const qreal result = match.captured(1).toDouble(&ok);
    if (!ok) {
        return fallback;
    }
    return text.endsWith('%') ? reference * result / 100.0 : result;
}

QList<ClockIcon::Layer> AdaptiveIcon::clockLayers(const ResourceResolver &resolver, const QDomElement &node, Icon::Type type,
                                                const QRectF &bounds, const ClockMetadata &clock)
{
    auto list = node.firstChildElement("layer-list");
    const ResourceRef resource(drawableAttr(node));
    if (list.isNull() && resource.isValid()) list = resolver.xmlRoot(resolver.resolveXml(resource, type).filePath);
    if (list.tagName() != "layer-list") return {};
    const QSize size = bounds.size().toSize();
    QList<ClockIcon::Layer> layers;
    for (auto item = list.firstChildElement("item"); !item.isNull(); item = item.nextSiblingElement("item")) {
        const auto index = layers.size();
        if (index >= 32) return {};
        ClockIcon::Layer layer;
        if (index == clock.hour || index == clock.minute || index == clock.second) {
            auto rotation = item.firstChildElement("rotate");
            const ResourceRef ref(drawableAttr(item));
            if (rotation.isNull() && ref.isValid()) rotation = resolver.xmlRoot(resolver.resolveXml(ref, type).filePath);
            if (rotation.tagName() != "rotate") return {};
            bool fromOk, toOk;
            layer.from = rotation.attribute("android:fromDegrees", "0").toDouble(&fromOk);
            layer.to = rotation.attribute("android:toDegrees", "360").toDouble(&toOk);
            if (!fromOk || !toOk || !qIsFinite(layer.from) || !qIsFinite(layer.to)) return {};
            layer.pivot = bounds.topLeft() + QPointF(percentAttr(rotation.attribute("android:pivotX")) * size.width(),
                                                     percentAttr(rotation.attribute("android:pivotY")) * size.height());
            // Render the unrotated source without mutating the resolver's cached DOM.
            auto source = rotation.cloneNode(true).toElement();
            source.setAttribute("android:fromDegrees", "0");
            layer.image = renderDrawableElement(resolver, source, type, size);
            if (layer.image.isNull()) return {};
        } else {
            layer.image = renderDrawableElement(resolver, item, type, size);
        }
        layers.append(layer);
    }
    if (clock.hour >= layers.size() || clock.minute >= layers.size() || clock.second >= layers.size()) return {};
    return layers;
}

AdaptiveIcon::Result AdaptiveIcon::resolve(const ResourceResolver &resolver, const ResourceRef &iconRef, Icon::Type type,
                                           const QSize &size, const ClockMetadata &clock, bool liveIcon)
{
    Result result;
    ResourceResolver::Value xml = resolver.resolveXml(iconRef, type);
    if (!xml.found) {
        return result;
    }

    const QDomElement root = resolver.xmlRoot(xml.filePath);
    if (root.tagName() != "adaptive-icon") {
        return result;
    }

    const QDomElement backgroundNode = root.firstChildElement("background");
    const QDomElement foregroundNode = root.firstChildElement("foreground");
    const QDomElement monochromeNode = root.firstChildElement("monochrome");
    ResourceRef backgroundRef(drawableAttr(backgroundNode));
    ResourceRef foregroundRef(drawableAttr(foregroundNode));
    ResourceRef monochromeRef(drawableAttr(monochromeNode));
    const QSize renderSize = scaledSize(size, previewOversample);
    const QSize layerSize = adaptiveLayerSize(renderSize);

    QImage backgroundPixmap;
    QImage foregroundVector;
    QImage monochromePixmap;
    ResourceResolver::Value background = backgroundRef.isValid()
            ? resolveLayer(resolver, backgroundRef, type, layerSize, &backgroundPixmap)
            : ResourceResolver::Value();
    ResourceResolver::Value foreground = foregroundRef.isValid()
            ? resolveLayer(resolver, foregroundRef, type, layerSize, &foregroundVector)
            : ResourceResolver::Value();
    ResourceResolver::Value monochrome = monochromeRef.isValid()
            ? resolveLayer(resolver, monochromeRef, type, layerSize, &monochromePixmap)
            : ResourceResolver::Value();
    if (!backgroundNode.isNull() && !backgroundRef.isValid()) {
        backgroundPixmap = renderDrawableElement(resolver, backgroundNode, type, layerSize);
        background.found = !backgroundPixmap.isNull();
        background.isXml = background.found;
    }
    if (!foregroundNode.isNull() && !foregroundRef.isValid()) {
        foregroundVector = renderDrawableElement(resolver, foregroundNode, type, layerSize);
        foreground.found = !foregroundVector.isNull();
        foreground.isXml = foreground.found;
    }
    if (!monochromeNode.isNull() && !monochromeRef.isValid()) {
        monochromePixmap = renderDrawableElement(resolver, monochromeNode, type, layerSize);
        monochrome.found = !monochromePixmap.isNull();
        monochrome.isXml = monochrome.found;
    }
    if (!foreground.found) {
        qDebug() << "Adaptive icon foreground is not renderable:" << (foregroundRef.original().isEmpty() ? QString("inline foreground") : foregroundRef.original());
        return result;
    }

    if (background.isBitmap) backgroundPixmap = resolver.image(background.filePath);
    if (foreground.isBitmap) foregroundVector = resolver.image(foreground.filePath);
    QImage pixmap = render(background, foreground, renderSize, foregroundVector, backgroundPixmap);
    if (pixmap.isNull()) {
        return result;
    }
    if (previewOversample > 1) {
        pixmap = pixmap.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    if (monochrome.isBitmap) monochromePixmap = resolver.image(monochrome.filePath);

    result.valid = true;
    result.image = pixmap;
    result.xmlPath = xml.filePath;
    result.descriptor.xmlPath = xml.filePath;
    result.descriptor.foregroundRef = foregroundRef.original();
    result.descriptor.foregroundPath = foreground.isBitmap ? foreground.filePath : QString();
    result.descriptor.backgroundRef = backgroundRef.original();
    result.descriptor.backgroundPath = background.filePath;
    result.descriptor.backgroundColor = background.color;
    result.descriptor.monochromeRef = monochromeRef.original();
    result.descriptor.monochromePath = monochrome.isBitmap ? monochrome.filePath : QString();
    result.descriptor.monochromeColor = monochrome.color;
    result.descriptor.monochromeMask = monochromeMask(monochromePixmap, monochrome.color,
                                                      adaptiveLayerRect(renderSize), renderSize, size);
    if (!clock.resource.isEmpty() && (clock.resource == iconRef.original()
            || resolver.resolveXml(ResourceRef(clock.resource), type).filePath == xml.filePath)) {
        auto preview = std::make_shared<ClockIcon>();
        preview->metadata = clock;
        preview->size = size;
        preview->bounds = adaptiveLayerRect(renderSize);
        preview->layers = clockLayers(resolver, foregroundNode, type, preview->bounds, clock);
        if (!preview->layers.isEmpty()) {
            preview->background = render(background, foreground, renderSize, {}, backgroundPixmap);
            preview->monochrome = clockLayers(resolver, monochromeNode, type, preview->bounds, clock);
            result.descriptor.clock = preview;
        }
    }
    result.type = type;
    if (liveIcon && !result.descriptor.clock) prepareLiveIcon(resolver, result, renderSize);
    return result;
}

QImage AdaptiveIcon::render(const ResourceResolver::Value &background, const ResourceResolver::Value &foreground, const QSize &size, const QImage &foregroundOverride, const QImage &backgroundOverride)
{
    if (!size.isValid() || !foreground.found) {
        return QImage();
    }

    QImage canvas(size, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    const QRectF layerRect = adaptiveLayerRect(size);

    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);

    if (!backgroundOverride.isNull()) {
        painter.drawImage(layerRect, backgroundOverride, backgroundOverride.rect());
    } else if (background.color.isValid()) {
        painter.fillRect(canvas.rect(), background.color);
    }

    if (!foregroundOverride.isNull()) {
        painter.drawImage(layerRect, foregroundOverride, foregroundOverride.rect());
    }
    painter.end();
    return canvas;
}

QRectF AdaptiveIcon::adaptiveLayerRect(const QSize &size)
{
    static const qreal extraInsetPercentage = 0.25;
    const qreal insetX = size.width() * extraInsetPercentage;
    const qreal insetY = size.height() * extraInsetPercentage;
    return QRectF(-insetX, -insetY, size.width() + insetX * 2.0, size.height() + insetY * 2.0);
}

QSize AdaptiveIcon::adaptiveLayerSize(const QSize &size)
{
    const QRectF rect = adaptiveLayerRect(size);
    return rect.size().toSize();
}

AdaptiveLayers AdaptiveIcon::composeReplacement(const QPixmap &image, const AdaptiveBackground &background, const QSize &size)
{
    AdaptiveLayers layers;
    if (image.isNull() || size.isEmpty() || !background.isValid()) return layers;

    // A 48dp launcher preview shows the central 72dp of a 108dp layer.
    // Keep the entire imported foreground inside that viewport, without a launcher mask.
    const QSize viewport = size * 1.5;
    const QSize layerSize = adaptiveLayerSize(viewport);
    layers.foreground = QPixmap(layerSize);
    layers.background = QPixmap(layerSize);
    if (layers.foreground.isNull() || layers.background.isNull()) return {};
    layers.foreground.fill(Qt::transparent);
    layers.background.fill(background.color);
    const auto drawCentered = [](QPixmap &layer, QPixmap source, const QSize &target, Qt::AspectRatioMode mode) {
        source.setDevicePixelRatio(1);
        const QPixmap scaled = source.scaled(target, mode, Qt::SmoothTransformation);
        QPainter painter(&layer);
        painter.drawPixmap((layer.width() - scaled.width()) / 2, (layer.height() - scaled.height()) / 2, scaled);
    };
    drawCentered(layers.foreground, image, viewport, Qt::KeepAspectRatio);
    if (!background.image.isNull()) {
        drawCentered(layers.background, background.image, layerSize, Qt::KeepAspectRatioByExpanding);
    }

    // The preview and a subsequent reopen use the same inset and sampling.
    ResourceResolver::Value foreground;
    foreground.found = true;
    const auto preview = render({}, foreground, scaledSize(size, previewOversample),
                                layers.foreground.toImage(), layers.background.toImage());
    layers.preview = QPixmap::fromImage(preview.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
    return layers;
}

ResourceResolver::Value AdaptiveIcon::resolveLayer(const ResourceResolver &resolver, const ResourceRef &ref, Icon::Type type, const QSize &size, QImage *pixmap)
{
    const auto value = resolver.resolveBest(ref, type);
    if (!value.isXml) return value;

    const auto rendered = renderDrawableXml(resolver, value.filePath, type, size);
    if (!rendered.isNull()) {
        if (pixmap) *pixmap = rendered;
        return value;
    }

    // Some XML wrappers refer back to a bitmap with the same resource ID.
    const auto bitmap = resolver.resolveBitmap(ref, type);
    return bitmap.found ? bitmap : resolver.resolveColor(ref, type);
}

QImage AdaptiveIcon::renderDrawableXml(const ResourceResolver &resolver, const QString &filePath, Icon::Type type, const QSize &size)
{
    // XML drawables can reference their own resource, directly or via another layer.
    static thread_local QSet<QString> active;
    if (active.contains(filePath) || active.size() >= 32) return {};
    active.insert(filePath);
    const auto cleanup = qScopeGuard([&] { active.remove(filePath); });
    return renderDrawableElement(resolver, resolver.xmlRoot(filePath), type, size);
}

QImage AdaptiveIcon::renderDrawableElement(const ResourceResolver &resolver, const QDomElement &node, Icon::Type type, const QSize &size)
{
    if (!size.isValid() || node.isNull()) {
        return QImage();
    }

    const QString tag = node.tagName();
    if (tag == "vector") {
        return AndroidVectorRenderer::render(resolver, node, size, type);
    }

    if (tag == "color") {
        const QColor color = resolveColorValue(resolver, type, node.attribute("android:color").isEmpty() ? node.text().trimmed() : node.attribute("android:color"));
        if (!color.isValid()) {
            return QImage();
        }
        QImage canvas(size, QImage::Format_ARGB32_Premultiplied);
        canvas.fill(color);
        return canvas;
    }

    if (tag == "shape") {
        QImage canvas(size, QImage::Format_ARGB32_Premultiplied);
        canvas.fill(Qt::transparent);
        QPainter painter(&canvas);
        painter.setRenderHint(QPainter::Antialiasing);
        const QDomElement solid = node.firstChildElement("solid");
        const QDomElement gradient = node.firstChildElement("gradient");
        const QPainterPath path = shapePath(node, size);
        if (!gradient.isNull()) {
            const QColor start = resolveColorValue(resolver, type, drawableAttr(gradient).isEmpty() ? gradient.attribute("android:startColor") : drawableAttr(gradient));
            const QColor end = resolveColorValue(resolver, type, gradient.attribute("android:endColor"));
            QLinearGradient brush(0, size.height(), 0, 0);
            if (gradient.attribute("android:angle").toDouble() == 0.0) {
                brush = QLinearGradient(0, 0, size.width(), 0);
            }
            brush.setColorAt(0, start.isValid() ? start : Qt::transparent);
            brush.setColorAt(1, end.isValid() ? end : start);
            painter.fillPath(path, brush);
        } else if (!solid.isNull()) {
            const QColor color = resolveColorValue(resolver, type, solid.attribute("android:color"));
            painter.fillPath(path, color.isValid() ? color : Qt::transparent);
        }
        const QDomElement stroke = node.firstChildElement("stroke");
        if (!stroke.isNull()) {
            const QColor strokeColor = resolveColorValue(resolver, type, stroke.attribute("android:color"));
            const qreal width = dimensionAttr(stroke.attribute("android:width"), 0.0);
            if (strokeColor.isValid() && width > 0.0) {
                QPen pen(strokeColor, width);
                painter.strokePath(path, pen);
            }
        }
        painter.end();
        return canvas;
    }

    if (tag == "bitmap") {
        const ResourceRef ref(srcAttr(node));
        if (!ref.isValid()) {
            return QImage();
        }

        QImage pixmap;
        const ResourceResolver::Value value = resolveLayer(resolver, ref, type, size, &pixmap);
        if (pixmap.isNull() && value.isBitmap) {
            pixmap = resolver.image(value.filePath);
        } else if (pixmap.isNull() && value.color.isValid()) {
            QImage fill(size, QImage::Format_ARGB32_Premultiplied);
            fill.fill(value.color);
            pixmap = fill;
        }
        if (pixmap.isNull()) {
            return pixmap;
        }

        QImage canvas(size, QImage::Format_ARGB32_Premultiplied);
        canvas.fill(Qt::transparent);
        QPainter painter(&canvas);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(canvas.rect(), pixmap);
        painter.end();
        return canvas;
    }

    if (tag == "layer-list") {
        QImage canvas(size, QImage::Format_ARGB32_Premultiplied);
        canvas.fill(Qt::transparent);
        QPainter painter(&canvas);
        QDomElement item = node.firstChildElement("item");
        while (!item.isNull()) {
            QImage layer;
            const ResourceRef ref(drawableAttr(item));
            if (ref.isValid()) {
                layer = renderDrawableElement(resolver, item, type, size);
            } else {
                QDomElement child = item.firstChildElement();
                if (!child.isNull()) {
                    layer = renderDrawableElement(resolver, child, type, size);
                }
            }
            if (!layer.isNull()) {
                painter.drawImage(canvas.rect(), layer);
            }
            item = item.nextSiblingElement("item");
        }
        painter.end();
        return canvas;
    }

    if (tag == "item" || tag == "rotate" || tag == "inset" || tag == "background" || tag == "foreground" || tag == "monochrome") {
        const QString attr = drawableAttr(node);
        const ResourceRef ref(attr);
        QImage pixmap;
        if (ref.isValid()) {
            ResourceResolver::Value value = resolveLayer(resolver, ref, type, size, &pixmap);
            if (pixmap.isNull() && value.isBitmap) {
                pixmap = resolver.image(value.filePath);
            } else if (pixmap.isNull() && value.color.isValid()) {
                QImage canvas(size, QImage::Format_ARGB32_Premultiplied);
                canvas.fill(value.color);
                pixmap = canvas;
            }
        } else if (attr.startsWith("@android:color/")) {
            QColor color = Qt::transparent;
            const QString name = attr.mid(QString("@android:color/").length());
            if (name == "white") {
                color = Qt::white;
            } else if (name == "black") {
                color = Qt::black;
            } else if (name == "transparent") {
                color = Qt::transparent;
            }
            QImage canvas(size, QImage::Format_ARGB32_Premultiplied);
            canvas.fill(color);
            pixmap = canvas;
        } else {
            const QDomElement child = node.firstChildElement();
            if (!child.isNull()) {
                pixmap = renderDrawableElement(resolver, child, type, size);
            }
        }
        if (pixmap.isNull()) {
            return pixmap;
        }
        if (tag == "item" || tag == "inset") {
            const QString uniformInset = tag == "inset" ? node.attribute("android:inset") : QString();
            const qreal left = dimensionAttrForSize(node.attribute(tag == "inset" ? "android:insetLeft" : "android:left"), size.width(), dimensionAttrForSize(uniformInset, size.width()));
            const qreal top = dimensionAttrForSize(node.attribute(tag == "inset" ? "android:insetTop" : "android:top"), size.height(), dimensionAttrForSize(uniformInset, size.height()));
            const qreal right = dimensionAttrForSize(node.attribute(tag == "inset" ? "android:insetRight" : "android:right"), size.width(), dimensionAttrForSize(uniformInset, size.width()));
            const qreal bottom = dimensionAttrForSize(node.attribute(tag == "inset" ? "android:insetBottom" : "android:bottom"), size.height(), dimensionAttrForSize(uniformInset, size.height()));
            if (!qFuzzyIsNull(left) || !qFuzzyIsNull(top) || !qFuzzyIsNull(right) || !qFuzzyIsNull(bottom)) {
                QImage canvas(size, QImage::Format_ARGB32_Premultiplied);
                canvas.fill(Qt::transparent);
                QPainter painter(&canvas);
                painter.setRenderHint(QPainter::SmoothPixmapTransform);
                painter.drawImage(QRectF(left, top, size.width() - left - right, size.height() - top - bottom), pixmap, pixmap.rect());
                painter.end();
                pixmap = canvas;
            }
        }
        if (tag == "rotate") {
            const qreal degrees = node.attribute("android:fromDegrees").toDouble();
            if (!qFuzzyIsNull(degrees)) {
                const qreal pivotX = percentAttr(node.attribute("android:pivotX"), 0.5) * size.width();
                const qreal pivotY = percentAttr(node.attribute("android:pivotY"), 0.5) * size.height();
                QImage canvas(size, QImage::Format_ARGB32_Premultiplied);
                canvas.fill(Qt::transparent);
                QPainter painter(&canvas);
                painter.setRenderHint(QPainter::SmoothPixmapTransform);
                painter.translate(pivotX, pivotY);
                painter.rotate(degrees);
                painter.translate(-pivotX, -pivotY);
                painter.drawImage(canvas.rect(), pixmap);
                painter.end();
                pixmap = canvas;
            }
        }
        return pixmap;
    }

    qDebug() << "Adaptive drawable XML tag is not renderable:" << tag;
    return QImage();
}

QString AdaptiveIcon::drawableAttr(const QDomElement &node)
{
    QString value = node.attribute("android:drawable");
    if (value.isEmpty()) {
        value = node.attribute("drawable");
    }
    if (value.isEmpty()) {
        const QDomNamedNodeMap attrs = node.attributes();
        for (int i = 0; i < attrs.count(); ++i) {
            const QDomAttr attr = attrs.item(i).toAttr();
            if (attr.name().section(':', -1) == "drawable") {
                value = attr.value();
                break;
            }
        }
    }
    return value.trimmed();
}

QString AdaptiveIcon::srcAttr(const QDomElement &node)
{
    QString value = node.attribute("android:src");
    if (value.isEmpty()) {
        value = node.attribute("src");
    }
    if (value.isEmpty()) {
        const QDomNamedNodeMap attrs = node.attributes();
        for (int i = 0; i < attrs.count(); ++i) {
            const QDomAttr attr = attrs.item(i).toAttr();
            if (attr.name().section(':', -1) == "src") {
                value = attr.value();
                break;
            }
        }
    }
    return value.trimmed();
}

QColor AdaptiveIcon::resolveColorValue(const ResourceResolver &resolver, Icon::Type type, const QString &value)
{
    if (value.startsWith('@')) {
        const ResourceResolver::Value color = resolver.resolveColor(ResourceRef(value), type);
        if (color.found) {
            return color.color;
        }
    }
    return QColor(value);
}

qreal AdaptiveIcon::dimensionAttr(const QString &value, qreal fallback)
{
    QString text = value.trimmed();
    if (text.isEmpty()) {
        return fallback;
    }

    static const QRegularExpression number("^(-?\\d+(?:\\.\\d+)?)");
    const QRegularExpressionMatch match = number.match(text);
    if (!match.hasMatch()) {
        return fallback;
    }

    bool ok = false;
    const qreal result = match.captured(1).toDouble(&ok);
    return ok ? result : fallback;
}

QPainterPath AdaptiveIcon::shapePath(const QDomElement &node, const QSize &size)
{
    QPainterPath path;
    const QRectF rect(0, 0, size.width(), size.height());
    const QString shape = node.attribute("android:shape", "rectangle");
    if (shape == "oval") {
        path.addEllipse(rect);
        return path;
    }

    const QDomElement corners = node.firstChildElement("corners");
    const qreal radius = dimensionAttr(corners.attribute("android:radius"), 0.0);
    const qreal topLeft = dimensionAttr(corners.attribute("android:topLeftRadius"), radius);
    const qreal topRight = dimensionAttr(corners.attribute("android:topRightRadius"), radius);
    const qreal bottomRight = dimensionAttr(corners.attribute("android:bottomRightRadius"), radius);
    const qreal bottomLeft = dimensionAttr(corners.attribute("android:bottomLeftRadius"), radius);
    if (!qFuzzyIsNull(topLeft - topRight)
            || !qFuzzyIsNull(topLeft - bottomRight)
            || !qFuzzyIsNull(topLeft - bottomLeft)) {
        path.moveTo(rect.left() + topLeft, rect.top());
        path.lineTo(rect.right() - topRight, rect.top());
        path.quadTo(rect.right(), rect.top(), rect.right(), rect.top() + topRight);
        path.lineTo(rect.right(), rect.bottom() - bottomRight);
        path.quadTo(rect.right(), rect.bottom(), rect.right() - bottomRight, rect.bottom());
        path.lineTo(rect.left() + bottomLeft, rect.bottom());
        path.quadTo(rect.left(), rect.bottom(), rect.left(), rect.bottom() - bottomLeft);
        path.lineTo(rect.left(), rect.top() + topLeft);
        path.quadTo(rect.left(), rect.top(), rect.left() + topLeft, rect.top());
        path.closeSubpath();
        return path;
    }

    if (radius > 0.0) {
        path.addRoundedRect(rect, radius, radius);
    } else {
        path.addRect(rect);
    }
    return path;
}

qreal AdaptiveIcon::percentAttr(const QString &value, qreal fallback)
{
    QString text = value.trimmed();
    if (text.endsWith('%')) {
        bool ok = false;
        const qreal percent = text.left(text.length() - 1).toDouble(&ok);
        return ok ? percent / 100.0 : fallback;
    }
    bool ok = false;
    const qreal number = text.toDouble(&ok);
    return ok ? number : fallback;
}
