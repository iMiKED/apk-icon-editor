#include "adaptiveicon.h"
#include "androidvectorrenderer.h"
#include <QDomDocument>
#include <QLinearGradient>
#include <QPainter>
#include <QPen>
#include <QRegularExpression>
#include <QScopeGuard>
#include <algorithm>

static QSize scaledSize(const QSize &size, int scale)
{
    return QSize(size.width() * scale, size.height() * scale);
}

static const int previewOversample = 2;

static QByteArray inlineDrawableXml(const QDomElement &layer)
{
    QDomDocument result;
    auto drawable = result.importNode(layer.firstChildElement(), true).toElement();
    if (drawable.isNull()) return {};
    // Namespace declarations can live on either enclosing element.
    for (auto node = layer; !node.isNull(); node = node.parentNode().toElement()) {
        const auto attributes = node.attributes();
        for (int i = 0; i < attributes.count(); ++i) {
            const auto attr = attributes.item(i);
            const auto name = attr.nodeName();
            if ((name == "xmlns" || name.startsWith("xmlns:")) && !drawable.hasAttribute(name))
                drawable.setAttribute(name, attr.nodeValue());
        }
    }
    result.appendChild(drawable);
    return result.toByteArray(4);
}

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
    const ResourceRef resource(resolver.styledAttribute(node, "drawable", type));
    if (list.isNull() && (resource.isValid() || resource.isAttribute())) list = resolver.xmlRoot(resolver.resolveXml(resource, type).filePath);
    if (list.tagName() != "layer-list") return {};
    const QSize size = bounds.size().toSize();
    QList<ClockIcon::Layer> layers;
    for (auto item = list.firstChildElement("item"); !item.isNull(); item = item.nextSiblingElement("item")) {
        const auto index = layers.size();
        if (index >= 32) return {};
        ClockIcon::Layer layer;
        if (index == clock.hour || index == clock.minute || index == clock.second) {
            auto rotation = item.firstChildElement("rotate");
            const ResourceRef ref(resolver.styledAttribute(item, "drawable", type));
            if (rotation.isNull() && (ref.isValid() || ref.isAttribute())) rotation = resolver.xmlRoot(resolver.resolveXml(ref, type).filePath);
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

    const QDomElement root = resolver.xmlRoot(xml.filePath, &result.descriptor.originalXml);
    if (root.tagName() != "adaptive-icon") {
        return result;
    }

    const QDomElement backgroundNode = root.firstChildElement("background");
    const QDomElement foregroundNode = root.firstChildElement("foreground");
    const QDomElement monochromeNode = root.firstChildElement("monochrome");
    const ResourceRef backgroundRef(resolver.styledAttribute(backgroundNode, "drawable", type));
    const ResourceRef foregroundRef(resolver.styledAttribute(foregroundNode, "drawable", type));
    const ResourceRef monochromeRef(resolver.styledAttribute(monochromeNode, "drawable", type));
    const QSize renderSize = scaledSize(size, previewOversample);
    const QSize layerSize = adaptiveLayerSize(renderSize);

    QImage backgroundPixmap;
    QImage foregroundVector;
    QImage monochromePixmap;
    const auto layer = [&](const QDomElement &node, const ResourceRef &ref, QImage *image) {
        if (!ref.original().isEmpty()) return resolveLayer(resolver, ref, type, layerSize, image);
        *image = renderDrawableElement(resolver, node, type, layerSize);
        ResourceResolver::Value value;
        value.found = value.isXml = !image->isNull();
        return value;
    };
    const auto background = layer(backgroundNode, backgroundRef, &backgroundPixmap);
    const auto foreground = layer(foregroundNode, foregroundRef, &foregroundVector);
    const auto monochrome = layer(monochromeNode, monochromeRef, &monochromePixmap);
    if (!foreground.found) {
        resolver.unresolved(iconRef.original(), "foreground: " + foregroundRef.original());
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
    result.descriptor.monochromeDeclared = !monochromeNode.isNull();
    result.descriptor.monochromePath = monochrome.isBitmap ? monochrome.filePath : QString();
    result.descriptor.monochromeColor = monochrome.color;
    result.descriptor.monochromeMask = monochromeMask(monochromePixmap, monochrome.color,
                                                      adaptiveLayerRect(renderSize), renderSize, size);
    // The launcher crops the outer margin. Keep it for inspection and export.
    // Raster resources retain their own pixels; scalable artwork uses a 108dp canvas.
    const QSize canvas = adaptiveLayerSize(size * 1.5);
    const auto retain = [&](IconLayer id, const ResourceResolver::Value &value, QImage image) {
        LayerSource source;
        source.path = value.filePath;
        if (value.isXml) {
            source.kind = value.filePath.isEmpty() ? LayerSource::InlineXml : LayerSource::Xml;
            if (source.kind == LayerSource::InlineXml) {
                source.path = xml.filePath;
                source.inlineXml = inlineDrawableXml(root.firstChildElement(Icon::layerKey(id)));
            }
            image = image.scaled(canvas, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        } else if (value.color.isValid()) {
            source.kind = LayerSource::Color;
            source.color = value.color;
            image = QImage(canvas, QImage::Format_ARGB32_Premultiplied);
            image.fill(value.color);
        }
        if (image.isNull()) return;
        source.image = id == IconLayer::Monochrome ? image.convertToFormat(QImage::Format_Alpha8) : image;
        result.descriptor.layers.insert(id, source);
    };
    retain(IconLayer::Foreground, foreground, foregroundVector);
    retain(IconLayer::Background, background, backgroundPixmap);
    retain(IconLayer::Monochrome, monochrome, monochromePixmap);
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
    } else if (foreground.color.isValid()) {
        painter.fillRect(canvas.rect(), foreground.color);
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

static MonochromeLayer::Status coverage(const QImage &alpha)
{
    Q_ASSERT(alpha.format() == QImage::Format_Alpha8);
    int low = 255, high = 0;
    for (int y = 0; y < alpha.height(); ++y) {
        const auto *line = alpha.constScanLine(y);
        const auto bounds = std::minmax_element(line, line + alpha.width());
        low = qMin(low, int(*bounds.first));
        high = qMax(high, int(*bounds.second));
        if (low != high) return MonochromeLayer::Ready;
    }
    return high == 0 ? MonochromeLayer::Empty : MonochromeLayer::Solid;
}

MonochromeLayer AdaptiveIcon::prepareMonochrome(const QImage &source, const QSize &size, bool fitViewport)
{
    if (source.isNull() || size.isEmpty()) return {};
    MonochromeLayer result;
    auto alpha = source.convertToFormat(QImage::Format_Alpha8);
    if (alpha.isNull()) return {};
    result.status = coverage(alpha);
    if (result.status != MonochromeLayer::Ready) return result;

    // A whole-icon import fits the visible 72dp. Raw layers use the entire 108dp canvas.
    const QSize viewport = size * 1.5;
    const QSize canvas = adaptiveLayerSize(viewport);
    alpha.setDevicePixelRatio(1);
    const auto scaled = alpha.convertToFormat(QImage::Format_ARGB32_Premultiplied)
            .scaled(fitViewport ? viewport : canvas, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QImage layer(canvas, QImage::Format_ARGB32_Premultiplied);
    if (layer.isNull() || scaled.isNull()) return {};
    layer.fill(Qt::transparent);
    QPainter painter(&layer);
    painter.drawImage((canvas.width() - scaled.width()) / 2, (canvas.height() - scaled.height()) / 2, scaled);
    painter.end();
    result.image = layer.convertToFormat(QImage::Format_Alpha8);
    const auto renderSize = scaledSize(size, previewOversample);
    result.mask = monochromeMask(layer, {}, adaptiveLayerRect(renderSize), renderSize, size);
    result.status = result.mask.isNull() ? MonochromeLayer::Empty : coverage(result.mask);
    return result;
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
    layers.preview = composeLayers(layers.foreground.toImage(), layers.background.toImage(), size);
    return layers;
}

QPixmap AdaptiveIcon::composeLayers(const QImage &foreground, const QImage &background, const QSize &size)
{
    if (foreground.isNull() || size.isEmpty()) return {};
    ResourceResolver::Value value;
    value.found = true;
    const auto preview = render({}, value, scaledSize(size, previewOversample), foreground, background);
    return QPixmap::fromImage(preview.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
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

QImage AdaptiveIcon::previewLayer(const LayerSource &source, const ResourceResolver &resolver, Icon::Type type, int side)
{
    const QSize size(side, side);
    if (source.kind == LayerSource::Xml) return renderDrawableXml(resolver, source.path, type, size);
    QDomDocument doc;
    if (!doc.setContent(source.inlineXml)) return {};
    return renderDrawableElement(resolver, doc.documentElement(), type, size);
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
        const auto value = resolver.styledAttribute(node, "color", type);
        const QColor color = resolveColorValue(resolver, type, value.isEmpty() ? node.text().trimmed() : value);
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
            const QColor start = resolveColorValue(resolver, type, resolver.styledAttribute(gradient, "startColor", type));
            const QColor end = resolveColorValue(resolver, type, resolver.styledAttribute(gradient, "endColor", type));
            QLinearGradient brush(0, size.height(), 0, 0);
            if (gradient.attribute("android:angle").toDouble() == 0.0) {
                brush = QLinearGradient(0, 0, size.width(), 0);
            }
            brush.setColorAt(0, start.isValid() ? start : Qt::transparent);
            brush.setColorAt(1, end.isValid() ? end : start);
            painter.fillPath(path, brush);
        } else if (!solid.isNull()) {
            const QColor color = resolveColorValue(resolver, type, resolver.styledAttribute(solid, "color", type));
            painter.fillPath(path, color.isValid() ? color : Qt::transparent);
        }
        const QDomElement stroke = node.firstChildElement("stroke");
        if (!stroke.isNull()) {
            const QColor strokeColor = resolveColorValue(resolver, type, resolver.styledAttribute(stroke, "color", type));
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
        const ResourceRef ref(resolver.styledAttribute(node, "src", type));
        if (!ref.isValid() && !ref.isAttribute()) {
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
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        QDomElement item = node.firstChildElement("item");
        while (!item.isNull()) {
            const QImage layer = renderDrawableElement(resolver, item, type, size);
            if (!layer.isNull()) {
                painter.drawImage(canvas.rect(), layer);
            }
            item = item.nextSiblingElement("item");
        }
        painter.end();
        return canvas;
    }

    if (tag == "item" || tag == "rotate" || tag == "inset" || tag == "background" || tag == "foreground" || tag == "monochrome") {
        const QString attr = resolver.styledAttribute(node, "drawable", type);
        const ResourceRef ref(attr);
        QImage pixmap;
        if (!attr.isEmpty()) {
            ResourceResolver::Value value = resolveLayer(resolver, ref, type, size, &pixmap);
            if (pixmap.isNull() && value.isBitmap) {
                pixmap = resolver.image(value.filePath);
            } else if (pixmap.isNull() && value.color.isValid()) {
                QImage canvas(size, QImage::Format_ARGB32_Premultiplied);
                canvas.fill(value.color);
                pixmap = canvas;
            }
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

    resolver.unresolved("<" + tag + ">");
    return QImage();
}

QColor AdaptiveIcon::resolveColorValue(const ResourceResolver &resolver, Icon::Type type, const QString &value)
{
    return resolver.resolveColor(ResourceRef(value), type).color;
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
