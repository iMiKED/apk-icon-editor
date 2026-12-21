#ifndef PREVIEWMASK_H
#define PREVIEWMASK_H

#include <QDir>
#include <QImage>

class PreviewMasks
{
public:
    explicit PreviewMasks(const QDir &directory) : directory(directory) {}

    static QImage fromFile(const QString &filePath);
    static QImage fromData(const QByteArray &data);

    QStringList names() const;
    QString save(const QString &baseName, const QImage &image) const;
    QImage load(const QString &name) const;
    bool remove(const QString &name) const;

private:
    QDir directory;
};

#endif // PREVIEWMASK_H
