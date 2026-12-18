#ifndef OEMICON_H
#define OEMICON_H

#include <QColor>
#include <QDate>
#include <QImage>
#include <QLocale>

enum class OemIcon { None, LiveIcon, FancyIcon, MiuiTheme };

// Unlike a calendar array, these templates never represent writable days.
struct SamsungCalendar {
    QSize size;
    QRectF bounds;
    QImage face;
    QImage monochrome;
    QColor weekdayColor;
    QColor dateColor;

    QImage render(const QDate &date, const QLocale &locale, bool themed) const;
};

#endif
