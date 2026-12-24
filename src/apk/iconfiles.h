#ifndef ICONFILES_H
#define ICONFILES_H

#include <QByteArray>
#include <QMap>
#include <QPixmap>
#include <QSet>
#include <functional>

class Icon;

// One save attempt. History belongs to the open APK, not to the exported APK.
class IconFiles
{
public:
    struct Edit {
        QByteArray original;
        QByteArray applied;
        bool generated;
        bool removed = false;
    };
    using History = QMap<QString, Edit>;

    IconFiles(History &history, QString *failedPath) : history(history), failedPath(failedPath) {}
    bool stageImage(const QString &path, const QPixmap &image, bool generated);
    bool stageRemoval(const QString &path, const QByteArray &expected);
    bool stageXml(const Icon &icon, bool writeForeground);
    bool stageDay(const Icon &icon);
    bool commit(const std::function<bool()> &saveManifest);
    bool restore(const History &previous, const std::function<bool()> &restoreManifest);
    bool fail(const QString &path);

private:
    bool prepare(const QString &path, bool generated);
    History &history;
    History pending;
    QMap<QString, int> widths;
    QSet<QString> stagedDays;
    QString *failedPath;
};

#endif // ICONFILES_H
