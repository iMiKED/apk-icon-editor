#ifndef APKOUTPUT_H
#define APKOUTPUT_H

#include <QFile>
#include <QSaveFile>

namespace Apk {

// Keep the destination untouched until the final chunk has been committed.
class OutputFile
{
public:
    enum Result { More, Saved, Failed };

    OutputFile(const QString &inputPath, const QString &outputPath);
    Result writeNext();
    QString errorString() const { return error; }

    static bool isPackage(const QString &path);

private:
    QFile input;
    QSaveFile output;
    qint64 remaining = -1;
    QString error;
};

}

#endif // APKOUTPUT_H
