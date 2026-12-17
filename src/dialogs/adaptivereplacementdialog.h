#ifndef ADAPTIVEREPLACEMENTDIALOG_H
#define ADAPTIVEREPLACEMENTDIALOG_H

#include <QDialog>
#include "icon.h"

class QCheckBox;
class QVBoxLayout;

class AdaptiveReplacementDialog : public QDialog
{
    Q_OBJECT
public:
    AdaptiveReplacementDialog(Icon *icon, const QPixmap &replacement, int densityCount,
                              const QList<Icon *> &legacy, QWidget *parent = nullptr);
    bool updateLegacy() const;

private:
    void addLegacyControls(QVBoxLayout *layout, const QList<Icon *> &legacy);
    QCheckBox *legacyCheck = nullptr;
};

#endif
