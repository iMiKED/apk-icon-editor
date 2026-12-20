#include "previewmask.h"
#include "androidvectorrenderer.h"
#include <QBuffer>
#include <QFile>
#include <QImageReader>
#include <QPainter>
#include <QRegularExpression>
#include <QSvgRenderer>
#include <QXmlStreamReader>

namespace {
constexpr int edge = 1024;
constexpr int maxBytes = 8 * 1024 * 1024;
constexpr int maxXmlBytes = 1024 * 1024;

QRectF fit(QSizeF size)
{
    size.scale(edge, edge, Qt::KeepAspectRatio);
    return {(edge - size.width()) / 2, (edge - size.height()) / 2, size.width(), size.height()};
}

QImage png(QByteArray data)
{
    QBuffer buffer(&data);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer, "png");
    const auto size = reader.size();
    if (size.isEmpty() || size.width() > 4096 || size.height() > 4096) return {};
    const auto image = reader.read();
    if (!image.hasAlphaChannel()) return {};
    return image.scaled(edge, edge, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

QImage androidPath(QString data, bool evenOdd = false)
{
    data = data.trimmed();
    const auto equals = data.indexOf('=');
    if (equals >= 0) {
        const auto key = data.left(equals).trimmed();
        if (key != "android:pathData" && key != "pathData" && key != "config_icon_mask") return {};
        data = data.mid(equals + 1).trimmed();
    }
    if (data.size() >= 2 && (data.front() == '"' || data.front() == '\'') && data.front() == data.back())
        data = data.mid(1, data.size() - 2);
    auto path = AndroidVectorRenderer::parsePath(data);
    if (path.isEmpty()) return {};
    path.setFillRule(evenOdd ? Qt::OddEvenFill : Qt::WindingFill);
    QImage image(edge, edge, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    // Framework masks use a 100 x 100 viewport, including any padding in the path.
    painter.scale(edge / 100.0, edge / 100.0);
    painter.fillPath(path, Qt::white);
    painter.end();
    return image;
}

QImage xmlMask(const QByteArray &data)
{
    // Only self-contained artwork. Do not follow image links or load animated content.
    QXmlStreamReader xml(data);
    xml.setNamespaceProcessing(false);
    int depth = 0;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isDTD() || xml.isProcessingInstruction()) return {};
        if (xml.isEndElement()) --depth;
        if (!xml.isStartElement()) continue;
        const auto tag = xml.qualifiedName().toString().section(':', -1);
        if (++depth > 64 || tag == "image" || tag == "script" || tag == "foreignObject"
                || tag.startsWith("animate") || tag == "set") return {};
        for (const auto &attr : xml.attributes()) {
            if (attr.qualifiedName().toString().section(':', -1) == "href"
                    && !attr.value().trimmed().startsWith('#')) return {};
        }
    }
    if (xml.hasError()) return {};

    QDomDocument doc;
    if (!doc.setContent(data)) return {};
    auto root = doc.documentElement();
    if (root.tagName() == "svg") {
        QSvgRenderer svg;
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
        svg.setAnimationEnabled(false);
#endif
        if (!svg.load(data) || svg.animated() || svg.viewBoxF().isEmpty()) return {};
        QImage image(edge, edge, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        svg.render(&painter, fit(svg.viewBoxF().size()));
        painter.end();
        return image;
    }
    if (root.tagName() == "resources") {
        root = root.firstChildElement();
        while (!root.isNull() && root.attribute("name") != "config_icon_mask")
            root = root.nextSiblingElement();
    }
    if ((root.tagName() == "string" || root.tagName() == "item")
            && root.attribute("name") == "config_icon_mask") return androidPath(root.text());
    if (root.tagName() == "path") {
        const auto rule = root.attribute("android:fillType", root.attribute("fillType"));
        return androidPath(root.attribute("android:pathData", root.attribute("pathData")),
                           rule == "evenOdd" || rule == "1");
    }
    if (root.tagName() != "vector") return {};
    for (const QString &key : {QString("viewportWidth"), QString("viewportHeight")}) {
        if (!root.hasAttribute("android:" + key) && !root.hasAttribute(key)) root.setAttribute(key, "100");
    }
    const auto width = root.attribute("android:viewportWidth", root.attribute("viewportWidth")).toDouble();
    const auto height = root.attribute("android:viewportHeight", root.attribute("viewportHeight")).toDouble();
    if (!qIsFinite(width) || !qIsFinite(height) || width <= 0 || height <= 0) return {};
    const auto paths = root.elementsByTagName("path");
    for (int i = 0; i < paths.count(); ++i) {
        auto path = paths.at(i).toElement();
        if (!path.hasAttribute("android:fillColor") && !path.hasAttribute("fillColor")
                && !path.hasAttribute("android:strokeColor") && !path.hasAttribute("strokeColor"))
            path.setAttribute("android:fillColor", "#ffffff");
    }
    return AndroidVectorRenderer::render(ResourceResolver(), root, fit({width, height}).size().toSize());
}

QString maskFile(const QString &name)
{
    return "mask-" + name + ".png";
}
}

QImage PreviewMasks::fromFile(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly) || file.size() > maxBytes) return {};
    return fromData(file.read(maxBytes + 1));
}

QImage PreviewMasks::fromData(const QByteArray &data)
{
    if (data.isEmpty() || data.size() > maxBytes) return {};
    QImage source;
    if (data.startsWith("\x89PNG\r\n\x1a\n")) {
        source = png(data);
    } else {
        if (data.size() > maxXmlBytes) return {};
        const auto text = QString::fromUtf8(data).trimmed();
        source = text.startsWith('<') ? xmlMask(data) : androidPath(text);
    }
    if (source.isNull()) return {};

    // Store only coverage. Discard colors, profile, text chunks and original file paths.
    const auto alpha = source.convertToFormat(QImage::Format_Alpha8);
    QImage image(edge, edge, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    const int left = (edge - alpha.width()) / 2;
    const int top = (edge - alpha.height()) / 2;
    bool visible = false, transparent = alpha.size() != image.size();
    for (int y = 0; y < alpha.height(); ++y) {
        const auto *in = alpha.constScanLine(y);
        auto *out = reinterpret_cast<QRgb *>(image.scanLine(top + y)) + left;
        for (int x = 0; x < alpha.width(); ++x) {
            const auto a = in[x];
            out[x] = qRgba(a, a, a, a);
            visible |= a != 0;
            transparent |= a != 255;
        }
    }
    return visible && transparent ? image : QImage();
}

QStringList PreviewMasks::names() const
{
    QStringList result;
    const auto files = directory.entryList({"mask-*.png"}, QDir::Files | QDir::NoSymLinks, QDir::Name);
    for (const auto &file : files) result.append(QFileInfo(file).completeBaseName().mid(5));
    result.removeAll(QString());
    return result;
}

QString PreviewMasks::save(const QString &baseName, const QImage &image) const
{
    if (image.isNull() || !directory.mkpath(".")) return {};
    QString base = baseName.simplified().left(64);
    base.replace(QRegularExpression(R"([\\/:*?"<>|\x00-\x1f])"), "_");
    if (base.isEmpty()) base = "Android";
    QString name = base;
    for (int i = 2; directory.exists(maskFile(name)); ++i)
        name = base + QString(" (%1)").arg(i);

    QFile file(directory.filePath(maskFile(name)));
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) return {};
    if (!image.save(&file, "PNG") || !file.flush()) {
        file.remove();
        return {};
    }
    return name;
}

QImage PreviewMasks::load(const QString &name) const
{
    if (!names().contains(name)) return {};
    return fromFile(directory.filePath(maskFile(name)));
}

bool PreviewMasks::remove(const QString &name) const
{
    return names().contains(name) && QFile::remove(directory.filePath(maskFile(name)));
}
