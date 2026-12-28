#ifndef PACKFILES_H
#define PACKFILES_H

#include <QByteArray>
#include <QMap>
#include <QStringList>

namespace Apk {

// One packing attempt, not the lifetime of the decoded project. Only remember
// metadata we touch; icon files have their own per-session history.
class PackFiles
{
public:
    enum Mode { Write, CheckOnly };
    PackFiles(Mode mode = Write) : mode(mode) {}
    bool checking() const { return mode == CheckOnly; }
    bool read(const QString &path, QByteArray &bytes) const;
    bool replace(const QString &path, const QByteArray &before, const QByteArray &after);
    QByteArray applied(const QString &path) const;
    bool recoverManifest(const QString &path) const;
    QString conflict() const;
    QStringList rollback() const;

private:
    Mode mode;
    struct Edit {
        QByteArray before;
        QByteArray after;
    };
    QMap<QString, Edit> edits;
};

}

#endif
