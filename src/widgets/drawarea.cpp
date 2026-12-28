#include "drawarea.h"
#include "layerbutton.h"
#include "globals.h"
#include <QApplication>
#include <QFileInfo>
#include <QVBoxLayout>
#include <QEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTransform>

DrawArea::DrawArea(QWidget *parent) : QLabel(parent)
{
#ifndef Q_OS_OSX
    setFont(QFont("Open Sans Light", 12));
#else
    setFont(QFont("Open Sans", 15, QFont::Light));
#endif
    setAlignment(Qt::AlignCenter);
    setAllowHover(true);

    setMouseTracking(true);
    setAutoFillBackground(true);

    icon = NULL;
    bounds = QSize(0, 0);
    background = palette().color(QPalette::Window);
    customBackground = false;
    previewShape = PreviewShapeNone;
    adaptivePreviewMode = AdaptivePreviewNormal;
    layers = new LayerButton(this);
    layers->setFont(QApplication::font());
    layers->hide();
    auto *overlay = new QVBoxLayout(this);
    overlay->setContentsMargins(10, 10, 10, 10);
    auto *tools = new QHBoxLayout;
    tools->addStretch();
    editLayer = new QToolButton(this);
    editLayer->setObjectName("editAdaptive");
    editLayer->setFixedSize(36, 36);
    editLayer->setIconSize(QSize(19, 19));
    editLayer->setStyleSheet("QToolButton { padding: 2px; }");
    editLayer->hide();
    connect(editLayer, &QToolButton::clicked, this, [this]() { emit layers->editRequested(activeLayer); });
    tools->addWidget(editLayer);
    tools->addWidget(layers);
    overlay->addLayout(tools);
    overlay->addStretch();
}

void DrawArea::setIcon(Icon *icon)
{
    if (this->icon != icon) layers->dismissPopup();
    this->icon = icon;
    setLayer(activeLayer);
    setAllowHover(!icon);
    repaint();
}

void DrawArea::setLayer(IconLayer layer)
{
    activeLayer = icon && layer != IconLayer::Composite && !icon->layerSource(layer).image.isNull()
            ? layer : IconLayer::Composite;
    layers->setVisible(icon && icon->isAdaptiveIcon());
    editLayer->setVisible(icon && icon->isAdaptiveIcon() && !icon->isReadOnly());
    editLayer->setToolTip(LayerButton::tr("Edit layer"));
    editLayer->setAccessibleName(editLayer->toolTip());
    editLayer->setIcon(layerGlyph("pencil", palette().buttonText().color(), 19, devicePixelRatioF()));
    layers->refresh();
    const auto path = activeLayer == IconLayer::Composite ? QString() : icon->layerSource(activeLayer).path;
    setToolTip(path.isEmpty() ? QString() : Path::display(path).toHtmlEscaped());
    update();
}

void DrawArea::resetBackground()
{
    background = palette().color(QPalette::Window);
    customBackground = false;
    repaint();
}

void DrawArea::syncPaletteBackground()
{
    if (!customBackground) {
        background = palette().color(QPalette::Window);
    }
    update();
}

void DrawArea::mousePressEvent(QMouseEvent *event)
{
    if (!icon && event->button() == Qt::LeftButton) {
        emit clicked();
    }
    event->accept();
}

QPainterPath DrawArea::maskPath(PreviewShape shape)
{
    QPainterPath path;
    const QRectF square(0, 0, 1, 1);
    switch (shape) {
    case DrawArea::PreviewShapeNone:
        break;
    case DrawArea::PreviewShapeCircle:
        path.addEllipse(square);
        break;
    case DrawArea::PreviewShapeRoundedSquare:
        path.addRoundedRect(square, 0.22, 0.22);
        break;
    case DrawArea::PreviewShapeSquircle:
        path.moveTo(0.5, 0);
        path.cubicTo(0.84, 0, 1, 0.16, 1, 0.5);
        path.cubicTo(1, 0.84, 0.84, 1, 0.5, 1);
        path.cubicTo(0.16, 1, 0, 0.84, 0, 0.5);
        path.cubicTo(0, 0.16, 0.16, 0, 0.5, 0);
        break;
    case DrawArea::PreviewShapeTeardrop:
        path.moveTo(1, 0);
        path.arcTo(square, 90, 270);
        break;
    case DrawArea::PreviewShapeHexagon:
        path.addPolygon({{0.5, 0}, {1, 0.25}, {1, 0.75}, {0.5, 1}, {0, 0.75}, {0, 0.25}});
        break;
    case DrawArea::PreviewShapeOctagon:
        path.addPolygon({{0.293, 0}, {0.707, 0}, {1, 0.293}, {1, 0.707},
                         {0.707, 1}, {0.293, 1}, {0, 0.707}, {0, 0.293}});
        break;
    }
    path.closeSubpath();
    return path;
}

MonochromeColors DrawArea::previewColors() const
{
    if (monochromePalette == PaletteCustom) return customColors;
    MonochromeColors colors;
    if (monochromePalette == PaletteDark
            || (monochromePalette == PaletteAutomatic && palette().window().color().lightness() < 128))
        qSwap(colors.foreground, colors.background);
    return colors;
}

bool DrawArea::usesThemedPreview() const
{
    return icon && activeLayer == IconLayer::Composite
            && adaptivePreviewMode == AdaptivePreviewThemed && icon->hasThemedPixmap();
}

QPixmap DrawArea::previewPixmap() const
{
    if (icon && activeLayer != IconLayer::Composite)
        return QPixmap::fromImage(icon->layerSource(activeLayer).pngImage());
    return icon ? previewFor(*icon, usesThemedPreview(), clockTime, calendarDate) : QPixmap();
}

QPixmap DrawArea::previewFor(const Icon &source, bool themed, const QTime &time, const QDate &date) const
{
    if (!source.isAdaptiveIcon()) return source.getPixmap();

    QImage live;
    if (source.hasClockPreview() && !(themed && source.hasMonochromeEdit()))
        live = source.getAdaptiveDescriptor().clock->render(time, themed);
    else if (source.hasCalendarPreview() && !(themed && source.hasMonochromeEdit()))
        live = source.getAdaptiveDescriptor().calendar->render(date, locale(), themed);
    QPixmap preview = source.getPixmap();
    if (themed) {
        preview = source.getThemedPixmap(previewColors(), live);
    } else if (!live.isNull()) {
        preview = QPixmap::fromImage(live);
    }
    return applyPreviewMask(preview);
}

QPixmap DrawArea::applyPreviewMask(const QPixmap &preview, PreviewShape fallback) const
{
    const auto shape = previewShape == PreviewShapeNone ? fallback : previewShape;
    if (preview.isNull() || (shape == PreviewShapeNone && customMask.isNull())) return preview;

    const int size = qMin(preview.width(), preview.height());
    if (!customMask.isNull()) {
        QPixmap masked(preview.size());
        masked.fill(Qt::transparent);
        QPainter painter(&masked);
        painter.drawImage((preview.width() - size) / 2, (preview.height() - size) / 2,
                          customMask.scaled(size, size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
        painter.drawPixmap(0, 0, preview);
        painter.end();
        return masked;
    }

    QTransform transform;
    transform.translate((preview.width() - size) / 2.0, (preview.height() - size) / 2.0);
    transform.scale(size, size);
    QPixmap masked(preview.size());
    masked.fill(Qt::transparent);
    QPainter painter(&masked);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillPath(transform.map(maskPath(shape)), QBrush(preview));
    painter.end();
    return masked;
}

QPixmap DrawArea::transparencyGrid(int cell)
{
    QPixmap grid(cell * 2, cell * 2);
    grid.fill(QColor(230, 230, 230));
    QPainter tiles(&grid);
    tiles.fillRect(0, 0, cell, cell, QColor(188, 188, 188));
    tiles.fillRect(cell, cell, cell, cell, QColor(188, 188, 188));
    return grid;
}

void DrawArea::paintLayerInfo(QPainter &painter) const
{
    const auto source = icon->layerSource(activeLayer);
    const auto size = source.image.size();
    const auto dimensions = QStringLiteral("%1 \u00d7 %2 px").arg(size.width()).arg(size.height());
    QString label;
    switch (source.kind) {
    case LayerSource::Color: label = source.color.name(QColor::HexArgb).toUpper(); break;
    case LayerSource::Replacement: label = QApplication::translate("MainWindow", "Replacement image"); break;
    case LayerSource::InlineXml:
        label = QApplication::translate("MainWindow", "Inline XML: %1").arg(QFileInfo(source.path).fileName());
        break;
    default: label = QFileInfo(source.path).fileName(); break;
    }

    QFont font = QApplication::font();
    painter.setFont(font);
    painter.setPen(palette().windowText().color());
    const int line = painter.fontMetrics().height() + 1;
    const auto bottom = QRect(12, height() - 10 - line, width() - 24, line);
    const int space = bottom.width() - painter.fontMetrics().horizontalAdvance(dimensions) - 8;
    if (space <= 0) return;
    painter.setOpacity(0.82);
    painter.drawText(bottom, Qt::AlignRight | Qt::AlignVCenter, dimensions);
    QRect text = bottom;
    text.setWidth(space);
    if (!label.isEmpty()) {
        painter.drawText(text, Qt::AlignLeft | Qt::AlignVCenter,
                         painter.fontMetrics().elidedText(label, Qt::ElideMiddle, space));
        text.translate(0, -line);
        text.setWidth(bottom.width());
    }
    font.setWeight(QFont::DemiBold);
    painter.setFont(font);
    painter.setOpacity(1);
    painter.drawText(text, Qt::AlignLeft | Qt::AlignVCenter,
                     painter.fontMetrics().elidedText(Icon::layerName(activeLayer), Qt::ElideRight, text.width()));
}

void DrawArea::paintEvent(QPaintEvent *event)
{
    if (icon && activeLayer != IconLayer::Composite) {
        const auto image = previewPixmap();
        if (image.isNull()) return;
        const int inset = qMax(layers->height() + 20, QFontMetrics(QApplication::font()).height() * 2 + 20);
        const auto available = rect().adjusted(10, inset, -10, -inset);
        if (available.isEmpty()) return;
        QRect target(QPoint(), image.size().scaled(available.size().boundedTo(image.size()), Qt::KeepAspectRatio));
        target.moveCenter(rect().center());
        QPainter painter(this);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        if (customBackground) {
            painter.fillRect(target, background);
        } else {
            painter.drawTiledPixmap(target, transparencyGrid(8));
        }
        painter.drawPixmap(target, image);
        paintLayerInfo(painter);
        return;
    }
    if (icon) {

        // Border bounds:
        const int bx = width() / 2 - bounds.width() / 2;
        const int by = height() / 2 - bounds.height() / 2;
        const int bw = bounds.width();
        const int bh = bounds.height();

        // Paint border and icon:
        QPainter painter(this);
        painter.fillRect(bx + 1, by + 1, bw - 1, bh - 1, background);
        if (background == palette().color(QPalette::Window)) {
            painter.fillRect(bx + 1, by + 1, bw - 1, bh - 1, Qt::Dense7Pattern);
        }
        const QPixmap preview = previewPixmap();
        painter.drawPixmap(width() / 2 - preview.width() / 2, height() / 2 - preview.height() / 2, preview);
        painter.drawRect(bx, by, bw, bh);
        painter.setPen(Qt::lightGray);
        painter.drawRect(bx - 1, by - 1, bw + 2, bh + 2);
        if (icon->isAdaptiveIcon()) paintLayerInfo(painter);
    }
    else {
        QLabel::paintEvent(event);
    }
}

void DrawArea::changeEvent(QEvent *event)
{
    if (editLayer && (event->type() == QEvent::PaletteChange || event->type() == QEvent::LanguageChange)) {
        editLayer->setIcon(layerGlyph("pencil", palette().buttonText().color(), 19, devicePixelRatioF()));
        editLayer->setToolTip(LayerButton::tr("Edit layer"));
        editLayer->setAccessibleName(editLayer->toolTip());
    }
    if (event->type() == QEvent::PaletteChange) {
        syncPaletteBackground();
    }
    QLabel::changeEvent(event);
}

void DrawArea::setAllowHover(bool allow)
{
    QString style =
        "DrawArea { background: url(:/gfx/background.png)"
        "no-repeat bottom left;"
        "border: 1px solid gray; }"
    ;
    if (allow) style += "DrawArea::hover { background-color: palette(base); }";
    setStyleSheet(style);
    setCursor(allow ? Qt::PointingHandCursor : Qt::ArrowCursor);
}
