#include "oemicon.h"
#include "adaptiveicon.h"
#include <QDebug>
#include <QFontMetricsF>
#include <QPainter>
#include <QtMath>

void AdaptiveIcon::prepareLiveIcon(const ResourceResolver &resolver, Result &result, const QSize &renderSize)
{
    auto &descriptor = result.descriptor;
    const auto bitmap = [&](const QString &ref, bool required = true) {
        const auto value = resolver.resolveBitmap(ResourceRef(ref), result.type);
        const auto image = resolver.image(value.filePath);
        if (!image.isNull() && image.width() == image.height()) return image;
        if (required)
            qDebug().noquote() << "LiveIconSupport: missing or invalid layer" << ref
                               << ResourceResolver::qualifierForType(result.type);
        return QImage();
    };
    const QRectF bounds = adaptiveLayerRect(renderSize);
    if (descriptor.foregroundRef == "@mipmap/clock_adaptive_fg"
            && descriptor.backgroundRef == "@mipmap/clock_adaptive_bg") {
        const auto bg = bitmap("@mipmap/clock_adaptive_bg_default");
        const auto dial = bitmap("@mipmap/clock_adaptive_dial_default");
        const auto hour = bitmap("@mipmap/clock_adaptive_hour_default");
        const auto minute = bitmap("@mipmap/clock_adaptive_min_default");
        if (bg.isNull() || dial.isNull() || hour.isNull() || minute.isNull()) return;
        auto clock = std::make_shared<ClockIcon>();
        clock->size = result.image.size();
        clock->bounds = bounds;
        clock->bitmapHands = true;
        clock->metadata.hour = 0;
        clock->metadata.minute = 1;
        clock->layers = { { hour, bounds.center() }, { minute, bounds.center() } };
        clock->background = QImage(renderSize, QImage::Format_ARGB32_Premultiplied);
        clock->background.fill(Qt::transparent);
        QPainter painter(&clock->background);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(bounds, bg);
        painter.drawImage(bounds, dial);
        painter.end();
        descriptor.clock = clock;
    } else if (descriptor.foregroundRef == "@mipmap/ic_calendar_foreground"
               && descriptor.backgroundRef == "@mipmap/ic_calendar_background") {
        const auto bg = bitmap(descriptor.backgroundRef);
        const auto face = bitmap("@mipmap/ic_calendar_foreground_live");
        if (bg.isNull() || face.isNull()) return;
        auto calendar = std::make_shared<SamsungCalendar>();
        calendar->size = result.image.size();
        calendar->bounds = bounds;
        calendar->face = QImage(renderSize, QImage::Format_ARGB32_Premultiplied);
        calendar->face.fill(Qt::transparent);
        QPainter painter(&calendar->face);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        painter.drawImage(bounds, bg);
        painter.drawImage(bounds, face);
        painter.end();
        if (descriptor.monochromeRef == "@mipmap/ic_calendar_monochrome")
            calendar->monochrome = bitmap("@mipmap/ic_calendar_monochrome_live", false);
        calendar->weekdayColor = resolver.resolveColor(ResourceRef("@color/live_icon_day_of_week_text_color"), result.type).color;
        calendar->dateColor = resolver.resolveColor(ResourceRef("@color/tw_live_icon_date_text_color"), result.type).color;
        descriptor.calendar = calendar;
    }
}

QImage SamsungCalendar::render(const QDate &date, const QLocale &locale, bool themed) const
{
    if (!date.isValid() || (themed && monochrome.isNull())) return {};
    QImage frame = themed ? QImage(face.size(), QImage::Format_ARGB32_Premultiplied) : face;
    if (themed) frame.fill(Qt::transparent);
    QPainter painter(&frame);
    painter.setRenderHints(QPainter::SmoothPixmapTransform | QPainter::TextAntialiasing);
    if (themed) painter.drawImage(bounds, monochrome);

    // Samsung's live templates position both baselines relative to the full 108dp layer.
    const auto draw = [&](const QString &text, qreal height, qreal baseline, const QColor &color) {
        QFont font = painter.font();
        font.setWeight(QFont::Bold);
        font.setHintingPreference(QFont::PreferNoHinting);
        font.setPixelSize(qRound(height * bounds.height()));
        const qreal width = QFontMetricsF(font).horizontalAdvance(text);
        const qreal limit = bounds.width() * 0.425;
        if (width > limit) font.setPixelSize(qMax(1, qFloor(font.pixelSize() * limit / width)));
        painter.setFont(font);
        painter.setPen(color);
        const qreal x = bounds.center().x() - QFontMetricsF(font).horizontalAdvance(text) / 2;
        painter.drawText(QPointF(x, bounds.top() + baseline * bounds.height()), text);
    };
    const QString weekday = locale.toUpper(locale.standaloneDayName(date.dayOfWeek(), QLocale::ShortFormat));
    if (themed) painter.setCompositionMode(QPainter::CompositionMode_Clear);
    draw(weekday, 0.12, 0.333, weekdayColor.isValid() ? weekdayColor : QColor(Qt::white));
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    draw(locale.toString(date.day()), 0.333, 0.703, !themed && dateColor.isValid() ? dateColor : QColor(Qt::black));
    painter.end();
    return frame.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}
