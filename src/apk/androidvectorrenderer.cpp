#include "androidvectorrenderer.h"
#include "resourceref.h"
#include <QConicalGradient>
#include <QFile>
#include <QGuiApplication>
#include <QLinearGradient>
#include <QPainter>
#include <QPen>
#include <QRadialGradient>
#include <QRegularExpression>
#include <QTextStream>
#include <QtMath>
#include <algorithm>
#include <cmath>
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
#include <QStringConverter>
#endif

static void setUtf8Encoding(QTextStream &stream)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    stream.setEncoding(QStringConverter::Utf8);
#else
    stream.setCodec("UTF-8");
#endif
}

AndroidVectorRenderer::Parser::Parser(const QString &pathData)
    : data(pathData)
{
}

bool AndroidVectorRenderer::Parser::hasMore() const
{
    return pos < data.length();
}

void AndroidVectorRenderer::Parser::skipSeparators()
{
    while (hasMore()) {
        const QChar ch = data.at(pos);
        if (!ch.isSpace() && ch != ',') {
            break;
        }
        ++pos;
    }
}

bool AndroidVectorRenderer::Parser::nextIsCommand()
{
    skipSeparators();
    return hasMore() && data.at(pos).isLetter();
}

QChar AndroidVectorRenderer::Parser::readCommand()
{
    skipSeparators();
    return hasMore() ? data.at(pos++) : QChar();
}

bool AndroidVectorRenderer::Parser::readNumber(qreal *value)
{
    skipSeparators();
    static const QRegularExpression numberPattern(QStringLiteral(R"(^[+-]?(?:(?:\d+\.\d*)|(?:\.\d+)|(?:\d+))(?:[eE][+-]?\d+)?)"));
    const QRegularExpressionMatch match = numberPattern.match(data.mid(pos));
    if (!match.hasMatch()) {
        return false;
    }

    *value = match.captured(0).toDouble();
    pos += match.capturedLength(0);
    skipSeparators();
    return true;
}

QPainterPath AndroidVectorRenderer::Parser::parse()
{
    QChar command;
    while (hasMore()) {
        if (nextIsCommand()) {
            command = readCommand();
        } else if (command.isNull()) {
            break;
        }

        const bool relative = command.isLower();
        const QChar op = command.toUpper();
        if (op == 'Z') {
            path.closeSubpath();
            current = subpathStart;
            previousCommand = op;
            command = QChar();
            continue;
        }

        bool firstMove = true;
        while (hasMore() && !nextIsCommand()) {
            qreal x = 0, y = 0, x1 = 0, y1 = 0, x2 = 0, y2 = 0, rx = 0, ry = 0, angle = 0, large = 0, sweep = 0;
            if (op == 'M') {
                if (!readNumber(&x) || !readNumber(&y)) break;
                QPointF p(x, y);
                if (relative) p += current;
                if (firstMove) {
                    path.moveTo(p);
                    subpathStart = p;
                    firstMove = false;
                } else {
                    path.lineTo(p);
                }
                current = p;
            } else if (op == 'L') {
                if (!readNumber(&x) || !readNumber(&y)) break;
                QPointF p(x, y);
                if (relative) p += current;
                path.lineTo(p);
                current = p;
            } else if (op == 'H') {
                if (!readNumber(&x)) break;
                if (relative) x += current.x();
                current.setX(x);
                path.lineTo(current);
            } else if (op == 'V') {
                if (!readNumber(&y)) break;
                if (relative) y += current.y();
                current.setY(y);
                path.lineTo(current);
            } else if (op == 'C') {
                if (!readNumber(&x1) || !readNumber(&y1) || !readNumber(&x2) || !readNumber(&y2) || !readNumber(&x) || !readNumber(&y)) break;
                QPointF c1(x1, y1), c2(x2, y2), p(x, y);
                if (relative) {
                    c1 += current; c2 += current; p += current;
                }
                path.cubicTo(c1, c2, p);
                lastControl = c2;
                current = p;
            } else if (op == 'S') {
                if (!readNumber(&x2) || !readNumber(&y2) || !readNumber(&x) || !readNumber(&y)) break;
                QPointF c1 = (previousCommand == 'C' || previousCommand == 'S') ? current * 2 - lastControl : current;
                QPointF c2(x2, y2), p(x, y);
                if (relative) {
                    c2 += current; p += current;
                }
                path.cubicTo(c1, c2, p);
                lastControl = c2;
                current = p;
            } else if (op == 'Q') {
                if (!readNumber(&x1) || !readNumber(&y1) || !readNumber(&x) || !readNumber(&y)) break;
                QPointF c(x1, y1), p(x, y);
                if (relative) {
                    c += current; p += current;
                }
                path.quadTo(c, p);
                lastControl = c;
                current = p;
            } else if (op == 'T') {
                if (!readNumber(&x) || !readNumber(&y)) break;
                QPointF c = (previousCommand == 'Q' || previousCommand == 'T') ? current * 2 - lastControl : current;
                QPointF p(x, y);
                if (relative) p += current;
                path.quadTo(c, p);
                lastControl = c;
                current = p;
            } else if (op == 'A') {
                if (!readNumber(&rx) || !readNumber(&ry) || !readNumber(&angle) || !readNumber(&large) || !readNumber(&sweep) || !readNumber(&x) || !readNumber(&y)) break;
                QPointF p(x, y);
                if (relative) p += current;
                AndroidVectorRenderer::arcTo(this, current, rx, ry, angle, large != 0, sweep != 0, p);
                current = p;
            } else {
                break;
            }
            previousCommand = op;
        }
    }
    return path;
}

QPixmap AndroidVectorRenderer::render(const ResourceResolver &resolver, const QString &filePath, const QSize &size)
{
    QFile file(filePath);
    if (!size.isValid() || !file.open(QFile::ReadOnly | QFile::Text)) {
        return QPixmap();
    }

    QTextStream stream(&file);
    setUtf8Encoding(stream);
    QDomDocument doc;
    if (!doc.setContent(stream.readAll())) {
        return QPixmap();
    }

    const QDomElement root = doc.documentElement();
    return render(resolver, root, size);
}

QPixmap AndroidVectorRenderer::render(const ResourceResolver &resolver, const QDomElement &root, const QSize &size)
{
    if (root.tagName() != "vector" || size.isEmpty()) {
        return QPixmap();
    }

    const qreal viewportWidth = numberAttr(root, "viewportWidth", size.width());
    const qreal viewportHeight = numberAttr(root, "viewportHeight", size.height());
    if (viewportWidth <= 0 || viewportHeight <= 0) {
        return QPixmap();
    }

    QImage canvas(size, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::transparent);
    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(size.width() / viewportWidth, size.height() / viewportHeight);

    QDomElement child = root.firstChildElement();
    while (!child.isNull()) {
        renderNode(resolver, &painter, child);
        child = child.nextSiblingElement();
    }
    painter.end();

    // Apply the drawable's opacity to the composited image, not to overlapping paths.
    const qreal alpha = qBound<qreal>(0, numberAttr(root, "alpha", 1), 1);
    if (alpha < 1) {
        QPainter opacity(&canvas);
        opacity.setCompositionMode(QPainter::CompositionMode_DestinationIn);
        opacity.fillRect(canvas.rect(), QColor::fromRgbF(0, 0, 0, alpha));
    }
    if (!stringAttr(root, "tint").isEmpty()) {
        const QBrush tint = resolveBrush(resolver, root, "tint");
        if (tint.style() == Qt::SolidPattern) applyTint(canvas, tint.color(), stringAttr(root, "tintMode"));
    }
    if (QGuiApplication::layoutDirection() == Qt::RightToLeft) {
        const auto mirrored = stringAttr(root, "autoMirrored");
        if (mirrored == "true" || mirrored == "1") canvas = canvas.mirrored(true, false);
    }
    return QPixmap::fromImage(canvas);
}

void AndroidVectorRenderer::applyTint(QImage &image, const QColor &color, const QString &mode)
{
    if (mode == "multiply" || mode == "14") {
        // Android's XML multiply is MODULATE, including alpha. Qt Multiply uses source-over alpha.
        const QRgb tint = qPremultiply(color.rgba());
        const auto product = [](int a, int b) { return (a * b + 127) / 255; };
        for (int y = 0; y < image.height(); ++y) {
            auto *row = reinterpret_cast<QRgb *>(image.scanLine(y));
            for (int x = 0; x < image.width(); ++x) {
                const QRgb pixel = row[x];
                row[x] = qRgba(product(qRed(pixel), qRed(tint)), product(qGreen(pixel), qGreen(tint)),
                               product(qBlue(pixel), qBlue(tint)), product(qAlpha(pixel), qAlpha(tint)));
            }
        }
        return;
    }

    auto blend = QPainter::CompositionMode_SourceIn;
    if (mode == "src_over" || mode == "3") blend = QPainter::CompositionMode_SourceOver;
    else if (mode == "src_atop" || mode == "9") blend = QPainter::CompositionMode_SourceAtop;
    else if (mode == "screen" || mode == "15") blend = QPainter::CompositionMode_Screen;
    else if (mode == "add" || mode == "16") blend = QPainter::CompositionMode_Plus;
    QPainter painter(&image);
    painter.setCompositionMode(blend);
    painter.fillRect(image.rect(), color);
}

static Qt::FillRule fillRule(const QString &value)
{
    return value == "evenOdd" || value == "1" ? Qt::OddEvenFill : Qt::WindingFill;
}

void AndroidVectorRenderer::renderNode(const ResourceResolver &resolver, QPainter *painter, const QDomElement &node)
{
    if (node.tagName() == "group") {
        renderGroup(resolver, painter, node);
    } else if (node.tagName() == "path") {
        renderPath(resolver, painter, node);
    } else if (node.tagName() == "clip-path") {
        Parser parser(stringAttr(node, "pathData"));
        QPainterPath clip = parser.parse();
        clip.setFillRule(fillRule(stringAttr(node, "fillType")));
        painter->setClipPath(clip, Qt::IntersectClip);
    }
}

void AndroidVectorRenderer::renderGroup(const ResourceResolver &resolver, QPainter *painter, const QDomElement &node)
{
    painter->save();
    const qreal pivotX = numberAttr(node, "pivotX");
    const qreal pivotY = numberAttr(node, "pivotY");
    painter->translate(numberAttr(node, "translateX"), numberAttr(node, "translateY"));
    painter->translate(pivotX, pivotY);
    const qreal rotation = numberAttr(node, "rotation");
    if (!qFuzzyIsNull(rotation)) {
        painter->rotate(rotation);
    }
    painter->scale(numberAttr(node, "scaleX", 1), numberAttr(node, "scaleY", 1));
    painter->translate(-pivotX, -pivotY);

    QDomElement child = node.firstChildElement();
    while (!child.isNull()) {
        renderNode(resolver, painter, child);
        child = child.nextSiblingElement();
    }
    painter->restore();
}

// A sub-curve preserves the original tangents, scaled to its parameter interval.
static void appendSegment(QPainterPath &out, const QPainterPath &segment, qreal from, qreal to, bool move)
{
    const QPointF start = segment.pointAtPercent(from);
    const QPointF end = segment.pointAtPercent(to);
    if (move) out.moveTo(start);
    if (segment.elementAt(1).isLineTo()) {
        out.lineTo(end);
        return;
    }

    const QPointF p0 = segment.elementAt(0), p1 = segment.elementAt(1);
    const QPointF p2 = segment.elementAt(2), p3 = segment.elementAt(3);
    const auto handle = [&](qreal t) {
        const qreal u = 1 - t;
        return ((p1 - p0) * (u * u) + (p2 - p1) * (2 * u * t) + (p3 - p2) * (t * t)) * (to - from);
    };
    out.cubicTo(start + handle(from), end - handle(to), end);
}

static QPainterPath trimPath(const QPainterPath &path, qreal start, qreal end, qreal offset)
{
    if (start == 0 && end == 1) return path;
    if (start == end) return {};

    // Android measures only the first contour before applying group transforms.
    // Qt 6.8 exposes length and curve parameters, but not QPainterPath::trimmed().
    struct Segment {
        QPainterPath path;
        qreal length;
    };
    QList<Segment> segments;
    qreal length = 0;
    for (int i = 1; i < path.elementCount(); ++i) {
        const auto element = path.elementAt(i);
        if (element.isMoveTo()) break;
        QPainterPath segment(path.elementAt(i - 1));
        if (element.isLineTo()) {
            segment.lineTo(element);
        } else {
            segment.cubicTo(element, path.elementAt(i + 1), path.elementAt(i + 2));
            i += 2;
        }
        const qreal size = segment.length();
        if (size > 0) {
            segments.append({segment, size});
            length += size;
        }
    }

    QPainterPath result;
    const auto appendRange = [&](qreal first, qreal last) {
        bool move = true;
        qreal position = 0;
        for (const auto &segment : segments) {
            if (position >= last) break;
            const qreal next = position + segment.length;
            if (next > first) {
                const qreal from = first <= position ? 0 : segment.path.percentAtLength(first - position);
                const qreal to = last >= next ? 1 : segment.path.percentAtLength(last - position);
                appendSegment(result, segment.path, from, to, move);
                move = false;
            }
            position = next;
        }
    };
    const qreal first = std::fmod(start + offset, 1.0) * length;
    const qreal last = std::fmod(end + offset, 1.0) * length;
    if (first > last) {
        appendRange(first, length);
        appendRange(0, last);
    } else if (first < last) {
        appendRange(first, last);
    }
    return result;
}

void AndroidVectorRenderer::renderPath(const ResourceResolver &resolver, QPainter *painter, const QDomElement &node)
{
    Parser parser(stringAttr(node, "pathData"));
    QPainterPath path = trimPath(parser.parse(), numberAttr(node, "trimPathStart"),
                                 numberAttr(node, "trimPathEnd", 1), numberAttr(node, "trimPathOffset"));
    if (path.isEmpty()) {
        return;
    }

    path.setFillRule(fillRule(stringAttr(node, "fillType")));
    const QBrush fill = resolveBrush(resolver, node, "fillColor");
    const QBrush stroke = resolveBrush(resolver, node, "strokeColor");
    const qreal width = numberAttr(node, "strokeWidth");

    // Opacity multiplies the brush's own alpha, including the alpha at every gradient stop.
    painter->save();
    const qreal opacity = painter->opacity();
    if (fill.style() != Qt::NoBrush) {
        painter->setOpacity(opacity * qBound<qreal>(0, numberAttr(node, "fillAlpha", 1), 1));
        painter->fillPath(path, fill);
    }
    if (stroke.style() != Qt::NoBrush && width >= 0) {
        const QString cap = stringAttr(node, "strokeLineCap");
        const QString join = stringAttr(node, "strokeLineJoin");
        QPen pen(stroke, width, Qt::SolidLine, Qt::FlatCap, Qt::SvgMiterJoin);
        if (cap == "round" || cap == "1") pen.setCapStyle(Qt::RoundCap);
        else if (cap == "square" || cap == "2") pen.setCapStyle(Qt::SquareCap);
        if (join == "round" || join == "1") pen.setJoinStyle(Qt::RoundJoin);
        else if (join == "bevel" || join == "2") pen.setJoinStyle(Qt::BevelJoin);
        pen.setMiterLimit(qMax<qreal>(0, numberAttr(node, "strokeMiterLimit", 4)));
        painter->setOpacity(opacity * qBound<qreal>(0, numberAttr(node, "strokeAlpha", 1), 1));
        painter->strokePath(path, pen);
    }
    painter->restore();
}

QBrush AndroidVectorRenderer::resolveBrush(const ResourceResolver &resolver, const QDomElement &node, const QString &name)
{
    for (auto attr = node.firstChildElement("aapt:attr"); !attr.isNull(); attr = attr.nextSiblingElement("aapt:attr")) {
        if (attr.attribute("name").section(':', -1) != name) continue;
        const auto gradient = attr.firstChildElement("gradient");
        if (!gradient.isNull()) return gradientBrush(resolver, gradient);
    }

    const QString value = stringAttr(node, name);
    if (value.isEmpty()) return {};
    const QColor color = resolveColor(resolver, value);
    if (color.isValid()) return QBrush(color);

    const ResourceRef ref(value);
    if (!ref.isValid()) return {};
    const auto xml = resolver.resolveXml(ref);
    if (!xml.found) return {};

    QFile file(xml.filePath);
    QDomDocument doc;
    if (!file.open(QFile::ReadOnly) || !doc.setContent(file.readAll())) return {};
    const QDomElement root = doc.documentElement();
    if (root.tagName() == "gradient") return gradientBrush(resolver, root);
    if (root.tagName() == "selector") {
        // A static launcher preview uses the default (unqualified) state.
        auto item = root.firstChildElement("item");
        auto selected = item;
        for (; !item.isNull(); item = item.nextSiblingElement("item")) {
            bool conditional = false;
            const auto attributes = item.attributes();
            for (int i = 0; i < attributes.size(); ++i) {
                if (attributes.item(i).nodeName().section(':', -1).startsWith("state_")) {
                    conditional = true;
                    break;
                }
            }
            if (!conditional) {
                selected = item;
                break;
            }
        }
        QColor selectedColor = resolveColor(resolver, stringAttr(selected, "color"));
        if (selectedColor.isValid()) {
            selectedColor.setAlphaF(selectedColor.alphaF() * qBound<qreal>(0, numberAttr(selected, "alpha", 1), 1));
            return QBrush(selectedColor);
        }
    }
    return {};
}

QBrush AndroidVectorRenderer::gradientBrush(const ResourceResolver &resolver, const QDomElement &root)
{
    QGradient gradient;
    const QString type = stringAttr(root, "type");
    const bool sweep = type == "sweep" || type == "2";
    if (type == "radial" || type == "1") {
        const qreal radius = numberAttr(root, "gradientRadius");
        if (radius <= 0) return {};
        gradient = QRadialGradient(numberAttr(root, "centerX"), numberAttr(root, "centerY"), radius);
    } else if (sweep) {
        gradient = QConicalGradient(numberAttr(root, "centerX"), numberAttr(root, "centerY"), 0);
    } else {
        gradient = QLinearGradient(numberAttr(root, "startX"), numberAttr(root, "startY"),
                                   numberAttr(root, "endX"), numberAttr(root, "endY"));
    }
    const QString tile = stringAttr(root, "tileMode");
    if (tile == "repeat" || tile == "1") gradient.setSpread(QGradient::RepeatSpread);
    else if (tile == "mirror" || tile == "2") gradient.setSpread(QGradient::ReflectSpread);

    QGradientStops stops;
    for (auto item = root.firstChildElement("item"); !item.isNull(); item = item.nextSiblingElement("item")) {
        const qreal offset = numberAttr(item, "offset", -1);
        const QColor color = resolveColor(resolver, stringAttr(item, "color"));
        if (offset < 0 || offset > 1 || !color.isValid()) return {};
        stops.append({offset, color});
    }
    // Explicit stops take precedence over the two- or three-color shorthand.
    if (stops.isEmpty()) {
        const auto color = [&](const QString &name) {
            const auto value = stringAttr(root, name);
            return value.isEmpty() ? QColor(Qt::transparent) : resolveColor(resolver, value);
        };
        stops.append({0, color("startColor")});
        if (!stringAttr(root, "centerColor").isEmpty()) stops.append({0.5, color("centerColor")});
        stops.append({1, color("endColor")});
        for (const auto &stop : stops) {
            if (!stop.second.isValid()) return {};
        }
    }

    if (sweep) {
        // Android sweeps clockwise, QConicalGradient counterclockwise.
        std::reverse(stops.begin(), stops.end());
        for (auto &stop : stops) stop.first = 1 - stop.first;
    }
    // Separate equal offsets after reversing: rounding 1 - offset can merge them again.
    QGradientStops distinct;
    for (qsizetype i = 0; i < stops.size(); ++i) {
        const auto start = stops.at(i);
        if (!distinct.isEmpty() && start.first < distinct.last().first) return {};
        const auto first = i;
        while (i + 1 < stops.size() && stops.at(i + 1).first == start.first) ++i;
        if (i != first && start.first > 0) {
            distinct.append({std::nextafter(start.first, 0.0), start.second});
        }
        distinct.append(stops.at(i));
    }
    gradient.setStops(distinct);
    return QBrush(gradient);
}

QColor AndroidVectorRenderer::resolveColor(const ResourceResolver &resolver, const QString &value)
{
    if (value == "@android:color/white") return Qt::white;
    if (value == "@android:color/black") return Qt::black;
    if (value == "@android:color/transparent") return Qt::transparent;
    if (value.startsWith('@')) {
        const ResourceRef ref(value);
        return ref.isValid() ? resolver.resolveColor(ref).color : QColor();
    }
    QString text = value.trimmed();
    if (text.length() == 5 && text.startsWith('#')) {
        QString expanded("#");
        for (const QChar ch : text.mid(1)) expanded += QString(2, ch);
        text = expanded;
    }
    if (text.length() == 9 && text.startsWith('#')) {
        bool ok = false;
        const uint argb = text.mid(1).toUInt(&ok, 16);
        if (ok) {
            return QColor((argb >> 16) & 0xff, (argb >> 8) & 0xff, argb & 0xff, (argb >> 24) & 0xff);
        }
    }
    return QColor(text);
}

qreal AndroidVectorRenderer::numberAttr(const QDomElement &node, const QString &name, qreal fallback)
{
    const QString value = stringAttr(node, name);
    if (value.isEmpty()) {
        return fallback;
    }

    QString number = value;
    number.remove(QStringLiteral("dp"));
    bool ok = false;
    const qreal result = number.toDouble(&ok);
    return ok && qIsFinite(result) ? result : fallback;
}

QString AndroidVectorRenderer::stringAttr(const QDomElement &node, const QString &name)
{
    QString value = node.attribute("android:" + name);
    if (value.isEmpty()) {
        value = node.attribute(name);
    }
    return value.trimmed();
}

void AndroidVectorRenderer::arcTo(Parser *parser, const QPointF &from, qreal rx, qreal ry, qreal rotation, bool largeArc, bool sweep, const QPointF &to)
{
    if (qFuzzyIsNull(rx) || qFuzzyIsNull(ry) || from == to) {
        parser->path.lineTo(to);
        return;
    }

    rx = qAbs(rx);
    ry = qAbs(ry);
    const qreal phi = qDegreesToRadians(rotation);
    const qreal cosPhi = qCos(phi);
    const qreal sinPhi = qSin(phi);
    const qreal dx = (from.x() - to.x()) / 2.0;
    const qreal dy = (from.y() - to.y()) / 2.0;
    const qreal x1p = cosPhi * dx + sinPhi * dy;
    const qreal y1p = -sinPhi * dx + cosPhi * dy;

    const qreal lambda = (x1p * x1p) / (rx * rx) + (y1p * y1p) / (ry * ry);
    if (lambda > 1) {
        const qreal scale = qSqrt(lambda);
        rx *= scale;
        ry *= scale;
    }

    const qreal rx2 = rx * rx;
    const qreal ry2 = ry * ry;
    const qreal x1p2 = x1p * x1p;
    const qreal y1p2 = y1p * y1p;
    const qreal sign = (largeArc == sweep) ? -1.0 : 1.0;
    const qreal coef = sign * qSqrt(qMax<qreal>(0, (rx2 * ry2 - rx2 * y1p2 - ry2 * x1p2) / (rx2 * y1p2 + ry2 * x1p2)));
    const qreal cxp = coef * (rx * y1p / ry);
    const qreal cyp = coef * (-ry * x1p / rx);
    const qreal cx = cosPhi * cxp - sinPhi * cyp + (from.x() + to.x()) / 2.0;
    const qreal cy = sinPhi * cxp + cosPhi * cyp + (from.y() + to.y()) / 2.0;

    auto angleBetween = [](qreal ux, qreal uy, qreal vx, qreal vy) {
        const qreal dot = ux * vx + uy * vy;
        const qreal len = qSqrt((ux * ux + uy * uy) * (vx * vx + vy * vy));
        qreal angle = qAcos(qBound<qreal>(-1, dot / len, 1));
        if (ux * vy - uy * vx < 0) {
            angle = -angle;
        }
        return angle;
    };

    const qreal ux = (x1p - cxp) / rx;
    const qreal uy = (y1p - cyp) / ry;
    const qreal vx = (-x1p - cxp) / rx;
    const qreal vy = (-y1p - cyp) / ry;
    qreal start = angleBetween(1, 0, ux, uy);
    qreal delta = angleBetween(ux, uy, vx, vy);
    if (!sweep && delta > 0) delta -= 2 * M_PI;
    if (sweep && delta < 0) delta += 2 * M_PI;

    const int segments = qCeil(qAbs(delta) / (M_PI / 2.0));
    const qreal step = delta / segments;
    for (int i = 0; i < segments; ++i) {
        const qreal t1 = start + i * step;
        const qreal t2 = t1 + step;
        const qreal alpha = 4.0 / 3.0 * qTan((t2 - t1) / 4.0);
        QPointF p1(rx * (qCos(t1) - alpha * qSin(t1)), ry * (qSin(t1) + alpha * qCos(t1)));
        QPointF p2(rx * (qCos(t2) + alpha * qSin(t2)), ry * (qSin(t2) - alpha * qCos(t2)));
        QPointF p(rx * qCos(t2), ry * qSin(t2));
        auto map = [&](const QPointF &pt) {
            return QPointF(cx + cosPhi * pt.x() - sinPhi * pt.y(), cy + sinPhi * pt.x() + cosPhi * pt.y());
        };
        parser->path.cubicTo(map(p1), map(p2), map(p));
    }
}
