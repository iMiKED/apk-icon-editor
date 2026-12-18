#include "clockicon.h"
#include <QPainter>

QImage ClockIcon::render(const QTime &time, bool themed) const
{
    const auto &stack = themed ? monochrome : layers;
    if (stack.isEmpty() || !time.isValid()) return {};

    // Launcher3 ClockDrawableWrapper.applyTime supplies levels to RotateDrawable.
    const int hour = time.hour() % 12;
    const int hourLevel = (hour + 12 - metadata.defaults.hour() % 12) % 12 * 60 + time.minute();
    const int minuteLevel = hour * 60 + (time.minute() + 60 - metadata.defaults.minute()) % 60;
    const int secondLevel = (time.second() + 60 - metadata.defaults.second()) % 60 * 10;
    QImage frame = themed ? QImage(background.size(), QImage::Format_ARGB32_Premultiplied) : background;
    if (themed) frame.fill(Qt::transparent);
    QPainter painter(&frame);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    for (qsizetype i = 0; i < stack.size(); ++i) {
        const auto &layer = stack.at(i);
        if (layer.image.isNull()) continue;
        const int level = i == metadata.hour ? hourLevel : i == metadata.minute ? minuteLevel
                : i == metadata.second ? secondLevel : 0;
        painter.save();
        if (bitmapHands && (i == metadata.hour || i == metadata.minute)) {
            // Samsung's two transparent hand images both point to twelve.
            painter.translate(layer.pivot);
            painter.rotate(i == metadata.hour ? hour * 30 + time.minute() * 0.5 : time.minute() * 6);
            painter.translate(-layer.pivot);
        } else if (layer.from != layer.to) {
            painter.translate(layer.pivot);
            painter.rotate(layer.from + (layer.to - layer.from) * level / 10000.0);
            painter.translate(-layer.pivot);
        }
        painter.drawImage(bounds, layer.image);
        painter.restore();
    }
    painter.end();
    return frame.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}
