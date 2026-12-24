#ifndef LAYERBUTTON_H
#define LAYERBUTTON_H

#include "icon.h"
#include <QToolButton>

class DrawArea;

QPixmap layerGlyph(const QString &name, const QColor &color, int size, qreal scale);

class LayerButton : public QToolButton
{
    Q_OBJECT

public:
    explicit LayerButton(DrawArea *preview);
    void refresh();
    void dismissPopup();

signals:
    void layerSelected(IconLayer layer);
    void saveRequested(IconLayer layer, bool xml);
    void editRequested(IconLayer layer);
    void revertMonochromeRequested();

protected:
    void changeEvent(QEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    DrawArea *preview;
    void showLayers();
};

#endif // LAYERBUTTON_H
