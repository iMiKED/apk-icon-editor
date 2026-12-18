#ifndef CLOCKICON_H
#define CLOCKICON_H

#include <QImage>
#include <QList>
#include <QTime>

struct ClockMetadata {
    QString resource;
    int hour = -1;
    int minute = -1;
    int second = -1;
    QTime defaults;
};

// Pre-rendered off the GUI thread. Updating the time never touches the APK.
struct ClockIcon {
    struct Layer {
        QImage image;
        QPointF pivot;
        qreal from = 0;
        qreal to = 0;
    };

    ClockMetadata metadata;
    bool bitmapHands = false;
    QSize size;
    QRectF bounds;
    QImage background;
    QList<Layer> layers;
    QList<Layer> monochrome;

    QImage render(const QTime &time, bool themed) const;
};

#endif
