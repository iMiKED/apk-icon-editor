#ifndef DENSITYCOMBO_H
#define DENSITYCOMBO_H

#include "layerbutton.h"
#include <QComboBox>
#include <QListView>
#include <QPainter>
#include <QStyle>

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

#endif // DENSITYCOMBO_H
