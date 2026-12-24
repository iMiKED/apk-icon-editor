#ifndef STRING_H
#define STRING_H

#include <QString>

namespace Apk { class PackFiles; }

class String {

public:
    String(const QString &filename, const QString &key, const QString &value);

    void setValue(const QString &value);
    QString getValue() const;
    QString original() const { return savedValue; }
    QString resource() const { return "@string/" + key; }
    QString getFilePath() const;
    bool wasModified() const;
    bool stage(Apk::PackFiles &files) const;
    void accept() { savedValue = value; }

private:
    QString filename;
    QString key;
    QString value;
    QString savedValue;
};

#endif // STRING_H
