#ifndef LAYEREDITOR_H
#define LAYEREDITOR_H

#include "layercanvas.h"
#include <QElapsedTimer>
#include <QKeySequence>

class QButtonGroup;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLineEdit;
class QMenu;
class QPushButton;
class QSlider;
class QToolButton;
class QVBoxLayout;

class LayerEditor : public QWidget
{
    Q_OBJECT

public:
    LayerEditor(const QList<Icon *> &family, const QList<Icon *> &legacy, Icon *selected,
                IconLayer layer, const DrawArea *preview, QWidget *parent);
    bool importImage(const QString &path);
    bool changed() const { return !(draft == initial); }
    bool updateLegacy() const;
    const LayerEdits &edits() const { return draft; }
    void showError(const QString &message);
    QList<QMenu *> menus() const { return {fileMenu, iconMenu, viewMenu}; }

signals:
    void finished(bool accepted);
    void exportRequested(Icon *icon, IconLayer layer, const LayerSource &source, bool xml);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    struct Row {
        QPushButton *button;
        QToolButton *restore;
    };
    struct Step {
        LayerEdits layers;
        IconLayer layer;
    };
    void buildCanvas(QVBoxLayout *layout);
    void buildInspector(QVBoxLayout *layout);
    void buildControls(QVBoxLayout *layout);
    void select(IconLayer layer);
    void setMode(LayerCanvas::View view);
    void change(const LayerEdit &edit, bool wheel = false);
    void beginGesture();
    void endGesture();
    void undo(bool forward);
    void refresh();
    void exportLayer(bool xml);
    void chooseImage();
    void setColor(const QColor &value);
    void resetPosition(LayerEdit &edit);
    QImage inputImage();
    QPixmap themed(const LayerEdits &state) const;
    QToolButton *tool(const QString &key, const QString &hint);
    QAction *command(QMenu *menu, QToolButton *button, const QKeySequence &shortcut = {});
    QPushButton *button(const QString &text, const QString &key = {});
    QPixmap glyph(const QString &key, int size = 16) const;

    QList<Icon *> variants;
    QMap<Icon *, QColor> flatBackgrounds;
    Icon *icon;
    IconLayer selected;
    LayerEdits initial, draft;
    QList<Step> history, redo;
    Step previous;
    QElapsedTimer wheelScaleTime;
    bool gesture = false;
    bool refreshing = false;
    MonochromeColors paletteColors;

    LayerCanvas *canvas;
    QButtonGroup *views, *shapes;
    QMenu *fileMenu, *iconMenu, *viewMenu;
    QAction *applyAction, *compare, *undoAction, *redoAction, *xmlAction, *pngAction;
    QToolButton *remove, *reset, *clear;
    QCheckBox *legacyCheck;
    QComboBox *density;
    QLabel *error, *positionTitle;
    QMap<IconLayer, Row> rows;
    QMap<QString, QToolButton *> swatches;
    QPushButton *apply, *before, *result, *tinted, *pick;
    QWidget *imageLine, *backgroundLine, *maskLine, *geometryControls, *colorControls;
    QLineEdit *hex;
    QDoubleSpinBox *percent, *dx, *dy;
    QSlider *scaleSlider;
};

#endif
