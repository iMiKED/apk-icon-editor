#include "layerbutton.h"
#include "drawarea.h"
#include <QApplication>
#include <QDir>
#include <QFrame>
#include <QGridLayout>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScreen>
#include <QStyle>
#include <QSvgRenderer>

QPixmap layerGlyph(const QString &name, const QColor &color, int size, qreal scale)
{
    QSvgRenderer svg(":/gfx/actions/" + name + ".svg");
    QPixmap pixmap(qRound(size * scale), qRound(size * scale));
    pixmap.setDevicePixelRatio(scale);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    svg.render(&painter, QRectF(0, 0, size, size));
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(pixmap.rect(), color);
    return pixmap;
}

namespace {

class LayerChoice : public QAbstractButton
{
public:
    LayerChoice(IconLayer id, const LayerSource &source, bool selected, QWidget *parent)
        : QAbstractButton(parent)
    {
        setText(Icon::layerName(id));
        setCheckable(true);
        setChecked(selected);
        setAttribute(Qt::WA_Hover);
        setFocusPolicy(Qt::StrongFocus);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        detail = QStringLiteral("%1 \u00d7 %2 px").arg(source.image.width()).arg(source.image.height());
        if (source.kind == LayerSource::Color)
            detail += QStringLiteral("  \u00b7  ") + source.color.name(QColor::HexArgb).toUpper();
        setAccessibleDescription(detail);
        if (!source.path.isEmpty()) setToolTip(QDir::toNativeSeparators(source.path).toHtmlEscaped());

        const int pixels = qRound(34 * devicePixelRatioF());
        thumbnail = QPixmap::fromImage(source.pngImage().scaled(pixels, pixels, Qt::KeepAspectRatio, Qt::SmoothTransformation));
        thumbnail.setDevicePixelRatio(devicePixelRatioF());
        if (selected) check = layerGlyph("check", palette().highlightedText().color(), 17, devicePixelRatioF());
    }

    QSize sizeHint() const override
    {
        const QFontMetrics title(boldFont());
        return QSize(84 + qMax(title.horizontalAdvance(text()), fontMetrics().horizontalAdvance(detail)),
                     qMax(51, title.height() + fontMetrics().height() + 12));
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        const auto colors = palette();
        const auto ink = isChecked() ? colors.highlightedText().color() : colors.text().color();
        if (isChecked() || underMouse() || isDown()) {
            p.setRenderHint(QPainter::Antialiasing);
            p.setBrush(isChecked() ? colors.highlight() : colors.alternateBase());
            p.setPen(Qt::NoPen);
            p.drawRoundedRect(rect(), 3, 3);
        }
        auto visual = [this](const QRect &r) { return QStyle::visualRect(layoutDirection(), rect(), r); };
        if (isChecked()) p.drawPixmap(visual(QRect(5, (height() - 17) / 2, 17, 17)).topLeft(), check);
        const QRect tile = visual(QRect(30, (height() - 34) / 2, 34, 34));
        p.drawTiledPixmap(tile, DrawArea::transparencyGrid(4));
        p.drawPixmap(QStyle::alignedRect(layoutDirection(), Qt::AlignCenter,
                                         thumbnail.deviceIndependentSize().toSize(), tile).topLeft(), thumbnail);
        p.setBrush(Qt::NoBrush);
        p.setPen(colors.mid().color());
        p.drawRect(tile.adjusted(0, 0, -1, -1));
        const auto font = boldFont();
        const QFontMetrics title(font);
        const int y = (height() - title.height() - fontMetrics().height() - 2) / 2;
        const auto label = visual(QRect(72, y, width() - 77, title.height()));
        p.setPen(ink);
        p.setFont(font);
        p.drawText(label, Qt::AlignVCenter | Qt::AlignLeading, title.elidedText(text(), Qt::ElideRight, label.width()));
        p.setFont(this->font());
        p.setOpacity(0.82);
        const auto line = visual(QRect(72, label.bottom() + 3, label.width(), fontMetrics().height()));
        p.drawText(line, Qt::AlignVCenter | Qt::AlignLeading, fontMetrics().elidedText(detail, Qt::ElideRight, line.width()));
        if (hasFocus() && !isChecked()) {
            p.setPen(colors.highlight().color());
            p.setBrush(Qt::NoBrush);
            p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 3, 3);
        }
    }

private:
    QFont boldFont() const
    {
        QFont result = font();
        result.setWeight(QFont::DemiBold);
        return result;
    }

    QPixmap thumbnail, check;
    QString detail;
};

class LayerPopup : public QFrame
{
public:
    explicit LayerPopup(QToolButton *button) : QFrame(button, Qt::Popup)
    {
        setObjectName("layerPopup");
        setAttribute(Qt::WA_DeleteOnClose);
        setBackgroundRole(QPalette::Base);
        setAutoFillBackground(true);
        setFrameStyle(QFrame::Box | QFrame::Plain);
        setForegroundRole(QPalette::Mid);
        setStyleSheet("QToolButton { padding: 2px; color: palette(text); background: palette(base);"
                      " border: 1px solid palette(mid); border-radius: 3px; }"
                      "QToolButton:hover, QToolButton:focus { background: palette(alternate-base);"
                      " border-color: palette(highlight); } QToolButton:pressed { background: palette(highlight); }");
    }

    void openNextTo(QToolButton *button, QWidget *focus)
    {
        const auto area = button->screen()->availableGeometry().adjusted(4, 4, -4, -4);
        const QRect anchor(button->mapToGlobal(QPoint()), button->size());
        resize(sizeHint().expandedTo(QSize(346, 0)).boundedTo(area.size()));
        QPoint pos(anchor.right() + 8, anchor.top());
        if (pos.x() + width() > area.right() + 1)
            pos = QPoint(area.right() + 1 - width(), anchor.bottom() + 7);
        move(qBound(area.left(), pos.x(), qMax(area.left(), area.right() + 1 - width())),
             qBound(area.top(), pos.y(), qMax(area.top(), area.bottom() + 1 - height())));
        button->setDown(true);
        show();
        focus->setFocus(Qt::PopupFocusReason);
    }

    QList<QList<QAbstractButton *>> rows;

protected:
    void hideEvent(QHideEvent *event) override
    {
        if (auto *button = qobject_cast<QToolButton *>(parentWidget())) button->setDown(false);
        QFrame::hideEvent(event);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (parentWidget()->rect().contains(parentWidget()->mapFromGlobal(event->globalPosition().toPoint())))
            setAttribute(Qt::WA_NoMouseReplay);
        QFrame::mousePressEvent(event);
    }

    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() != QEvent::KeyPress) return QFrame::eventFilter(object, event);
        auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Space || key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab)
            return false;
        keyPressEvent(key);
        return key->isAccepted();
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Escape) {
            close();
            return;
        }
        auto *button = qobject_cast<QAbstractButton *>(focusWidget());
        for (qsizetype i = 0; i < rows.size(); ++i) {
            const auto &row = rows.at(i);
            const auto col = row.indexOf(button);
            if (col < 0) continue;
            switch (event->key()) {
            case Qt::Key_Up: rows.at(i ? i - 1 : rows.size() - 1).first()->setFocus(); return;
            case Qt::Key_Down: rows.at((i + 1) % rows.size()).first()->setFocus(); return;
            case Qt::Key_Home: rows.first().first()->setFocus(); return;
            case Qt::Key_End: rows.last().first()->setFocus(); return;
            case Qt::Key_Left:
            case Qt::Key_Right: {
                const int step = (event->key() == Qt::Key_Right) != isRightToLeft() ? 1 : -1;
                if (auto *next = row.value(col + step)) next->setFocus();
                return;
            }
            case Qt::Key_Return:
            case Qt::Key_Enter: button->click(); return;
            }
        }
        QFrame::keyPressEvent(event);
    }
};

} // namespace

LayerButton::LayerButton(DrawArea *preview) : QToolButton(preview), preview(preview)
{
    setObjectName("adaptiveLayer");
    setFocusPolicy(Qt::StrongFocus);
    setFixedSize(36, 36);
    setIconSize(QSize(21, 21));
    setStyleSheet("QToolButton { padding: 2px; }");
    connect(this, &QToolButton::clicked, this, &LayerButton::showLayers);
    refresh();
}

void LayerButton::changeEvent(QEvent *event)
{
    QToolButton::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::LanguageChange)
        refresh();
}

void LayerButton::dismissPopup()
{
    auto *popup = QApplication::activePopupWidget();
    if (popup && popup->parentWidget() == this) popup->close();
}

void LayerButton::hideEvent(QHideEvent *event)
{
    dismissPopup();
    QToolButton::hideEvent(event);
}

void LayerButton::refresh()
{
    const auto title = QApplication::translate("IconExportDialog", "Layers") + ": " + Icon::layerName(preview->layer());
    setToolTip(title);
    setAccessibleName(title);
    setIcon(layerGlyph("layers", palette().buttonText().color(), 21, devicePixelRatioF()));
}

void LayerButton::showLayers()
{
    const QPointer<Icon> icon = preview->getIcon();
    if (!icon || !icon->isAdaptiveIcon()) return;

    auto *popup = new LayerPopup(this);
    popup->setAccessibleName(accessibleName());
    auto *grid = new QGridLayout(popup);
    grid->setContentsMargins(5, 5, 5, 5);
    grid->setHorizontalSpacing(4);
    grid->setVerticalSpacing(2);
    grid->setColumnStretch(0, 1);
    QWidget *focus = nullptr;
    for (auto layer : {IconLayer::Composite, IconLayer::Foreground, IconLayer::Background, IconLayer::Monochrome}) {
        const auto source = icon->layerSource(layer);
        if (source.image.isNull()) continue;

        const bool current = layer == preview->layer();
        auto *choice = new LayerChoice(layer, source, current, popup);
        const auto key = layer == IconLayer::Composite ? QStringLiteral("combined") : Icon::layerKey(layer);
        choice->setObjectName("choose-" + key);
        if (current) focus = choice;
        connect(choice, &QAbstractButton::clicked, this, [this, popup, layer]() {
            popup->close();
            emit layerSelected(layer);
        });
        const int row = grid->rowCount();
        grid->addWidget(choice, row, 0);
        popup->rows.append(QList<QAbstractButton *>{choice});
        choice->installEventFilter(popup);

        if (!icon->isReadOnly()) {
            auto *edit = new QToolButton(popup);
            edit->setObjectName("edit-" + key);
            edit->setFixedSize(32, 32);
            edit->setFocusPolicy(Qt::StrongFocus);
            edit->setIcon(layerGlyph("pencil", palette().text().color(), 16, devicePixelRatioF()));
            edit->setToolTip(tr("Edit layer") + ": " + choice->text());
            edit->setAccessibleName(edit->toolTip());
            connect(edit, &QToolButton::clicked, this, [this, popup, layer]() {
                popup->close();
                emit editRequested(layer);
            });
            grid->addWidget(edit, row, 1);
            popup->rows.last().append(edit);
            edit->installEventFilter(popup);
        }

        for (bool xml : {true, false}) {
            if (xml && !source.hasXml()) continue;
            auto *save = new QToolButton(popup);
            save->setFocusPolicy(Qt::StrongFocus);
            save->setObjectName((xml ? "xml-" : "png-") + key);
            save->setFixedSize(xml ? 62 : 32, 32);
            const auto title = xml ? QApplication::translate("MainWindow", "Save layer XML")
                                   : QApplication::translate("MainWindow", "Save layer PNG");
            save->setAccessibleName(title + ": " + choice->text());
            save->setToolTip(save->accessibleName());
            if (xml) {
                save->setText("XML");
                save->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
                save->setIcon(layerGlyph("download", popup->palette().text().color(), 16, devicePixelRatioF()));
                save->setFixedWidth(qMax(62, save->sizeHint().width()));
            } else {
                save->setIcon(QIcon(":/gfx/actions/save.png"));
            }
            connect(save, &QToolButton::clicked, this, [this, popup, save, icon, layer, xml]() {
                // Release the popup's grab before a native file dialog enters its event loop.
                const QPointer<LayerPopup> guard(popup);
                popup->hide();
                if (icon && icon == preview->getIcon()) emit saveRequested(layer, xml);
                if (!guard) return;
                if (icon && icon == preview->getIcon() && isVisible() && isEnabled())
                    popup->openNextTo(this, save);
                else
                    popup->deleteLater();
            });
            grid->addWidget(save, row, xml ? 2 : 3);
            popup->rows.last().append(save);
            save->installEventFilter(popup);
        }
        if (layer == IconLayer::Composite) {
            auto *rule = new QFrame(popup);
            rule->setFrameShape(QFrame::HLine);
            rule->setForegroundRole(QPalette::Mid);
            grid->addWidget(rule, row + 1, 0, 1, 4);
        }
    }
    if (!focus) {
        delete popup;
        return;
    }
    if (!icon->isReadOnly() && (icon->hasMonochromeEdit()
                               || icon->layerSource(IconLayer::Monochrome).image.isNull())) {
        auto *edit = new QToolButton(popup);
        edit->setObjectName("editMonochrome");
        edit->setText(icon->hasMonochromeLayer() ? tr("Edit monochrome layer...") : tr("Add monochrome layer..."));
        edit->setIcon(QIcon(icon->hasMonochromeLayer() ? ":/gfx/actions/open-icon.png" : ":/gfx/actions/add.png"));
        edit->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        edit->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        edit->setMinimumHeight(30);
        edit->setFocusPolicy(Qt::StrongFocus);
        connect(edit, &QToolButton::clicked, this, [this, popup]() {
            popup->close();
            emit editRequested(IconLayer::Monochrome);
        });
        const int row = grid->rowCount();
        grid->addWidget(edit, row, 0, 1, icon->hasMonochromeEdit() ? 3 : 4);
        popup->rows.append({edit});
        edit->installEventFilter(popup);
        if (icon->hasMonochromeEdit()) {
            auto *undo = new QToolButton(popup);
            undo->setObjectName("revertMonochrome");
            undo->setIcon(QIcon(":/gfx/actions/undo.png"));
            const auto title = Icon::layerName(IconLayer::Monochrome) + ": "
                    + QApplication::translate("MainWindow", "Revert &Original").remove('&');
            undo->setToolTip(title);
            undo->setAccessibleName(title);
            undo->setMinimumSize(30, 30);
            undo->setFocusPolicy(Qt::StrongFocus);
            connect(undo, &QToolButton::clicked, this, [this, popup]() {
                popup->close();
                emit revertMonochromeRequested();
            });
            grid->addWidget(undo, row, 3);
            popup->rows.last().append(undo);
            undo->installEventFilter(popup);
        }
    }
    popup->openNextTo(this, focus);
}
