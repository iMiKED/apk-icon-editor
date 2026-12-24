#include "reviewdialog.h"
#include "adaptiveicon.h"
#include "apkfile.h"
#include "densitycombo.h"
#include "drawarea.h"
#include "resourceresolver.h"
#include <QApplication>
#include <QButtonGroup>
#include <QDir>
#include <QFileInfo>
#include <QGridLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QSlider>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QTreeWidget>
#include <algorithm>

namespace {

const QString dot = QStringLiteral(" \u00b7 ");
enum RowRole { EntryIndex = Qt::UserRole, OldValue, NewValue };

QPixmap transparencyGrid(int cell, const QPalette &palette)
{
    auto grid = DrawArea::transparencyGrid(cell);
    if (palette.base().color().lightness() < 128) {
        QPainter p(&grid);
        p.fillRect(grid.rect(), QColor(0, 0, 0, 193));
    }
    return grid;
}

QPixmap layerImage(const LayerSource &source)
{
    QPixmap image = QPixmap::fromImage(source.pngImage());
    if (source.image.format() == QImage::Format_Alpha8 && !image.isNull()) {
        QPainter p(&image);
        p.setCompositionMode(QPainter::CompositionMode_SourceIn);
        p.fillRect(image.rect(), qApp->palette().text());
    }
    return image;
}

QString dimensions(QSize size)
{
    return (size.width() == size.height() ? QString::number(size.width())
        : QStringLiteral("%1 \u00d7 %2").arg(size.width()).arg(size.height())) + " px";
}

QString description(const IconsModel::Change &change)
{
    if (!change.icon) return Icon::tr("Removed");
    if (change.before.preview.isNull()) return ReviewDialog::tr("Added");
    if (change.layer == IconLayer::Composite) return QApplication::translate("LayerEditor", "Modified");
    const auto edit = change.after.adjustments.value(change.layer);
    if (edit.kind == LayerEdit::Removed) return Icon::tr("Removed");
    if (edit.kind == LayerEdit::Solid) return edit.color.name().toUpper();
    if (edit.scale != 100) return QApplication::translate("LayerEditor", "Scale") + " " + QLocale().toString(edit.scale, 'g', 5) + " %";
    if (!edit.offset.isNull()) return QApplication::translate("LayerEditor", "Offset")
        + QString(" %1, %2 dp").arg(edit.offset.x()).arg(edit.offset.y());
    if (!edit.changed()) return QApplication::translate("LayerEditor", "Original");
    if (change.layer == IconLayer::Monochrome) return ReviewDialog::tr("New mask");
    return edit.name.isEmpty() ? QApplication::translate("LayerEditor", "Image") : edit.name;
}

QString layerValue(const IconsModel::Appearance &state, IconLayer layer, const LayerEdit &other)
{
    const auto edit = state.adjustments.value(layer);
    const auto source = state.layers.value(layer);
    if (source.image.isNull()) return ReviewDialog::tr("Not present");
    if (edit.kind == LayerEdit::Solid) return edit.color.name().toUpper();
    if (source.kind == LayerSource::Color) return source.color.name().toUpper();
    QStringList values;
    if (edit.scale != 100 || other.scale != 100)
        values << QLocale().toString(edit.scale, 'g', 5) + " %";
    if (!edit.offset.isNull() || !other.offset.isNull())
        values << QString("(%1, %2) dp").arg(edit.offset.x()).arg(edit.offset.y());
    if (!values.isEmpty()) return values.join(dot);
    if (!edit.name.isEmpty()) return edit.name;
    if (source.hasXml()) return "XML";
    return source.kind == LayerSource::Replacement ? "PNG" : QApplication::translate("LayerEditor", "Image");
}

class ChangeDelegate : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &opt, const QModelIndex &index) const override
    {
        const int h = !index.parent().isValid() ? 32 : index.data(Qt::DecorationRole).isValid() ? 47 : 38;
        return {0, qMax(h, opt.fontMetrics.height() + 10)};
    }

    void paint(QPainter *p, const QStyleOptionViewItem &opt, const QModelIndex &index) const override
    {
        p->save();
        const bool group = !index.parent().isValid();
        const bool selected = opt.state & QStyle::State_Selected;
        const QPalette &pal = opt.palette;
        const QColor fg = selected ? pal.highlightedText().color() : pal.text().color();
        p->fillRect(opt.rect, selected ? pal.highlight() : group ? qApp->palette().window() :
                    opt.state & QStyle::State_MouseOver ? pal.alternateBase() : pal.base());
        auto line = pal.text().color();
        line.setAlpha(30);
        p->setPen(line);
        p->drawLine(opt.rect.bottomLeft(), opt.rect.bottomRight());
        p->setPen(fg);
        const auto text = [&](QRect rect, const QString &s, bool bold = false, int alignment = Qt::AlignLeft) {
            QFont f = opt.font;
            if (bold) f.setWeight(QFont::Bold);
            p->setFont(f);
            p->drawText(rect, alignment | Qt::AlignVCenter,
                        p->fontMetrics().elidedText(s.simplified(), Qt::ElideRight, rect.width()));
        };
        auto r = opt.rect.adjusted(group ? 32 : 28, 0, -12, 0);
        const auto thumb = index.data(Qt::DecorationRole).value<QPixmap>();
        if (group) {
            p->save();
            p->translate(opt.rect.left() + 16, opt.rect.center().y());
            if (!(opt.state & QStyle::State_Open)) p->rotate(-90);
            p->drawPixmap(-7, -7, layerGlyph("chevron-down", fg, 14, p->device()->devicePixelRatioF()));
            p->restore();
            text(r, index.data().toString(), true);
        } else if (!thumb.isNull()) {
            QRect box(r.left(), r.center().y() - 14, 28, 28);
            p->drawTiledPixmap(box, transparencyGrid(5, pal));
            const QSize size = thumb.size().scaled(box.size(), Qt::KeepAspectRatio);
            p->setRenderHint(QPainter::SmoothPixmapTransform);
            p->drawPixmap(QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter, size, box), thumb);
            r.adjust(38, 0, 0, 0);
            const int w = r.width() * 3 / 5;
            text(r.adjusted(0, 0, w - r.width() - 6, 0), index.data().toString());
            text(r.adjusted(w, 0, 0, 0), index.data(NewValue).toString(), false, Qt::AlignRight);
        } else {
            const int a = r.width() * 36 / 100, b = r.width() * 67 / 100;
            text(r.adjusted(0, 0, a - r.width() - 6, 0), index.data().toString());
            text(r.adjusted(a, 0, b - r.width() - 10, 0), index.data(OldValue).toString());
            text(r.adjusted(b + 12, 0, 0, 0), index.data(NewValue).toString(), true);
            p->translate(r.left() + b, r.center().y());
            p->rotate(-90);
            p->drawPixmap(-6, -6, layerGlyph("chevron-down", fg, 12, p->device()->devicePixelRatioF()));
        }
        p->restore();
    }
};

} // namespace

// A horizontal slider provides keyboard navigation as well as a draggable wipe.
class ReviewDialog::Comparison : public QSlider
{
public:
    Comparison() : QSlider(Qt::Horizontal)
    {
        setRange(0, 100);
        setValue(50);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        setMinimumHeight(130);
        setAccessibleName(ReviewDialog::tr("Split comparison"));
        setSplit(false);
    }

    QPixmap before, after;
    bool checker = false;
    bool split = false;
    void setSplit(bool enabled)
    {
        split = enabled;
        setCursor(split ? Qt::SplitHCursor : Qt::ArrowCursor);
        setFocusPolicy(split ? Qt::StrongFocus : Qt::NoFocus);
        update();
    }

protected:
    QRect box() const
    {
        const int side = qMin(height() - fontMetrics().height() - 42, split ? width() - 40 : (width() - 56) / 2);
        return QRect(split ? (width() - side) / 2 : 20, (height() + fontMetrics().height() + 8 - side) / 2, side, side);
    }

    void mousePressEvent(QMouseEvent *e) override
    {
        if (split && e->buttons().testFlag(Qt::LeftButton))
            setValue(qRound(100 * (e->position().x() - box().x()) / box().width()));
    }
    void mouseMoveEvent(QMouseEvent *e) override { mousePressEvent(e); }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::SmoothPixmapTransform);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(palette().text().color());
        const auto left = box();
        const auto right = split ? left : left.translated(width() - left.width() - 40, 0);
        const int x = left.left() + qRound(left.width() * value() / 100.);
        const int labelY = left.top() - fontMetrics().height() - 9;
        for (bool old : {true, false}) {
            const auto &image = old ? before : after;
            const auto target = old ? left : right;
            const int w = split ? target.width() / 2 : target.width();
            p.drawText(QRect(old ? left.x() : right.right() - w + 1, labelY, w, fontMetrics().height()),
                       Qt::AlignCenter, old ? ReviewDialog::tr("Before") : ReviewDialog::tr("After"));
            p.save();
            if (split) p.setClipRect(old ? QRect(0, 0, x, height()) : QRect(x, 0, width() - x, height()));
            if (image.isNull()) {
                QRect empty = target;
                if (split) {
                    if (old) empty.setRight(x - 15);
                    else empty.setLeft(x + 15);
                }
                p.drawText(empty, Qt::AlignCenter | Qt::TextWordWrap, ReviewDialog::tr("Not present"));
            } else {
                const auto size = image.size().scaled(target.size(), Qt::KeepAspectRatio);
                const auto rect = QStyle::alignedRect(Qt::LeftToRight, Qt::AlignCenter, size, target);
                if (checker) p.drawTiledPixmap(rect, transparencyGrid(7, palette()));
                p.drawPixmap(rect, image);
            }
            p.restore();
        }
        if (split) {
            p.setPen(QPen(Qt::white, 2));
            p.drawLine(x, left.top(), x, left.bottom());
            p.setPen(QPen(palette().highlight(), 1));
            p.drawLine(x + 1, left.top(), x + 1, left.bottom());
            p.setBrush(palette().highlight());
            p.setPen(QPen(palette().highlightedText(), hasFocus() ? 2 : 1));
            p.drawEllipse(QPoint(x, left.center().y()), 13, 13);
            p.drawPixmap(x - 8, left.center().y() - 8, layerGlyph("columns-2", palette().highlightedText().color(), 16, devicePixelRatioF()));
        }
    }

};

void ReviewDialog::collect(const Apk::File &file)
{
    const QDir root(file.getContentsPath());
    const auto changes = file.iconsModel.changes();
    for (const auto &change : changes) {
        const auto *icon = change.icon;
        // A single adaptive edit can write seven densities. Do not mix separate
        // launcher entries, calendar days, or the companion Legacy bitmaps.
        auto it = std::find_if(entries.begin(), entries.end(), [&](const Entry &entry) {
            const auto &first = entry.variants.first();
            if (!icon || !first.icon || first.layer != change.layer || first.legacy != change.legacy) return false;
            if (change.legacy) return icon->getFamilyPath() == first.icon->getFamilyPath();
            return icon->sameXmlFamily(first.icon);
        });
        if (it == entries.end()) {
            Entry entry;
            entry.title = change.layer != IconLayer::Composite ? Icon::layerName(change.layer) :
                          change.legacy ? QStringLiteral("Legacy") : change.title;
            if (change.layer == IconLayer::Composite && !change.legacy && !change.density.isEmpty()
                    && (!icon || !icon->isXmlDrawableIcon()))
                entry.title += dot + change.density;
            entry.after = description(change);
            if (icon) entry.resource = icon->getResourceRef();
            entry.path = QDir::toNativeSeparators(root.relativeFilePath(change.path));
            entries.append(entry);
            it = entries.end() - 1;
        }
        it->variants.append(change);
    }

    QTreeWidgetItem *group = nullptr;
    const auto append = [&](const QString &category, int i) {
        if (!group) {
            group = new QTreeWidgetItem(tree);
            group->setFlags(Qt::ItemIsEnabled);
            group->setExpanded(true);
        }
        const auto &entry = entries.at(i);
        auto *item = new QTreeWidgetItem(group, {entry.title});
        item->setData(0, EntryIndex, i);
        item->setData(0, OldValue, entry.before);
        item->setData(0, NewValue, entry.after);
        if (!entry.variants.isEmpty()) {
            const auto &c = entry.variants.last();
            const auto &image = c.icon ? c.after : c.before;
            auto thumb = layerImage(image.layers.value(c.layer));
            if (thumb.isNull()) thumb = image.preview;
            if (!thumb.isNull())
                item->setData(0, Qt::DecorationRole, thumb.scaled(56, 56, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        }
        item->setToolTip(0, Qt::convertFromPlainText(entry.title + "\n" + entry.path + "\n" + entry.after));
        group->setText(0, category + QString("  (%1)").arg(group->childCount()));
    };
    for (int i = 0; i < entries.size(); ++i) {
        auto &entry = entries[i];
        const auto &first = entry.variants.first();
        if (first.layer != IconLayer::Composite || first.legacy) {
            if (std::any_of(entries.cbegin(), entries.cend(), [&](const Entry &other) {
                    return &other != &entry && other.variants.first().layer == first.layer
                            && other.variants.first().legacy == first.legacy;
                })) entry.title = first.title + dot + entry.title;
        }
        append(QApplication::translate("MainWindow", "Icons"), i);
    }

    group = nullptr;
    const auto &model = file.manifestModel;
    const QStringList keys = {"versionCode", "versionName", "minSdkVersion", "targetSdkVersion", "android:label"};
    for (int i = 0; i < model.rowCount(); ++i) {
        const auto old = model.savedValue(ManifestModel::ManifestRow(i));
        const auto value = model.index(i, 0).data();
        if (old == value) continue;
        const auto path = i == ManifestModel::ApplicationLabel ? "AndroidManifest.xml" : "apktool.yml";
        entries.append({model.headerData(i, Qt::Vertical).toString(), old.toString(), value.toString(), keys.at(i), path, {}});
        append(QApplication::translate("MainWindow", "Properties"), entries.size() - 1);
    }
    group = nullptr;
    const auto &titles = file.titlesModel;
    for (int i = 0; i < titles.rowCount(); ++i) {
        const auto &title = titles.title(i);
        if (!title.wasModified()) continue;
        const auto path = titles.index(i, TitlesModel::Path).data().toString();
        const auto dir = path.section('/', 0, 0);
        auto language = titles.index(i, TitlesModel::Language).data().toString();
        if (dir == "values") language = QApplication::translate("MainWindow", "Default");
        else if (language.isEmpty() || language == "C") language = dir.mid(7);
        entries.append({language, title.original(), title.getValue(), title.resource(), QDir::toNativeSeparators("res/" + path), {}});
        append(QApplication::translate("MainWindow", "Translations"), entries.size() - 1);
    }
}

ReviewDialog::ReviewDialog(const Apk::File &file, const DrawArea *preview, QWidget *parent)
    : QDialog(parent), preview(preview)
{
    setWindowTitle(tr("Review Changes") + dot + QFileInfo(file.getFilePath()).fileName());
    setWindowFlag(Qt::WindowMaximizeButtonHint);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setStyleSheet(QString(
        "QTreeWidget#reviewTree, QFrame#reviewDetails {border:1px solid %1; background:palette(base);}"
        "QFrame#reviewHeader, QStackedWidget#reviewPages {background:palette(alternate-base);border-bottom:1px solid %1;}"
        "QToolButton {padding:2px;}"
        "QPushButton:checked, QToolButton:checked, QPushButton#reviewPack:enabled {"
        "background:palette(highlight);color:palette(highlighted-text);border:1px solid %1;border-radius:3px;}"
        "QPushButton#reviewPack:hover:enabled {border-color:palette(highlighted-text);}")
        .arg(palette().base().color().lightness() < 128 ? "#55555a" : "#b6b6b6"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(13, 12, 13, 12);
    layout->setSpacing(12);
    tree = new QTreeWidget;
    tree->setObjectName("reviewTree");
    tree->setHeaderHidden(true);
    tree->setIndentation(0);
    tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tree->setItemDelegate(new ChangeDelegate(tree));
    tree->setMouseTracking(true);
    tree->setExpandsOnDoubleClick(false);
    tree->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    tree->setAccessibleName(tr("Changes"));
    collect(file);

    auto *count = new QLabel(tr("Changes") + "  " + QString::number(entries.size()));
    auto font = count->font();
    font.setWeight(QFont::DemiBold);
    font.setPointSizeF(font.pointSizeF() + 2);
    count->setFont(font);
    layout->addWidget(count);
    auto *body = new QHBoxLayout;
    body->setSpacing(12);
    layout->addLayout(body, 1);
    body->addWidget(tree, 8);
    if (entries.isEmpty()) {
        tree->hide();
        auto *empty = new QLabel(tr("No changes"));
        empty->setAlignment(Qt::AlignCenter);
        empty->setFont(font);
        body->addWidget(empty);
    } else {
        body->addWidget(buildDetails(), 7);
        connect(tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item) {
            if (!item->parent()) item->setExpanded(!item->isExpanded());
            else if (selected && !selected->variants.isEmpty() && selected->variants.first().layer != IconLayer::Composite)
                (layer->isChecked() ? whole : layer)->click();
        });
        connect(tree, &QTreeWidget::currentItemChanged, this, &ReviewDialog::select);
        tree->setCurrentItem(tree->topLevelItem(0)->child(0));
        tree->setFocus();
    }

    auto *buttons = new QHBoxLayout;
    buttons->addStretch();
    auto *close = new QPushButton(QApplication::translate("ResourceDialog", "Close"));
    auto *pack = new QPushButton(QApplication::translate("MainWindow", "Pack APK"));
    pack->setObjectName("reviewPack");
    for (auto *button : {close, pack}) {
        button->setMinimumSize(button == pack ? 122 : 100, 30);
        button->setAutoDefault(false);
        buttons->addWidget(button);
    }
    pack->setEnabled(!entries.isEmpty());
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    connect(pack, &QPushButton::clicked, this, &QDialog::accept);
    layout->addLayout(buttons);
    resize(QSize(943, 580).boundedTo(screen()->availableGeometry().size() - QSize(30, 70)));
}

QWidget *ReviewDialog::buildDetails()
{
    auto *frame = new QFrame;
    frame->setObjectName("reviewDetails");
    auto *layout = new QVBoxLayout(frame);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto *header = new QFrame;
    header->setObjectName("reviewHeader");
    header->setMinimumHeight(47);
    auto *top = new QHBoxLayout(header);
    heading = new QLabel;
    heading->setTextFormat(Qt::PlainText);
    heading->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto font = heading->font();
    font.setWeight(QFont::Bold);
    heading->setFont(font);
    top->addWidget(heading, 1);
    displayModes = new QWidget;
    auto *modes = new QHBoxLayout(displayModes);
    modes->setContentsMargins(0, 0, 0, 0);
    auto *buttons = new QButtonGroup(this);
    for (bool split : {false, true}) {
        auto *button = new QToolButton;
        const QString name = split ? tr("Split comparison") : tr("Side by side");
        button->setObjectName(split ? "reviewSplit" : "reviewSideBySide");
        button->setAccessibleName(name);
        button->setToolTip(name);
        button->setFixedSize(29, 28);
        button->setCheckable(true);
        const QString key = split ? "contrast" : "columns-2";
        QIcon icon(layerGlyph(key, palette().buttonText().color(), 16, devicePixelRatioF()));
        icon.addPixmap(layerGlyph(key, palette().highlightedText().color(), 16, devicePixelRatioF()), QIcon::Normal, QIcon::On);
        button->setIcon(icon);
        buttons->addButton(button, int(split));
        button->setChecked(!split);
        modes->addWidget(button);
    }
    top->addWidget(displayModes);
    layout->addWidget(header);
    pages = new QStackedWidget;
    pages->setObjectName("reviewPages");
    layout->addWidget(pages, 1);
    auto *images = new QWidget;
    auto *stack = new QVBoxLayout(images);
    stack->setContentsMargins(0, 0, 0, 0);
    stack->setSpacing(0);
    comparison = new Comparison;
    comparison->setObjectName("reviewComparison");
    stack->addWidget(comparison, 1);
    connect(buttons, &QButtonGroup::idClicked, this, [this](int id) { comparison->setSplit(id == 1); });
    auto *toolbar = new QHBoxLayout;
    toolbar->setSpacing(6);
    toolbar->setContentsMargins(10, 9, 10, 9);
    whole = new QPushButton(tr("Whole icon"));
    layer = new QPushButton(QApplication::translate("LayerEditor", "Layer"));
    layer->setObjectName("reviewLayer");
    auto *views = new QButtonGroup(this);
    for (auto *button : {whole, layer}) {
        button->setMinimumHeight(28);
        button->setMinimumWidth(button->fontMetrics().horizontalAdvance(button->text()) + 18);
        button->setCheckable(true);
        button->setAutoDefault(false);
        views->addButton(button);
        toolbar->addWidget(button);
    }
    whole->setChecked(true);
    connect(views, &QButtonGroup::buttonClicked, this, &ReviewDialog::updateImages);
    toolbar->addStretch();
    density = new DensityCombo;
    density->setObjectName("reviewDensity");
    density->setMinimumWidth(density->fontMetrics().horizontalAdvance(QStringLiteral("XXXHDPI \u00b7 432 px")) + 40);
    density->setAccessibleName(QApplication::translate("LayerEditor", "Preview density"));
    toolbar->addWidget(density);
    connect(density, &QComboBox::currentIndexChanged, this, &ReviewDialog::updateImages);
    stack->addLayout(toolbar);
    pages->addWidget(images);
    auto *text = new QWidget;
    auto *column = new QVBoxLayout(text);
    for (bool old : {true, false}) {
        auto *value = new QPlainTextEdit;
        value->setObjectName(old ? "reviewBefore" : "reviewAfter");
        value->setReadOnly(true);
        value->setAccessibleName(old ? tr("Before") : tr("After"));
        value->setTabChangesFocus(true);
        column->addWidget(new QLabel(value->accessibleName()));
        column->addWidget(value, 1);
        (old ? beforeText : afterText) = value;
    }
    pages->addWidget(text);
    auto *details = new QGridLayout;
    details->setContentsMargins(11, 11, 11, 11);
    details->setColumnStretch(1, 1);
    details->setHorizontalSpacing(14);
    details->setVerticalSpacing(6);
    for (int i = 0; i < 3; ++i) {
        names[i] = new QLabel;
        values[i] = new QLabel;
        values[i]->setTextFormat(Qt::PlainText);
        values[i]->setTextInteractionFlags(Qt::TextSelectableByMouse);
        values[i]->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        details->addWidget(names[i], i, 0);
        details->addWidget(values[i], i, 1);
    }
    layout->addLayout(details);
    return frame;
}

void ReviewDialog::showDetail(int row, const QString &name, const QString &value)
{
    names[row]->setVisible(!value.isEmpty());
    values[row]->setVisible(!value.isEmpty());
    names[row]->setText(name);
    values[row]->setText(value);
    values[row]->setToolTip(Qt::convertFromPlainText(value));
}

void ReviewDialog::select(QTreeWidgetItem *item)
{
    if (!item || !item->parent()) return;
    selected = &entries.at(item->data(0, EntryIndex).toInt());
    const bool artwork = !selected->variants.isEmpty();
    displayModes->setVisible(artwork);
    pages->setCurrentIndex(artwork ? 0 : 1);
    if (!artwork) {
        heading->setText(selected->title);
        heading->setToolTip(Qt::convertFromPlainText(selected->title));
        beforeText->setPlainText(selected->before);
        afterText->setPlainText(selected->after);
        showDetail(0, tr("File"), selected->path);
        showDetail(1, selected->resource.startsWith('@') ? QApplication::translate("TitlesModel", "Resource") : tr("Parameter"),
                   selected->resource);
        showDetail(2, {}, {});
        return;
    }

    const auto &first = selected->variants.first();
    const bool adaptive = first.layer != IconLayer::Composite;
    whole->setChecked(true);
    whole->setVisible(adaptive);
    layer->setVisible(adaptive);
    const auto previous = density->currentData();
    const QSignalBlocker blocker(density);
    density->clear();
    for (const auto &change : selected->variants) {
        auto label = change.icon ? ResourceResolver::qualifierForType(change.icon->getType()).toUpper() : QString();
        if (label.isEmpty()) label = change.density;
        density->addItem(label, label);
    }
    const int row = density->findData(previous);
    density->setCurrentIndex(row >= 0 ? row : density->count() - 1);
    density->setVisible(density->count() > 1 || adaptive);
    density->setEnabled(density->count() > 1);
    updateImages();
}

void ReviewDialog::updateImages()
{
    if (!selected || density->currentIndex() < 0 || density->currentIndex() >= selected->variants.size()) return;
    const auto &change = selected->variants.at(density->currentIndex());
    const bool adaptive = change.layer != IconLayer::Composite;
    const bool isolated = adaptive && layer->isChecked();
    const bool themed = change.layer == IconLayer::Monochrome;
    heading->setText(isolated ? Icon::layerName(change.layer) : themed ? tr("Themed icon") : change.title);
    heading->setToolTip(Qt::convertFromPlainText(heading->text()));
    const auto image = [&](const IconsModel::Appearance &state) {
        if (isolated) return layerImage(state.layers.value(change.layer));
        if (!adaptive) return state.preview;
        if (themed && state.mask.isNull()) return QPixmap();
        auto pixmap = themed ? Icon::colorizeMask(state.mask, preview->previewColors()) : state.preview;
        // The quick foreground replacement stores raw foreground pixels, not a composite.
        if (!themed && state.foregroundOnly)
            pixmap = AdaptiveIcon::composeLayers(state.layers.value(IconLayer::Foreground).image,
                                                state.layers.value(IconLayer::Background).image, change.icon->launcherSize());
        return preview->applyPreviewMask(pixmap, DrawArea::PreviewShapeRoundedSquare);
    };
    comparison->checker = isolated || !adaptive;
    comparison->before = image(change.before);
    comparison->after = image(change.after);
    comparison->update();
    const auto size = [isolated](const IconsModel::Change &variant, const IconsModel::Appearance &state) {
        if (isolated) return state.layers.value(variant.layer).image.size();
        return state.foregroundOnly ? variant.icon->launcherSize() : state.preview.size();
    };
    for (int i = 0; i < density->count(); ++i) {
        const auto &variant = selected->variants.at(i);
        auto label = density->itemData(i).toString();
        if (!label.isEmpty()) label += dot;
        const auto side = size(variant, variant.after);
        density->setItemText(i, label + dimensions(side.isEmpty() ? size(variant, variant.before) : side));
    }

    const auto densities = QApplication::translate("LayerEditor", "Densities: %1").arg(selected->variants.size());
    const auto resource = QApplication::translate("TitlesModel", "Resource");
    const auto before = size(change, change.before), after = size(change, change.after);
    const auto pixels = before.isEmpty() ? dimensions(after) : after.isEmpty() || before == after ? dimensions(before)
                        : dimensions(before) + QStringLiteral(" \u2192 ") + dimensions(after);
    if (isolated) {
        const auto id = change.layer;
        const auto &original = change.icon->getAdaptiveDescriptor();
        auto source = QFileInfo(original.layers.value(id).path).fileName();
        if (source.isEmpty()) source = id == IconLayer::Foreground ? original.foregroundRef :
                                        id == IconLayer::Background ? original.backgroundRef : original.monochromeRef;
        if (source.isEmpty()) source = selected->resource;
        const auto from = layerValue(change.before, id, change.after.adjustments.value(id));
        const auto to = layerValue(change.after, id, change.before.adjustments.value(id));
        showDetail(0, QApplication::translate("LayerEditor", "Layer"), source);
        showDetail(1, tr("Change"), from == to ? description(change) : from + QStringLiteral(" \u2192 ") + to);
        showDetail(2, tr("Size"), pixels + dot + densities);
    } else if (adaptive) {
        int layers = 0, legacy = 0;
        for (const auto &entry : std::as_const(entries)) {
            if (entry.variants.isEmpty()) continue;
            const auto &other = entry.variants.first();
            if (other.icon && change.icon->sameXmlFamily(other.icon)) ++layers;
            if (other.icon && other.legacy && change.icon->getFamilyPath() == other.icon->getFamilyPath())
                legacy += entry.variants.size();
        }
        showDetail(0, resource, selected->resource);
        showDetail(1, tr("Changed"), tr("Layers: %1").arg(layers) + dot + densities);
        showDetail(2, "Legacy",
                   legacy ? QApplication::translate("LayerEditor", "Densities: %1").arg(legacy) : tr("Unchanged"));
    } else {
        showDetail(0, resource, selected->resource);
        showDetail(1, tr("Size"), pixels + dot + densities);
        showDetail(2, tr("File"), QDir::toNativeSeparators("res/" + change.path.section("/res/", -1)));
    }
}
