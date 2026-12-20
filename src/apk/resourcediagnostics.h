#ifndef RESOURCEDIAGNOSTICS_H
#define RESOURCEDIAGNOSTICS_H

#include <QList>
#include <QString>

// A snapshot from the worker. Translate only when opening the report, not when
// parsing the APK: the user can change languages without reopening the file.
struct ResourceDiagnostics
{
    enum Reason {
        Selected, Alternative, Separate, OtherFormat, OtherMode, NewerApi,
        NeedsApi26, PreferMode, OtherLocale, PreferLocale, OtherDirection, PreferDirection,
        Inherited, Resolved, Unresolved, Cycle, NoMatch
    };
    struct Entry {
        Reason reason;
        QString reference;
        QString source;
        int score = -1;
    };

    QList<Entry> entries;
    bool truncated = false;
    void add(Reason reason, const QString &reference, const QString &source, int score = -1);
    void append(const ResourceDiagnostics &other);
};

#endif // RESOURCEDIAGNOSTICS_H
