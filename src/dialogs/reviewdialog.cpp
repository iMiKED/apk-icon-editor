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
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScreen>
#include <QScrollBar>
#include <QShortcut>
#include <QSlider>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QTreeWidget>
#include <algorithm>
#include <numeric>

namespace {

const QString dot = QStringLiteral(" \u00b7 ");
enum RowRole { EntryIndex = Qt::UserRole, OldValue, NewValue, Category };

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
        if (index.column() == 1) {
            p->restore();
            return;
        }
        p->setPen(fg);
        const auto text = [&](QRect rect, const QString &s, bool bold = false, int alignment = Qt::AlignLeft) {
            QFont f = opt.font;
            if (bold) f.setWeight(QFont::Bold);
            p->setFont(f);
            p->drawText(rect, alignment | Qt::AlignVCenter,
                        p->fontMetrics().elidedText(s.simplified(), Qt::ElideRight, rect.width()));
        };
        auto r = opt.rect.adjusted(group ? 32 : 28, 0, -5, 0);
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

void ReviewDialog::collect()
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

    const auto addRestore = [this](QTreeWidgetItem *item, const QString &label) {
        auto *button = new QToolButton;
        button->setObjectName(item->parent() ? "reviewRestore" : "reviewRestoreGroup");
        button->setFocusPolicy(Qt::NoFocus);
        button->setAutoRaise(true);
        button->setToolTip(Qt::convertFromPlainText(label));
        button->setAccessibleName(label);
        button->setIcon(layerGlyph("rotate-ccw", palette().text().color(), 15, devicePixelRatioF()));
        button->setIconSize({15, 15});
        tree->setItemWidget(item, 1, button);
        connect(button, &QToolButton::clicked, this, [this, item]() {
            if (item->parent()) {
                restore({item->data(0, EntryIndex).toInt()});
            } else {
                QList<int> rows;
                for (int i = 0; i < item->childCount(); ++i)
                    rows.append(item->child(i)->data(0, EntryIndex).toInt());
                restore(rows, tr("Revert all changes in %1?").arg(item->data(0, Category).toString()),
                        !entries.at(rows.first()).variants.isEmpty());
            }
        });
    };
    QTreeWidgetItem *group = nullptr;
    const auto append = [&](const QString &category, int i) {
        if (!group) {
            group = new QTreeWidgetItem(tree);
            group->setFlags(Qt::ItemIsEnabled);
            group->setData(0, Category, category);
            group->setExpanded(true);
            addRestore(group, tr("Restore group: %1").arg(category));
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
        addRestore(item, tr("Restore original value: %1").arg(entry.title));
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
    auto &model = file.manifestModel;
    const QStringList keys = {"versionCode", "versionName", "minSdkVersion", "targetSdkVersion", "android:label"};
    for (int i = 0; i < model.rowCount(); ++i) {
        const auto old = model.savedValue(ManifestModel::ManifestRow(i));
        const auto value = model.index(i, 0).data();
        if (old == value) continue;
        const auto path = i == ManifestModel::ApplicationLabel ? "AndroidManifest.xml" : "apktool.yml";
        entries.append({model.headerData(i, Qt::Vertical).toString(), old.toString(), value.toString(), keys.at(i), path, {}, &model, i});
        append(QApplication::translate("MainWindow", "Properties"), entries.size() - 1);
    }
    group = nullptr;
    auto &titles = file.titlesModel;
    for (int i = 0; i < titles.rowCount(); ++i) {
        const auto &title = titles.title(i);
        if (!title.wasModified()) continue;
        const auto path = titles.index(i, TitlesModel::Path).data().toString();
        const auto dir = path.section('/', 0, 0);
        auto language = titles.index(i, TitlesModel::Language).data().toString();
        if (dir == "values") language = QApplication::translate("MainWindow", "Default");
        else if (language.isEmpty() || language == "C") language = dir.mid(7);
        entries.append({language, title.original(), title.getValue(), title.resource(), QDir::toNativeSeparators("res/" + path), {}, &titles, i});
        append(QApplication::translate("MainWindow", "Translations"), entries.size() - 1);
    }
}

ReviewDialog::ReviewDialog(Apk::File &file, const DrawArea *preview, QWidget *parent)
    : QDialog(parent), file(file), preview(preview)
{
    setWindowTitle(tr("Review Changes") + dot + QFileInfo(file.getFilePath()).fileName());
    setWindowFlag(Qt::WindowMaximizeButtonHint);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setStyleSheet(QString(
        "QTreeWidget#reviewTree, QFrame#reviewDetails {border:1px solid %1; background:palette(base);}"
        "QFrame#reviewHeader, QStackedWidget#reviewPages {background:palette(alternate-base);border-bottom:1px solid %1;}"
        "QToolButton {padding:2px;}"
        "QTreeWidget QToolButton {border:none;background:transparent;}"
        "QTreeWidget QToolButton:hover {background:rgba(128,128,128,55);}"
        "QTreeWidget QToolButton:pressed {background:rgba(128,128,128,95);}"
        "QPushButton:checked, QToolButton:checked, QPushButton#reviewPack:enabled {"
        "background:palette(highlight);color:palette(highlighted-text);border:1px solid %1;border-radius:3px;}"
        "QPushButton#reviewPack:hover:enabled {border-color:palette(highlighted-text);}")
        .arg(palette().base().color().lightness() < 128 ? "#55555a" : "#b6b6b6"));

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(13, 12, 13, 12);
    layout->setSpacing(12);
    tree = new QTreeWidget;
    tree->setObjectName("reviewTree");
    tree->setColumnCount(2);
    tree->header()->setStretchLastSection(false);
    tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    tree->header()->setSectionResizeMode(1, QHeaderView::Fixed);
    tree->setColumnWidth(1, 38);
    tree->setHeaderHidden(true);
    tree->setIndentation(0);
    tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    tree->setItemDelegate(new ChangeDelegate(tree));
    tree->setMouseTracking(true);
    tree->setExpandsOnDoubleClick(false);
    tree->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    tree->setAccessibleName(tr("Changes"));
    auto *head = new QHBoxLayout;
    count = new QLabel;
    auto font = count->font();
    font.setWeight(QFont::DemiBold);
    font.setPointSizeF(font.pointSizeF() + 2);
    count->setFont(font);
    head->addWidget(count, 1);
    for (bool forward : {false, true}) {
        auto *button = new QToolButton;
        (forward ? redo : undo) = button;
        button->setObjectName(forward ? "reviewRedo" : "reviewUndo");
        button->setFixedSize(29, 28);
        const auto name = QApplication::translate("LayerEditor", forward ? "Redo" : "Undo");
        const QKeySequence key(forward ? "Ctrl+Y" : "Ctrl+Z");
        button->setAccessibleName(name);
        button->setToolTip(name + " (" + key.toString(QKeySequence::NativeText) + ")");
        button->setIcon(layerGlyph(forward ? "redo-2" : "undo-2", palette().buttonText().color(), 16, devicePixelRatioF()));
        connect(button, &QToolButton::clicked, this, [this, forward] { replay(forward); });
        auto *shortcut = new QShortcut(key, this);
        if (forward) shortcut->setKeys({key, QKeySequence("Ctrl+Shift+Z")});
        connect(shortcut, &QShortcut::activated, button, &QToolButton::click);
        head->addWidget(button);
    }
    layout->addLayout(head);
    auto *body = new QHBoxLayout;
    body->setSpacing(12);
    layout->addLayout(body, 1);
    body->addWidget(tree, 8);
    details = buildDetails();
    body->addWidget(details, 7);
    empty = new QWidget;
    auto *emptyLayout = new QVBoxLayout(empty);
    auto *message = new QLabel(tr("No changes"));
    message->setFont(font);
    emptyLayout->addStretch();
    emptyLayout->addWidget(message, 0, Qt::AlignCenter);
    bringBack = new QPushButton(tr("Bring back changes"));
    bringBack->setObjectName("reviewBringBack");
    bringBack->setMinimumHeight(30);
    bringBack->setAutoDefault(false);
    emptyLayout->addWidget(bringBack, 0, Qt::AlignCenter);
    emptyLayout->addStretch();
    connect(bringBack, &QPushButton::clicked, undo, &QToolButton::click);
    body->addWidget(empty);
    connect(tree, &QTreeWidget::itemClicked, this, [this](QTreeWidgetItem *item, int column) {
        if (column != 0) return;
        if (!item->parent()) item->setExpanded(!item->isExpanded());
        else if (selected && !selected->variants.isEmpty() && selected->variants.first().layer != IconLayer::Composite)
            (layer->isChecked() ? whole : layer)->click();
    });
    connect(tree, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *item, QTreeWidgetItem *previous) {
        if (previous) {
            if (auto *button = qobject_cast<QToolButton *>(tree->itemWidget(previous, 1)))
                button->setIcon(layerGlyph("rotate-ccw", tree->palette().text().color(), 15, devicePixelRatioF()));
        }
        select(item);
    });
    auto *remove = new QShortcut(QKeySequence::Delete, tree);
    remove->setContext(Qt::WidgetShortcut);
    connect(remove, &QShortcut::activated, this, [this]() {
        auto *item = tree->currentItem();
        if (item && item->parent()) restore({item->data(0, EntryIndex).toInt()});
    });

    auto *buttons = new QHBoxLayout;
    restoreAll = new QPushButton(tr("Restore all"));
    restoreAll->setObjectName("reviewRestoreAll");
    restoreBranch = new QPushButton(tr("Restore icon"));
    restoreBranch->setObjectName("reviewRestoreBranch");
    for (auto *button : {restoreAll, restoreBranch}) {
        button->setMinimumSize(104, 30);
        button->setAutoDefault(false);
        buttons->addWidget(button);
    }
    connect(restoreAll, &QPushButton::clicked, this, [this]() {
        QList<int> rows(entries.size());
        std::iota(rows.begin(), rows.end(), 0);
        restore(rows, tr("Revert all changes?"), true);
    });
    connect(restoreBranch, &QPushButton::clicked, this, [this]() {
        restore(branch(), tr("Restore all layers of this icon?"));
    });
    buttons->addStretch();
    auto *close = new QPushButton(QApplication::translate("ResourceDialog", "Close"));
    pack = new QPushButton(QApplication::translate("MainWindow", "Pack APK"));
    pack->setObjectName("reviewPack");
    for (auto *button : {close, pack}) {
        button->setMinimumSize(button == pack ? 122 : 100, 30);
        button->setAutoDefault(false);
        buttons->addWidget(button);
    }
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    connect(pack, &QPushButton::clicked, this, &QDialog::accept);
    layout->addLayout(buttons);
    refresh(0, false);
    resize(QSize(943, 580).boundedTo(screen()->availableGeometry().size() - QSize(30, 70)));
}

QList<int> ReviewDialog::branch() const
{
    QList<int> rows;
    if (!selected || selected->variants.isEmpty()) return rows;
    const auto *icon = selected->variants.first().icon;
    if (!icon || !icon->isAdaptiveIcon()) return rows;
    for (int i = 0; i < entries.size(); ++i) {
        const auto &variants = entries.at(i).variants;
        if (!variants.isEmpty() && icon->sameXmlFamily(variants.first().icon)) rows.append(i);
    }
    return rows;
}

void ReviewDialog::refresh(int index, bool isolated, const Entry *keep)
{
    const QSignalBlocker blocker(tree);
    const auto scroll = tree->verticalScrollBar()->value();
    QSet<QString> collapsed;
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        auto *group = tree->topLevelItem(i);
        if (!group->isExpanded()) collapsed.insert(group->data(0, Category).toString());
    }
    selected = nullptr;
    tree->clear();
    entries.clear();
    collect();
    count->setText(tr("Changes") + "  " + QString::number(entries.size()));
    undo->setEnabled(!undoStack.isEmpty());
    redo->setEnabled(!redoStack.isEmpty());
    empty->setVisible(!hasChanges());
    tree->setVisible(hasChanges());
    details->setVisible(hasChanges());
    restoreAll->setEnabled(hasChanges());
    pack->setEnabled(hasChanges());
    bringBack->setVisible(!undoStack.isEmpty());
    restoreBranch->hide();
    if (!hasChanges()) {
        if (!undoStack.isEmpty()) bringBack->setFocus();
        return;
    }

    // Keep an unrelated comparison selected even if the rows above disappeared.
    if (keep) {
        for (int i = 0; i < entries.size(); ++i) {
            const auto &entry = entries.at(i);
            if (entry.model != keep->model || entry.row != keep->row) continue;
            if (!entry.model) {
                const auto &a = entry.variants.first(), &b = keep->variants.first();
                if (a.icon != b.icon || a.path != b.path || a.layer != b.layer) continue;
            }
            index = i;
            break;
        }
    }
    index = qBound(0, index, int(entries.size()) - 1);
    QTreeWidgetItem *next = nullptr;
    for (int i = 0; i < tree->topLevelItemCount(); ++i) {
        auto *group = tree->topLevelItem(i);
        group->setExpanded(!collapsed.contains(group->data(0, Category).toString()));
        for (int j = 0; j < group->childCount(); ++j)
            if (group->child(j)->data(0, EntryIndex).toInt() == index) next = group->child(j);
    }
    next->parent()->setExpanded(true);
    tree->setCurrentItem(next);
    select(next);
    if (isolated && !layer->isHidden() && !selected->variants.isEmpty()) layer->click();
    tree->verticalScrollBar()->setValue(scroll);
    tree->scrollToItem(next);
    tree->setFocus();
}

void ReviewDialog::restore(const QList<int> &rows, const QString &question, bool allIcons)
{
    if (rows.isEmpty() || !selected) return;
    if (!question.isEmpty()) {
        QMessageBox confirm(QMessageBox::Question, tr("Review Changes"),
                            question + "\n" + tr("Changes to revert: %1").arg(rows.size()),
                            QMessageBox::Yes | QMessageBox::Cancel, this);
        confirm.setTextFormat(Qt::PlainText);
        confirm.setDefaultButton(QMessageBox::Cancel);
        confirm.button(QMessageBox::Yes)->setText(tr("Restore"));
        confirm.button(QMessageBox::Cancel)->setText(QApplication::translate("LayerEditor", "Cancel"));
        if (confirm.exec() != QMessageBox::Yes) return;
    }
    const auto keep = *selected;
    Restoration action;
    action.selection = int(selected - entries.constData());
    action.isolated = layer->isChecked();
    QList<IconsModel::Change> icons;
    for (int i : rows) {
        const auto &entry = entries.at(i);
        if (entry.model) {
            const auto field = entry.model->index(entry.row, 0);
            action.fields.append({entry.model, entry.row, field.data()});
            entry.model->setData(field, entry.model == &file.manifestModel
                ? file.manifestModel.savedValue(ManifestModel::ManifestRow(entry.row)) : QVariant(entry.before));
        } else {
            icons.append(entry.variants);
        }
    }
    action.icons = file.iconsModel.restoreChanges(icons, allIcons);
    undoStack.append(action);
    redoStack.clear();
    refresh(action.selection, action.isolated, &keep);
}

void ReviewDialog::replay(bool forward)
{
    auto &from = forward ? redoStack : undoStack;
    if (from.isEmpty()) return;
    auto action = from.takeLast();
    file.iconsModel.exchange(action.icons);
    for (auto &field : action.fields) {
        const auto index = field.model->index(field.row, 0);
        const auto old = index.data();
        field.model->setData(index, field.value);
        field.value = old;
    }
    const auto index = action.selection;
    const auto isolated = action.isolated;
    action.selection = selected ? int(selected - entries.constData()) : 0;
    action.isolated = layer->isChecked();
    (forward ? undoStack : redoStack).append(std::move(action));
    refresh(index, isolated);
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
    restoreBranch->setVisible(branch().size() > 1);
    auto *restore = qobject_cast<QToolButton *>(tree->itemWidget(item, 1));
    if (restore) restore->setIcon(layerGlyph("rotate-ccw", tree->palette().highlightedText().color(), 15, devicePixelRatioF()));
    const bool artwork = !selected->variants.isEmpty();
    displayModes->setVisible(artwork);
    pages->setCurrentIndex(artwork ? 0 : 1);
    if (!artwork) {
        heading->setText(selected->title);
        heading->setToolTip(Qt::convertFromPlainText(selected->title));
        beforeText->setPlainText(selected->before);
        afterText->setPlainText(selected->after);
        showDetail(0, tr("File"), selected->path);
        const auto label = selected->resource.startsWith('@')
            ? QApplication::translate("TitlesModel", "Resource") : QApplication::translate("ReviewDialog", "Parameter");
        showDetail(1, label, selected->resource);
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
