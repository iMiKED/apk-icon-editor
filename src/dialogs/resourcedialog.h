#ifndef RESOURCEDIALOG_H
#define RESOURCEDIALOG_H

#include <QDialog>
#include "resourcediagnostics.h"

class Icon;

class ResourceDialog : public QDialog
{
    Q_OBJECT
public:
    ResourceDialog(const Icon *icon, const ResourceDiagnostics &issues, const QString &configuration, QWidget *parent);

private:
    static QString reasonText(ResourceDiagnostics::Reason reason);
};

#endif // RESOURCEDIALOG_H
