#ifndef ADAPTIVEICON_H
#define ADAPTIVEICON_H

#include "resourceref.h"
#include "resourceresolver.h"
#include <QDomElement>
#include <QPainterPath>
#include <QImage>

class AdaptiveIcon
{
public:
    struct Result {
        bool valid = false;
        QImage image;
        QString xmlPath;
        AdaptiveIconDescriptor descriptor;
        Icon::Type type = Icon::Unknown;
    };

    static Result resolve(const ResourceResolver &resolver, const ResourceRef &iconRef, Icon::Type type, const QSize &size,
                          const ClockMetadata &clock = {}, bool liveIcon = false);
    static QImage renderDrawableXml(const ResourceResolver &resolver, const QString &filePath, Icon::Type type, const QSize &size);
    static QImage previewLayer(const LayerSource &source, const ResourceResolver &resolver, Icon::Type type, int side);
    static AdaptiveLayers composeReplacement(const QPixmap &image, const AdaptiveBackground &background, const QSize &size);
    static QPixmap composeLayers(const QImage &foreground, const QImage &background, const QSize &size);
    static MonochromeLayer prepareMonochrome(const QImage &source, const QSize &size, bool fitViewport = false);

private:
    static void prepareLiveIcon(const ResourceResolver &resolver, Result &result, const QSize &renderSize);
    static QList<ClockIcon::Layer> clockLayers(const ResourceResolver &resolver, const QDomElement &node, Icon::Type type,
                                               const QRectF &bounds, const ClockMetadata &clock);
    static QImage render(const ResourceResolver::Value &background, const ResourceResolver::Value &foreground, const QSize &size, const QImage &foregroundOverride = QImage(), const QImage &backgroundOverride = QImage());
    static QRectF adaptiveLayerRect(const QSize &size);
    static QSize adaptiveLayerSize(const QSize &size);
    static ResourceResolver::Value resolveLayer(const ResourceResolver &resolver, const ResourceRef &ref, Icon::Type type, const QSize &size, QImage *pixmap);
    static QImage renderDrawableElement(const ResourceResolver &resolver, const QDomElement &node, Icon::Type type, const QSize &size);
    static QColor resolveColorValue(const ResourceResolver &resolver, Icon::Type type, const QString &value);
    static qreal dimensionAttr(const QString &value, qreal fallback = 0.0);
    static QPainterPath shapePath(const QDomElement &node, const QSize &size);
    static qreal percentAttr(const QString &value, qreal fallback = 0.5);
};

#endif // ADAPTIVEICON_H
