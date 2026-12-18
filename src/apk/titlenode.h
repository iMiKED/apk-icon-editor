#ifndef STRING_H
#define STRING_H

#include <QString>

class String {

public:
    String(const QString &filename, const QString &key, const QString &value);

    void setValue(const QString &value);
    QString getValue() const;
    QString getFilePath() const;
    bool wasModified() const;
    bool save() const;

private:
    QString filename;
    QString key;
    QString value;
    bool modified;
};

#endif // STRING_H
