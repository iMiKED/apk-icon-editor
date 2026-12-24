#include "mainwindow.h"
#include "globals.h"
#include "settings.h"
#include "apkfile.h"
#include "decorationdelegate.h"
#include "adaptivereplacementdialog.h"
#include "iconexportdialog.h"
#include "layerbutton.h"
#include "layereditor.h"
#include "reviewdialog.h"
#include "previewmask.h"
#include "resourcedialog.h"
#include <QAbstractItemView>
#include <QHeaderView>
#include <QSignalBlocker>
#include <QHBoxLayout>
#include <QContextMenuEvent>
#include <QIcon>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QFileDialog>
#include <QSaveFile>
#include <QScreen>
#include <QScrollArea>
#include <QMimeData>
#include <QPaintEvent>
#include <QRegularExpression>
#include <QDesktopServices>
#include <QEvent>
#include <QPainterPath>
#include <QProcess>
#include <QDebug>
#include <QPainter>
#include <QProxyStyle>
#include <QResizeEvent>
#include <QRegion>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>
#include <QStyleHints>
#include <QStyleOption>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QDateEdit>
#include <QTimeEdit>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>
#include <QtConcurrent/QtConcurrentRun>
#include <QApplication>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <windowsx.h>
#endif

static const char THEME_SYSTEM[] = "system";
static const char THEME_LIGHT[] = "light";
static const char THEME_DARK[] = "dark";

static QPalette defaultPalette()
{
    static const QPalette palette = qApp->palette();
    return palette;
}

static QString defaultStyleName()
{
    static const QString styleName = qApp->style()->objectName();
    return styleName;
}

static bool isSystemDark()
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    return qApp->styleHints()->colorScheme() == Qt::ColorScheme::Dark;
#else
    return false;
#endif
}

static QColor defaultAccentColor()
{
    return QColor(0, 120, 215);
}

static QColor systemAccentColor()
{
#ifdef Q_OS_WIN
    const QStringList keys = QStringList()
        << "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\DWM"
        << "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent";
    const QStringList values = QStringList() << "AccentColor" << "AccentColorMenu";

    foreach (const QString &key, keys) {
        QSettings registry(key, QSettings::NativeFormat);
        foreach (const QString &name, values) {
            if (!registry.contains(name)) {
                continue;
            }

            bool ok = false;
            const QVariant rawValue = registry.value(name);
            qulonglong wideValue = rawValue.toULongLong(&ok);
            if (!ok) {
                const qlonglong signedValue = rawValue.toLongLong(&ok);
                wideValue = quint32(signedValue);
            }
            if (!ok) {
                continue;
            }

            const quint32 value = quint32(wideValue);
            const QColor color(value & 0xff, (value >> 8) & 0xff, (value >> 16) & 0xff);
            if (color.isValid()) {
                return color;
            }
        }
    }
#endif
    return defaultAccentColor();
}

static QColor titleButtonHoverColor(bool dark)
{
    QColor color = systemAccentColor();
    color.setAlpha(dark ? 96 : 44);
    return color;
}

static QColor titleButtonPressedColor()
{
    return systemAccentColor().darker(115);
}

static QString colorName(const QColor &color)
{
    return color.name(QColor::HexRgb);
}

static bool systemAccentWindowBordersEnabled()
{
#ifdef Q_OS_WIN
    QSettings registry("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\DWM", QSettings::NativeFormat);
    return registry.value("ColorPrevalence", 0).toInt() != 0;
#else
    return false;
#endif
}

static QColor windowBorderColor(bool dark)
{
    if (systemAccentWindowBordersEnabled()) {
        return systemAccentColor();
    }

    return dark ? QColor(85, 85, 90) : QColor(204, 204, 204);
}

enum class TitleButtonKind {
    Minimize,
    Maximize,
    Restore,
    Close
};

class TitleBarButton : public QToolButton
{
public:
    explicit TitleBarButton(TitleButtonKind kind, QWidget *parent = nullptr)
        : QToolButton(parent), kind(kind)
    {
        setObjectName("customTitleButton");
        setAutoRaise(true);
        setFixedSize(46, 32);
        setFocusPolicy(Qt::NoFocus);
        setCursor(Qt::ArrowCursor);
        setAttribute(Qt::WA_Hover, true);
        setMouseTracking(true);
    }

    void setKind(TitleButtonKind newKind)
    {
        if (kind == newKind) {
            return;
        }
        kind = newKind;
        update();
    }

protected:
    bool event(QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::Enter:
        case QEvent::HoverEnter:
            setHovered(true);
            break;
        case QEvent::MouseMove:
            // The first move after a popup closes can arrive without Enter.
            setHovered(rect().contains(static_cast<QMouseEvent *>(event)->pos()));
            break;
        case QEvent::Leave:
        case QEvent::HoverLeave:
        case QEvent::Hide:
            setHovered(false);
            break;
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonRelease:
            update();
            break;
        default:
            break;
        }
        return QToolButton::event(event);
    }

    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event)

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const bool pressed = isDown();
        const bool dark = parentWidget() && parentWidget()->property("darkTitleBar").toBool();
        const bool closeButton = kind == TitleButtonKind::Close;
        if (closeButton && hovered) {
            painter.fillRect(rect(), pressed ? QColor(153, 31, 23) : QColor(196, 43, 28));
        } else if (pressed) {
            painter.fillRect(rect(), titleButtonPressedColor());
        } else if (hovered) {
            painter.fillRect(rect(), titleButtonHoverColor(dark));
        }

        const QColor color = closeButton && hovered ? QColor(255, 255, 255)
            : palette().color(QPalette::WindowText);
        QPen pen(color, 1.0);
        pen.setCosmetic(true);
        pen.setCapStyle(Qt::FlatCap);
        pen.setJoinStyle(Qt::MiterJoin);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);

        const qreal cx = width() / 2.0;
        const qreal cy = height() / 2.0;
        switch (kind) {
        case TitleButtonKind::Minimize:
            painter.drawLine(QPointF(cx - 4.5, cy + 4.0), QPointF(cx + 4.5, cy + 4.0));
            break;
        case TitleButtonKind::Maximize:
            painter.drawRect(QRectF(cx - 4.5, cy - 4.5, 9.0, 9.0));
            break;
        case TitleButtonKind::Restore:
            painter.drawRect(QRectF(cx - 2.5, cy - 5.5, 7.5, 7.5));
            painter.fillRect(QRectF(cx - 5.0, cy - 3.0, 7.5, 7.5),
                             dark ? QColor(45, 45, 48) : QColor(255, 255, 255));
            painter.drawRect(QRectF(cx - 5.0, cy - 3.0, 7.5, 7.5));
            break;
        case TitleButtonKind::Close:
            painter.drawLine(QPointF(cx - 4.5, cy - 4.5), QPointF(cx + 4.5, cy + 4.5));
            painter.drawLine(QPointF(cx + 4.5, cy - 4.5), QPointF(cx - 4.5, cy + 4.5));
            break;
        }
    }

private:
    void setHovered(bool value)
    {
        if (hovered == value) return;
        hovered = value;
        update();
    }

    TitleButtonKind kind;
    bool hovered = false;
};

class AccentBorderOverlay : public QWidget
{
public:
    explicit AccentBorderOverlay(QWidget *parent = nullptr) : QWidget(parent)
    {
        setObjectName("accentBorderOverlay");
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setFocusPolicy(Qt::NoFocus);
    }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QWidget::resizeEvent(event);
        QRegion border(rect());
        const QRect inner = rect().adjusted(1, 1, -1, -1);
        if (inner.isValid()) {
            border -= QRegion(inner);
        }
        setMask(border);
    }

    void paintEvent(QPaintEvent *event) override
    {
        Q_UNUSED(event)

        QWidget *window = parentWidget();
        if (window && (window->isMaximized() || window->isFullScreen())) {
            return;
        }

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, false);
        const bool dark = qApp->palette().color(QPalette::Window).lightness() < 128;
        painter.setPen(QPen(windowBorderColor(dark), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(rect().adjusted(0, 0, -1, -1));
    }
};

class FramelessTitleBar : public QWidget
{
public:
    explicit FramelessTitleBar(QWidget *targetWindow, QWidget *parent = nullptr)
        : QWidget(parent), targetWindow(targetWindow)
    {
        setObjectName("customTitleBar");
        setFixedHeight(32);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

        titleLabel = new QLabel(this);
        titleLabel->setObjectName("customTitleLabel");
        titleLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);

        btnIcon = new QToolButton(this);
        btnIcon->setObjectName("customTitleIconButton");
        btnIcon->setAutoRaise(true);
        btnIcon->setFixedSize(32, 32);
        btnIcon->setIconSize(QSize(16, 16));
        btnIcon->setFocusPolicy(Qt::NoFocus);
        btnIcon->setCursor(Qt::ArrowCursor);

        btnMinimize = new TitleBarButton(TitleButtonKind::Minimize, this);
        btnMaximize = new TitleBarButton(TitleButtonKind::Maximize, this);
        btnClose = new TitleBarButton(TitleButtonKind::Close, this);
        btnClose->setObjectName("customTitleCloseButton");

        QHBoxLayout *layout = new QHBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        layout->addWidget(btnIcon);
        layout->addWidget(titleLabel);
        layout->addWidget(btnMinimize);
        layout->addWidget(btnMaximize);
        layout->addWidget(btnClose);

        connect(targetWindow, &QWidget::windowTitleChanged, this, &FramelessTitleBar::syncTitle);
        connect(btnIcon, &QToolButton::clicked, [this]() {
            showWindowMenu(btnIcon->mapToGlobal(QPoint(0, btnIcon->height())));
        });
        connect(btnMinimize, &QToolButton::clicked, targetWindow, &QWidget::showMinimized);
        connect(btnMaximize, &QToolButton::clicked, this, &FramelessTitleBar::toggleMaximized);
        connect(btnClose, &QToolButton::clicked, targetWindow, &QWidget::close);
        titleLabel->installEventFilter(this);
        targetWindow->installEventFilter(this);
        syncIcon();
        syncTitle();
        syncMaximizeButton();
    }

protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (object == titleLabel && event->type() == QEvent::MouseButtonDblClick) {
            QMouseEvent *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->button() == Qt::LeftButton) {
                toggleMaximized();
                mouseEvent->accept();
                return true;
            }
        }
        if (object == targetWindow && event->type() == QEvent::WindowStateChange) {
            syncMaximizeButton();
        }
        if (object == targetWindow && event->type() == QEvent::WindowIconChange) {
            syncIcon();
        }
        return QWidget::eventFilter(object, event);
    }

    void contextMenuEvent(QContextMenuEvent *event) override
    {
        showWindowMenu(event->globalPos());
        event->accept();
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            toggleMaximized();
            event->accept();
            return;
        }
        QWidget::mouseDoubleClickEvent(event);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton && targetWindow) {
            if (targetWindow->isMaximized()) {
                QWidget::mousePressEvent(event);
                return;
            }
            if (QWindow *handle = targetWindow->windowHandle()) {
                handle->startSystemMove();
                event->accept();
                return;
            }
        }
        QWidget::mousePressEvent(event);
    }

private:
    void showWindowMenu(const QPoint &globalPos)
    {
        QMenu menu(this);
        QAction *restore = menu.addAction("Restore");
        QAction *minimize = menu.addAction("Minimize");
        QAction *maximize = menu.addAction("Maximize");
        menu.addSeparator();
        QAction *close = menu.addAction("Close");

        const bool maximized = targetWindow && targetWindow->isMaximized();
        restore->setEnabled(maximized);
        maximize->setEnabled(!maximized);

        QAction *selected = menu.exec(globalPos);
        if (!selected || !targetWindow) {
            return;
        }
        if (selected == restore) {
            targetWindow->showNormal();
        } else if (selected == minimize) {
            targetWindow->showMinimized();
        } else if (selected == maximize) {
            targetWindow->showMaximized();
        } else if (selected == close) {
            targetWindow->close();
        }
        syncMaximizeButton();
    }

    void syncIcon()
    {
        QIcon icon = targetWindow ? targetWindow->windowIcon() : QIcon();
        if (icon.isNull()) {
            icon = qApp->windowIcon();
        }
        if (icon.isNull()) {
            icon.addPixmap(QPixmap(":/gfx/icon/16.png"));
            icon.addPixmap(QPixmap(":/gfx/icon/24.png"));
            icon.addPixmap(QPixmap(":/gfx/icon/32.png"));
        }
        btnIcon->setIcon(icon);
    }

    void syncTitle()
    {
        QString title = targetWindow ? targetWindow->windowTitle().remove("[*]") : QString();
        if (title.isEmpty()) {
            title = qApp->applicationDisplayName();
        }
        titleLabel->setText(title);
    }

    void syncMaximizeButton()
    {
        btnMaximize->setKind(targetWindow && targetWindow->isMaximized()
            ? TitleButtonKind::Restore
            : TitleButtonKind::Maximize);
    }

    void toggleMaximized()
    {
        if (!targetWindow) {
            return;
        }
        if (targetWindow->isMaximized()) {
            targetWindow->showNormal();
        } else {
            targetWindow->showMaximized();
        }
        syncMaximizeButton();
    }

    QWidget *targetWindow;
    QToolButton *btnIcon;
    QLabel *titleLabel;
    TitleBarButton *btnMinimize;
    TitleBarButton *btnMaximize;
    TitleBarButton *btnClose;
};

class MenuProxyStyle : public QProxyStyle
{
public:
    explicit MenuProxyStyle(QStyle *style) : QProxyStyle(style)
    {
        setObjectName(style->objectName());
    }

    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
                  QStyleHintReturn *returnData) const override
    {
        const int value = QProxyStyle::styleHint(hint, option, widget, returnData);
        return hint == SH_Menu_SubMenuPopupDelay ? qMin(value, 120) : value;
    }
};

class DarkProxyStyle : public MenuProxyStyle
{
public:
    explicit DarkProxyStyle(QStyle *style) : MenuProxyStyle(style) {}

    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter,
                       const QWidget *widget = nullptr) const override
    {
        if ((element == PE_IndicatorCheckBox || element == PE_IndicatorRadioButton) && option) {
            drawChoiceIndicator(element == PE_IndicatorRadioButton, option, painter);
            return;
        }

        if ((element == PE_IndicatorSpinUp || element == PE_IndicatorSpinDown) && option) {
            drawSpinArrow(element == PE_IndicatorSpinUp, option, painter);
            return;
        }

        if ((element == PE_IndicatorArrowRight || element == PE_IndicatorArrowDown) && option) {
            painter->save();
            painter->setRenderHint(QPainter::Antialiasing, true);
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(241, 241, 241));
            const QRect r = option->rect;
            const QPoint center = r.center();
            QPolygon arrow;
            if (element == PE_IndicatorArrowRight) {
                arrow << QPoint(center.x() - 2, center.y() - 5)
                      << QPoint(center.x() - 2, center.y() + 5)
                      << QPoint(center.x() + 4, center.y());
            } else {
                arrow << QPoint(center.x() - 5, center.y() - 2)
                      << QPoint(center.x() + 5, center.y() - 2)
                      << QPoint(center.x(), center.y() + 4);
            }
            painter->drawPolygon(arrow);
            painter->restore();
            return;
        }
        QProxyStyle::drawPrimitive(element, option, painter, widget);
    }

    void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                     const QWidget *widget = nullptr) const override
    {
        QStyleOptionMenuItem menuCopy;
        const QStyleOptionMenuItem *menuItem = nullptr;
        const bool checkedMenuItem = element == CE_MenuItem
            && (menuItem = qstyleoption_cast<const QStyleOptionMenuItem *>(option))
            && menuItem->checked
            && menuItem->checkType != QStyleOptionMenuItem::NotCheckable;
        if (element == CE_MenuItem) {
            if (checkedMenuItem) {
                menuCopy = *menuItem;
                menuCopy.checked = false;
                menuCopy.checkType = QStyleOptionMenuItem::NotCheckable;
                option = &menuCopy;
            }
        }

        if (checkedMenuItem && menuItem->checkType != QStyleOptionMenuItem::Exclusive && !menuItem->icon.isNull()) {
            painter->save();
            painter->setPen(Qt::NoPen);
            painter->setBrush(systemAccentColor());
            painter->drawRect(menuIndicatorFrameRect(menuItem));
            painter->restore();
        }

        QProxyStyle::drawControl(element, option, painter, widget);

        if (element != CE_MenuItem) {
            return;
        }

        if (!menuItem) {
            menuItem = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
        }
        if (!menuItem || !menuItem->checked || menuItem->checkType == QStyleOptionMenuItem::NotCheckable) {
            return;
        }

        const bool exclusiveLike = menuItem->checkType == QStyleOptionMenuItem::Exclusive;
        if (!exclusiveLike && !menuItem->icon.isNull()) {
            return;
        }

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        const QRectF r = menuIndicatorRect(menuItem, QSizeF(12.0, 12.0));
        painter->setPen(QPen(QColor(241, 241, 241), 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter->setBrush(Qt::NoBrush);

        if (exclusiveLike) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(241, 241, 241));
            painter->drawEllipse(QRectF(r.center().x() - 3.0, r.center().y() - 3.0, 6.0, 6.0));
        } else {
            QPainterPath path;
            path.moveTo(r.left() + 1.0, r.center().y());
            path.lineTo(r.center().x() - 1.0, r.bottom() - 1.5);
            path.lineTo(r.right() - 0.5, r.top() + 1.5);
            painter->drawPath(path);
        }
        painter->restore();
    }

    void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option, QPainter *painter,
                            const QWidget *widget = nullptr) const override
    {
        QProxyStyle::drawComplexControl(control, option, painter, widget);

        if (control != CC_SpinBox) {
            return;
        }

        const QStyleOptionSpinBox *spinBox = qstyleoption_cast<const QStyleOptionSpinBox *>(option);
        if (!spinBox) {
            return;
        }

        drawSpinButton(spinBox, SC_SpinBoxUp, painter, widget);
        drawSpinButton(spinBox, SC_SpinBoxDown, painter, widget);
    }

private:
    static QRectF menuIndicatorRect(const QStyleOptionMenuItem *menuItem, const QSizeF &size)
    {
        const qreal columnWidth = 28.0;
        const qreal columnLeft = menuItem->direction == Qt::RightToLeft
            ? menuItem->rect.right() + 1.0 - columnWidth
            : menuItem->rect.left();
        return QRectF(columnLeft + (columnWidth - size.width()) / 2.0,
                      menuItem->rect.top() + (menuItem->rect.height() - size.height()) / 2.0,
                      size.width(),
                      size.height());
    }

    static QRectF menuIndicatorFrameRect(const QStyleOptionMenuItem *menuItem)
    {
        const qreal width = qMin<qreal>(26.0, qMax<qreal>(22.0, menuItem->maxIconWidth + 8.0));
        const qreal height = qMin<qreal>(24.0, qMax<qreal>(20.0, menuItem->rect.height() - 2.0));
        return menuIndicatorRect(menuItem, QSizeF(width, height));
    }

    static void drawChoiceIndicator(bool radio, const QStyleOption *option, QPainter *painter)
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const bool checked = option->state & State_On;
        const bool enabled = option->state & State_Enabled;
        const bool hover = option->state & State_MouseOver;
        QRect r = option->rect.adjusted(1, 1, -1, -1);

        QColor border = enabled ? QColor(154, 154, 160) : QColor(85, 85, 90);
        if (hover && enabled) {
            border = QColor(200, 200, 200);
        }

        painter->setPen(QPen(border, 1.2));
        painter->setBrush(QColor(37, 37, 38));
        if (radio) {
            painter->drawEllipse(r);
        } else {
            painter->drawRoundedRect(r, 2, 2);
        }

        if (!radio && (option->state & State_NoChange)) {
            painter->setPen(QPen(enabled ? QColor(241, 241, 241) : QColor(140, 140, 140), 2));
            painter->drawLine(r.left() + 3, r.center().y(), r.right() - 3, r.center().y());
        } else if (checked) {
            painter->setPen(QPen(enabled ? QColor(241, 241, 241) : QColor(140, 140, 140), 1.7,
                                 Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            if (radio) {
                painter->setPen(Qt::NoPen);
                painter->setBrush(enabled ? QColor(241, 241, 241) : QColor(140, 140, 140));
                const QPointF center = QRectF(r).center();
                painter->drawEllipse(QRectF(center.x() - 3.0, center.y() - 3.0, 6.0, 6.0));
            } else {
                QPainterPath path;
                path.moveTo(r.left() + 3, r.center().y());
                path.lineTo(r.center().x() - 1, r.bottom() - 3);
                path.lineTo(r.right() - 2, r.top() + 3);
                painter->drawPath(path);
            }
        }

        painter->restore();
    }

    static void drawSpinArrow(bool up, const QStyleOption *option, QPainter *painter)
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(Qt::NoPen);
        painter->setBrush(option->state & State_Enabled ? QColor(241, 241, 241) : QColor(140, 140, 140));
        const QPoint c = option->rect.center();
        QPolygon arrow;
        if (up) {
            arrow << QPoint(c.x() - 4, c.y() + 2)
                  << QPoint(c.x() + 4, c.y() + 2)
                  << QPoint(c.x(), c.y() - 3);
        } else {
            arrow << QPoint(c.x() - 4, c.y() - 2)
                  << QPoint(c.x() + 4, c.y() - 2)
                  << QPoint(c.x(), c.y() + 3);
        }
        painter->drawPolygon(arrow);
        painter->restore();
    }

    void drawSpinButton(const QStyleOptionSpinBox *spinBox, SubControl control, QPainter *painter,
                        const QWidget *widget) const
    {
        const QRect buttonRect = subControlRect(CC_SpinBox, spinBox, control, widget);
        if (buttonRect.isEmpty()) {
            return;
        }

        const bool enabled = spinBox->state & State_Enabled;
        const bool active = spinBox->activeSubControls & control;
        const bool pressed = active && (spinBox->state & State_Sunken);

        painter->save();
        painter->setPen(QPen(QColor(85, 85, 90), 1));
        painter->setBrush(pressed ? systemAccentColor() : active ? QColor(75, 75, 82) : QColor(63, 63, 70));
        painter->drawRect(buttonRect.adjusted(0, 0, -1, -1));

        QStyleOption arrowOption;
        arrowOption.rect = buttonRect.adjusted(3, 2, -3, -2);
        arrowOption.state = enabled ? State_Enabled : State_None;
        drawSpinArrow(control == SC_SpinBoxUp, &arrowOption, painter);
        painter->restore();
    }
};

class IconSizePresetComboBox : public QComboBox
{
public:
    explicit IconSizePresetComboBox(QWidget *parent = nullptr) : QComboBox(parent)
    {
        setAttribute(Qt::WA_Hover);
    }

protected:
    static constexpr int textMargin = 5;
    static constexpr int arrowWidth = 24;
    static constexpr int textPadding = 2 * textMargin + arrowWidth;

    void paintEvent(QPaintEvent *event) override
    {
        const bool dark = palette().color(QPalette::Base).lightness() < 64;
        if (!dark) {
            QComboBox::paintEvent(event);
            return;
        }

        Q_UNUSED(event)
        const bool enabled = isEnabled();
        const QColor base = palette().color(QPalette::Base);
        const QColor text = enabled ? palette().color(QPalette::Text) : QColor(140, 140, 140);
        const QColor border = hasFocus() || underMouse() ? QColor(102, 102, 109) : QColor(85, 85, 90);
        const QColor arrow = enabled ? QColor(241, 241, 241) : QColor(140, 140, 140);

        QPainter painter(this);
        painter.fillRect(rect(), base);
        painter.setPen(border);
        painter.drawRect(rect().adjusted(0, 0, -1, -1));

        int left = textMargin;
        const QIcon icon = itemIcon(currentIndex());
        if (!icon.isNull()) {
            const int size = qMin(16, qMax(0, height() - 8));
            const QRect iconRect(left, (height() - size) / 2, size, size);
            icon.paint(&painter, iconRect, Qt::AlignCenter, enabled ? QIcon::Normal : QIcon::Disabled);
            left += size + textMargin;
        }

        const QRect textRect(left, 0, qMax(0, width() - left - arrowWidth - textMargin), height());
        painter.setPen(text);
        QStyleOptionComboBox option;
        initStyleOption(&option);
        painter.drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft,
                         fontMetrics().elidedText(option.currentText, Qt::ElideRight, textRect.width()));

        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::NoPen);
        painter.setBrush(arrow);
        const QPoint c(width() - arrowWidth / 2, height() / 2);
        QPolygonF polygon;
        polygon << QPointF(c.x() - 4.0, c.y() - 2.0)
                << QPointF(c.x() + 4.0, c.y() - 2.0)
                << QPointF(c.x(), c.y() + 3.0);
        painter.drawPolygon(polygon);
    }
};

class ResourceComboBox : public IconSizePresetComboBox
{
public:
    explicit ResourceComboBox(QWidget *parent) : IconSizePresetComboBox(parent)
    {
        setSizeAdjustPolicy(AdjustToContents);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        connect(this, &QComboBox::currentTextChanged, this, &QWidget::setToolTip);
    }

    // Keep parenthesized Android codenames and native language names in the popup.
    QSize minimumSizeHint() const override
    {
        QSize size = IconSizePresetComboBox::minimumSizeHint();
        int width = fontMetrics().horizontalAdvance(itemText(0));
        for (int i = 1; i < count(); ++i)
            width = qMax(width, fontMetrics().horizontalAdvance(itemText(i).section(" (", 0, 0)));
        size.setWidth(width + textPadding);
        return size;
    }

    void showPopup() override
    {
        view()->setMinimumWidth(sizeHint().width());
        IconSizePresetComboBox::showPopup();
    }

protected:
    void initStyleOption(QStyleOptionComboBox *option) const override
    {
        IconSizePresetComboBox::initStyleOption(option);
        if (option && option->fontMetrics.horizontalAdvance(option->currentText) > width() - textPadding)
            option->currentText = option->currentText.section(" (", 0, 0);
    }
};

static QPalette lightPalette()
{
    QPalette palette = defaultPalette();
    palette.setColor(QPalette::Highlight, systemAccentColor());
    palette.setColor(QPalette::HighlightedText, Qt::white);
    return palette;
}

static QPalette darkPalette()
{
    const QColor accent = systemAccentColor();
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(45, 45, 48));
    palette.setColor(QPalette::WindowText, QColor(241, 241, 241));
    palette.setColor(QPalette::Base, QColor(30, 30, 30));
    palette.setColor(QPalette::AlternateBase, QColor(37, 37, 38));
    palette.setColor(QPalette::ToolTipBase, QColor(45, 45, 48));
    palette.setColor(QPalette::ToolTipText, QColor(241, 241, 241));
    palette.setColor(QPalette::Text, QColor(241, 241, 241));
    palette.setColor(QPalette::Button, QColor(63, 63, 70));
    palette.setColor(QPalette::ButtonText, QColor(241, 241, 241));
    palette.setColor(QPalette::BrightText, Qt::red);
    palette.setColor(QPalette::Link, QColor(88, 166, 255));
    palette.setColor(QPalette::Highlight, accent);
    palette.setColor(QPalette::HighlightedText, Qt::white);
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor(140, 140, 140));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(140, 140, 140));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QColor(140, 140, 140));
    return palette;
}

static QString darkStyleSheet()
{
    const QColor accent = systemAccentColor();
    const QColor accentBorder = accent.lighter(135);
    const QString accentName = colorName(accent);
    const QString accentBorderName = colorName(accentBorder);
    return QString(
        "QMainWindow, QDialog, QMessageBox, QColorDialog { color: #f1f1f1; background-color: #2d2d30; selection-background-color: %1; selection-color: #ffffff; }"
        "QMenuBar { background-color: #2d2d30; color: #f1f1f1; }"
        "QMenuBar::item { background: transparent; padding: 3px 8px; }"
        "QMenuBar::item:selected, QMenuBar::item:pressed { background-color: #3f3f46; }"
        "QMenuBar QToolButton { background: transparent; border: none; border-radius: 0px; padding: 1px 6px; margin: 0px; }"
        "QMenuBar QToolButton:hover { background-color: #3f3f46; }"
        "QTabWidget::pane { border: 1px solid #55555a; background-color: #2d2d30; }"
        "QTabBar::tab { background-color: #3f3f46; color: #f1f1f1; border: 1px solid #55555a; padding: 5px 10px; }"
        "QTabBar::tab:selected { background-color: #2d2d30; border-bottom-color: #2d2d30; }"
        "QTabBar::tab:!selected { background-color: #252526; }"
        "QHeaderView::section { background-color: #3f3f46; color: #f1f1f1; border: 1px solid #55555a; padding: 4px; }"
        "QTableView, QListView, QTreeView, QPlainTextEdit, QTextEdit, QLineEdit, QSpinBox, QComboBox {"
        " background-color: #1e1e1e; color: #f1f1f1; border: 1px solid #55555a; selection-background-color: %1; selection-color: #ffffff; }"
        "QTreeView#iconsList { background-color: #1e1e1e; alternate-background-color: #1e1e1e; outline: 0px; }"
        "QTreeView#iconsList::item { background-color: #1e1e1e; color: #f1f1f1; padding: 1px; }"
        "QTreeView#iconsList::item:hover:!selected { background-color: #252526; color: #f1f1f1; }"
        "QTreeView#iconsList::item:selected, QTreeView#iconsList::item:selected:active, QTreeView#iconsList::item:selected:!active {"
        " background-color: %1; color: #ffffff; }"
        "QComboBox { min-height: 22px; padding: 3px 28px 3px 5px; }"
        "QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: top right; top: 0px; right: 0px; bottom: 0px; width: 24px; border: none; background: transparent; }"
        "QComboBox::drop-down:on, QComboBox::drop-down:open { background: transparent; border: none; }"
        "QComboBox::down-arrow { image: url(:/gfx/actions/combo-arrow-down-light.xpm); width: 9px; height: 5px; }"
        "QComboBox::down-arrow:on, QComboBox::down-arrow:open { image: url(:/gfx/actions/combo-arrow-down-light.xpm); width: 9px; height: 5px; }"
        "QComboBox::down-arrow:disabled { image: url(:/gfx/actions/combo-arrow-down-light.xpm); }"
        "QComboBox QAbstractItemView { background-color: #1e1e1e; color: #f1f1f1; border: 1px solid #55555a; outline: 0px; selection-background-color: %1; }"
        "QPushButton, QToolButton { background-color: #3f3f46; color: #f1f1f1; border: 1px solid #66666d; border-radius: 3px; padding: 4px 8px; }"
        "QPushButton:hover, QToolButton:hover { background-color: #4b4b52; }"
        "QPushButton:pressed, QToolButton:pressed, QToolButton:checked { background-color: %1; border-color: %2; }"
        "QPushButton:disabled, QToolButton:disabled { background-color: #333337; color: #8c8c8c; border-color: #44444a; }"
        "QCheckBox, QRadioButton, QGroupBox, QLabel { color: #f1f1f1; background-color: transparent; }"
        "QGroupBox { border: 1px solid #55555a; border-radius: 3px; margin-top: 8px; padding-top: 8px; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 8px; padding: 0 3px; background-color: #2d2d30; color: #f1f1f1; }"
        "QProgressBar { border: 1px solid #55555a; background-color: #1e1e1e; color: #f1f1f1; text-align: center; }"
        "QProgressBar::chunk { background-color: %1; }"
        "QSlider::groove:horizontal { height: 4px; background: #55555a; }"
        "QSlider::handle:horizontal { background: #f1f1f1; border: 1px solid #77777d; width: 12px; margin: -5px 0; border-radius: 6px; }"
        "QDialogButtonBox QPushButton { min-width: 72px; }"
        "QToolTip { color: #f1f1f1; background-color: #2d2d30; border: 1px solid #767676; }"
    ).arg(accentName, accentBorderName);
}

static QString framelessTitleBarStyleSheet(bool dark)
{
    const QString accentName = colorName(systemAccentColor());
    if (dark) {
        return QString(
            "#customTitleBar { background-color: #2d2d30; border: none; }"
            "#customTitleLabel { color: #f1f1f1; padding-left: 4px; }"
            "#customTitleIconButton, #customTitleButton, #customTitleCloseButton {"
            " background: transparent; color: #f1f1f1; border: none; border-radius: 0px; padding: 0px; margin: 0px; }"
            "#customTitleIconButton:hover { background-color: #3f3f46; }"
            "#customTitleIconButton:pressed { background-color: %1; }"
        ).arg(accentName);
    }

    return QString(
        "#customTitleBar { background-color: #ffffff; border: none; }"
        "#customTitleLabel { color: #202020; padding-left: 4px; }"
        "#customTitleIconButton, #customTitleButton, #customTitleCloseButton {"
        " background: transparent; color: #202020; border: none; border-radius: 0px; padding: 0px; margin: 0px; }"
        "#customTitleIconButton:hover { background-color: #e5e5e5; }"
        "#customTitleIconButton:pressed { background-color: %1; color: #ffffff; }"
    ).arg(accentName);
}

#ifdef Q_OS_WIN
struct DwmMargins
{
    int cxLeftWidth;
    int cxRightWidth;
    int cyTopHeight;
    int cyBottomHeight;
};

static DWORD windowsColorRef(const QColor &color)
{
    return (DWORD(color.blue()) << 16) | (DWORD(color.green()) << 8) | DWORD(color.red());
}

static HWND hwndForWidget(QWidget *widget)
{
    return widget ? reinterpret_cast<HWND>(widget->winId()) : nullptr;
}

static void setWindowsFramelessFrame(QWidget *widget)
{
    if (!widget || !widget->isWindow() || !widget->windowFlags().testFlag(Qt::FramelessWindowHint)) {
        return;
    }

    HWND hwnd = hwndForWidget(widget);
    if (!hwnd) {
        return;
    }

    using GetWindowLongPtrFunc = LONG_PTR (WINAPI *)(HWND, int);
    using SetWindowLongPtrFunc = LONG_PTR (WINAPI *)(HWND, int, LONG_PTR);
    using SetWindowPosFunc = BOOL (WINAPI *)(HWND, HWND, int, int, int, int, UINT);
    HMODULE user32 = LoadLibraryW(L"user32.dll");
    if (!user32) {
        return;
    }

    auto getWindowLongPtr = reinterpret_cast<GetWindowLongPtrFunc>(GetProcAddress(user32, "GetWindowLongPtrW"));
    auto setWindowLongPtr = reinterpret_cast<SetWindowLongPtrFunc>(GetProcAddress(user32, "SetWindowLongPtrW"));
    auto setWindowPos = reinterpret_cast<SetWindowPosFunc>(GetProcAddress(user32, "SetWindowPos"));
    if (!getWindowLongPtr || !setWindowLongPtr || !setWindowPos) {
        FreeLibrary(user32);
        return;
    }

    LONG_PTR style = getWindowLongPtr(hwnd, GWL_STYLE);
    style |= WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX | WS_MAXIMIZEBOX;
    setWindowLongPtr(hwnd, GWL_STYLE, style);

    HMODULE module = LoadLibraryW(L"dwmapi.dll");
    if (module) {
        using DwmExtendFrameIntoClientAreaFunc = HRESULT (WINAPI *)(HWND, const DwmMargins *);
        auto extendFrame = reinterpret_cast<DwmExtendFrameIntoClientAreaFunc>(
                    GetProcAddress(module, "DwmExtendFrameIntoClientArea"));
        if (extendFrame) {
            const DwmMargins margins = { 1, 1, 1, 1 };
            extendFrame(hwnd, &margins);
        }
        FreeLibrary(module);
    }

    UINT flags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED;
    setWindowPos(hwnd, nullptr, 0, 0, 0, 0, flags);
    FreeLibrary(user32);
}

// Apply DWM colors before the first paint. Resizing on activation causes visible flashes.
static void setWindowsDarkTitleBar(QWidget *widget, bool dark)
{
    using DwmSetWindowAttributeFunc = HRESULT (WINAPI *)(HWND, DWORD, LPCVOID, DWORD);
    HMODULE module = LoadLibraryW(L"dwmapi.dll");
    if (!module) {
        return;
    }

    auto setAttribute = reinterpret_cast<DwmSetWindowAttributeFunc>(GetProcAddress(module, "DwmSetWindowAttribute"));
    if (setAttribute) {
        const DWORD DWMWA_USE_IMMERSIVE_DARK_MODE_CURRENT = 20;
        const DWORD DWMWA_USE_IMMERSIVE_DARK_MODE_OLD = 19;
        const DWORD DWMWA_BORDER_COLOR = 34;
        const DWORD DWMWA_CAPTION_COLOR = 35;
        const DWORD DWMWA_TEXT_COLOR = 36;
        const DWORD DWMWA_COLOR_DEFAULT = 0xFFFFFFFF;
        const DWORD darkCaptionColor = 0x00302d2d;
        const DWORD darkTextColor = 0x00f1f1f1;
        HWND hwnd = reinterpret_cast<HWND>(widget->winId());
        const bool frameless = widget->windowFlags().testFlag(Qt::FramelessWindowHint);
        const DWORD captionColor = dark ? darkCaptionColor : DWMWA_COLOR_DEFAULT;
        const DWORD borderColor = frameless ? windowsColorRef(windowBorderColor(dark)) : captionColor;
        const DWORD textColor = dark ? darkTextColor : DWMWA_COLOR_DEFAULT;
        const BOOL systemDarkCaption = dark ? TRUE : FALSE;
        if (FAILED(setAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE_CURRENT,
                                &systemDarkCaption, sizeof(systemDarkCaption)))) {
            setAttribute(hwnd, DWMWA_USE_IMMERSIVE_DARK_MODE_OLD, &systemDarkCaption, sizeof(systemDarkCaption));
        }

        setAttribute(hwnd, DWMWA_CAPTION_COLOR, &captionColor, sizeof(captionColor));
        setAttribute(hwnd, DWMWA_BORDER_COLOR, &borderColor, sizeof(borderColor));
        setAttribute(hwnd, DWMWA_TEXT_COLOR, &textColor, sizeof(textColor));
    }
    FreeLibrary(module);
}
#endif

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
#ifdef Q_OS_WIN
    // Qt 6.8 caches the hover delay when constructing each QMenu, before settings_load().
    if (QStyle *style = QStyleFactory::create(defaultStyleName())) {
        qApp->setStyle(new MenuProxyStyle(style));
    }
#endif
    init_core();
    init_gui();
    init_languages();
    init_devices();
    init_slots();
#ifdef Q_OS_WIN
    qApp->installEventFilter(this);
#endif

    apk_close();

    Settings::init();
    settings_load();

    if (actAutoUpdate->isChecked()) {
        // Update check is delayed in order to handle uninitialized GUI occuring with some firewalls.
        QTimer *delay = new QTimer(this);
        connect(delay, SIGNAL(timeout()), updater, SLOT(check()));
        connect(delay, SIGNAL(timeout()), delay, SLOT(deleteLater()));
        delay->setSingleShot(true);
        delay->start(1200);
    }
}

void MainWindow::checkReqs()
{
    QtConcurrent::run([=]() {
        resetApktool();

        QString version_jre;
        QString version_jdk;
        QString version_apktool = Apk::getApktoolVersion();
        const QString JRE = Apk::getJreVersion();
        const QString JDK = Apk::getJdkVersion();

        QRegularExpression rx;
        QRegularExpressionMatch match;

        rx.setPattern("version \"(.+)\"");
        match = rx.match(JRE);
        if (match.hasMatch()) {
            version_jre = match.captured(1);
            Settings::set_java_version(version_jre);
            toolDialog->reset();
        }

        rx.setPattern("javac (.+)");
        match = rx.match(JDK);
        if (match.hasMatch()) {
            version_jdk = match.captured(1);
        }

        qDebug() << "JRE version:" << qPrintable(!JRE.isNull() ? version_jre : "---");
        qDebug() << "JDK version:" << qPrintable(!JDK.isNull() ? version_jdk : "---");
        qDebug() << "Apktool version:" << qPrintable(!version_apktool.isNull() ? version_apktool : "---") << '\n';

        if (!JRE.isNull()) qDebug().nospace() << "java -version\n" << qPrintable(JRE) << '\n';
        if (!JDK.isNull()) qDebug().nospace() << "javac -version\n" << qPrintable(JDK) << '\n';

        emit reqsChecked(version_jre, version_jdk, version_apktool);
    });
}

void MainWindow::init_core()
{
    apk = NULL;
    apkManager = new ApkManager(this);
    updater = new Updater(this);
    recent = NULL;
    manualUpdateCheck = false;
    framelessResizeCursorActive = false;
    windowsThemePrimed = false;
    accentBorderOverlay = NULL;
    customTitleBar = NULL;
    mainMenuBar = NULL;

    dropbox = new Dropbox(this);
    gdrive = new GoogleDrive(this);
    onedrive = new OneDrive(this);
    dropbox->setIcon(QPixmap(":/gfx/clouds/dropbox.png"));
    gdrive->setIcon(QPixmap(":/gfx/clouds/gdrive.png"));
    onedrive->setIcon(QPixmap(":/gfx/clouds/onedrive.png"));
}

static QAction *addPreviewChoice(QMenu *menu, QActionGroup *group, int value)
{
    auto *action = new QAction(group);
    action->setCheckable(true);
    action->setData(value);
    menu->addAction(action);
    return action;
}

void MainWindow::init_gui()
{
    qDebug() << "Screen DPI:" << Gui::Screen::dpi();

    // Dialogs:

    effects = new EffectsDialog(this);
    toolDialog = new ToolDialog(this);
    keyManager = new KeyManager(this);
    about = new About(this);

    // Main Window:

#ifdef Q_OS_WIN
    setWindowFlag(Qt::FramelessWindowHint, true);
    setMouseTracking(true);
#endif
    splitter = new QSplitter(this);
    workspace = new QStackedWidget(this);
    workspace->addWidget(splitter);
    setCentralWidget(workspace);
    setAcceptDrops(true);

#ifdef Q_OS_WIN
    accentBorderOverlay = new AccentBorderOverlay(this);

    customTitleBar = new FramelessTitleBar(this, this);
    mainMenuBar = new QMenuBar(this);
    QWidget *topBar = new QWidget(this);
    QVBoxLayout *topBarLayout = new QVBoxLayout(topBar);
    topBarLayout->setContentsMargins(0, 0, 0, 0);
    topBarLayout->setSpacing(0);
    topBarLayout->addWidget(customTitleBar);
    topBarLayout->addWidget(mainMenuBar);
    setMenuWidget(topBar);
#else
    mainMenuBar = new QMenuBar(this);
    setMenuBar(mainMenuBar);
#endif

    QMenuBar *menu = mainMenuBar;
    menuFile = new QMenu(this);
    menuIcon = new QMenu(this);
    menuView = new QMenu(this);
    menuAdaptivePreviewMode = new QMenu(this);
    menuMonochromePalette = new QMenu(this);
    menuPreviewShape = new QMenu(this);
    menuSett = new QMenu(this);
    menuHelp = new QMenu(this);
    btnDonate = new QToolButton(this);
    btnDonate->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    btnDonate->setIcon(QPixmap(":/gfx/actions/donate.png"));
    menu->addMenu(menuFile);
    menu->addMenu(menuIcon);
    menu->addMenu(menuView);
    menu->addMenu(menuSett);
    menu->addMenu(menuHelp);
    menu->setCornerWidget(btnDonate);
    connect(btnDonate, SIGNAL(clicked()), this, SLOT(donate()));

    actApkOpen = new QAction(this);
    actApkSave = new QAction(this);
    actReview = new QAction(this);
    actReview->setObjectName("reviewChanges");
    menuRecent = new QMenu(this);
    actApkExplore = new QAction(this);
    actApkClose = new QAction(this);
    actExit = new QAction(this);
    actRecentClear = new QAction(this);
    actNoRecent = new QAction(this);
    iconActions = new QActionGroup(this);
    actIconOpen = new QAction(iconActions);
    actIconSave = new QAction(iconActions);
    actExportPreview = new QAction(iconActions);
    actExportAll = new QAction(iconActions);
    actResourceDiagnostics = new QAction(iconActions);
    actResourceDiagnostics->setObjectName("resourceDiagnostics");
    menuIconAdd = new QMenu(this);
    actIconRemove = new QAction(iconActions);
    actIconScale = new QAction(iconActions);
    actIconResize = new QAction(iconActions);
    actIconRevert = new QAction(iconActions);
    actIconEffect = new QAction(iconActions);
    actIconClone = new QAction(iconActions);
    actIconBackground = new QAction(this);
    actViewActivities = new QAction(this);
    actViewActivities->setCheckable(true);
    actViewDisabledLaunchers = new QAction(this);
    actViewDisabledLaunchers->setCheckable(true);
    adaptivePreviewModeActions = new QActionGroup(this);
    actAdaptivePreviewNormal = addPreviewChoice(menuAdaptivePreviewMode, adaptivePreviewModeActions, DrawArea::AdaptivePreviewNormal);
    actAdaptivePreviewThemed = addPreviewChoice(menuAdaptivePreviewMode, adaptivePreviewModeActions, DrawArea::AdaptivePreviewThemed);
    monochromePaletteActions = new QActionGroup(this);
    actPaletteAutomatic = addPreviewChoice(menuMonochromePalette, monochromePaletteActions, DrawArea::PaletteAutomatic);
    actPaletteLight = addPreviewChoice(menuMonochromePalette, monochromePaletteActions, DrawArea::PaletteLight);
    actPaletteDark = addPreviewChoice(menuMonochromePalette, monochromePaletteActions, DrawArea::PaletteDark);
    actPaletteCustom = addPreviewChoice(menuMonochromePalette, monochromePaletteActions, DrawArea::PaletteCustom);
    menuMonochromePalette->addSeparator();
    actMonochromeForeground = menuMonochromePalette->addAction(QString());
    actMonochromeBackground = menuMonochromePalette->addAction(QString());
    previewShapeActions = new QActionGroup(this);
    actPreviewShapeNone = addPreviewChoice(menuPreviewShape, previewShapeActions, DrawArea::PreviewShapeNone);
    actPreviewShapeCircle = addPreviewChoice(menuPreviewShape, previewShapeActions, DrawArea::PreviewShapeCircle);
    actPreviewShapeRoundedSquare = addPreviewChoice(menuPreviewShape, previewShapeActions, DrawArea::PreviewShapeRoundedSquare);
    actPreviewShapeSquircle = addPreviewChoice(menuPreviewShape, previewShapeActions, DrawArea::PreviewShapeSquircle);
    actPreviewShapeTeardrop = addPreviewChoice(menuPreviewShape, previewShapeActions, DrawArea::PreviewShapeTeardrop);
    actPreviewShapeHexagon = addPreviewChoice(menuPreviewShape, previewShapeActions, DrawArea::PreviewShapeHexagon);
    actPreviewShapeOctagon = addPreviewChoice(menuPreviewShape, previewShapeActions, DrawArea::PreviewShapeOctagon);
    menuPreviewShape->addSeparator();
    maskSeparator = menuPreviewShape->addSeparator();
    actImportMask = menuPreviewShape->addAction(QString());
    actPasteMask = menuPreviewShape->addAction(QString());
    actRemoveMask = menuPreviewShape->addAction(QString());
    actPacking = new QAction(this);
    actKeys = new QAction(this);
    menuLang = new QMenu(this);
    menuTheme = new QMenu(this);
    themeActions = new QActionGroup(this);
    themeActions->setExclusive(true);
    actThemeSystem = new QAction(themeActions);
    actThemeLight = new QAction(themeActions);
    actThemeDark = new QAction(themeActions);
    foreach (QAction *action, themeActions->actions()) {
        action->setCheckable(true);
        menuTheme->addAction(action);
    }
    actThemeSystem->setChecked(true);
    actAutoUpdate = new QAction(this);
    actAssoc = new QAction(this);
    actReset = new QAction(this);
    actFaq = new QAction(this);
    actWebsite = new QAction(this);
    actReport = new QAction(this);
    actDonate = new QAction(this);
    menuLogs = new QMenu(this);
    actLogFile = new QAction(this);
    actLogPath = new QAction(this);
    actUpdate = new QAction(this);
    actAboutQt = new QAction(this);
    actAbout = new QAction(this);

    menuFile->addAction(actApkOpen);
    menuFile->addMenu(menuRecent);
    menuFile->addSeparator();
    menuFile->addAction(actApkExplore);
    menuFile->addSeparator();
    menuFile->addAction(actReview);
    menuFile->addAction(actApkSave);
    menuFile->addSeparator();
    menuFile->addAction(actApkClose);
    menuFile->addSeparator();
    menuFile->addAction(actExit);
    menuIcon->addActions(iconActions->actions());
    menuIcon->addSeparator();
    menuIcon->addMenu(menuIconAdd);
    menuIcon->addSeparator();
    menuIcon->addAction(actIconBackground);
    menuView->addAction(actViewActivities);
    menuView->addAction(actViewDisabledLaunchers);
    menuView->addMenu(menuAdaptivePreviewMode);
    menuView->addMenu(menuMonochromePalette);
    menuView->addMenu(menuPreviewShape);
    menuSett->addAction(actPacking);
    menuSett->addAction(actKeys);
    menuSett->addSeparator();
    menuSett->addMenu(menuLang);
#ifdef Q_OS_WIN
    menuSett->addMenu(menuTheme);
#endif
    menuSett->addAction(actAutoUpdate);
    menuSett->addSeparator();
#ifndef Q_OS_UNIX
    menuSett->addAction(actAssoc);
#endif
    menuSett->addAction(actReset);
    menuHelp->addAction(actFaq);
    menuHelp->addSeparator();
    menuHelp->addAction(actWebsite);
    menuHelp->addAction(actReport);
    menuHelp->addAction(actDonate);
    menuHelp->addSeparator();
    menuHelp->addMenu(menuLogs);
    menuLogs->addAction(actLogFile);
    menuLogs->addAction(actLogPath);
    menuHelp->addSeparator();
    menuHelp->addAction(actUpdate);
    menuHelp->addSeparator();
    menuHelp->addAction(actAboutQt);
    menuHelp->addAction(actAbout);
    actNoRecent->setEnabled(false);
    actAutoUpdate->setCheckable(true);

    actApkOpen->setShortcut(QKeySequence::Open);
    actApkExplore->setShortcut(QKeySequence("Ctrl+D"));
    actApkSave->setShortcut(QKeySequence("Ctrl+E"));
    actReview->setShortcut(QKeySequence("Ctrl+Shift+E"));
    actIconOpen->setShortcut(QKeySequence("Ctrl+R"));
    actIconSave->setShortcut(QKeySequence::Save);
    actExportPreview->setShortcut(QKeySequence::SaveAs);
    actResourceDiagnostics->setShortcut(QKeySequence("Ctrl+Shift+D"));
    actIconRemove->setShortcut(QKeySequence::Delete);
    actIconScale->setShortcut(QKeySequence("Ctrl+W"));
    actIconResize->setShortcut(QKeySequence("Ctrl+I"));
    actIconRevert->setShortcut(QKeySequence::Undo);
    actIconEffect->setShortcut(QKeySequence("Ctrl+F"));
    actIconClone->setShortcut(QKeySequence("Ctrl+C"));
    actPacking->setShortcut(QKeySequence("Ctrl+P"));
    actKeys->setShortcut(QKeySequence("Ctrl+K"));
    actFaq->setShortcut(QKeySequence::HelpContents);
    actLogPath->setShortcut(QKeySequence("Ctrl+L"));
    actExit->setShortcut(QKeySequence("Ctrl+Q"));

    actApkOpen->setIcon(QIcon(":/gfx/actions/open.png"));
    menuRecent->setIcon(QIcon(":/gfx/actions/open-list.png"));
    actRecentClear->setIcon(QIcon(":/gfx/actions/close.png"));
    actApkExplore->setIcon(QIcon(":/gfx/actions/explore.png"));
    actReview->setIcon(QIcon(":/gfx/actions/review-changes.png"));
    actApkSave->setIcon(QIcon(":/gfx/actions/pack.png"));
    actApkClose->setIcon(QIcon(":/gfx/actions/remove.png"));
    actIconOpen->setIcon(QIcon(":/gfx/actions/open-icon.png"));
    actIconSave->setIcon(QIcon(":/gfx/actions/save.png"));
    actExportPreview->setIcon(QIcon(":/gfx/actions/export-preview.png"));
    actExportAll->setIcon(QIcon(":/gfx/actions/open-list.png"));
    actResourceDiagnostics->setIcon(QIcon(":/gfx/actions/resource-diagnostics.png"));
    actIconBackground->setIcon(QIcon(":/gfx/actions/preview-background.png"));
    actIconRemove->setIcon(QIcon(":/gfx/actions/remove.png"));
    actIconScale->setIcon(QIcon(":/gfx/actions/scale.png"));
    actIconResize->setIcon(QIcon(":/gfx/actions/resize.png"));
    actIconRevert->setIcon(QIcon(":/gfx/actions/undo.png"));
    actIconEffect->setIcon(QIcon(":/gfx/actions/effects.png"));
    actIconClone->setIcon(QIcon((":/gfx/actions/copy-icon.png")));
    actPacking->setIcon(QIcon(":/gfx/actions/box.png"));
    actKeys->setIcon(QIcon(":/gfx/actions/key.png"));
    actAutoUpdate->setIcon(QIcon(":/gfx/actions/update.png"));
    actAssoc->setIcon(QIcon(":/gfx/actions/associate.png"));
    actReset->setIcon(QIcon(":/gfx/actions/reset.png"));
    actFaq->setIcon(QIcon(":/gfx/actions/help.png"));
    actWebsite->setIcon(QIcon(":/gfx/actions/world.png"));
    actReport->setIcon(QIcon(":/gfx/actions/bug.png"));
    actDonate->setIcon(QIcon(":/gfx/actions/donate.png"));
    menuLogs->setIcon(QIcon(":/gfx/actions/file.png"));
    actLogFile->setIcon(QIcon(":/gfx/actions/file.png"));
    actLogPath->setIcon(QIcon(":/gfx/actions/open-list.png"));
    actUpdate->setIcon(QIcon(":/gfx/actions/update.png"));
    actAbout->setIcon(QIcon(":/gfx/actions/logo.png"));
    actAboutQt->setIcon(QIcon(":/gfx/actions/qt.png"));
    actExit->setIcon(QIcon(":/gfx/actions/close.png"));

    drawArea = new DrawArea(this);
    QAction *separator = new QAction(this);
    separator->setSeparator(true);
    drawArea->setContextMenuPolicy(Qt::ActionsContextMenu);
    drawArea->addAction(actApkOpen);
    drawArea->addAction(separator);
    drawArea->addActions(menuIcon->actions());

    QPushButton *btnStudio = new QPushButton(this);
    btnStudio->setText("APK Editor Studio");
    btnStudio->setIcon(QPixmap(":/gfx/apk-editor-studio.png"));
    btnStudio->setFixedHeight(32);
    btnStudio->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Maximum);
    connect(btnStudio, &QPushButton::clicked, []() {
        QDesktopServices::openUrl(QUrl("https://qwertycube.com/apk-editor-studio/#utm_source=apk-icon-editor&utm_medium=application"));
    });

    loadingDialog = new ProgressDialog(this);
    loadingDialog->setIcon(QPixmap(":/gfx/actions/box.png"));

    uploadDialog = new ProgressDialog(this);

    tabIcons = new QWidget(this);
    QHBoxLayout *layoutDevices = new QHBoxLayout;
    QVBoxLayout *layoutIcons = new QVBoxLayout(tabIcons);
    liveControls = new QWidget(tabIcons);
    auto *liveLayout = new QHBoxLayout(liveControls);
    liveLayout->setContentsMargins(0, 0, 0, 0);
    clockLive = new QCheckBox(liveControls);
    clockLive->setChecked(true);
    clockTime = new QTimeEdit(QTime::currentTime(), liveControls);
    clockTime->setDisplayFormat("HH:mm:ss");
    clockTime->setWrapping(true);
    calendarLive = new QCheckBox(liveControls);
    calendarLive->setChecked(true);
    calendarDate = new QDateEdit(QDate::currentDate(), liveControls);
    calendarDate->setCalendarPopup(true);
    calendarDate->setDisplayFormat("ddd, dd.MM.yyyy");
    liveLayout->addWidget(clockLive, 1);
    liveLayout->addWidget(clockTime);
    liveLayout->addWidget(calendarLive, 1);
    liveLayout->addWidget(calendarDate);
    liveControls->hide();
    liveTimer = new QTimer(this);
    liveTimer->setTimerType(Qt::PreciseTimer);
    liveTimer->setSingleShot(true);
    connect(liveTimer, &QTimer::timeout, this, &MainWindow::updateLivePreview);
    connect(clockLive, &QCheckBox::toggled, this, &MainWindow::updateLivePreview);
    connect(calendarLive, &QCheckBox::toggled, this, &MainWindow::updateLivePreview);
    connect(clockTime, &QTimeEdit::timeChanged, drawArea, &DrawArea::setClockTime);
    connect(calendarDate, &QDateEdit::dateChanged, drawArea, &DrawArea::setCalendarDate);
    devicesLabel = new QLabel(this);
    devices = new IconSizePresetComboBox(this);
    devices->setObjectName("iconSizePresetCombo");
    devices->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    layoutDevices->addWidget(devicesLabel);
    layoutDevices->addWidget(devices);

    auto *layoutResources = new QHBoxLayout;
    auto *apiLabel = new QLabel("Android API:", tabIcons);
    resourceApi = new ResourceComboBox(tabIcons);
    resourceApi->setObjectName("resourceApi");
    resourceApi->addItem(QString(), 0);
    const auto levels = ResourceConfiguration::apiLevels(Path::Data::shared() + "android-api.ini");
    for (auto it = levels.cend(); it != levels.cbegin();) {
        --it;
        resourceApi->addItem(QStringLiteral("%1 - Android %2").arg(it.key()).arg(it.value()), it.key());
    }
    resourceApi->setMaxVisibleItems(resourceApi->count());
    apiLabel->setBuddy(resourceApi);
    resourceMode = new IconSizePresetComboBox(tabIcons);
    resourceMode->setObjectName("resourceMode");
    resourceMode->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    resourceMode->addItem(QString(), int(ResourceConfiguration::Mode::Default));
    resourceMode->addItem(QString(), int(ResourceConfiguration::Mode::Day));
    resourceMode->addItem(QString(), int(ResourceConfiguration::Mode::Night));

    auto *layoutLocale = new QHBoxLayout;
    resourceLanguage = new QLabel(tabIcons);
    resourceLocale = new ResourceComboBox(tabIcons);
    resourceLocale->setObjectName("resourceLocale");
    resourceLocale->addItem(QString(), QString());
    resourceLanguage->setBuddy(resourceLocale);
    resourceDirection = new IconSizePresetComboBox(tabIcons);
    resourceDirection->setObjectName("resourceDirection");
    resourceDirection->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    resourceDirection->addItem(QString(), int(Qt::LayoutDirectionAuto));
    resourceDirection->addItem("LTR", int(Qt::LeftToRight));
    resourceDirection->addItem("RTL", int(Qt::RightToLeft));
    layoutLocale->addWidget(resourceLanguage);
    layoutLocale->addWidget(resourceLocale, 1);
    layoutLocale->addWidget(resourceDirection);
#ifdef Q_OS_WIN
    // Fusion's menu delegate draws a check mark over text-only combo box items.
    for (auto *combo : {resourceApi, resourceMode, resourceLocale, resourceDirection})
        combo->setItemDelegate(new QStyledItemDelegate(combo));
#endif
    resourceReset = new QToolButton(tabIcons);
    resourceReset->setObjectName("resourceReset");
    resourceReset->setIcon(style()->standardIcon(QStyle::SP_ArrowBack));
    resourceReset->setAutoRaise(true);
    resourceStatus = new QLabel(tabIcons);
    resourceStatus->setWordWrap(true);
    layoutResources->addWidget(apiLabel);
    layoutResources->addWidget(resourceApi, 1);
    layoutResources->addWidget(resourceMode);
    layoutLocale->addWidget(resourceReset);

    listIcons = new QTreeView(this);
    listIcons->setHeaderHidden(true);
    listIcons->setIndentation(16);
    listIcons->setExpandsOnDoubleClick(true);
    listIcons->setObjectName("iconsList");
    listIcons->addActions(menuIcon->actions());
    listIcons->setContextMenuPolicy(Qt::ActionsContextMenu);
    listIcons->setAlternatingRowColors(false);
    listIcons->viewport()->setAutoFillBackground(true);
    listIcons->setItemDelegate(new DecorationDelegate(QSize(32, 32), this));
    iconsProxy = new IconsProxy(this);
    listIcons->setModel(iconsProxy);
    connect(iconsProxy, &IconsProxy::modelReset, this, [this]() {
        for (int row = 0; row < iconsProxy->rowCount(); ++row) {
            const QModelIndex family = iconsProxy->index(row, 0);
            listIcons->setExpanded(family, family.data(IconsProxy::DefaultExpandedRole).toBool());
            for (int child = 0; child < iconsProxy->rowCount(family); ++child) {
                const QModelIndex group = iconsProxy->index(child, 0, family);
                listIcons->setExpanded(group, group.data(IconsProxy::DefaultExpandedRole).toBool());
            }
        }
        const QModelIndex current = iconsProxy->defaultIcon();
        listIcons->setCurrentIndex(current);
        if (!current.isValid()) setCurrentIcon(current);
    });
    setCurrentIcon(QModelIndex());

    QWidget *iconsLoading = new QWidget(this);
    QVBoxLayout *layoutIconsLoading = new QVBoxLayout(iconsLoading);
    layoutIconsLoading->addStretch();
    iconsLoadingIndicator = new BusyIndicator(this);
    iconsLoadingLabel = new QLabel(this);
    iconsLoadingLabel->setAlignment(Qt::AlignCenter);
    layoutIconsLoading->addWidget(iconsLoadingIndicator, 0, Qt::AlignHCenter);
    layoutIconsLoading->addWidget(iconsLoadingLabel);
    previewCancel = new QPushButton(iconsLoading);
    previewCancel->hide();
    layoutIconsLoading->addWidget(previewCancel, 0, Qt::AlignHCenter);
    layoutIconsLoading->addStretch();

    iconsStack = new QStackedWidget(this);
    iconsStack->addWidget(listIcons);
    iconsStack->addWidget(iconsLoading);
    previewDelay = new QTimer(this);
    previewDelay->setSingleShot(true);
    connect(previewDelay, &QTimer::timeout, this, [this, iconsLoading]() {
        iconsStack->setCurrentWidget(iconsLoading);
    });
    connect(previewCancel, &QPushButton::clicked, this, &MainWindow::cancelResourcePreview);

    actAddIconLdpi = new QAction(this);
    actAddIconMdpi = new QAction(this);
    actAddIconHdpi = new QAction(this);
    actAddIconTvdpi = new QAction(this);
    actAddIconXhdpi = new QAction(this);
    actAddIconXxhdpi = new QAction(this);
    actAddIconXxxhdpi = new QAction(this);
    actAddIconTv = new QAction(this);
    actAddIconTv->setIcon(QIcon(":/gfx/dpi/tv.png"));
    menuIconAdd->setIcon(QIcon(":/gfx/actions/add.png"));
    menuIconAdd->addAction(actAddIconLdpi);
    menuIconAdd->addAction(actAddIconMdpi);
    menuIconAdd->addAction(actAddIconTvdpi);
    menuIconAdd->addAction(actAddIconHdpi);
    menuIconAdd->addAction(actAddIconXhdpi);
    menuIconAdd->addAction(actAddIconXxhdpi);
    menuIconAdd->addAction(actAddIconXxxhdpi);
    menuIconAdd->addAction(actAddIconTv);
    connect(menuIconAdd, &QMenu::aboutToShow, [this]() {
        const int row = devices->currentIndex();
        Device *device = static_cast<Device *>(devices->model()->index(row, 0).internalPointer());
        actAddIconLdpi->setText(device->getIconTitle(Icon(QString(), Icon::Ldpi)));
        actAddIconMdpi->setText(device->getIconTitle(Icon(QString(), Icon::Mdpi)));
        actAddIconHdpi->setText(device->getIconTitle(Icon(QString(), Icon::Hdpi)));
        actAddIconTvdpi->setText(device->getIconTitle(Icon(QString(), Icon::Tvdpi)));
        actAddIconXhdpi->setText(device->getIconTitle(Icon(QString(), Icon::Xhdpi)));
        actAddIconXxhdpi->setText(device->getIconTitle(Icon(QString(), Icon::Xxhdpi)));
        actAddIconXxxhdpi->setText(device->getIconTitle(Icon(QString(), Icon::Xxxhdpi)));
        actAddIconTv->setText(device->getIconTitle(Icon(QString(), Icon::TvBanner)));
    });
    btnAddIcon = new QToolButton(this);
    btnAddIcon->setShortcut(QKeySequence("+"));
    btnAddIcon->setIcon(QIcon(":/gfx/actions/add.png"));
    btnAddIcon->setMenu(menuIconAdd);
    btnAddIcon->setPopupMode(QToolButton::InstantPopup);
    btnAddIcon->setStyleSheet("QToolButton::menu-indicator { image: none; width: 0; }");
    btnRemoveIcon = new QToolButton(this);
    btnOpenIcon = new QToolButton(this);
    btnSaveIcon = new QToolButton(this);
    btnScaleIcon = new QToolButton(this);
    btnResizeIcon = new QToolButton(this);
    btnRevertIcon = new QToolButton(this);
    btnEffectIcon = new QToolButton(this);
    btnCloneIcons = new QToolButton(this);
    btnRemoveIcon->setDefaultAction(actIconRemove);
    btnOpenIcon->setDefaultAction(actIconOpen);
    btnSaveIcon->setDefaultAction(actIconSave);
    btnScaleIcon->setDefaultAction(actIconScale);
    btnResizeIcon->setDefaultAction(actIconResize);
    btnRevertIcon->setDefaultAction(actIconRevert);
    btnEffectIcon->setDefaultAction(actIconEffect);
    btnCloneIcons->setDefaultAction(actIconClone);
    btnAddIcon->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Maximum);
    btnRemoveIcon->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Maximum);
    btnOpenIcon->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Maximum);
    btnSaveIcon->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Maximum);
    btnScaleIcon->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Maximum);
    btnResizeIcon->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Maximum);
    btnRevertIcon->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Maximum);
    btnEffectIcon->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Maximum);
    btnCloneIcons->setSizePolicy(QSizePolicy::MinimumExpanding, QSizePolicy::Maximum);
    QHBoxLayout *layoutIconsButtons = new QHBoxLayout;
    layoutIconsButtons->addWidget(btnAddIcon);
    layoutIconsButtons->addWidget(btnRemoveIcon);
    layoutIconsButtons->addWidget(btnOpenIcon);
    layoutIconsButtons->addWidget(btnSaveIcon);
    layoutIconsButtons->addWidget(btnScaleIcon);
    layoutIconsButtons->addWidget(btnResizeIcon);
    layoutIconsButtons->addWidget(btnRevertIcon);
    layoutIconsButtons->addWidget(btnEffectIcon);
    layoutIconsButtons->addWidget(btnCloneIcons);
    layoutIconsButtons->setSpacing(2);

    layoutIcons->addLayout(layoutDevices);
    layoutIcons->addLayout(layoutResources);
    layoutIcons->addLayout(layoutLocale);
    layoutIcons->addWidget(resourceStatus);
    layoutIcons->addWidget(liveControls);
    layoutIcons->addWidget(iconsStack);
    layoutIcons->addLayout(layoutIconsButtons);
    layoutIcons->setContentsMargins(4, 4, 4, 4);
    layoutIcons->setSpacing(6);

    tabTranslations = new QWidget(this);
    QVBoxLayout *layoutTranslations = new QVBoxLayout(tabTranslations);
    tableTitles = new QTableView(this);
    tableTitles->verticalHeader()->setVisible(false);
    tableTitles->setSelectionMode(QTableView::SingleSelection);
    tableTitles->setSelectionBehavior(QAbstractItemView::SelectRows);
    tableTitles->setHorizontalScrollMode(QTableView::ScrollPerPixel);
    tableTitles->setVerticalScrollMode(QTableView::ScrollPerPixel);
    btnApplyAppName = new QPushButton(this);
    layoutTranslations->addWidget(tableTitles);
    layoutTranslations->addWidget(btnApplyAppName);
    layoutTranslations->setContentsMargins(4, 4, 4, 4);

    tabProperties = new QWidget(this);
    QVBoxLayout *layoutProperties = new QVBoxLayout(tabProperties);
    tableManifest = new QTableView(this);
    tableManifest->horizontalHeader()->hide();
    tableManifest->horizontalHeader()->setStretchLastSection(true);
    tableManifest->setSelectionMode(QTableView::SingleSelection);
    tableManifest->setHorizontalScrollMode(QTableView::ScrollPerPixel);
    tableManifest->setVerticalScrollMode(QTableView::ScrollPerPixel);
    layoutProperties->addWidget(tableManifest);
    layoutProperties->setContentsMargins(4, 4, 4, 4);

    tabs = new QTabWidget(this);
    tabs->addTab(tabIcons, NULL);
    tabs->addTab(tabTranslations, NULL);
    tabs->addTab(tabProperties, NULL);

    checkDropbox = new QCheckBox(this);
    checkDropbox->setIcon(dropbox->getIcon());
    checkGDrive = new QCheckBox(this);
    checkGDrive->setIcon(gdrive->getIcon());
    checkOneDrive = new QCheckBox(this);
    checkOneDrive->setIcon(onedrive->getIcon());
    checkUpload = new QCheckBox(this);
    checkUpload->setChecked(true);
    checkUpload->setIcon(QPixmap(":/gfx/clouds/upload.png"));
    btnPack = new QPushButton(this);
    btnPack->setFixedHeight(64);

    QWidget *sidebar = new QWidget(this);
    QVBoxLayout *layoutSide = new QVBoxLayout(sidebar);
    layoutSide->setContentsMargins(0, 0, 0, 0);
    layoutSide->addWidget(tabs);
    layoutSide->addWidget(checkDropbox);
    layoutSide->addWidget(checkGDrive);
    layoutSide->addWidget(checkOneDrive);
    layoutSide->addWidget(checkUpload);
    layoutSide->addWidget(btnStudio);
    auto *review = new QToolButton;
    review->setDefaultAction(actReview);
    review->setFixedSize(44, btnPack->height());
    review->setIconSize(QSize(16, 16));
    auto *packRow = new QHBoxLayout;
    packRow->addWidget(review);
    packRow->addWidget(btnPack, 1);
    layoutSide->addLayout(packRow);

    splitter->addWidget(drawArea);
    splitter->addWidget(sidebar);
    splitter->setCollapsible(0, false);
    splitter->setCollapsible(1, false);
    splitter->setStyleSheet("QSplitter {padding: 8px;}");

    setInitialSize();
    updateAccentBorderOverlay();
}

void MainWindow::init_languages()
{
    translator = new QTranslator(this);
    translatorQt = new QTranslator(this);

    // Add default English:

    QStringList langs;
    langs << "apk-icon-editor.en";

    // Load language list:

    const QDir LANGPATH(Path::Data::shared() + "lang");
    langs << LANGPATH.entryList(QStringList() << "apk-icon-editor.*");

    for (int i = 0; i < langs.size(); ++i) {

        // Get native language title:

        QString locale = langs[i].split('.')[1];
        QString title = QLocale(locale).nativeLanguageName();
        if (title.size() > 1) {
            title[0] = title[0].toUpper();
        }

        // Set up menu action:

        QAction *actLang = new QAction(this);
        actLang->setText(title);
        actLang->setIcon(QIcon(QString("%1/flag.%2.png").arg(LANGPATH.absolutePath(), locale)));
        connect(actLang, &QAction::triggered, [=]() { setLanguage(locale); });
        menuLang->addAction(actLang);
    }

    // Add "Help Translate" action:

    menuLang->addSeparator();
    actTranslate = new QAction(this);
    actTranslate->setIcon(QPixmap(":/gfx/actions/world.png"));
    connect(actTranslate, SIGNAL(triggered()), this, SLOT(browseTranslate()));
    menuLang->addAction(actTranslate);
}

void MainWindow::init_devices()
{
    devices->setModel(&deviceModel);
    Device *firstDevice = static_cast<Device *>(deviceModel.index(0, 0).internalPointer());
    iconsProxy->setDevice(firstDevice);
}

void MainWindow::init_slots()
{
    connect(drawArea, SIGNAL(clicked()), this, SLOT(apk_open()));
    connect(drawArea->layerButton(), &LayerButton::layerSelected, this, [this](IconLayer layer) {
        drawArea->setLayer(layer);
        updateIconActions(drawArea->getIcon());
    });
    connect(drawArea->layerButton(), &LayerButton::saveRequested, this, [this](IconLayer layer, bool xml) {
        saveLayer(layer, xml);
    });
    connect(drawArea->layerButton(), &LayerButton::revertMonochromeRequested, this, &MainWindow::revertMonochrome);
    connect(drawArea->layerButton(), &LayerButton::editRequested, this, [this](IconLayer layer) {
        editLayers(layer);
    });
    connect(checkUpload, SIGNAL(toggled(bool)), this, SLOT(enableUpload(bool)));
    connect(actApkOpen, SIGNAL(triggered()), this, SLOT(apk_open()));
    connect(actApkSave, SIGNAL(triggered()), this, SLOT(apk_save()));
    connect(actReview, &QAction::triggered, this, [this]() {
        if (!apk || layerEditor || resourcePreview || loadingPreview || loadingDisabled) return;
        // A keyboard shortcut can arrive before the table delegate commits the active cell.
        if (auto *editor = QApplication::focusWidget(); editor &&
                (tableTitles->isAncestorOf(editor) || tableManifest->isAncestorOf(editor))) editor->clearFocus();
        ReviewDialog review(*apk, drawArea, this);
        const auto result = review.exec();
        setWindowModified(review.hasChanges());
        if (result == QDialog::Accepted) apk_save();
    });
    connect(actApkExplore, SIGNAL(triggered()), this, SLOT(apk_explore()));
    connect(actApkClose, SIGNAL(triggered()), this, SLOT(apk_close()));
    connect(actExit, SIGNAL(triggered()), this, SLOT(close()));
    connect(actRecentClear, SIGNAL(triggered()), this, SLOT(recent_clear()));
    connect(actIconOpen, SIGNAL(triggered()), this, SLOT(icon_open()));
    connect(actIconSave, SIGNAL(triggered()), this, SLOT(icon_save()));
    connect(actExportPreview, &QAction::triggered, this, [this]() { icon_exportPreview(); });
    connect(actExportAll, &QAction::triggered, this, [this]() {
        if (!apk || loadingPreview || loadingDisabled || !iconsProxy->rowCount()) return;
        IconExportDialog dialog(*iconsProxy, *drawArea, currentApk,
                                clockLive->isChecked() ? QTime() : clockTime->time(),
                                calendarLive->isChecked() ? QDate() : calendarDate->date(), this);
        dialog.exec();
    });
    connect(actResourceDiagnostics, &QAction::triggered, this, [this]() {
        if (!apk || loadingPreview || loadingDisabled) return;
        const auto &model = resourcePreview ? *resourcePreview : apk->iconsModel;
        QStringList config{resourceApi->currentText()};
        if (resourcePreview) {
            config << resourceMode->accessibleName() + ": " + resourceMode->currentText()
                   << resourceLanguage->text() + " " + resourceLocale->currentText()
                   << resourceDirection->currentText();
        }
        ResourceDialog dialog(drawArea->getIcon(), model.resourceIssues(), config.join(" / "), this);
        dialog.exec();
    });
    connect(actIconRemove, SIGNAL(triggered()), this, SLOT(removeIcon()));
    connect(actIconScale, SIGNAL(triggered()), this, SLOT(icon_scale()));
    connect(actIconResize, SIGNAL(triggered()), this, SLOT(icon_resize()));
    connect(actIconRevert, SIGNAL(triggered()), this, SLOT(icon_revert()));
    connect(actIconEffect, SIGNAL(triggered()), this, SLOT(showEffectsDialog()));
    connect(actIconClone, SIGNAL(triggered()), this, SLOT(cloneIcons()));
    connect(actIconBackground, SIGNAL(triggered()), this, SLOT(setPreviewColor()));
    connect(actViewActivities, &QAction::toggled, iconsProxy, &IconsProxy::setShowActivities);
    for (auto *combo : {resourceApi, resourceMode, resourceLocale, resourceDirection})
        connect(combo, &QComboBox::activated, this, &MainWindow::requestResourcePreview);
    connect(resourceReset, &QToolButton::clicked, this, &MainWindow::resetResourcePreview);
    connect(actViewDisabledLaunchers, &QAction::toggled, this, [this](bool show) {
        const QPersistentModelIndex current = iconsProxy->mapToSource(listIcons->currentIndex());
        if (show && apk && apk->hasPendingDisabledLaunchers()) {
            disabledSelection = current;
            loadingDisabled = true;
            setIconsLoading(true);
            loadingDialog->setProgress(0, tr("Building icon list..."));
            apkManager->loadDisabled();
            return;
        }
        iconsProxy->setShowDisabledLaunchers(show);
        const QModelIndex restored = iconsProxy->mapFromSource(current);
        if (restored.isValid()) listIcons->setCurrentIndex(restored);
    });
    connect(adaptivePreviewModeActions, &QActionGroup::triggered, this, [this](QAction *action) {
        drawArea->setAdaptivePreviewMode(static_cast<DrawArea::AdaptivePreviewMode>(action->data().toInt()));
        drawArea->setLayer(IconLayer::Composite);
        updateIconActions(drawArea->getIcon());
    });
    connect(monochromePaletteActions, &QActionGroup::triggered, this, [this](QAction *action) {
        drawArea->setMonochromePalette(static_cast<DrawArea::MonochromePalette>(action->data().toInt()));
        actAdaptivePreviewThemed->trigger();
    });
    connect(actMonochromeForeground, &QAction::triggered, this, [this]() { chooseMonochromeColor(true); });
    connect(actMonochromeBackground, &QAction::triggered, this, [this]() { chooseMonochromeColor(false); });
    connect(previewShapeActions, &QActionGroup::triggered, this, [this](QAction *action) {
        drawArea->setLayer(IconLayer::Composite);
        updateIconActions(drawArea->getIcon());
        const auto name = action->property("maskName").toString();
        actRemoveMask->setEnabled(!name.isEmpty());
        if (name.isEmpty()) {
            drawArea->setPreviewShape(static_cast<DrawArea::PreviewShape>(action->data().toInt()));
            return;
        }
        const auto mask = PreviewMasks(Settings::maskDirectory()).load(name);
        drawArea->setPreviewMask(mask);
        if (mask.isNull()) {
            actPreviewShapeNone->trigger();
            warning(menuPreviewShape->title(), tr("Could not load the saved mask."));
        }
    });
    connect(actImportMask, &QAction::triggered, this, [this]() { importPreviewMask(false); });
    connect(actPasteMask, &QAction::triggered, this, [this]() { importPreviewMask(true); });
    connect(actRemoveMask, &QAction::triggered, this, &MainWindow::removePreviewMask);
    connect(actPacking, SIGNAL(triggered()), toolDialog, SLOT(open()));
    connect(actKeys, SIGNAL(triggered()), keyManager, SLOT(open()));
    connect(actThemeSystem, &QAction::triggered, [=]() { setTheme(THEME_SYSTEM); });
    connect(actThemeLight, &QAction::triggered, [=]() { setTheme(THEME_LIGHT); });
    connect(actThemeDark, &QAction::triggered, [=]() { setTheme(THEME_DARK); });
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
    connect(qApp->styleHints(), &QStyleHints::colorSchemeChanged, [=]() {
        if (currentTheme == THEME_SYSTEM) {
            applyTheme(currentTheme);
        }
    });
#endif
    connect(actAssoc, SIGNAL(triggered()), this, SLOT(associate()));
    connect(actReset, SIGNAL(triggered()), this, SLOT(settings_reset()));
    connect(actWebsite, SIGNAL(triggered()), this, SLOT(browseSite()));
    connect(actReport, SIGNAL(triggered()), this, SLOT(browseBugs()));
    connect(actDonate, SIGNAL(triggered()), this, SLOT(donate()));
    connect(actFaq, SIGNAL(triggered()), this, SLOT(browseFaq()));
    connect(actLogFile, SIGNAL(triggered()), this, SLOT(openLogFile()));
    connect(actLogPath, SIGNAL(triggered()), this, SLOT(openLogPath()));
    connect(actUpdate, SIGNAL(triggered()), this, SLOT(checkUpdates()));
    connect(actAbout, SIGNAL(triggered()), about, SLOT(exec()));
    connect(actAboutQt, SIGNAL(triggered()), qApp, SLOT(aboutQt()));
    connect(btnPack, SIGNAL(clicked()), this, SLOT(apk_save()));
    const auto addIcon = [this](QAction *action, Icon::Type type) {
        connect(action, &QAction::triggered, this, [this, type]() {
            if (apk && apk->addIcon(type)) setWindowModified(true);
        });
    };
    addIcon(actAddIconLdpi, Icon::Ldpi);
    addIcon(actAddIconMdpi, Icon::Mdpi);
    addIcon(actAddIconHdpi, Icon::Hdpi);
    addIcon(actAddIconTvdpi, Icon::Tvdpi);
    addIcon(actAddIconXhdpi, Icon::Xhdpi);
    addIcon(actAddIconXxhdpi, Icon::Xxhdpi);
    addIcon(actAddIconXxxhdpi, Icon::Xxxhdpi);
    addIcon(actAddIconTv, Icon::TvBanner);
    void (QComboBox::*devicesIndexChanged)(int row) = &QComboBox::currentIndexChanged;
    connect(devices, devicesIndexChanged, [=](int row) {
        Device *device = static_cast<Device *>(devices->model()->index(row, 0).internalPointer());
        iconsProxy->setDevice(device);
        setCurrentIcon(listIcons->currentIndex());
    });
    connect(iconsProxy, &IconsProxy::dataChanged, this, [this](const QModelIndex &first, const QModelIndex &last) {
        const QModelIndex current = listIcons->currentIndex();
        if (current.isValid() && current.parent() == first.parent()
                && current.row() >= first.row() && current.row() <= last.row()) {
            setCurrentIcon(current);
        }
    });
    connect(iconsProxy, &IconsProxy::rowsInserted, [=]() { setCurrentIcon(listIcons->currentIndex()); });
    connect(iconsProxy, &IconsProxy::rowsRemoved, [=]() { setCurrentIcon(listIcons->currentIndex()); });
    connect(listIcons->selectionModel(), &QItemSelectionModel::currentChanged, this, &MainWindow::setCurrentIcon);
    connect(btnApplyAppName, SIGNAL(clicked()), this, SLOT(applyAppName()));
    connect(apkManager, SIGNAL(loading(short, QString)), loadingDialog, SLOT(setProgress(short, QString)));
    apkManager->setConfirmCleanup([this](const QString &warning) {
        if (confirmPackCheck({{}, {warning}}, loadingDialog)) return true;
        loadingDialog->accept();
        return false;
    });
    connect(apkManager, SIGNAL(error(QString, QString, QString)), loadingDialog, SLOT(accept()));
    connect(apkManager, &ApkManager::error, this, [this]() {
        if (!apk) apk_close();
    });
    connect(apkManager, SIGNAL(error(QString, QString, QString)), this, SLOT(error(QString, QString, QString)));
    connect(apkManager, &ApkManager::disabledLoaded, this, [this]() { finishDisabledLoad(true); });
    connect(apkManager, &ApkManager::previewReady, this, &MainWindow::finishResourcePreview);
    connect(apkManager, &ApkManager::packed, this, &MainWindow::apk_packed);
    connect(apkManager, SIGNAL(unpacked(Apk::File*)), this, SLOT(apk_unpacked(Apk::File*)));
    connect(loadingDialog, SIGNAL(rejected()), apkManager, SLOT(cancel()));
    connect(loadingDialog, &QDialog::rejected, this, [this]() {
        if (loadingDisabled) finishDisabledLoad(false);
        else if (!apk) apk_close();
    });
    connect(toolDialog, &ToolDialog::accepted, [=]() { checkReqs(); });
    connect(keyManager, SIGNAL(success(QString, QString)), this, SLOT(success(QString, QString)));
    connect(keyManager, SIGNAL(warning(QString, QString)), this, SLOT(warning(QString, QString)));
    connect(keyManager, SIGNAL(error(QString, QString)), this, SLOT(error(QString, QString)));
    connect(dropbox, SIGNAL(auth_required()), this, SLOT(authCloud()));
    connect(dropbox, SIGNAL(progress(short, QString)), uploadDialog, SLOT(setProgress(short, QString)));
    connect(dropbox, SIGNAL(error(QString, QString)), this, SLOT(error(QString, QString)));
    connect(gdrive, SIGNAL(auth_required()), this, SLOT(authCloud()));
    connect(gdrive, SIGNAL(progress(short, QString)), uploadDialog, SLOT(setProgress(short, QString)));
    connect(gdrive, SIGNAL(error(QString, QString)), this, SLOT(error(QString, QString)));
    connect(onedrive, SIGNAL(auth_required()), this, SLOT(authCloud()));
    connect(onedrive, SIGNAL(progress(short, QString)), uploadDialog, SLOT(setProgress(short, QString)));
    connect(onedrive, SIGNAL(error(QString, QString)), this, SLOT(error(QString, QString)));
    connect(uploadDialog, SIGNAL(rejected()), dropbox, SLOT(cancel()));
    connect(uploadDialog, SIGNAL(rejected()), gdrive, SLOT(cancel()));
    connect(uploadDialog, SIGNAL(rejected()), onedrive, SLOT(cancel()));
    connect(updater, SIGNAL(version(QString)), this, SLOT(newVersion(QString)));
    connect(updater, SIGNAL(checked(QString,bool,QString)), this, SLOT(updateChecked(QString,bool,QString)));
    connect(this, SIGNAL(reqsChecked(QString, QString, QString)), about, SLOT(setVersions(QString, QString, QString)));
}

void MainWindow::settings_load()
{
    checkReqs();

    // Global:

    restoreGeometry(Settings::get_geometry());
    splitter->restoreState(Settings::get_splitter());
    setLanguage(Settings::get_language());
    setTheme(Settings::get_theme());
    currentPath = Settings::get_last_path();
    devices->setCurrentText(Settings::get_device());
    actAutoUpdate->setChecked(Settings::get_update());
    actViewActivities->setChecked(Settings::get_activities());
    actViewDisabledLaunchers->setChecked(Settings::get_disabled_launchers());

    const QVariantMap preview = Settings::get_preview();
    layerPreferences = preview.value("layerEditor").toMap();
    MonochromeColors colors;
    const QColor foreground(preview.value("foreground").toString());
    const QColor background(preview.value("background").toString());
    if (foreground.isValid()) colors.foreground = foreground;
    if (background.isValid()) colors.background = background;
    setCustomMonochromeColors(colors);
    auto restoreChoice = [&preview](QActionGroup *group, const QString &key) {
        const int value = preview.value(key).toInt();
        for (auto *action : group->actions()) {
            if (action->data().toInt() == value) {
                action->trigger();
                return;
            }
        }
        group->actions().first()->trigger();
    };
    // Choosing a palette also enables themed mode. Restore the user's mode last.
    restoreChoice(monochromePaletteActions, "palette");
    // A settings reset keeps the user's files, but clears the selected mask.
    for (auto *action : previewShapeActions->actions()) {
        if (action->property("maskName").isValid()) delete action;
    }
    QAction *selectedMask = nullptr;
    const auto masks = PreviewMasks(Settings::maskDirectory()).names();
    for (const auto &name : masks) {
        auto *action = addPreviewMask(name);
        if (name == preview.value("mask").toString()) selectedMask = action;
    }
    if (selectedMask) selectedMask->trigger();
    else restoreChoice(previewShapeActions, "shape");
    restoreChoice(adaptivePreviewModeActions, "mode");

    // Recent List:

    if (recent) { delete recent; }
    recent = new Recent(Settings::get_recent());
    recent_update();

    // APK:

    toolDialog->reset();

    // Keys:

    keyManager->reset();

    // Cloud Services:

    checkUpload->setChecked(Settings::get_upload());
    checkDropbox->setChecked(Settings::get_dropbox());
    checkGDrive->setChecked(Settings::get_gdrive());
    checkOneDrive->setChecked(Settings::get_onedrive());
    dropbox->setToken(Settings::get_dropbox_token());
    gdrive->setToken(Settings::get_gdrive_token());
    onedrive->setToken(Settings::get_onedrive_token());
}

bool MainWindow::resetApktool()
{
    const QString FRAMEWORK = Settings::get_temp() + "/apk-icon-editor-reborn/framework/1.apk";
    return QFile::remove(FRAMEWORK);
}

void MainWindow::settings_reset()
{
    if (QMessageBox::question(this, tr("Reset?"), tr("Reset settings to default?")) == QMessageBox::Yes) {
        Settings::reset();
        settings_load();
        resetApktool();
        setInitialSize();
    }
}

void MainWindow::setInitialSize()
{
#ifndef Q_OS_OSX
    resize(Gui::Screen::scaled(800, 540));
#else
    resize(Gui::Screen::scaled(880, 540));
#endif
    splitter->setSizes(QList<int>() << Gui::Screen::scaled(492)
                                    << Gui::Screen::scaled(280));
}

void MainWindow::setLanguage(QString lang)
{
    qDebug() << "Language set to" << lang << "\n";
    const QString LANGPATH(Path::Data::shared() + "lang");
    QApplication::removeTranslator(translator);
    QApplication::removeTranslator(translatorQt);
    if (translator->load(QString("apk-icon-editor.%1").arg(lang), LANGPATH)) {
        translatorQt->load(QString("qt.%1").arg(lang), LANGPATH);
        QApplication::installTranslator(translator);
        QApplication::installTranslator(translatorQt);
    }
    else {
        lang = "en";
    }

    currentLang = lang;
    QPixmap flag;
    if (flag.load(QString("%1/flag.%2.png").arg(LANGPATH, lang)) == false) {
        lang = lang.left(2);
        flag = QString("%1/flag.%2.png").arg(LANGPATH, lang);
    }
    menuLang->setIcon(flag);

    // Retranslate strings:

    drawArea->setText(tr("CLICK HERE\n(or drag APK and icons)"));
    tabs->setTabText(0, tr("Icons"));
    tabs->setTabText(1, tr("Translations"));
    tabs->setTabText(2, tr("Properties")); // tr("Details")
    devicesLabel->setText(tr("Icon size preset:"));
    resourceApi->setItemText(0, tr("All resources"));
    resourceMode->setItemText(0, tr("Default"));
    resourceMode->setItemText(1, tr("Day"));
    resourceMode->setItemText(2, tr("Night"));
    resourceMode->setToolTip(tr("Day") + " / " + tr("Night"));
    resourceMode->setAccessibleName(resourceMode->toolTip());
    resourceLanguage->setText(tr("Language") + ":");
    resourceLocale->setItemText(0, tr("Default"));
    resourceDirection->setToolTip(tr("Layout direction"));
    resourceDirection->setAccessibleName(resourceDirection->toolTip());
    resourceDirection->setItemData(1, tr("Left to right"), Qt::ToolTipRole);
    resourceDirection->setItemData(2, tr("Right to left"), Qt::ToolTipRole);
    resourceReset->setToolTip(tr("Return to editing"));
    resourceReset->setAccessibleName(resourceReset->toolTip());
    updateResourceControls();
    iconsLoadingLabel->setText(tr("Building icon list..."));
    previewCancel->setText(tr("Cancel"));
    previewCancel->setShortcut(QKeySequence(Qt::Key_Escape));
    btnApplyAppName->setText(tr("Apply to All"));
    checkDropbox->setText(tr("Upload to %1").arg(dropbox->getTitle()));
    checkGDrive->setText(tr("Upload to %1").arg(gdrive->getTitle()));
    checkOneDrive->setText(tr("Upload to %1").arg(onedrive->getTitle()));
    checkUpload->setText(tr("Enable Upload to Cloud Storages"));
    btnPack->setText(tr("Pack APK"));
    menuFile->setTitle(tr("&File"));
    menuIcon->setTitle(tr("&Icon"));
    menuView->setTitle(tr("&View"));
    menuSett->setTitle(tr("&Settings"));
    menuHelp->setTitle(tr("&Help"));
    actApkOpen->setText(tr("&Open APK"));
    actApkSave->setText(tr("&Export (Pack) APK"));
    actReview->setText(ReviewDialog::tr("Review Changes") + "...");
    actReview->setToolTip(ReviewDialog::tr("Review Changes") + " (" + actReview->shortcut().toString(QKeySequence::NativeText) + ")");
    menuRecent->setTitle(tr("&Recent APKs"));
    actApkExplore->setText(tr("Explore APK &Contents"));
    actApkClose->setText(tr("&Close APK"));
    actExit->setText(tr("E&xit"));
    actRecentClear->setText(tr("&Clear List"));
    actNoRecent->setText(tr("No Recent Files"));
    actIconOpen->setText(tr("Replace &Icon"));
    actExportPreview->setText(tr("Export Preview..."));
    actExportAll->setText(tr("Export All Icons..."));
    actResourceDiagnostics->setText(tr("Resource diagnostics..."));
    clockLive->setText(tr("Current time"));
    calendarLive->setText(tr("Current date"));
    calendarDate->setLocale(QLocale(currentLang));
    drawArea->setLocale(QLocale(currentLang));
    updateLayerControls();
    drawArea->update();
    actIconRemove->setText(tr("Remove Icon"));
    actIconScale->setText(tr("Scale to &Fit"));
    actIconResize->setText(tr("&Resize Icon"));
    actIconRevert->setText(tr("Revert &Original"));
    actIconEffect->setText(tr("E&ffects"));
    actIconClone->setText(tr("Apply to All"));
    menuIconAdd->setTitle(tr("&Add Icon"));
    btnAddIcon->setToolTip(tr("&Add Icon").remove('&'));
    actViewActivities->setText(tr("Android Activities"));
    actViewDisabledLaunchers->setText(tr("Show disabled launcher icons"));
    menuAdaptivePreviewMode->setTitle(tr("Adaptive Icon Preview Mode"));
    actAdaptivePreviewNormal->setText(tr("Normal"));
    actAdaptivePreviewThemed->setText(tr("Themed Monochrome"));
    menuMonochromePalette->setTitle(tr("Monochrome Palette"));
    actPaletteAutomatic->setText(tr("Automatic"));
    actPaletteLight->setText(tr("Light"));
    actPaletteDark->setText(tr("Dark"));
    actPaletteCustom->setText(tr("Custom"));
    actMonochromeForeground->setText(tr("Foreground Color..."));
    actMonochromeBackground->setText(tr("Background Color..."));
    menuPreviewShape->setTitle(tr("Adaptive Icon Preview Shape"));
    actPreviewShapeNone->setText(tr("No Mask"));
    actPreviewShapeCircle->setText(tr("Circle"));
    actPreviewShapeRoundedSquare->setText(tr("Rounded Square"));
    actPreviewShapeSquircle->setText(tr("Squircle"));
    actPreviewShapeTeardrop->setText(tr("Teardrop"));
    actPreviewShapeHexagon->setText(tr("Hexagon"));
    actPreviewShapeOctagon->setText(tr("Octagon"));
    actImportMask->setText(tr("Import Mask..."));
    actPasteMask->setText(tr("Paste Android Path..."));
    actRemoveMask->setText(tr("Remove Selected Mask..."));
    actIconBackground->setText(tr("Preview Background &Color"));
    actPacking->setText(tr("&Repacking"));
    actKeys->setText(tr("Key Manager"));
    menuLang->setTitle(tr("&Language"));
    actTranslate->setText(tr("Help Translate"));
    menuTheme->setTitle(tr("&Theme"));
    actThemeSystem->setText(tr("System"));
    actThemeLight->setText(tr("Light"));
    actThemeDark->setText(tr("Dark"));
    actAutoUpdate->setText(tr("Auto-check for Updates"));
    actAssoc->setText(tr("Associate .APK"));
    actReset->setText(tr("Reset Settings"));
    actFaq->setText(tr("FAQ"));
    actWebsite->setText(tr("Visit Website"));
    actReport->setText(tr("Report a Bug"));
    actDonate->setText(tr("Donate"));
    menuLogs->setTitle(tr("Logs"));
    actLogFile->setText(tr("Open Log File"));
    actLogPath->setText(tr("Open Log Directory"));
    actUpdate->setText(tr("Check for &Updates"));
    actAboutQt->setText(tr("About Qt"));
    actAbout->setText(tr("About %1").arg(APP));
    btnDonate->setText(tr("Donate"));
    loadingDialog->setWindowTitle(tr("Processing"));
    uploadDialog->setWindowTitle(tr("Uploading"));
    mainMenuBar->resize(0, 0); // "Repaint" menu bar

    effects->retranslate();
    toolDialog->retranslate();
    keyManager->retranslate();
    about->retranslate();
    listIcons->viewport()->update();
}

void MainWindow::setTheme(QString theme)
{
#ifndef Q_OS_WIN
    Q_UNUSED(theme)
    theme = THEME_SYSTEM;
#endif
    if (theme != THEME_LIGHT && theme != THEME_DARK && theme != THEME_SYSTEM) {
        theme = THEME_SYSTEM;
    }

    currentTheme = theme;
    actThemeSystem->setChecked(theme == THEME_SYSTEM);
    actThemeLight->setChecked(theme == THEME_LIGHT);
    actThemeDark->setChecked(theme == THEME_DARK);
    Settings::set_theme(theme);
    applyTheme(theme);
    qDebug() << "Theme set to" << theme;
}

void MainWindow::applyTheme(QString theme)
{
    const QString styleName = defaultStyleName();
#ifdef Q_OS_WIN
    const QPalette nativePalette = defaultPalette();
    Q_UNUSED(nativePalette)
    const bool dark = theme == THEME_DARK || (theme == THEME_SYSTEM && isSystemDark());
    const bool initialThemeApply = !windowsThemePrimed;
    if (dark) {
        if (QStyle *style = QStyleFactory::create("Fusion")) {
            qApp->setStyle(new DarkProxyStyle(style));
        }
    } else if (!initialThemeApply && !styleName.isEmpty()) {
        if (QStyle *style = QStyleFactory::create(styleName)) {
            qApp->setStyle(new MenuProxyStyle(style));
        }
    }
    qApp->setPalette(dark ? darkPalette() : lightPalette());
    qApp->setStyleSheet(dark ? darkStyleSheet() : QString());
    if (listIcons) {
        QPalette listPalette = dark ? darkPalette() : lightPalette();
        listIcons->setPalette(listPalette);
        listIcons->viewport()->setPalette(listPalette);
        listIcons->viewport()->setAutoFillBackground(true);
        listIcons->viewport()->update();
    }
    if (devices) {
        devices->update();
    }
    if (customTitleBar) {
        customTitleBar->setProperty("darkTitleBar", dark);
        customTitleBar->setStyleSheet(framelessTitleBarStyleSheet(dark));
        for (QToolButton *button : customTitleBar->findChildren<QToolButton *>()) {
            button->update();
        }
        customTitleBar->update();
    }
    for (QWidget *window : QApplication::topLevelWidgets()) {
        if (window->isVisible() && (window == this || qobject_cast<QDialog *>(window))) {
            setWindowsDarkTitleBar(window, dark);
        }
    }
    windowsThemePrimed = true;
    updateAccentBorderOverlay();
#else
    Q_UNUSED(theme)
    if (!styleName.isEmpty()) {
        if (QStyle *style = QStyleFactory::create(styleName)) {
            qApp->setStyle(style);
        }
    }
    qApp->setPalette(defaultPalette());
    qApp->setStyleSheet(QString());
    if (listIcons) {
        const QPalette nativePalette = defaultPalette();
        listIcons->setPalette(nativePalette);
        listIcons->viewport()->setPalette(nativePalette);
        listIcons->viewport()->setAutoFillBackground(true);
        listIcons->viewport()->update();
    }
    if (devices) {
        devices->update();
    }
#endif
    drawArea->syncPaletteBackground();
}

void MainWindow::recent_add(QString filename)
{
    recent->add(filename, apk->getThumbnail().pixmap(32, 32));
    recent_update();
}

void MainWindow::recent_update()
{
    menuRecent->clear();

    if (!recent->empty()) {
        for (int i = 0; i < recent->size(); ++i) {
            const RecentFile RECENT = recent->at(i);
            QAction *actRecent = new QAction(RECENT.filename, menuRecent);
            actRecent->setIcon(RECENT.icon);
            menuRecent->addAction(actRecent);
            connect(actRecent, &QAction::triggered, [=]() { apk_open(RECENT.filename); });
        }
        menuRecent->addSeparator();
        menuRecent->addAction(actRecentClear);
    }
    else {
        menuRecent->addAction(actNoRecent);
    }
}

void MainWindow::recent_clear()
{
    recent->clear();
    recent_update();
}

void MainWindow::cloneIcons()
{
    if (resourcePreview) return;
    Icon *newIcon = drawArea->getIcon();
    if (newIcon) {
        if (QMessageBox::question(this, NULL, tr("Apply the current icon to all sizes?")) == QMessageBox::Yes) {
            apk->iconsModel.clone(newIcon);
            setWindowModified(true);
        }
    }
}

void MainWindow::applyAppName()
{
    QModelIndex index = tableTitles->currentIndex();
    if (index.isValid()) {
        if (QMessageBox::question(this, NULL, tr("Apply the current application name to all translations?")) == QMessageBox::Yes) {
            const QString title = index.sibling(index.row(), 0).data().toString();
            static_cast<TitlesModel *>(tableTitles->model())->applyToAll(title);
        }
    }
}

void MainWindow::setCurrentIcon(const QModelIndex &index)
{
    Icon *icon = nullptr;

    if (apk && index.isValid()) {
        icon = static_cast<Icon *>(iconsProxy->mapToSource(index).internalPointer());
    }
    disconnect(effects, 0, 0, 0);
    if (icon) {
        drawArea->setIcon(icon);
        if (icon->isAdaptiveIcon())
            qDebug().noquote() << "Selected adaptive icon:" << icon->getTitle() << Path::display(icon->getFilename());

        const Device *device = static_cast<Device *>(devices->model()->index(devices->currentIndex(), 0).internalPointer());
        const QSize size = device->getIconSize(*icon).size;
        drawArea->setBounds(size.width(), size.height());

        connect(effects, SIGNAL(colorActivated(bool)), icon,     SLOT(setColorize(bool)), Qt::DirectConnection);
        connect(effects, SIGNAL(rotate(int)),          icon,     SLOT(setAngle(int)),     Qt::DirectConnection);
        connect(effects, SIGNAL(flipX(bool)),          icon,     SLOT(setFlipX(bool)),    Qt::DirectConnection);
        connect(effects, SIGNAL(flipY(bool)),          icon,     SLOT(setFlipY(bool)),    Qt::DirectConnection);
        connect(effects, SIGNAL(colorize(QColor)),     icon,     SLOT(setColor(QColor)),  Qt::DirectConnection);
        connect(effects, SIGNAL(colorDepth(qreal)),    icon,     SLOT(setDepth(qreal)),   Qt::DirectConnection);
        connect(effects, SIGNAL(blur(qreal)),          icon,     SLOT(setBlur(qreal)),    Qt::DirectConnection);
        connect(effects, SIGNAL(round(qreal)),         icon,     SLOT(setCorners(qreal)), Qt::DirectConnection);
        connect(effects, SIGNAL(colorActivated(bool)), drawArea, SLOT(repaint()));
        connect(effects, SIGNAL(blurActivated(bool)),  drawArea, SLOT(repaint()));
        connect(effects, SIGNAL(rotate(int)),          drawArea, SLOT(repaint()));
        connect(effects, SIGNAL(flipX(bool)),          drawArea, SLOT(repaint()));
        connect(effects, SIGNAL(flipY(bool)),          drawArea, SLOT(repaint()));
        connect(effects, SIGNAL(colorize(QColor)),     drawArea, SLOT(repaint()));
        connect(effects, SIGNAL(colorDepth(qreal)),    drawArea, SLOT(repaint()));
        connect(effects, SIGNAL(blur(qreal)),          drawArea, SLOT(repaint()));
        connect(effects, SIGNAL(round(qreal)),         drawArea, SLOT(repaint()));
    }

    drawArea->setIcon(icon);
    updateIconActions(icon);
}

void MainWindow::updateLivePreview()
{
    const Icon *icon = drawArea->layer() == IconLayer::Composite ? drawArea->getIcon() : nullptr;
    const bool themed = drawArea->usesThemedPreview();
    const bool clock = icon && icon->hasClockPreview()
            && (!themed || (!icon->hasMonochromeEdit() && !icon->getAdaptiveDescriptor().clock->monochrome.isEmpty()));
    const bool calendar = icon && icon->hasCalendarPreview()
            && (!themed || (!icon->hasMonochromeEdit() && !icon->getAdaptiveDescriptor().calendar->monochrome.isNull()));
    clockLive->setVisible(clock);
    clockTime->setVisible(clock);
    calendarLive->setVisible(calendar);
    calendarDate->setVisible(calendar);
    liveControls->setVisible(clock || calendar);
    liveTimer->stop();
    if (clock) {
        const bool seconds = !icon->getAdaptiveDescriptor().clock->bitmapHands;
        const QString format = seconds ? "HH:mm:ss" : "HH:mm";
        if (clockTime->displayFormat() != format) clockTime->setDisplayFormat(format);
        clockTime->setEnabled(!clockLive->isChecked());
        if (clockLive->isChecked()) {
            const auto now = QTime::currentTime();
            clockTime->setTime(now);
            liveTimer->start((seconds ? 1000 : (60 - now.second()) * 1000) - now.msec());
        }
    } else if (calendar) {
        calendarDate->setEnabled(!calendarLive->isChecked());
        if (calendarLive->isChecked()) {
            calendarDate->setDate(QDate::currentDate());
            const auto now = QTime::currentTime();
            liveTimer->start((60 - now.second()) * 1000 - now.msec());
        }
    }
    drawArea->setClockTime(clock ? clockTime->time() : QTime());
    drawArea->setCalendarDate(calendar ? calendarDate->date() : QDate());
}

void MainWindow::updateLayerControls()
{
    drawArea->layerButton()->refresh();
    actIconSave->setText(drawArea->layer() == IconLayer::Composite ? tr("&Save Icon") : tr("Save layer PNG"));
}

void MainWindow::updateIconActions(Icon *icon)
{
    updateLayerControls();
    updateLivePreview();
    const bool editable = icon && !icon->isReadOnly() && drawArea->layer() == IconLayer::Composite;
    // Effects and resizing must not silently turn a vector into a bitmap.
    const bool bitmapTools = editable && (!icon->isXmlDrawableIcon() || icon->isModified());
    actIconRemove->setEnabled(editable && !icon->isAdaptiveIcon() && !icon->isXmlDrawableIcon() && !icon->isDisabledLauncher());
    actIconOpen->setEnabled(editable);
    actIconSave->setEnabled(icon);
    actExportPreview->setEnabled(icon);
    actExportAll->setEnabled(iconsProxy->rowCount() > 0);
    const auto *model = resourcePreview ? resourcePreview.get() : (apk ? &apk->iconsModel : nullptr);
    actResourceDiagnostics->setEnabled(icon || (model && (!model->rowCount() || !model->resourceIssues().entries.isEmpty())));
    actIconScale->setEnabled(bitmapTools);
    actIconResize->setEnabled(bitmapTools);
    actIconRevert->setEnabled(bitmapTools || (icon && !icon->isReadOnly() && icon->hasMonochromeEdit()
                              && drawArea->layer() == IconLayer::Monochrome));
    actIconEffect->setEnabled(bitmapTools);
    actIconClone->setEnabled(bitmapTools);
}

void MainWindow::setActiveApk(QString filename)
{
    currentApk = filename;
    setWindowModified(false);
    setWindowTitle(QFileInfo(filename).fileName() + "[*]");
    recent_add(filename);
}

void MainWindow::setIconsLoading(bool loading)
{
    // Keep the previous preview on screen during quick configuration changes.
    previewCancel->setVisible(loadingPreview);
    if (loadingPreview) {
        previewDelay->start(200);
    } else {
        previewDelay->stop();
        iconsStack->setCurrentWidget(loading ? iconsStack->widget(1) : listIcons);
    }
    devices->setEnabled(!loading);
    drawArea->layerButton()->setEnabled(!loading);
    resourceApi->setEnabled(!loading);
    resourceMode->setEnabled(!loading);
    resourceLocale->setEnabled(!loading && resourceLocale->count() > 1);
    resourceDirection->setEnabled(!loading);
    resourceReset->setEnabled(!loading && resourcePreview);
    actViewDisabledLaunchers->setEnabled(!loading && !resourcePreview);
    const bool editable = apk && !loading && !resourcePreview;
    actApkSave->setEnabled(editable);
    actReview->setEnabled(editable);
    btnPack->setEnabled(editable);
    menuIconAdd->setEnabled(editable);
    btnAddIcon->setEnabled(editable);
    if (loading && !loadingPreview) {
        setCurrentIcon(QModelIndex());
    }
}

void MainWindow::updateResourceControls()
{
    if (!loadingPreview) {
        resourceApi->setCurrentIndex(resourceApi->findData(resourceConfiguration.api));
        resourceMode->setCurrentIndex(resourceMode->findData(int(resourceConfiguration.mode)));
        resourceLocale->setCurrentIndex(resourceLocale->findData(resourceConfiguration.locale));
        resourceDirection->setCurrentIndex(resourceDirection->findData(int(resourceConfiguration.direction)));
    }
    auto automatic = selectedResourceConfiguration();
    automatic.direction = Qt::LayoutDirectionAuto;
    const bool rtl = automatic.effectiveDirection(QGuiApplication::layoutDirection()) == Qt::RightToLeft;
    resourceDirection->setItemText(0, tr("Auto") + (rtl ? " (RTL)" : " (LTR)"));
    resourceStatus->setVisible(bool(resourcePreview));
    resourceStatus->setText(resourcePreview && !iconsProxy->rowCount()
                            ? tr("No icons match this configuration.") : tr("Resource preview (read-only)"));
}

ResourceConfiguration MainWindow::selectedResourceConfiguration() const
{
    return {resourceApi->currentData().toInt(), ResourceConfiguration::Mode(resourceMode->currentData().toInt()),
            resourceLocale->currentData().toString(), Qt::LayoutDirection(resourceDirection->currentData().toInt())};
}

void MainWindow::requestResourcePreview()
{
    if (!apk || loadingPreview || loadingDisabled) return;
    const auto config = selectedResourceConfiguration();
    if (!config.isPreview()) {
        resetResourcePreview();
        return;
    }
    if (config.api == resourceConfiguration.api && config.mode == resourceConfiguration.mode
            && config.locale == resourceConfiguration.locale && config.direction == resourceConfiguration.direction) return;
    const auto mode = config.mode == ResourceConfiguration::Mode::Night ? "night"
                    : config.mode == ResourceConfiguration::Mode::Day ? "notnight" : "default";
    qDebug() << "Previewing APK resources: API" << (config.api ? QString::number(config.api) : QStringLiteral("all"))
             << "mode" << mode << "locale"
             << (config.locale.isEmpty() ? QStringLiteral("default") : config.locale)
             << (config.effectiveDirection(QGuiApplication::layoutDirection()) == Qt::RightToLeft ? "RTL" : "LTR");
    loadingPreview = true;
    iconActions->setEnabled(false);
    setIconsLoading(true);
    apkManager->preview(config, actViewDisabledLaunchers->isChecked());
}

void MainWindow::cancelResourcePreview()
{
    if (!loadingPreview) return;
    apkManager->cancel();
    finishResourcePreview();
}

void MainWindow::finishResourcePreview(Apk::File::Prepared data)
{
    if (!loadingPreview || !apk) return;
    loadingPreview = false;
    iconActions->setEnabled(true);
    if (data) {
        const auto layer = drawArea->layer();
        const auto current = iconsProxy->mapToSource(listIcons->currentIndex());
        if (!resourcePreview) editorSelection = current;
        const auto *selected = static_cast<Icon *>(current.internalPointer());
        auto next = Apk::File::previewIcons(data);
        resourceConfiguration = selectedResourceConfiguration();
        // Keep the old source alive until the tree and drawing area have detached.
        setCurrentIcon(QModelIndex());
        resourcePreview.swap(next);
        iconsProxy->setSourceModel(resourcePreview.get());
        // A pre-26 bitmap has no adaptive family id. Keep its density when
        // switching to/from the corresponding adaptive launcher.
        for (int row = 0; selected && row < resourcePreview->rowCount(); ++row) {
            const auto source = resourcePreview->index(row, 0);
            const auto *icon = static_cast<Icon *>(source.internalPointer());
            if (icon->getType() != selected->getType() || icon->getScope() != selected->getScope()
                    || icon->getEntryRole() != selected->getEntryRole()
                    || icon->calendarDay().number != selected->calendarDay().number
                    || icon->getLauncherComponent() != selected->getLauncherComponent()) continue;
            if (icon->isLegacyIcon() && !selected->isLegacyIcon()) continue;
            if (!icon->getResourceRef().isEmpty() && !selected->getResourceRef().isEmpty()
                    && (icon->isLegacyIcon() != selected->isLegacyIcon()
                        || icon->getResourceRef() != selected->getResourceRef())) continue;
            const auto match = iconsProxy->mapFromSource(source);
            if (match.isValid()) listIcons->setCurrentIndex(match);
            break;
        }
        drawArea->setLayer(layer);
        updateIconActions(drawArea->getIcon());
    }
    updateResourceControls();
    setIconsLoading(false);
}

void MainWindow::resetResourcePreview()
{
    if (!resourcePreview || !apk || loadingPreview) return;
    const auto layer = drawArea->layer();
    setCurrentIcon(QModelIndex());
    iconsProxy->setSourceModel(&apk->iconsModel);
    resourcePreview.reset();
    resourceConfiguration = {};
    const auto restored = iconsProxy->mapFromSource(editorSelection);
    editorSelection = QModelIndex();
    if (restored.isValid()) listIcons->setCurrentIndex(restored);
    drawArea->setLayer(layer);
    updateIconActions(drawArea->getIcon());
    updateResourceControls();
    setIconsLoading(false);
}

void MainWindow::finishDisabledLoad(bool completed)
{
    loadingDisabled = false;
    if (completed) {
        iconsProxy->setShowDisabledLaunchers(true);
        loadingDialog->accept();
    } else {
        const QSignalBlocker blocker(actViewDisabledLaunchers);
        actViewDisabledLaunchers->setChecked(false);
    }
    setIconsLoading(false);
    const QModelIndex restored = iconsProxy->mapFromSource(disabledSelection);
    disabledSelection = QModelIndex();
    const QModelIndex index = restored.isValid() ? restored : iconsProxy->defaultIcon();
    if (listIcons->currentIndex() == index) setCurrentIcon(index);
    else listIcons->setCurrentIndex(index);
}

void MainWindow::enableUpload(bool enable)
{
    checkDropbox->setVisible(enable);
    checkGDrive->setVisible(enable);
    checkOneDrive->setVisible(enable);
}

void MainWindow::upload(Cloud *uploader, QString filename)
{
    QEventLoop loop;
    connect(uploader, SIGNAL(finished(bool)), &loop, SLOT(quit()), Qt::QueuedConnection);
    uploadDialog->setIcon(uploader->getIcon());
    uploader->upload(filename);
    loop.exec(); // Block execution until cloud upload is finished.
}

void MainWindow::apk_packed(Apk::File *apk, QString text)
{
    loadingDialog->accept();
    const QString FILENAME = apk->getFilePath();
    currentPath = QFileInfo(FILENAME).absolutePath();
    setActiveApk(FILENAME);

    if (checkUpload->isChecked()) {
        if (checkDropbox->isChecked()) upload(dropbox, FILENAME);
        if (checkGDrive->isChecked()) upload(gdrive, FILENAME);
        if (checkOneDrive->isChecked()) upload(onedrive, FILENAME);
    }
    uploadDialog->accept();
    success(QString(), text, QString());
}

void MainWindow::apk_unpacked(Apk::File *apk)
{
    this->apk = apk;
    setActiveApk(apk->getFilePath());
    for (const auto &tag : apk->resourceLocales()) {
        const QLocale locale(tag);
        // Qt calls the default English locale "American English", even for bare en.
        const auto name = tag == "en" ? QLocale::languageToString(locale.language()) : locale.nativeLanguageName();
        resourceLocale->addItem(name.isEmpty() ? tag : tag + " (" + name + ")", tag);
    }

    // Set models:

    iconsProxy->setSourceModel(&apk->iconsModel);
    tableManifest->setModel(&apk->manifestModel);
    tableTitles->setModel(&apk->titlesModel);
    tableTitles->resizeColumnsToContents();
    listIcons->setCurrentIndex(iconsProxy->defaultIcon());
    setIconsLoading(false);
    connect(&apk->manifestModel, &ManifestModel::dataChanged, [=]() { setWindowModified(true); });
    connect(&apk->titlesModel, &TitlesModel::dataChanged, [=]() { setWindowModified(true); });

    // Enable operations with APK and icons:

    tabIcons->setEnabled(true);
    tabTranslations->setEnabled(true);
    tabProperties->setEnabled(true);
    actApkExplore->setEnabled(true);
    actApkClose->setEnabled(true);
    iconActions->setEnabled(true);

    loadingDialog->accept();
    setWindowModified(false);
}

bool MainWindow::editLayers(IconLayer layer, const QString &path)
{
    auto *icon = drawArea->getIcon();
    if (layerEditor || !apk || resourcePreview || loadingPreview || loadingDisabled
            || !icon || !icon->isAdaptiveIcon() || icon->isReadOnly()) return false;
    auto *editor = new LayerEditor(apk->iconsModel.xmlFamily(icon), apk->iconsModel.legacyAlternatives(icon),
                                   icon, layer, drawArea, workspace);
    layerEditor = editor;
    for (const auto &key : {"snapGuides", "snapGrid", "safeZone"}) {
        auto *control = editor->findChild<QCheckBox *>(key);
        control->setChecked(layerPreferences.value(key, control->isChecked()).toBool());
        connect(control, &QCheckBox::toggled, this, [this, key](bool enabled) {
            layerPreferences.insert(key, enabled);
        });
    }
    // The draft owns File, Icon and View. Keep Settings and Help on the main menu bar.
    const QList<QMenu *> documentMenus = {menuFile, menuIcon, menuView};
    for (auto *menu : documentMenus) mainMenuBar->removeAction(menu->menuAction());
    for (auto *menu : editor->menus()) mainMenuBar->insertMenu(menuSett->menuAction(), menu);
    // Some document shortcuts are also attached to the drawing area.
    const bool iconsEnabled = iconActions->isEnabled();
    iconActions->setEnabled(false);
    QList<QAction *> suspended;
    for (auto *action : {actApkOpen, actApkSave, actReview, actApkClose, actPacking, actReset,
                         menuLang->menuAction(), menuTheme->menuAction()}) {
        if (!action->isEnabled()) continue;
        suspended << action;
        action->setEnabled(false);
    }
    const auto prior = geometry();
    splitter->setEnabled(false);
    workspace->addWidget(editor);
    workspace->setCurrentWidget(editor);
    if (!isMaximized() && !isFullScreen()) {
        const auto available = screen()->availableGeometry().adjusted(10, 10, -10, -10);
        const auto target = size().expandedTo(QSize(990, 715)).boundedTo(available.size());
        resize(target);
        move(qBound(available.left(), x(), qMax(available.left(), available.right() - width())),
             qBound(available.top(), y(), qMax(available.top(), available.bottom() - height())));
    }
    const auto expanded = geometry();
    connect(editor, &LayerEditor::exportRequested, this, [this](Icon *variant, IconLayer id, const LayerSource &src, bool xml) {
        saveLayerSource(variant, id, src, xml);
    });
    connect(editor, &LayerEditor::finished, this,
            [this, editor, icon, documentMenus, suspended, iconsEnabled, prior, expanded](bool accepted) {
        if (editor != layerEditor) return;
        const bool changed = accepted && editor->changed();
        if (changed && !apk->iconsModel.applyLayers(icon, editor->edits(), editor->updateLegacy())) {
            editor->showError(tr("Could not edit all densities. Check for empty or solid masks and read-only resources."));
            return;
        }
        for (auto *menu : editor->menus()) mainMenuBar->removeAction(menu->menuAction());
        for (auto *menu : documentMenus) mainMenuBar->insertMenu(menuSett->menuAction(), menu);
        workspace->setCurrentWidget(splitter);
        workspace->removeWidget(editor);
        editor->setEnabled(false);
        editor->deleteLater();
        layerEditor = nullptr;
        splitter->setEnabled(true);
        iconActions->setEnabled(iconsEnabled);
        for (auto *action : suspended) action->setEnabled(true);
        if (geometry() == expanded && prior != expanded && !isMaximized() && !isFullScreen()) setGeometry(prior);
        if (changed) {
            drawArea->setLayer(IconLayer::Composite);
            setWindowModified(true);
        }
        updateIconActions(icon);
        drawArea->layerButton()->setFocus();
    });
    if (!path.isEmpty()) editor->importImage(path);
    editor->findChild<LayerCanvas *>()->setFocus();
    return true;
}

bool MainWindow::icon_open(QString filename)
{
    if (layerEditor) return false;
    if (resourcePreview || loadingPreview || drawArea->layer() != IconLayer::Composite) return false;
    Icon *icon = drawArea->getIcon();
    if (!icon) {
        return false;
    }

    if (icon->isAdaptiveIcon() && icon->getAdaptiveDescriptor().usesReadOnlySplitResources) {
        QMessageBox box(this);
        box.setIcon(QMessageBox::Warning);
        box.setWindowTitle(tr("Split APK Resources"));
        box.setText(tr("This adaptive icon uses resources from split APK files. Split APK resources are supported for preview only; replacing and repacking split APK sets is not supported yet."));
        box.setDetailedText(icon->getToolTip());
        box.setStandardButtons(QMessageBox::Ok);
        box.exec();
        qDebug().noquote() << "Adaptive icon replacement blocked: split APK resources are read-only.";
        return false;
    }

    if (icon->isXmlDrawableIcon() && icon->isReadOnly()) {
        QMessageBox box(this);
        box.setIcon(QMessageBox::Information);
        box.setWindowTitle(tr("XML Drawable Icon"));
        box.setText(tr("This XML icon uses split APK resources. You can preview and export it, but not replace it."));
        box.setDetailedText(icon->getToolTip());
        box.setStandardButtons(QMessageBox::Ok);
        box.exec();
        qDebug().noquote() << "XML drawable icon replacement blocked: split APK resources are read-only.";
        return false;
    }

    if (icon->isReadOnly()) return false;
    if (filename.isEmpty()) {
        filename = QFileDialog::getOpenFileName(this, tr("Import Icon"), NULL, Image::Formats::openDialogFilter());
        if (filename.isEmpty()) {
            return false;
        }
    }

    if (icon->isAdaptiveIcon()) return editLayers(IconLayer::Foreground, filename);
    QPixmap imported(filename);
    if (imported.isNull()) {
        warning(tr("Can't Load Icon"), tr("You are trying to load invalid or unsupported icon."));
        return false;
    }

    if (icon->isXmlDrawableIcon()) {
        const auto family = apk->iconsModel.xmlFamily(icon);
        AdaptiveReplacementDialog box(icon, imported, family.size(), {}, this);
        if (box.exec() != QDialog::Accepted) return false;
        if (!apk->iconsModel.replaceDrawable(icon, imported)) return false;
        updateIconActions(icon);
        drawArea->repaint();
        setWindowModified(true);
        return true;
    }

    const Device *device = static_cast<Device *>(devices->model()->index(devices->currentIndex(), 0).internalPointer());
    const QSize size = device->getIconSize(*icon).size;
    QSize selectedSize = imported.size();
    if (!size.isEmpty() && imported.size() != size) {
        const int result = QMessageBox::warning(this, tr("Resize?"),
                                               tr("Icon you are trying to load is off-size.\nResize automatically?"),
                                               QMessageBox::Yes, QMessageBox::No, QMessageBox::Cancel);
        if (result == QMessageBox::Cancel) return false;
        if (result == QMessageBox::Yes) {
            selectedSize = size;
        }
    }

    if (icon->replace(imported.scaled(selectedSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation))) {
        repaint();
        setWindowModified(true);
        return true;
    }
    else {
        warning(tr("Can't Load Icon"), tr("You are trying to load invalid or unsupported icon."));
        return false;
    }
}

static QString iconExportName(const QString &apkPath, const Icon &icon, const QSize &size)
{
    QString base = QFileInfo(apkPath).completeBaseName();
    if (icon.isCalendarDay()) base += "-" + icon.calendarDay().label();
    if (icon.isCalendarDay() && icon.getEntryRole() == Icon::EntryApplicationRoundIcon) base += "-round";
    if (icon.isDisabledLauncher()) base += "-" + icon.getResourceRef().section('/', -1);
    return QString("%1-%2x%3").arg(base).arg(size.width()).arg(size.height());
}

bool MainWindow::icon_save(QString filename)
{
    Icon *icon = drawArea->getIcon();
    if (!icon) {
        return false;
    }
    if (drawArea->layer() != IconLayer::Composite) return saveLayer(drawArea->layer(), false, filename);

    if (filename.isEmpty()) {
        const Device *device = static_cast<Device *>(devices->model()->index(devices->currentIndex(), 0).internalPointer());
        const QSize size = icon->isDisabledLauncher() ? icon->getPixmap().size() : device->getIconSize(*icon).size;
        filename = iconExportName(currentApk, *icon, size);
        filename = QFileDialog::getSaveFileName(this, tr("Save Icon"), filename, Image::Formats::saveDialogFilter());
        if (filename.isEmpty()) {
            return false;
        }
    }
    return icon->save(filename);
}

bool MainWindow::saveLayer(IconLayer layer, bool xml, QString filename)
{
    const auto *icon = drawArea->getIcon();
    if (!icon || !icon->isAdaptiveIcon()) return false;
    return saveLayerSource(icon, layer, icon->layerSource(layer), xml, filename);
}

bool MainWindow::saveLayerSource(const Icon *icon, IconLayer layer, const LayerSource &source, bool xml, QString filename)
{
    if (source.image.isNull() || (xml && !source.hasXml())) return false;
    const QString title = xml ? tr("Save layer XML") : tr("Save layer PNG");
    const QString suffix = xml ? ".xml" : ".png";
    if (filename.isEmpty()) {
        auto name = iconExportName(currentApk, *icon, source.image.size());
        if (layer != IconLayer::Composite) name += "-" + Icon::layerKey(layer);
        filename = QFileDialog::getSaveFileName(this, title, name + suffix, xml ? "XML (*.xml)" : "PNG (*.png)");
        if (filename.isEmpty()) return false;
        if (!filename.endsWith(suffix, Qt::CaseInsensitive)) {
            filename += suffix;
            if (QFileInfo::exists(filename) && QMessageBox::question(this, title,
                    tr("Replace the existing file?\n%1").arg(Path::display(filename)),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return false;
        }
    }
    const auto bytes = xml ? source.xmlData() : QByteArray();
    QSaveFile file(filename);
    if (!file.open(QIODevice::WriteOnly)
            || !(xml ? !bytes.isEmpty() && file.write(bytes) == bytes.size() : source.pngImage().save(&file, "PNG"))
            || !file.commit()) {
        error(title, tr("Could not save the layer to:\n%1").arg(Path::display(filename)), file.errorString());
        return false;
    }
    return true;
}

bool MainWindow::icon_exportPreview(QString filename)
{
    const QPixmap preview = drawArea->previewPixmap();
    if (preview.isNull()) return false;

    const QString title = tr("Export Preview");
    if (filename.isEmpty()) {
        QString name = iconExportName(currentApk, *drawArea->getIcon(), preview.size());
        if (drawArea->layer() != IconLayer::Composite) name += "-" + Icon::layerKey(drawArea->layer());
        if (!calendarDate->isHidden()) name += "-" + calendarDate->date().toString(Qt::ISODate);
        name += "-preview.png";
        filename = QFileDialog::getSaveFileName(this, title, name, "PNG (*.png)");
        if (filename.isEmpty()) return false;
    }
    if (!filename.endsWith(".png", Qt::CaseInsensitive)) {
        filename += ".png";
        if (QFileInfo::exists(filename) && QMessageBox::question(this, title,
                tr("Replace the existing PNG?\n%1").arg(Path::display(filename)),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return false;
        }
    }

    QSaveFile file(filename);
    if (!file.open(QIODevice::WriteOnly) || !preview.save(&file, "PNG") || !file.commit()) {
        error(title, tr("Could not export the preview to:\n%1").arg(Path::display(filename)), file.errorString());
        return false;
    }
    return true;
}

bool MainWindow::icon_scale()
{
    Icon *icon = drawArea->getIcon();
    if (!icon) {
        return false;
    }

    const Device *device = static_cast<Device *>(devices->model()->index(devices->currentIndex(), 0).internalPointer());
    const QSize size = device->getIconSize(*icon).size;
    return icon_resize(size);
}

bool MainWindow::icon_resize(QSize size)
{
    if (resourcePreview) return false;
    Icon *icon = drawArea->getIcon();
    if (!icon) {
        return false;
    }

    if (!size.isValid()) {
        const int WIDTH = icon->width();
        const int HEIGHT = icon->height();
        size = Dialogs::getSize(tr("Resize Icon"), WIDTH, HEIGHT, this);
        if (!size.isValid()) {
            return false;
        }
    }

    setWindowModified(true);
    bool result = icon->resize(size);
    updateLivePreview();
    drawArea->repaint();
    return result;
}

bool MainWindow::revertMonochrome()
{
    auto *icon = drawArea->getIcon();
    if (!apk || resourcePreview || loadingPreview || loadingDisabled || !apk->iconsModel.revertMonochrome(icon))
        return false;
    drawArea->setLayer(IconLayer::Monochrome);
    updateIconActions(icon);
    setWindowModified(true);
    return true;
}

bool MainWindow::icon_revert()
{
    if (resourcePreview) return false;
    if (drawArea->layer() == IconLayer::Monochrome) return revertMonochrome();
    Icon *icon = drawArea->getIcon();
    if (!icon) {
        return false;
    }

    const bool result = apk->iconsModel.revert(icon);
    updateIconActions(icon);
    if (result) setWindowModified(true);
    drawArea->repaint();
    return result;
}

QAction *MainWindow::addPreviewMask(const QString &name)
{
    auto label = menuPreviewShape->fontMetrics().elidedText(name, Qt::ElideMiddle, Gui::Screen::scaled(340));
    auto *action = new QAction(label.replace("&", "&&"), previewShapeActions);
    action->setProperty("maskName", name);
    action->setCheckable(true);
    menuPreviewShape->insertAction(maskSeparator, action);
    return action;
}

void MainWindow::importPreviewMask(bool paste)
{
    QString baseName;
    QImage image;
    const auto title = menuPreviewShape->title();
    if (paste) {
        QDialog dialog(this);
        dialog.setWindowTitle(actPasteMask->text());
        auto *layout = new QVBoxLayout(&dialog);
        auto *name = new QLineEdit("Android", &dialog);
        name->setMaxLength(64);
        auto *data = new QPlainTextEdit(&dialog);
        data->setPlaceholderText("M50,0 L100,50 L50,100 L0,50 Z");
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancel"));
        layout->addWidget(new QLabel(tr("Mask name"), &dialog));
        layout->addWidget(name);
        layout->addWidget(new QLabel("config_icon_mask / pathData (100 x 100)", &dialog));
        layout->addWidget(data);
        auto *validation = new QLabel(tr("Invalid or empty mask. Check the Android path."), &dialog);
        validation->setWordWrap(true);
        validation->setStyleSheet(dialog.palette().window().color().lightness() < 128
                                 ? "color: #ff9999" : "color: #ae1628");
        validation->hide();
        layout->addWidget(validation);
        layout->addWidget(buttons);
        connect(data, &QPlainTextEdit::textChanged, validation, &QLabel::hide);
        connect(buttons, &QDialogButtonBox::accepted, &dialog, [&]() {
            image = PreviewMasks::fromData(data->toPlainText().toUtf8());
            if (image.isNull()) {
                validation->show();
                data->setFocus();
                return;
            }
            dialog.accept();
        });
        connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        data->setFocus();
        dialog.resize(Gui::Screen::scaled(440, 290));
        if (!dialog.exec()) return;
        baseName = name->text();
    } else {
        const auto filter = tr("Supported Formats") + " (*.png *.svg *.xml *.txt *.path);;"
            + tr("All Files") + " (*)";
        const auto file = QFileDialog::getOpenFileName(this, actImportMask->text(), currentPath, filter);
        if (file.isEmpty()) return;
        baseName = QFileInfo(file).completeBaseName();
        image = PreviewMasks::fromFile(file);
        if (image.isNull()) {
            warning(title, tr("Use a PNG with transparency, a static SVG or an Android mask. The mask must have both visible and transparent areas."));
            return;
        }
    }
    const auto name = PreviewMasks(Settings::maskDirectory()).save(baseName, image);
    if (name.isEmpty()) {
        error(title, tr("Could not save the mask."), Path::display(Settings::maskDirectory()));
        return;
    }
    addPreviewMask(name)->trigger();
}

void MainWindow::removePreviewMask()
{
    auto *action = previewShapeActions->checkedAction();
    const auto name = action->property("maskName").toString();
    if (name.isEmpty()) return;
    const auto title = menuPreviewShape->title();
    QMessageBox confirm(QMessageBox::Question, title,
                        tr("Remove the saved mask? The original file will not be deleted."),
                        QMessageBox::Yes | QMessageBox::No, this);
    confirm.setDefaultButton(QMessageBox::No);
    confirm.button(QMessageBox::Yes)->setText(tr("Remove"));
    confirm.button(QMessageBox::No)->setText(tr("Cancel"));
    if (confirm.exec() != QMessageBox::Yes) return;
    if (!PreviewMasks(Settings::maskDirectory()).remove(name)) {
        error(title, tr("Could not remove the mask."), Path::display(Settings::maskDirectory()));
        return;
    }
    actPreviewShapeNone->trigger();
    delete action;
}

void MainWindow::setCustomMonochromeColors(const MonochromeColors &colors)
{
    drawArea->setCustomColors(colors);
    QPixmap swatch(16, 16);
    swatch.fill(colors.foreground);
    actMonochromeForeground->setIcon(QIcon(swatch));
    swatch.fill(colors.background);
    actMonochromeBackground->setIcon(QIcon(swatch));
}

void MainWindow::chooseMonochromeColor(bool foreground)
{
    MonochromeColors colors = drawArea->customMonochromeColors();
    QColor &target = foreground ? colors.foreground : colors.background;
    const auto *action = foreground ? actMonochromeForeground : actMonochromeBackground;
    const QColor selected = QColorDialog::getColor(target, this, action->text());
    if (!selected.isValid()) return;
    target = selected;
    setCustomMonochromeColors(colors);
    actPaletteCustom->trigger();
}

bool MainWindow::setPreviewColor()
{
    const QColor DEFAULT = drawArea->palette().color(QPalette::Window);
    const QColor COLOR = QColorDialog::getColor(DEFAULT, this);
    if (COLOR.isValid()) {
        drawArea->setBackground(COLOR);
        QPixmap icon(32, 32);
        icon.fill(COLOR);
        actIconBackground->setIcon(QIcon(icon));
        return true;
    }
    else {
        return false;
    }
}

void MainWindow::showEffectsDialog()
{
    if (resourcePreview) return;
    Icon *icon = drawArea->getIcon();
    if (icon) {
        const auto previous = icon->editState();
        effects->setRotation(previous.angle);
        effects->setFlipX(previous.flipX);
        effects->setFlipY(previous.flipY);
        effects->setColorize(previous.colorize);
        effects->setColor(previous.color);
        effects->setColorDepth(previous.depth * 100);
        effects->setBlur(previous.blur * 10);
        effects->setCorners(previous.corners);
        if (effects->exec() == QDialog::Accepted) {
            setWindowModified(true);
        }
        else {
            icon->restoreEditState(previous);
            drawArea->repaint();
        }
        updateLivePreview();
    }
}

bool MainWindow::apk_open(QString filename)
{
    if (layerEditor) return false;
    if (confirmExit()) {
        return false;
    }

    // "Open" dialog:

    if (filename.isEmpty()) {
        filename = QFileDialog::getOpenFileName(this, tr("Open APK"), currentPath, "APK (*.apk);;" + tr("All Files"));
        if (filename.isEmpty()) {
            return false;
        }
    }

    // Open APK:

    if (!QFile::exists(filename)) {
        error(tr("File not found"), tr("Could not find APK:\n%1").arg(filename));
        recent->remove(filename);
        recent_update();
        return false;
    }

    currentPath = QFileInfo(filename).absolutePath();

    // Unpacking:

    const QString destination = Settings::get_temp() + "/apk-icon-editor-reborn/";
    const QString apktool = Settings::get_apktool();
    const bool smali = Settings::get_smali();
    apk_close();
    setIconsLoading(true);
    tabIcons->setEnabled(true);
    loadingDialog->setProgress(0, QApplication::translate("Apk::Unpacker", "Unpacking APK..."));
    apkManager->unpack(filename, destination, apktool, smali, actViewDisabledLaunchers->isChecked());

    return true;
}

bool MainWindow::confirmPackCheck(const Apk::Packer::Check &check, QWidget *owner)
{
    if (check.errors.isEmpty() && check.warnings.isEmpty()) return true;
    QDialog dialog(owner);
    dialog.setObjectName("packCheck");
    dialog.setWindowTitle(tr("Preflight check"));
    dialog.setWindowIcon(QIcon(":/gfx/actions/box.png"));
    dialog.setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    auto *layout = new QVBoxLayout(&dialog);
    auto *scroll = new QScrollArea;
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidgetResizable(true);
    auto *body = new QWidget;
    auto *rows = new QVBoxLayout(body);
    rows->setContentsMargins(0, 0, 6, 0);
    rows->setSpacing(8);
    const auto section = [&](const QString &title, QStyle::StandardPixmap icon, const QStringList &items) {
        if (items.isEmpty()) return;
        if (rows->count()) rows->addSpacing(8);
        auto *heading = new QHBoxLayout;
        auto *symbol = new QLabel;
        symbol->setPixmap(dialog.style()->standardIcon(icon).pixmap(20, 20));
        heading->addWidget(symbol);
        auto *label = new QLabel(title);
        auto font = label->font();
        font.setBold(true);
        label->setFont(font);
        label->setWordWrap(true);
        heading->addWidget(label, 1);
        rows->addLayout(heading);
        for (const auto &text : items) {
            auto *item = new QLabel;
            item->setTextFormat(Qt::PlainText);
            item->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
            item->setWordWrap(true);
            item->setIndent(0);
            item->setContentsMargins(28, 0, 0, 0);
            item->setText(text);
            rows->addWidget(item);
        }
    };
    section(tr("Fix before packing"), QStyle::SP_MessageBoxCritical, check.errors);
    section(tr("Warnings"), QStyle::SP_MessageBoxWarning, check.warnings);
    rows->addStretch();
    scroll->setWidget(body);
    body->setAutoFillBackground(false);
    scroll->viewport()->setAutoFillBackground(false);
    layout->addWidget(scroll);
    auto *buttons = new QDialogButtonBox;
    const bool blocked = !check.errors.isEmpty();
    auto *cancel = buttons->addButton(blocked ? tr("Close") : tr("Cancel"), QDialogButtonBox::RejectRole);
    cancel->setDefault(true);
    if (!blocked) {
        auto *pack = buttons->addButton(tr("Pack APK"), QDialogButtonBox::AcceptRole);
        pack->setObjectName("packAnyway");
        connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    }
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    const auto available = owner->screen()->availableGeometry().size() * 0.9;
    const int width = qMin(available.width(), qMax(480, dialog.fontMetrics().averageCharWidth() * 75));
    const int height = rows->heightForWidth(width - 48) + buttons->sizeHint().height() + 52;
    dialog.resize(width, qMin(available.height(), height));
    cancel->setFocus();
    return dialog.exec() == QDialog::Accepted && !blocked;
}

bool MainWindow::apk_save(QString filename)
{
    if (!apk || layerEditor || resourcePreview || loadingPreview || loadingDisabled) return false;
    // Ctrl+E can arrive before the active Properties cell has committed.
    if (auto *editor = QApplication::focusWidget(); editor &&
            (tableTitles->isAncestorOf(editor) || tableManifest->isAncestorOf(editor))) editor->clearFocus();
    const auto conflict = apk->adaptiveSdkConflict();
    if (!conflict.isEmpty()) {
        auto &model = apk->manifestModel;
        const auto minimum = model.index(ManifestModel::MinimumSdk, 0);
        const auto saved = model.savedValue(ManifestModel::MinimumSdk);
        QMessageBox box(QMessageBox::Warning, tr("Pack APK"),
                        Apk::Packer::adaptiveSdkMessage(minimum.data().toInt()),
                        QMessageBox::Yes | QMessageBox::Cancel, this);
        box.setTextFormat(Qt::PlainText);
        box.setInformativeText(Path::display(conflict));
        auto *fix = box.button(QMessageBox::Yes);
        fix->setText(tr("Set Minimum SDK to %1").arg(saved.toInt()));
        fix->setMinimumWidth(fix->fontMetrics().horizontalAdvance(fix->text()) + 32);
        box.button(QMessageBox::Cancel)->setText(tr("Cancel"));
        box.setDefaultButton(QMessageBox::Cancel);
        if (box.exec() != QMessageBox::Yes) return false;
        if (!model.setData(minimum, saved)) return false;
    }

    // "Save" dialog:

    if (filename.isEmpty()) {
        filename = QFileDialog::getSaveFileName(this, tr("Pack APK"), currentPath, "APK (*.apk)");
        if (filename.isEmpty()) {
            return false;
        }
    }

    // The native dialog only confirms overwriting the name it returned.
    if (!filename.endsWith(".apk", Qt::CaseInsensitive)) {
        filename += ".apk";
        if (QFileInfo::exists(filename) && QMessageBox::question(this, tr("Pack APK"),
                tr("Replace the existing APK?\n%1").arg(Path::display(filename)),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
            return false;
        }
    }

    const auto temp = Settings::get_temp() + "/apk-icon-editor-reborn/";
    apk->setApktool(Settings::get_apktool(false));
    apk->setSmali(Settings::get_smali());
    apk->setSign(Settings::get_sign());
    apk->setZipalign(Settings::get_zipalign());
    apk->setApksigner(Settings::get_use_apksigner());
    apk->setFilePemPk8(Settings::get_pem(), Settings::get_pk8());
    apk->setKeystore(Settings::get_use_keystore());
    apk->setFileKeystore(Settings::get_keystore(), {}, {}, {});
    const auto check = Apk::Packer::preflight(*apk, temp, filename);
    qDebug() << "Preflight:" << check.errors.size() << "errors," << check.warnings.size() << "warnings";
    if (!confirmPackCheck(check, this)) return false;

    if (apk->getSign() && apk->getKeystore()) {
        QString alias = Settings::get_alias();
        QString pass_store = Settings::get_keystore_pass();
        QString pass_alias = Settings::get_alias_pass();
        const QPixmap PIXMAP_KEY(":/gfx/actions/key.png");
        if (pass_store.isEmpty()) {
            pass_store = Dialogs::getPassword(tr("Enter the KeyStore password:"), "", PIXMAP_KEY, this);
            if (pass_store.isEmpty()) return false;
        }
        if (alias.isEmpty()) {
            alias = Dialogs::getString(tr("Enter the alias:"), "", PIXMAP_KEY, this);
            if (alias.isEmpty()) return false;
        }
        if (pass_alias.isEmpty()) {
            pass_alias = Dialogs::getPassword(tr("Enter the alias password:"), "", PIXMAP_KEY, this);
            if (pass_alias.isEmpty()) return false;
        }
        apk->setFileKeystore(apk->getFileKeystore(), alias, pass_store, pass_alias);
    }

    // Saving APK:

    loadingDialog->setProgress(0);

    apkManager->pack(apk, temp, filename);
    return true;
}

void MainWindow::apk_explore()
{
    const QString TEMPDIR = Settings::get_temp() + "/apk-icon-editor-reborn/apk";
    QDesktopServices::openUrl(QUrl::fromLocalFile(TEMPDIR));
}

void MainWindow::apk_close()
{
    if (layerEditor) return;
    if (loadingDisabled) loadingDialog->reject();
    loadingPreview = false;
    apk = nullptr;

    setWindowTitle(QString());
    setWindowModified(false);
    setCurrentIcon(QModelIndex());

    iconsProxy->setSourceModel(NULL);
    resourcePreview.reset();
    editorSelection = QModelIndex();
    resourceConfiguration = {};
    while (resourceLocale->count() > 1) resourceLocale->removeItem(resourceLocale->count() - 1);
    updateResourceControls();
    tableManifest->setModel(NULL);
    tableTitles->setModel(NULL);
    apkManager->close();

    tabIcons->setEnabled(false);
    tabTranslations->setEnabled(false);
    tabProperties->setEnabled(false);
    actApkExplore->setEnabled(false);
    actApkClose->setEnabled(false);
    iconActions->setEnabled(false);
    setIconsLoading(false);
}

void MainWindow::associate() const
{
#ifdef Q_OS_WIN
    QString exe = QDir::toNativeSeparators(QApplication::applicationFilePath());
    QSettings reg("HKEY_CURRENT_USER\\Software\\Classes", QSettings::NativeFormat);
    reg.setValue("apk-icon-editor-reborn.apk/DefaultIcon/Default", exe + ",1");
    reg.setValue("apk-icon-editor-reborn.apk/Shell/Open/Command/Default", exe + " \"%1\"");
    reg.setValue(".apk/Default", "apk-icon-editor-reborn.apk");
#endif
}

void MainWindow::browseSite() const
{
    QDesktopServices::openUrl(Url::WEBSITE);
}

void MainWindow::browseBugs() const
{
    QDesktopServices::openUrl(Url::CONTACT);
}

void MainWindow::browseFaq()
{
    const QString path = Path::Data::shared() + "faq.txt";
    if (!QFile::exists(path)) {
        warning(tr("FAQ"), tr("Could not find FAQ file:\n%1").arg(path));
        return;
    }

    QString program;
    QStringList args;
#if defined(Q_OS_WIN)
    program = "notepad.exe";
    args << QDir::toNativeSeparators(path);
#elif defined(Q_OS_MAC) || defined(Q_OS_MACOS) || defined(Q_OS_OSX)
    program = "open";
    args << path;
#else
    program = "xdg-open";
    args << path;
#endif

    if (!QProcess::startDetached(program, args)) {
        warning(tr("FAQ"), tr("Could not open FAQ file:\n%1").arg(path));
    }
}

void MainWindow::openLogFile() const
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(Path::Log::file()));
}

void MainWindow::openLogPath() const
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(Path::Log::dir()));
}

void MainWindow::donate()
{
    QDesktopServices::openUrl(Url::DONATE);
}

void MainWindow::browseTranslate() const
{
    QDesktopServices::openUrl(Url::TRANSLATE);
}

void MainWindow::checkUpdates()
{
    manualUpdateCheck = true;
    updater->check();
}

bool MainWindow::newVersion(QString version)
{
    QMessageBox msgBox(
                QMessageBox::Information,
                tr("Update"),
                tr("%1 v%2 is available.\nDownload?").arg(APP, version),
                QMessageBox::Yes | QMessageBox::No,
                this);

    if (msgBox.exec() == QMessageBox::Yes) {
        updater->download();
        return true;
    }
    else {
        return false;
    }
}

void MainWindow::updateChecked(QString version, bool updateAvailable, QString error)
{
    if (!manualUpdateCheck) {
        return;
    }
    manualUpdateCheck = false;

    if (updateAvailable) {
        return;
    }

    if (!error.isEmpty()) {
        warning(tr("Update"), tr("Could not check for updates."), error);
        return;
    }

    if (version.isEmpty()) {
        success(tr("Update"), tr("No release version was found."));
    } else {
        success(tr("Update"), tr("%1 is up to date.").arg(APP), tr("Latest version: %1").arg(version));
    }
}

void MainWindow::authCloud()
{
    Cloud *cloud = dynamic_cast<Cloud*>(sender());
    QApplication::alert(this);
    QString code = Dialogs::getPassword(tr("Allow access to %1 in your browser and paste the provided code here:").arg(cloud->getTitle()),
                                        tr("Authorization"),
                                        cloud->getIcon(), this);
    if (!code.isEmpty()) {
        cloud->login(code);
        uploadDialog->activateWindow();
    }
    else {
        cloud->cancel();
    }
}

void MainWindow::message(QString title, QString text, QString details, QMessageBox::Icon type)
{
    if (type == QMessageBox::Warning) {
        qDebug() << qPrintable(QString("Warning (%1): %2").arg(title).arg(text));
    } else if (type == QMessageBox::Critical) {
        qDebug() << qPrintable(QString("Error (%1): %2").arg(title).arg(text));
    }
    QApplication::alert(this);
    QMessageBox box(this);
    box.setWindowTitle(title);
    box.setText(text);
    box.setIcon(type);
    box.setStandardButtons(QMessageBox::Ok);
    box.setDetailedText(details);
    if (!details.isEmpty()) {
        QSpacerItem *spacer = new QSpacerItem(320, 0, QSizePolicy::Minimum, QSizePolicy::Expanding);
        QGridLayout *layout = static_cast<QGridLayout *>(box.layout());
        layout->addItem(spacer, layout->rowCount(), 0, 1, layout->columnCount());
    }
    box.exec();
}

void MainWindow::success(QString title, QString text, QString details)
{
    message(title, text, details, QMessageBox::Information);
}

void MainWindow::warning(QString title, QString text, QString details)
{
    message(title, text, details, QMessageBox::Warning);
}

void MainWindow::error(QString title, QString text, QString details)
{
    message(title, text, details, QMessageBox::Critical);
}

void MainWindow::removeIcon()
{
    if (resourcePreview) return;
    Icon *icon = drawArea->getIcon();
    if (icon && QMessageBox::question(this, QString(), tr("Are you sure you want to delete this icon?")) == QMessageBox::Yes) {
        if (apk->removeIcon(icon)) setWindowModified(true);
        else error(tr("Remove Icon"), QApplication::translate("Cloud", "Could not open local file."),
                   Path::display(icon->getFilename()));
    }
}

bool MainWindow::confirmExit()
{
    if (isWindowModified()) {
        return (QMessageBox::question(this, tr("Discard Changes?"),
                                      tr("APK has been modified. Discard changes?"),
                                      QMessageBox::Discard, QMessageBox::Cancel)
                == QMessageBox::Cancel);
    }
    else {
        return false;
    }
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    if (layerEditor) return event->ignore();
    event->acceptProposedAction();
}

void MainWindow::dragMoveEvent(QDragMoveEvent *event)
{
    event->acceptProposedAction();
}

void MainWindow::dragLeaveEvent(QDragLeaveEvent *event)
{
    event->accept();
}

void MainWindow::dropEvent(QDropEvent *event)
{
    if (layerEditor) return event->ignore();
    const QMimeData *mimeData = event->mimeData();
    if (mimeData->hasUrls()) {
        const QString filename = mimeData->urls().at(0).toLocalFile();
        const QString ext = QFileInfo(filename).suffix().toLower();
        if (Image::Formats::supported().contains(ext)) {
            icon_open(filename);
        }
        else if (ext == "apk") {
            apk_open(filename);
        }
    }
}

void MainWindow::resizeEvent(QResizeEvent *event)
{
    QMainWindow::resizeEvent(event);
    updateAccentBorderOverlay();
}

void MainWindow::updateAccentBorderOverlay()
{
    if (!accentBorderOverlay) {
        return;
    }

    accentBorderOverlay->setGeometry(rect());
    accentBorderOverlay->raise();
    accentBorderOverlay->setVisible(!isMaximized() && !isFullScreen());
    accentBorderOverlay->update();
}

Qt::Edges MainWindow::framelessResizeEdgesAt(const QPoint &globalPos) const
{
    if (!isVisible() || isMaximized() || isFullScreen()) {
        return {};
    }

    const int border = 8;
    const QPoint pos = mapFromGlobal(globalPos);
    const QRect windowRect = rect();
    if (!windowRect.adjusted(-border, -border, border, border).contains(pos)) {
        return {};
    }

    Qt::Edges edges;
    if (pos.x() >= windowRect.left() && pos.x() < windowRect.left() + border) {
        edges |= Qt::LeftEdge;
    }
    if (pos.x() <= windowRect.right() && pos.x() > windowRect.right() - border) {
        edges |= Qt::RightEdge;
    }
    if (pos.y() >= windowRect.top() && pos.y() < windowRect.top() + border) {
        edges |= Qt::TopEdge;
    }
    if (pos.y() <= windowRect.bottom() && pos.y() > windowRect.bottom() - border) {
        edges |= Qt::BottomEdge;
    }
    return edges;
}

static Qt::CursorShape resizeCursorShape(Qt::Edges edges)
{
    const bool left = edges.testFlag(Qt::LeftEdge);
    const bool right = edges.testFlag(Qt::RightEdge);
    const bool top = edges.testFlag(Qt::TopEdge);
    const bool bottom = edges.testFlag(Qt::BottomEdge);

    if ((top && left) || (bottom && right)) {
        return Qt::SizeFDiagCursor;
    }
    if ((top && right) || (bottom && left)) {
        return Qt::SizeBDiagCursor;
    }
    if (left || right) {
        return Qt::SizeHorCursor;
    }
    if (top || bottom) {
        return Qt::SizeVerCursor;
    }
    return Qt::ArrowCursor;
}

void MainWindow::updateFramelessResizeCursor(const QPoint &globalPos)
{
    const Qt::Edges edges = framelessResizeEdgesAt(globalPos);
    if (!edges) {
        clearFramelessResizeCursor();
        return;
    }

    const QCursor cursor(resizeCursorShape(edges));
    if (framelessResizeCursorActive && QApplication::overrideCursor()) {
        QApplication::changeOverrideCursor(cursor);
    } else {
        QApplication::setOverrideCursor(cursor);
        framelessResizeCursorActive = true;
    }
}

void MainWindow::clearFramelessResizeCursor()
{
    if (framelessResizeCursorActive && QApplication::overrideCursor()) {
        QApplication::restoreOverrideCursor();
    }
    framelessResizeCursorActive = false;
}

bool MainWindow::startFramelessResize(const QPoint &globalPos)
{
    const Qt::Edges edges = framelessResizeEdgesAt(globalPos);
    if (!edges) {
        return false;
    }
    if (QWindow *handle = windowHandle()) {
        return handle->startSystemResize(edges);
    }
    return false;
}

#ifdef Q_OS_WIN
static bool isTitleBarCaption(const QWidget *bar, const QPoint &globalPos)
{
    if (!bar) return false;
    const QPoint pos = bar->mapFromGlobal(globalPos);
    return bar->rect().contains(pos) && !qobject_cast<QToolButton *>(bar->childAt(pos));
}
#endif

bool MainWindow::eventFilter(QObject *object, QEvent *event)
{
    QWidget *eventWidget = qobject_cast<QWidget *>(object);
#ifdef Q_OS_WIN
    if (event->type() == QEvent::MouseButtonPress && eventWidget
            && eventWidget == QApplication::activePopupWidget()) {
        const auto *press = static_cast<QMouseEvent *>(event);
        // Windows delivers the release on HTCAPTION outside Qt's client area.
        // Replaying the dismissing press there would leave Qt tracking the label.
        if (!eventWidget->rect().contains(press->pos())
                && isTitleBarCaption(customTitleBar, press->globalPosition().toPoint())) {
            eventWidget->setAttribute(Qt::WA_NoMouseReplay);
        }
    }
#endif
    if (eventWidget && (eventWidget == this || isAncestorOf(eventWidget))) {
        switch (event->type()) {
        case QEvent::Enter:
        case QEvent::HoverMove:
        case QEvent::MouseMove:
            updateFramelessResizeCursor(QCursor::pos());
            break;
        case QEvent::MouseButtonPress: {
            QMouseEvent *mouseEvent = static_cast<QMouseEvent *>(event);
            if (mouseEvent->button() == Qt::LeftButton && startFramelessResize(QCursor::pos())) {
                mouseEvent->accept();
                return true;
            }
            break;
        }
        case QEvent::Leave:
            if (!rect().contains(mapFromGlobal(QCursor::pos()))) {
                clearFramelessResizeCursor();
            }
            break;
        case QEvent::Hide:
        case QEvent::Close:
        case QEvent::WindowDeactivate:
            clearFramelessResizeCursor();
            break;
        default:
            break;
        }
    }

#ifdef Q_OS_WIN
    if (event->type() == QEvent::Show && eventWidget && eventWidget->isWindow()
            && (eventWidget == this || qobject_cast<QDialog *>(eventWidget))) {
        if (eventWidget == this) setWindowsFramelessFrame(this);
        const bool dark = currentTheme == THEME_DARK || (currentTheme == THEME_SYSTEM && isSystemDark());
        setWindowsDarkTitleBar(eventWidget, dark);
    }
#endif
    if (object == this && event->type() == QEvent::WindowStateChange) {
        updateAccentBorderOverlay();
    }
    return QMainWindow::eventFilter(object, event);
}

#ifdef Q_OS_WIN
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
#else
bool MainWindow::nativeEvent(const QByteArray &eventType, void *message, long *result)
#endif
{
    Q_UNUSED(eventType)
    MSG *msg = static_cast<MSG *>(message);
    if (msg && msg->message == WM_NCCALCSIZE && msg->wParam) {
        *result = 0;
        return true;
    }

    if (msg && msg->message == WM_NCHITTEST) {
        const QPoint globalPos(GET_X_LPARAM(msg->lParam), GET_Y_LPARAM(msg->lParam));
        const Qt::Edges edges = framelessResizeEdgesAt(globalPos);
        if (edges) {
            updateFramelessResizeCursor(globalPos);

            if (edges.testFlag(Qt::TopEdge) && edges.testFlag(Qt::LeftEdge)) {
                *result = HTTOPLEFT;
                return true;
            }
            if (edges.testFlag(Qt::TopEdge) && edges.testFlag(Qt::RightEdge)) {
                *result = HTTOPRIGHT;
                return true;
            }
            if (edges.testFlag(Qt::BottomEdge) && edges.testFlag(Qt::LeftEdge)) {
                *result = HTBOTTOMLEFT;
                return true;
            }
            if (edges.testFlag(Qt::BottomEdge) && edges.testFlag(Qt::RightEdge)) {
                *result = HTBOTTOMRIGHT;
                return true;
            }
            if (edges.testFlag(Qt::LeftEdge)) {
                *result = HTLEFT;
                return true;
            }
            if (edges.testFlag(Qt::RightEdge)) {
                *result = HTRIGHT;
                return true;
            }
            if (edges.testFlag(Qt::TopEdge)) {
                *result = HTTOP;
                return true;
            }
            if (edges.testFlag(Qt::BottomEdge)) {
                *result = HTBOTTOM;
                return true;
            }
        }

        if (isTitleBarCaption(customTitleBar, globalPos)) {
            *result = HTCAPTION;
            return true;
        }
    }
    return QMainWindow::nativeEvent(eventType, message, result);
}
#endif

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (layerEditor) {
        event->ignore();
        if (!layerEditor->changed() || QMessageBox::question(this, tr("Discard Changes?"),
                tr("Discard layer edits?"), QMessageBox::Discard | QMessageBox::Cancel,
                QMessageBox::Cancel) == QMessageBox::Discard) emit layerEditor->finished(false);
        return;
    }
    // Confirm exit:

    if (confirmExit()) {
        event->ignore();
        return;
    }

    // Save Settings:

    Settings::set_version(VER);
    Settings::set_device(devices->currentText());
    Settings::set_language(currentLang);
    Settings::set_theme(currentTheme);
    Settings::set_update(actAutoUpdate->isChecked());
    Settings::set_activities(actViewActivities->isChecked());
    Settings::set_disabled_launchers(actViewDisabledLaunchers->isChecked());
    const MonochromeColors colors = drawArea->customMonochromeColors();
    Settings::set_preview({
        {"layerEditor", layerPreferences},
        {"mode", adaptivePreviewModeActions->checkedAction()->data()},
        {"palette", monochromePaletteActions->checkedAction()->data()},
        {"shape", previewShapeActions->checkedAction()->data().toInt()},
        {"mask", previewShapeActions->checkedAction()->property("maskName").toString()},
        {"foreground", colors.foreground.name()},
        {"background", colors.background.name()}
    });
    Settings::set_path(currentPath);
    Settings::set_geometry(saveGeometry());
    Settings::set_splitter(splitter->saveState());
    Settings::set_recent(recent->files());

    Settings::set_upload(checkUpload->isChecked());
    Settings::set_dropbox(checkDropbox->isChecked());
    Settings::set_gdrive(checkGDrive->isChecked());
    Settings::set_onedrive(checkOneDrive->isChecked());
    Settings::set_dropbox_token(dropbox->getToken());
    Settings::set_gdrive_token(gdrive->getToken());
    Settings::set_onedrive_token(onedrive->getToken());

    Settings::kill();

    // Close window:

    event->accept();
}

MainWindow::~MainWindow()
{
    // Detach both the APK and preview models before a model reset can reach destroyed controls.
    if (iconsProxy->sourceModel()) {
        apk = nullptr;
        setCurrentIcon(QModelIndex());
        iconsProxy->setSourceModel(nullptr);
    }
    qDebug() << "Exiting...";
    delete recent;
    qInstallMessageHandler(0);
}
