#include "layereditor.h"
#include "adaptiveicon.h"
#include "globals.h"
#include "layerbutton.h"
#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QImageReader>
#include <QLineEdit>
#include <QListView>
#include <QMenu>
#include <QMimeData>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QScrollArea>
#include <QShortcut>
#include <QSlider>
#include <QSpinBox>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

class ZoomLevel : public QSpinBox
{
public:
    explicit ZoomLevel(LayerCanvas *canvas) : canvas(canvas) {}

protected:
    void stepBy(int steps) override
    {
        interpretText();
        canvas->zoomBy(steps);
        selectAll();
    }

private:
    LayerCanvas *canvas;
};

class DensityCombo : public QComboBox
{
public:
    DensityCombo()
    {
        setAttribute(Qt::WA_Hover);
        setObjectName("layerDensity");
        setView(new QListView(this));
        setMinimumHeight(30);
        setSizeAdjustPolicy(AdjustToContents);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), palette().base());
        p.setPen(hasFocus() || underMouse() ? palette().highlight().color() : palette().mid().color());
        p.drawRect(rect().adjusted(0, 0, -1, -1));
        p.setPen(palette().text().color());
        const auto text = QStyle::visualRect(layoutDirection(), rect(), rect().adjusted(8, 0, -25, 0));
        p.drawText(text, Qt::AlignLeading | Qt::AlignVCenter, currentText());
        const auto arrow = QStyle::visualRect(layoutDirection(), rect(), QRect(width() - 23, (height() - 16) / 2, 16, 16));
        p.drawPixmap(arrow.topLeft(), layerGlyph("chevron-down", palette().text().color(), 16, devicePixelRatioF()));
    }
};

QLabel *heading(const QString &title)
{
    auto *label = new QLabel(title);
    auto font = label->font();
    font.setWeight(QFont::DemiBold);
    label->setFont(font);
    return label;
}

QHBoxLayout *row(QWidget *widget = nullptr)
{
    auto *layout = new QHBoxLayout(widget);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(5);
    return layout;
}

QDoubleSpinBox *number(const QString &name, const QString &label, bool scale = false)
{
    auto *value = new QDoubleSpinBox;
    value->setObjectName(name);
    value->setAccessibleName(label);
    value->setToolTip(label);
    value->setDecimals(1);
    value->setRange(scale ? 10 : -108, scale ? 300 : 108);
    value->setSingleStep(scale ? 1 : .5);
    value->setButtonSymbols(QAbstractSpinBox::NoButtons);
    value->setAlignment(Qt::AlignRight);
    value->setKeyboardTracking(false);
    value->setMinimumHeight(26);
    if (scale) value->setSuffix(" %");
    return value;
}

QString detail(const LayerSource &source, const LayerEdit &edit)
{
    if (edit.kind == LayerEdit::Removed || source.image.isNull()) return LayerEditor::tr("No layer");
    if (edit.kind == LayerEdit::Image) return edit.name.isEmpty() ? LayerEditor::tr("Image") : edit.name;
    if (edit.kind == LayerEdit::Solid) return edit.color.name().toUpper();
    if (source.kind == LayerSource::Color) return source.color.name().toUpper();
    if (source.kind == LayerSource::InlineXml) return LayerEditor::tr("Inline XML");
    return QFileInfo(source.path).fileName();
}

// A flat background can also be encoded as a vector that covers the whole layer.
QColor flatColor(const LayerSource &source)
{
    if (source.kind == LayerSource::Color) return source.color;
    if (source.image.isNull()) return {};
    const auto image = source.image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) return {};
    const auto first = image.pixel(0, 0);
    for (int y = 0; y < image.height(); ++y) {
        const auto *pixels = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            if (pixels[x] != first) return {};
        }
    }
    return image.pixelColor(0, 0);
}

} // namespace

QPixmap LayerEditor::glyph(const QString &key, int size) const
{
    return layerGlyph(key, palette().buttonText().color(), size, devicePixelRatioF());
}

QToolButton *LayerEditor::tool(const QString &key, const QString &hint)
{
    auto *value = new QToolButton(this);
    value->setObjectName(key);
    value->setAccessibleName(hint);
    value->setToolTip(hint);
    value->setFixedSize(29, 29);
    value->setStyleSheet("QToolButton {padding: 2px;}");
    QIcon mark(glyph(key));
    mark.addPixmap(layerGlyph(key, palette().highlightedText().color(), 16, devicePixelRatioF()),
                   QIcon::Normal, QIcon::On);
    value->setIcon(mark);
    return value;
}

QAction *LayerEditor::command(QMenu *menu, QToolButton *button, const QKeySequence &shortcut)
{
    auto *action = menu->addAction(button->icon(), button->accessibleName(), shortcut);
    action->setIconText(button->text());
    button->setDefaultAction(action);
    addAction(action);
    return action;
}

QPushButton *LayerEditor::button(const QString &text, const QString &key)
{
    auto *value = new QPushButton(text, this);
    value->setMinimumHeight(28);
    if (!key.isEmpty()) value->setIcon(glyph(key));
    return value;
}

LayerEditor::LayerEditor(const QList<Icon *> &family, const QList<Icon *> &legacy, Icon *selectedIcon,
                         IconLayer layer, const DrawArea *preview, QWidget *parent)
    : QWidget(parent), icon(selectedIcon), selected(IconLayer::Foreground), initial(icon->layerEdits()),
      draft(initial), paletteColors(preview->previewColors())
{
    setObjectName("layerEditor");
    fileMenu = new QMenu(QApplication::translate("MainWindow", "&File"), this);
    iconMenu = new QMenu(QApplication::translate("MainWindow", "&Icon"), this);
    viewMenu = new QMenu(QApplication::translate("MainWindow", "&View"), this);
    setAcceptDrops(true);
    setStyleSheet("QWidget#layerEditor QPushButton {padding: 3px 4px;}"
                  "QWidget#layerEditor QPushButton:checked, QWidget#layerEditor QToolButton:checked {"
                  " background: palette(highlight); color: palette(highlighted-text); border: 1px solid palette(highlight); }"
                  "QWidget#layerEditor QDoubleSpinBox { background: palette(base); color: palette(text);"
                  " border: 1px solid palette(mid); border-radius: 2px; padding: 2px 6px; }"
                  "QWidget#layerEditor QDoubleSpinBox:focus {border: 1px solid palette(highlight);}");
    for (Icon *member : family) {
        if (member == icon || member->getEntryRole() == icon->getEntryRole()) {
            if (variants.isEmpty() || variants.last()->getType() != member->getType()) variants << member;
            else if (member == icon) variants.last() = member;
        }
    }
    for (auto *variant : variants)
        flatBackgrounds.insert(variant, flatColor(variant->getAdaptiveDescriptor().layers.value(IconLayer::Background)));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(12, 6, 12, 9);
    layout->setSpacing(7);
    auto *head = row();
    auto *mark = new QLabel;
    mark->setPixmap(glyph("layers", 19));
    head->addWidget(mark);
    head->addSpacing(3);
    head->addWidget(heading(tr("Layer editor")));
    head->addSpacing(7);
    auto *resource = new QLabel(icon->getResourceRef() + QStringLiteral("  \u00b7  ") +
                                tr("Densities: %1").arg(variants.size()));
    resource->setTextFormat(Qt::PlainText);
    resource->setToolTip(resource->text());
    resource->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    head->addWidget(resource, 1);
    auto *undoButton = tool("undo-2", tr("Undo"));
    auto *redoButton = tool("redo-2", tr("Redo"));
    head->addWidget(undoButton);
    head->addWidget(redoButton);
    layout->addLayout(head);
    undoAction = command(iconMenu, undoButton, QKeySequence::Undo);
    redoAction = command(iconMenu, redoButton, QKeySequence::Redo);
    connect(undoAction, &QAction::triggered, this, [this] { undo(false); });
    connect(redoAction, &QAction::triggered, this, [this] { undo(true); });
    new QShortcut(QKeySequence(Qt::Key_Escape), this, [this] { emit finished(false); });

    auto *columns = row();
    columns->setSpacing(12);
    auto *stage = new QFrame;
    stage->setObjectName("layerStage");
    const bool dark = palette().window().color().lightness() < 128;
    stage->setStyleSheet(QString("QFrame#layerStage {background: palette(alternate-base);"
                                " border: 1px solid %1; border-radius: 3px;}")
                         .arg(dark ? "#55555a" : "palette(mid)"));
    auto *left = new QVBoxLayout(stage);
    left->setContentsMargins(0, 0, 0, 0);
    left->setSpacing(0);
    columns->addWidget(stage, 1);
    canvas = new LayerCanvas(this);
    canvas->shape = preview->shape();
    buildCanvas(left);
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    auto *panel = new QWidget;
    auto *inspector = new QVBoxLayout(panel);
    inspector->setContentsMargins(1, 0, 2, 0);
    inspector->setSpacing(6);
    buildInspector(inspector);
    scroll->setWidget(panel);
    scroll->viewport()->setAutoFillBackground(false);
    panel->setAutoFillBackground(false);
    scroll->setFixedWidth(qMax(350, fontMetrics().horizontalAdvance("M") * 28));
    columns->addWidget(scroll);
    layout->addLayout(columns, 1);

    auto *footer = row();
    QSet<QString> files;
    bool writable = true;
    for (auto *alternative : legacy) {
        files.insert(alternative->getFilename());
        writable &= !alternative->isReadOnly();
    }
    legacyCheck = new QCheckBox(QApplication::translate("AdaptiveReplacementDialog", "Also update legacy bitmap alternatives")
                                + " (" + QString::number(files.size()) + ")");
    legacyCheck->setVisible(!files.isEmpty());
    legacyCheck->setObjectName("updateLegacyCheck");
    legacyCheck->setEnabled(writable);
    legacyCheck->setProperty("writable", writable);
    footer->addWidget(legacyCheck);
    footer->addStretch();
    apply = button(tr("Apply"));
    apply->setObjectName("applyLayers");
    apply->setStyleSheet("QPushButton:enabled { background: palette(highlight); color: palette(highlighted-text); }");
    auto *cancel = button(tr("Cancel"));
    cancel->setObjectName("cancelLayers");
    for (auto *b : {apply, cancel}) {
        b->setMinimumSize(104, 30);
        footer->addWidget(b);
    }
    layout->addLayout(footer);
    connect(cancel, &QPushButton::clicked, this, [this] { emit finished(false); });
    connect(apply, &QPushButton::clicked, this, [this] { emit finished(true); });
    fileMenu->addSeparator();
    applyAction = fileMenu->addAction(apply->text(), apply, &QPushButton::click);
    fileMenu->addAction(cancel->text(), cancel, &QPushButton::click);
    select(layer == IconLayer::Composite ? IconLayer::Foreground : layer);
}

void LayerEditor::buildCanvas(QVBoxLayout *layout)
{
    auto *bar = row();
    bar->setContentsMargins(10, 7, 10, 7);
    bar->setSpacing(2);
    views = new QButtonGroup(this);
    auto *switches = row();
    switches->setSpacing(0);
    bar->addLayout(switches);
    const QStringList modes = {Icon::layerName(IconLayer::Composite), tr("Layer"), tr("Themed")};
    auto *modeActions = new QActionGroup(viewMenu);
    for (int i = 0; i < modes.size(); ++i) {
        auto *b = button(modes[i]);
        b->setObjectName("viewMode" + QString::number(i));
        b->setStyleSheet("QPushButton {border-radius: 0; padding: 4px 9px;}"
                         "QPushButton:!checked {background: palette(button); border: 1px solid palette(mid);}"
                         "QPushButton:hover {border-color: palette(highlight);}");
        b->setMinimumHeight(30);
        b->setCheckable(true);
        switches->addWidget(b);
        views->addButton(b, i);
        auto *action = viewMenu->addAction(modes[i], b, &QPushButton::click);
        modeActions->addAction(action);
        action->setCheckable(true);
        connect(b, &QPushButton::toggled, action, &QAction::setChecked);
        connect(viewMenu, &QMenu::aboutToShow, action, [b, action] { action->setEnabled(b->isEnabled()); });
    }
    connect(views, &QButtonGroup::idClicked, this, [this](int id) { setMode(LayerCanvas::View(id)); });
    bar->addStretch();
    auto *out = tool("minus", tr("Zoom out"));
    auto *in = tool("plus", tr("Zoom in"));
    auto *fit = tool("scan", tr("Fit preview to window"));
    viewMenu->addSeparator();
    auto *zoomIn = command(viewMenu, in, QKeySequence::ZoomIn);
    auto *zoomOut = command(viewMenu, out, QKeySequence::ZoomOut);
    for (auto *button : {in, out}) {
        button->setAutoRepeat(true);
        button->setAutoRepeatDelay(350);
        button->setAutoRepeatInterval(90);
    }
    auto *actual = viewMenu->addAction("100%", Qt::CTRL | Qt::Key_1, canvas, [this] { canvas->setZoom(100); });
    addAction(actual);
    auto *fitAction = command(viewMenu, fit, Qt::CTRL | Qt::Key_0);
    fitAction->setCheckable(true);
    auto *level = new ZoomLevel(canvas);
    level->setObjectName("canvasZoom");
    level->setRange(1, LayerCanvas::maxZoom);
    level->setSuffix("%");
    level->setButtonSymbols(QAbstractSpinBox::NoButtons);
    level->setAlignment(Qt::AlignCenter);
    level->setKeyboardTracking(false);
    level->setAccessibleName(tr("Preview zoom"));
    level->setToolTip(tr("Preview zoom"));
    level->setFixedSize(qMax(63, fontMetrics().horizontalAdvance("6400%") + 16), 28);
    level->setStyleSheet("QSpinBox { background: palette(base); color: palette(text);"
                         " border: 1px solid palette(mid); padding: 1px; }"
                         "QSpinBox:focus {border: 1px solid palette(highlight);}");
    connect(level, &QSpinBox::valueChanged, canvas, &LayerCanvas::setZoom);
    connect(canvas, &LayerCanvas::zoomChanged, this, [level, fitAction, zoomIn, zoomOut](int percent, bool automatic) {
        const QSignalBlocker block(level);
        level->setValue(percent);
        fitAction->setChecked(automatic);
        zoomIn->setEnabled(percent < level->maximum());
        zoomOut->setEnabled(percent > level->minimum());
    });
    connect(zoomOut, &QAction::triggered, canvas, [this] { canvas->zoomBy(-1); });
    connect(zoomIn, &QAction::triggered, canvas, [this] { canvas->zoomBy(1); });
    connect(fitAction, &QAction::triggered, canvas, &LayerCanvas::fitView);
    bar->addWidget(out);
    bar->addWidget(level);
    bar->addWidget(in);
    bar->addSpacing(4);
    bar->addWidget(fit);
    layout->addLayout(bar);

    viewMenu->addSeparator();
    auto *compareButton = tool("columns-2", tr("Compare with original"));
    compare = command(viewMenu, compareButton);
    compare->setCheckable(true);
    connect(compare, &QAction::triggered, this, [this](bool on) {
        canvas->compare = on;
        canvas->original = false;
        canvas->divider = .5;
        refresh();
    });
    auto *overlay = new QVBoxLayout(canvas);
    overlay->setContentsMargins(9, 9, 9, 9);
    overlay->addWidget(compareButton, 0, Qt::AlignBottom | Qt::AlignRight);
    layout->addWidget(canvas, 1);
    connect(canvas, &LayerCanvas::gestureStarted, this, &LayerEditor::beginGesture);
    connect(canvas, &LayerCanvas::gestureEnded, this, &LayerEditor::endGesture);
    connect(canvas, &LayerCanvas::moved, this, [this](QPointF position) {
        auto edit = draft.at(selected);
        edit.offset = {qBound(-108., position.x(), 108.), qBound(-108., position.y(), 108.)};
        change(edit);
    });
    auto *snapping = row();
    snapping->setContentsMargins(11, 6, 11, 1);
    auto *safe = new QCheckBox(tr("Safe zone"));
    auto *guides = new QCheckBox(tr("Snap to guides"));
    auto *grid = new QCheckBox(tr("Snap to grid"));
    safe->setObjectName("safeZone");
    guides->setObjectName("snapGuides");
    grid->setObjectName("snapGrid");
    for (auto *check : {safe, guides, grid}) {
        auto *action = viewMenu->addAction(check->text(), check, &QCheckBox::click);
        action->setCheckable(true);
        connect(check, &QCheckBox::toggled, action, &QAction::setChecked);
    }
    guides->setChecked(true);
    guides->setToolTip(tr("Snap to the horizontal and vertical centre lines. Hold Alt to move freely."));
    grid->setToolTip(tr("Snap to a 6 dp grid. Hold Alt to move freely."));
    connect(safe, &QCheckBox::toggled, this, [this](bool on) { canvas->safe = on; canvas->update(); });
    connect(guides, &QCheckBox::toggled, this, [this](bool on) { canvas->guides = on; });
    connect(grid, &QCheckBox::toggled, this, [this](bool on) { canvas->grid = on ? 6 : 0; canvas->update(); });
    snapping->addWidget(safe);
    snapping->addStretch();
    snapping->addWidget(guides);
    snapping->addStretch();
    snapping->addWidget(grid);
    layout->addLayout(snapping);

    auto *footer = row();
    footer->setContentsMargins(10, 5, 10, 7);
    footer->setSpacing(3);
    shapes = new QButtonGroup(this);
    const QStringList titles = {"No Mask", "Circle", "Rounded Square", "Squircle", "Teardrop", "Hexagon", "Octagon"};
    const QStringList glyphs = {"square", "circle", "square-round-corner", "squircle", "droplet", "hexagon", "octagon"};
    for (int i = 0; i < titles.size(); ++i) {
        auto *b = new QToolButton;
        b->setObjectName("mask-" + glyphs[i]);
        b->setFixedSize(32, 32);
        b->setStyleSheet("QToolButton {padding: 0; background: transparent; border: 1px solid transparent; border-radius: 2px;}"
                         "QToolButton:hover, QToolButton:focus {border-color: palette(mid); background: palette(button);}"
                         "QToolButton:checked {background: palette(highlight); border-color: palette(link);}");
        b->setCheckable(true);
        b->setChecked(i == canvas->shape);
        b->setToolTip(QApplication::translate("MainWindow", titles[i].toLatin1().constData()));
        b->setAccessibleName(b->toolTip());
        QIcon mark(glyph(glyphs[i], 21));
        mark.addPixmap(layerGlyph(glyphs[i], palette().highlightedText().color(), 21, devicePixelRatioF()),
                       QIcon::Normal, QIcon::On);
        b->setIcon(mark);
        b->setIconSize(QSize(21, 21));
        shapes->addButton(b, i);
        footer->addWidget(b);
    }
    connect(shapes, &QButtonGroup::idClicked, this, [this](int id) {
        canvas->shape = DrawArea::PreviewShape(id);
        refresh();
    });
    footer->addStretch();
    density = new DensityCombo;
    density->setToolTip(tr("Preview density"));
    for (auto *member : variants) {
        const auto size = member->launcherSize();
        density->addItem(ResourceResolver::qualifierForType(member->getType()).toUpper()
                         + QStringLiteral(" \u00b7 %1 \u00d7 %2").arg(size.width()).arg(size.height()));
    }
    int labelWidth = 0;
    for (int i = 0; i < density->count(); ++i)
        labelWidth = qMax(labelWidth, fontMetrics().horizontalAdvance(density->itemText(i)));
    density->setFixedWidth(qMax(154, labelWidth + 36));
    density->setCurrentIndex(variants.indexOf(icon));
    connect(density, &QComboBox::currentIndexChanged, this, [this](int i) {
        if (i < 0) return;
        icon = variants.at(i);
        refresh();
    });
    footer->addWidget(density);
    layout->addLayout(footer);
}

void LayerEditor::buildInspector(QVBoxLayout *layout)
{
    auto *title = row();
    title->addWidget(heading(tr("Icon layers")));
    title->addStretch();
    const auto exportButton = [&](const QString &format, bool xml) {
        auto *b = tool("download", QApplication::translate("MainWindow", xml ? "Save layer XML" : "Save layer PNG"));
        b->setObjectName("export" + format);
        b->setText(format);
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setFixedWidth(63);
        auto *action = command(fileMenu, b, xml ? QKeySequence() : QKeySequence(QKeySequence::Save));
        connect(action, &QAction::triggered, this, [this, xml] { exportLayer(xml); });
        title->addWidget(b);
        return action;
    };
    xmlAction = exportButton("XML", true);
    pngAction = exportButton("PNG", false);
    layout->addLayout(title);

    auto *list = new QFrame;
    list->setFrameStyle(QFrame::StyledPanel);
    list->setAutoFillBackground(true);
    list->setBackgroundRole(QPalette::Base);
    auto *items = new QVBoxLayout(list);
    items->setContentsMargins(3, 3, 3, 3);
    items->setSpacing(2);
    for (auto layer : {IconLayer::Foreground, IconLayer::Background, IconLayer::Monochrome}) {
        auto *line = row();
        auto *b = button(Icon::layerName(layer));
        b->setObjectName("layer-" + Icon::layerKey(layer));
        b->setCheckable(true);
        b->setIconSize(QSize(34, 34));
        b->setAccessibleName(Icon::layerName(layer));
        b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        b->setFixedHeight(qMax(44, 2 * fontMetrics().height() + 9));
        b->setStyleSheet("QPushButton {text-align: left; padding-left: 6px; border: 1px solid transparent;}"
                         "QPushButton:!checked:!hover {background: palette(base); color: palette(text);}"
                         "QPushButton:focus {border: 1px solid palette(highlight);}");
        auto *restore = tool("rotate-ccw", tr("Restore layer") + ": " + Icon::layerName(layer));
        restore->setObjectName("restore-" + Icon::layerKey(layer));
        connect(b, &QPushButton::clicked, this, [this, layer] { select(layer); });
        connect(restore, &QToolButton::clicked, this, [this, layer] {
            select(layer);
            change({});
            select(layer);
        });
        rows.insert(layer, {b, restore});
        line->addWidget(b, 1);
        line->addWidget(restore);
        items->addLayout(line);
    }
    layout->addWidget(list);
    buildControls(layout);
    error = new QLabel;
    error->setWordWrap(true);
    error->setTextFormat(Qt::PlainText);
    error->setStyleSheet(palette().window().color().lightness() < 128 ? "color: #ff8989;" : "color: #ad1616;");
    error->hide();
    layout->addWidget(error);
    layout->addStretch();
    auto *previews = row();
    const auto variant = [&](const QString &title, const QString &name) {
        auto *b = button(title);
        b->setObjectName(name);
        b->setCheckable(true);
        b->setFixedHeight(82);
        b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        auto *layout = new QVBoxLayout(b);
        layout->setContentsMargins(2, 4, 2, 4);
        layout->setSpacing(2);
        auto *art = new QLabel;
        art->setAlignment(Qt::AlignCenter);
        art->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(art);
        auto *text = new QLabel(title);
        text->setAlignment(Qt::AlignCenter);
        text->setAttribute(Qt::WA_TransparentForMouseEvents);
        layout->addWidget(text);
        b->setText({});
        b->setAccessibleName(title);
        previews->addWidget(b, 1);
        return b;
    };
    before = variant(tr("Original"), "originalLayer");
    result = variant(tr("Result"), "resultLayer");
    tinted = variant(tr("Themed"), "themedLayer");
    connect(before, &QPushButton::clicked, this, [this] {
        canvas->original = !canvas->original;
        canvas->compare = false;
        canvas->view = LayerCanvas::Combined;
        refresh();
    });
    connect(result, &QPushButton::clicked, this, [this] { setMode(LayerCanvas::Combined); });
    connect(tinted, &QPushButton::clicked, this, [this] { setMode(LayerCanvas::Themed); });
    layout->addLayout(previews);
}

void LayerEditor::buildControls(QVBoxLayout *layout)
{
    auto *replace = button(tr("Replace image..."), "image-up");
    iconMenu->addSeparator();
    addAction(iconMenu->addAction(replace->icon(), replace->text(), QKeySequence("Ctrl+R"),
                                  this, &LayerEditor::chooseImage));
    imageLine = replace;
    layout->addWidget(replace);
    connect(replace, &QPushButton::clicked, this, &LayerEditor::chooseImage);
    backgroundLine = new QWidget;
    auto *bg = row(backgroundLine);
    pick = button({});
    pick->setFixedSize(32, 29);
    pick->setToolTip(tr("Background color"));
    hex = new QLineEdit;
    hex->setAccessibleName(tr("Background color"));
    hex->setObjectName("backgroundHex");
    hex->setFixedWidth(82);
    hex->setMaxLength(7);
    auto *image = button(tr("Image..."), "image");
    clear = tool("rotate-ccw", tr("Remove background image"));
    clear->setIcon(QIcon(":/gfx/actions/close.png"));
    clear->setObjectName("clearBackground");
    bg->addWidget(pick);
    bg->addWidget(hex);
    bg->addWidget(image, 1);
    bg->addWidget(clear);
    connect(image, &QPushButton::clicked, this, &LayerEditor::chooseImage);
    connect(pick, &QPushButton::clicked, this, [this] {
        setColor(QColorDialog::getColor(QColor(hex->text()), this, tr("Background color")));
    });
    connect(clear, &QToolButton::clicked, this, [this] {
        LayerEdit edit;
        edit.kind = LayerEdit::Solid;
        edit.color = QColor(hex->text());
        if (!edit.color.isValid()) return;
        change(edit);
    });
    connect(hex, &QLineEdit::editingFinished, this, [this] {
        if (refreshing || selected != IconLayer::Background || !hex->isModified()) return;
        hex->setModified(false);
        QString text = hex->text();
        if (!text.startsWith('#')) text.prepend('#');
        const QColor value(text);
        if (!value.isValid() || text.size() != 7) {
            refresh();
            showError(tr("Enter a color as #RRGGBB."));
        } else setColor(value);
    });
    layout->addWidget(backgroundLine);
    maskLine = new QWidget;
    auto *mask = row(maskLine);
    auto *alpha = button(tr("From foreground"), "contrast");
    alpha->setObjectName("useForeground");
    auto *custom = button(tr("Image..."), "image-up");
    remove = tool("trash-2", tr("Remove monochrome layer"));
    remove->setIcon(layerGlyph("trash-2", QColor("#eb5353"), 17, devicePixelRatioF()));
    mask->addWidget(alpha);
    mask->addWidget(custom);
    mask->addWidget(remove);
    connect(custom, &QPushButton::clicked, this, &LayerEditor::chooseImage);
    connect(alpha, &QPushButton::clicked, this, [this] {
        const auto *largest = variants.last();
        LayerEdit edit;
        edit.kind = LayerEdit::Image;
        edit.image = draft.source(*largest, IconLayer::Foreground).image.convertToFormat(QImage::Format_Alpha8);
        edit.name = tr("Foreground alpha");
        change(edit);
        setMode(LayerCanvas::Themed);
    });
    connect(remove, &QToolButton::clicked, this, [this] {
        LayerEdit edit;
        edit.kind = LayerEdit::Removed;
        change(edit);
    });
    layout->addWidget(maskLine);
    auto *title = row();
    positionTitle = heading(tr("Size and position"));
    title->addWidget(positionTitle);
    title->addStretch();
    reset = tool("rotate-ccw", tr("Reset size and position"));
    reset->setObjectName("resetPosition");
    title->addWidget(reset);
    layout->addLayout(title);
    connect(reset, &QToolButton::clicked, this, [this] {
        auto edit = draft.at(selected);
        resetPosition(edit);
        change(edit);
    });
    geometryControls = new QWidget;
    auto *form = new QGridLayout(geometryControls);
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(6);
    scaleSlider = new QSlider(Qt::Horizontal);
    scaleSlider->setRange(10, 300);
    scaleSlider->setAccessibleName(tr("Scale"));
    percent = number("layerScale", tr("Scale"), true);
    connect(canvas, &LayerCanvas::scaleRequested, this, [this](int steps) {
        if (gesture) return;
        auto edit = draft.at(selected);
        const auto scale = qBound(percent->minimum(), edit.scale + steps * percent->singleStep(), percent->maximum());
        if (scale == edit.scale) return;
        edit.scale = scale;
        change(edit, true);
    });
    dx = number("layerX", tr("Horizontal offset"), false);
    dy = number("layerY", tr("Vertical offset"), false);
    form->addWidget(new QLabel(tr("Scale")), 0, 0);
    form->addWidget(scaleSlider, 0, 1, 1, 3);
    form->addWidget(percent, 0, 4, 1, 2);
    form->addWidget(new QLabel(tr("Offset")), 1, 0);
    form->addWidget(new QLabel("X"), 1, 1);
    form->addWidget(dx, 1, 2);
    form->addWidget(new QLabel("Y"), 1, 3);
    form->addWidget(dy, 1, 4);
    form->addWidget(new QLabel("dp"), 1, 5);
    form->setColumnStretch(2, 1);
    form->setColumnStretch(4, 1);
    connect(scaleSlider, &QSlider::sliderPressed, this, &LayerEditor::beginGesture);
    connect(scaleSlider, &QSlider::sliderReleased, this, &LayerEditor::endGesture);
    connect(scaleSlider, &QSlider::valueChanged, this, [this](int value) {
        if (!refreshing) percent->setValue(value);
    });
    for (auto *spin : {percent, dx, dy}) {
        connect(spin, &QDoubleSpinBox::valueChanged, this, [this, spin](double value) {
            if (refreshing) return;
            auto edit = draft.at(selected);
            if (spin == percent) edit.scale = value;
            else if (spin == dx) edit.offset.setX(value);
            else edit.offset.setY(value);
            change(edit);
        });
    }
    auto *align = row();
    auto *fit = button(tr("Fit"), "minimize");
    auto *fill = button(tr("Fill"), "maximize");
    auto *center = button(tr("Center"), "focus");
    for (auto *b : {fit, fill, center}) {
        align->addWidget(b, 1);
        connect(b, &QPushButton::clicked, this, [this, b, center, fill] {
            auto edit = draft.at(selected);
            if (b == center) edit.offset = {};
            else edit.fit(inputImage(), selected == IconLayer::Background, b == fill);
            change(edit);
        });
    }
    form->addLayout(align, 2, 0, 1, 6);
    layout->addWidget(geometryControls);
    colorControls = new QWidget;
    auto *colors = new QGridLayout(colorControls);
    colors->setContentsMargins(1, 1, 1, 1);
    const QStringList choices = {"#1c232b","#ffffff","#dadfe8","#788491","#4a4b60","#302557","#121418","#000000",
                                 "#ba2e48","#be5215","#e3ae34","#15785f","#007e96","#1266bc","#4d47bb","#a03483"};
    for (int i = 0; i < choices.size(); ++i) {
        const auto color = choices[i];
        auto *b = new QToolButton;
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        b->setFixedHeight(27);
        b->setToolTip(color.toUpper());
        b->setAccessibleName(b->toolTip());
        b->setStyleSheet("QToolButton {background: " + color + "; padding: 1px; border: 1px solid palette(mid);}"
                         "QToolButton:hover {border: 2px solid palette(highlight);}");
        connect(b, &QToolButton::clicked, this, [this, color] { setColor(QColor(color)); });
        swatches.insert(color, b);
        colors->addWidget(b, i / 8, i % 8);
    }
    layout->addWidget(colorControls);
}

void LayerEditor::select(IconLayer layer)
{
    selected = layer;
    error->hide();
    setMode(layer == IconLayer::Monochrome ? LayerCanvas::Themed : LayerCanvas::Combined);
}

void LayerEditor::setMode(LayerCanvas::View mode)
{
    wheelScaleTime.invalidate();
    canvas->view = mode;
    canvas->original = canvas->compare = false;
    refresh();
}

QImage LayerEditor::inputImage()
{
    const auto &edit = draft.at(selected);
    return edit.kind == LayerEdit::Image ? edit.image : icon->getAdaptiveDescriptor().layers.value(selected).image;
}

void LayerEditor::resetPosition(LayerEdit &edit)
{
    edit.scale = 100;
    edit.offset = {};
    if (edit.kind != LayerEdit::Image) return;
    if (selected == IconLayer::Foreground) edit.scale = 100. * 72 / 108;
    if (selected == IconLayer::Background) edit.fit(edit.image, true, true);
}

void LayerEditor::setColor(const QColor &value)
{
    if (!value.isValid()) return;
    auto edit = draft.background;
    if (edit.kind != LayerEdit::Image) {
        edit = {};
        if (value != flatBackgrounds.value(icon)) edit.kind = LayerEdit::Solid;
    }
    if (edit.kind != LayerEdit::Original) edit.color = value;
    change(edit);
}

void LayerEditor::beginGesture()
{
    if (gesture) return;
    wheelScaleTime.invalidate();
    previous = {draft, selected};
    gesture = true;
}

void LayerEditor::endGesture()
{
    if (!gesture) return;
    gesture = false;
    if (!(previous.layers == draft)) {
        history.append(previous);
        if (history.size() > 30) history.removeFirst();
        redo.clear();
    }
    previous = {};
    refresh();
}

void LayerEditor::change(const LayerEdit &edit, bool wheel)
{
    if (refreshing) return;
    const bool single = !gesture;
    if (single) {
        // Merge a quick run of wheel ticks without delaying Apply or Undo.
        const bool merge = wheel && wheelScaleTime.isValid() && wheelScaleTime.elapsed() < 400
                && !history.isEmpty() && history.last().layer == selected;
        beginGesture();
        if (merge) previous = history.takeLast();
        if (wheel && !(previous.layers.at(selected) == edit)) wheelScaleTime.start();
    }
    draft.at(selected) = edit;
    canvas->compare = canvas->original = false;
    if ((canvas->view == LayerCanvas::Themed) != (selected == IconLayer::Monochrome)
            && canvas->view != LayerCanvas::Single)
        canvas->view = selected == IconLayer::Monochrome ? LayerCanvas::Themed : LayerCanvas::Combined;
    error->hide();
    if (single) endGesture();
    else refresh();
}

void LayerEditor::undo(bool forward)
{
    auto &from = forward ? redo : history;
    auto &to = forward ? history : redo;
    if (gesture || from.isEmpty()) return;
    const Step step = from.takeLast();
    to.append({draft, step.layer});
    draft = step.layers;
    if (selected == step.layer && canvas->view == LayerCanvas::Single) {
        error->hide();
        setMode(LayerCanvas::Single);
    } else {
        select(step.layer);
    }
}

bool LayerEditor::updateLegacy() const
{
    return legacyCheck->isEnabled() && legacyCheck->isChecked() && !legacyCheck->isHidden();
}

void LayerEditor::showError(const QString &message)
{
    error->setText(message);
    error->show();
}

QPixmap LayerEditor::themed(const LayerEdits &state) const
{
    auto mask = icon->getAdaptiveDescriptor().monochromeMask;
    if (state.monochrome.changed()) {
        const auto image = state.source(*icon, IconLayer::Monochrome).image;
        const auto prepared = AdaptiveIcon::prepareMonochrome(image, icon->launcherSize());
        if (prepared.status != MonochromeLayer::Ready) return {};
        mask = prepared.mask;
    }
    return mask.isNull() ? QPixmap() : Icon::colorizeMask(mask, paletteColors);
}

void LayerEditor::refresh()
{
    refreshing = true;
    const auto &edit = draft.at(selected);
    const bool bg = selected == IconLayer::Background;
    const bool mono = selected == IconLayer::Monochrome;
    const auto active = draft.source(*icon, selected);
    const bool exists = !active.image.isNull();
    const bool colorOnly = bg && (edit.kind == LayerEdit::Solid || !exists ||
                                   (edit.kind == LayerEdit::Original && flatBackgrounds.value(icon).isValid()));
    const auto mask = themed(draft);
    const bool invalid = draft.monochrome.changed() && draft.monochrome.kind != LayerEdit::Removed
            && mask.isNull();
    if (invalid) showError(tr("The monochrome layer must have visible and transparent areas."));
    apply->setEnabled(!invalid && !gesture);
    applyAction->setEnabled(apply->isEnabled());
    undoAction->setEnabled(!gesture && !history.isEmpty());
    redoAction->setEnabled(!gesture && !redo.isEmpty());
    legacyCheck->setEnabled(legacyCheck->property("writable").toBool()
                            && (!(draft.foreground == initial.foreground) || !(draft.background == initial.background)));
    xmlAction->setEnabled(active.hasXml());
    pngAction->setEnabled(exists);
    for (auto it = rows.begin(); it != rows.end(); ++it) {
        const auto id = it.key();
        const auto &item = draft.at(id);
        const auto source = draft.source(*icon, id);
        auto *b = it->button;
        b->setChecked(id == selected);
        const auto origin = icon->getAdaptiveDescriptor().layers.value(id);
        const auto label = detail(item.kind == LayerEdit::Original ? origin : source, item);
        const auto subtitle = (item.changed() ? tr("Modified") + QStringLiteral(" \u00b7 ") : QString()) + label;
        const auto line = b->fontMetrics().elidedText(subtitle, Qt::ElideMiddle, 212);
        b->setText(Icon::layerName(id) + "\n" + QString(line).replace("&","&&"));
        b->setToolTip(subtitle.toHtmlEscaped());
        QPixmap tile(34, 34);
        QPainter p(&tile);
        p.fillRect(tile.rect(), QBrush(DrawArea::transparencyGrid(4)));
        if (!source.image.isNull()) {
            p.setRenderHint(QPainter::SmoothPixmapTransform);
            p.drawImage(tile.rect(), source.pngImage());
        }
        p.end();
        b->setIcon(tile);
        it->restore->setEnabled(item.changed());
    }
    imageLine->setVisible(!bg && !mono);
    backgroundLine->setVisible(bg);
    maskLine->setVisible(mono);
    remove->setEnabled(exists || (icon->hasMonochromeLayer() && edit.kind != LayerEdit::Removed));
    clear->setEnabled(bg && !colorOnly);
    colorControls->setVisible(colorOnly);
    geometryControls->setVisible(!colorOnly && exists);
    positionTitle->setVisible(colorOnly || exists);
    positionTitle->setText(colorOnly ? tr("Background color") : tr("Size and position"));
    reset->setVisible(!colorOnly && exists);
    auto defaults = edit;
    resetPosition(defaults);
    reset->setEnabled(!(defaults == edit));
    percent->setValue(edit.scale);
    scaleSlider->setValue(qRound(edit.scale));
    dx->setValue(edit.offset.x());
    dy->setValue(edit.offset.y());
    if (bg) {
        auto color = edit.color;
        if (!color.isValid()) color = flatBackgrounds.value(icon);
        if (!color.isValid()) color = Qt::white;
        if (!hex->hasFocus() || !hex->isModified()) hex->setText(color.name().toUpper());
        pick->setStyleSheet("QPushButton { background: " + color.name() + ";border: 1px solid palette(mid); }");
        for (auto it = swatches.begin(); it != swatches.end(); ++it) {
            it.value()->setIcon(it.key() == color.name() ?
                QIcon(layerGlyph("check", color.lightness() < 140 ? Qt::white : Qt::black, 16, devicePixelRatioF())) : QIcon());
        }
    }

    if ((canvas->view == LayerCanvas::Themed && mask.isNull()) || (canvas->view == LayerCanvas::Single && !exists))
        canvas->view = LayerCanvas::Combined;
    const bool single = canvas->view == LayerCanvas::Single;
    const bool theme = canvas->view == LayerCanvas::Themed;
    views->button(LayerCanvas::Themed)->setEnabled(!mask.isNull());
    views->button(LayerCanvas::Single)->setEnabled(exists);
    views->button(canvas->view)->setChecked(true);
    for (auto *b : shapes->buttons()) b->setEnabled(!single);
    const auto current = draft.preview(*icon);
    const auto original = icon->originalPreview();
    const auto lhs = single ? QPixmap::fromImage(icon->getAdaptiveDescriptor().layers.value(selected).pngImage())
                            : theme ? themed({}) : original;
    const auto rhs = single ? QPixmap::fromImage(active.pngImage()) : theme ? mask : current;
    if (lhs.isNull()) canvas->compare = false;
    canvas->display(*icon, selected, draft, paletteColors, lhs, rhs,
                    exists && !colorOnly && (single || mono == theme));
    compare->setChecked(canvas->compare);
    compare->setEnabled(!lhs.isNull());
    const auto thumbnail = [&](QPushButton *b, const QPixmap &art, bool checked) {
        b->setChecked(checked);
        b->setEnabled(!art.isNull());
        const auto image = LayerCanvas::masked(art, canvas->shape);
        auto labels = b->findChildren<QLabel *>();
        labels.first()->setPixmap(image.isNull() ? QPixmap() : image.scaled(52,52,Qt::KeepAspectRatio,Qt::SmoothTransformation));
        labels.last()->setStyleSheet(checked ? "color: palette(highlighted-text);" : "color: palette(text);");
    };
    thumbnail(before, original, canvas->original);
    thumbnail(result, current, !canvas->original && !canvas->compare && canvas->view == LayerCanvas::Combined);
    thumbnail(tinted, mask, !canvas->original && !canvas->compare && theme);
    refreshing = false;
}

void LayerEditor::exportLayer(bool xml)
{
    const auto source = draft.source(*icon, selected);
    if (!source.image.isNull() && (!xml || source.hasXml())) emit exportRequested(icon, selected, source, xml);
}

void LayerEditor::chooseImage()
{
    const auto path = QFileDialog::getOpenFileName(this, tr("Replace image..."), {}, Image::Formats::openDialogFilter());
    if (!path.isEmpty()) importImage(path);
}

bool LayerEditor::importImage(const QString &path)
{
    QImageReader reader(path);
    reader.setAutoTransform(true);
    auto image = reader.read();
    if (image.isNull()) {
        showError(reader.errorString());
        return false;
    }
    image.setDevicePixelRatio(1);
    LayerEdit edit;
    edit.kind = LayerEdit::Image;
    edit.name = QFileInfo(path).fileName();
    if (selected == IconLayer::Monochrome) {
        image = image.convertToFormat(QImage::Format_Alpha8);
        if (AdaptiveIcon::prepareMonochrome(image, icon->launcherSize()).status != MonochromeLayer::Ready) {
            showError(tr("The monochrome layer must have visible and transparent areas."));
            return false;
        }
    }
    if (selected == IconLayer::Background) edit.color = QColor(hex->text());
    edit.image = image;
    resetPosition(edit);
    change(edit);
    return true;
}

void LayerEditor::dragEnterEvent(QDragEnterEvent *event)
{
    const auto urls = event->mimeData()->urls();
    if (urls.size() == 1 && urls.first().isLocalFile() &&
            Image::Formats::supported().contains(QFileInfo(urls.first().toLocalFile()).suffix().toLower()))
        event->acceptProposedAction();
}

void LayerEditor::dropEvent(QDropEvent *event)
{
    if (importImage(event->mimeData()->urls().value(0).toLocalFile())) event->acceptProposedAction();
}
