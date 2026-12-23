#ifndef ADAPTIVEREPLACEMENTDIALOG_H
#define ADAPTIVEREPLACEMENTDIALOG_H

#include <QDialog>
#include "icon.h"

class QCheckBox;
class QFormLayout;
class QLabel;
class QPushButton;
class QRadioButton;
class QVBoxLayout;

class AdaptiveReplacementDialog : public QDialog
{
    Q_OBJECT
public:
    AdaptiveReplacementDialog(Icon *icon, const QPixmap &replacement, int densityCount,
                              const QList<Icon *> &legacy, QWidget *parent = nullptr);
    bool updateLegacy() const;
    AdaptiveBackground replacementBackground() const;
    MonochromeEdit monochromeEdit() const { return monochrome; }

private:
    void addAdaptiveControls(QFormLayout *details, const Icon *icon, const QPixmap &replacement,
                             QLabel *preview, QLabel *caption);
    void addLegacyControls(QVBoxLayout *layout, const QList<Icon *> &legacy);
    void addMonochromeControls(QVBoxLayout *layout, const Icon *icon, const QPixmap &replacement, QPushButton *apply);
    QCheckBox *legacyCheck = nullptr;
    QRadioButton *fullIcon = nullptr;
    AdaptiveBackground background;
    MonochromeEdit monochrome;
};

#endif
