#include "apkoutput.h"
#include <QFileInfo>
#include <QtEndian>
#include <cstring>

namespace {

// Catch missing, empty and truncated tool output even if signing and alignment
// are disabled. This is a ZIP envelope check, not signature verification.
bool hasZipEnvelope(QFile &file)
{
    constexpr int endSize = 22;
    constexpr int maxComment = 65535;
    if (file.peek(4) != "PK\x03\x04" || !file.seek(qMax<qint64>(0, file.size() - endSize - maxComment)))
        return false;
    const QByteArray tail = file.read(endSize + maxComment);
    for (qsizetype i = tail.size() - endSize; i >= 0; --i) {
        if (tail[i] != 'P' || std::memcmp(tail.constData() + i, "PK\x05\x06", 4) != 0) continue;
        const char *end = tail.constData() + i;
        const auto length = qFromLittleEndian<quint16>(end + 20);
        if (i + endSize + length != tail.size()) continue;
        const auto entries = qFromLittleEndian<quint16>(end + 10);
        const auto size = qFromLittleEndian<quint32>(end + 12);
        const auto offset = qFromLittleEndian<quint32>(end + 16);
        const qint64 endOffset = file.size() - endSize - length;
        if (entries && size >= 46 && qint64(offset) + size <= endOffset
                && file.seek(offset) && file.read(4) == "PK\x01\x02")
            return file.seek(0);
    }
    return false;
}

}

bool Apk::OutputFile::isPackage(const QString &path)
{
    QFile file(path);
    return QFileInfo(path).isFile() && file.open(QIODevice::ReadOnly) && hasZipEnvelope(file);
}

Apk::OutputFile::OutputFile(const QString &inputPath, const QString &outputPath)
    : input(inputPath), output(outputPath)
{
    output.setDirectWriteFallback(false);
}

Apk::OutputFile::Result Apk::OutputFile::writeNext()
{
    if (remaining < 0) {
        if (!input.open(QIODevice::ReadOnly) || !hasZipEnvelope(input)) {
            error = input.fileName();
            return Failed;
        }
        remaining = input.size();
        const QFileInfo target(output.fileName());
        if (target.isSymLink() || (target.exists() && !target.isFile())) {
            error = output.fileName();
            return Failed;
        }
        if (!output.open(QIODevice::WriteOnly)) {
            error = output.errorString();
            return Failed;
        }
    }

    const auto count = qMin<qint64>(remaining, 1024 * 1024);
    const QByteArray bytes = input.read(count);
    if (bytes.size() != count || input.error() != QFileDevice::NoError) {
        error = input.fileName() + ": " + input.errorString();
        return Failed;
    }
    if (output.write(bytes) != count) {
        error = output.errorString();
        return Failed;
    }
    remaining -= count;
    if (remaining > 0) return More;
    if (input.size() != input.pos()) {
        error = input.fileName();
        return Failed;
    }
    if (!output.commit()) {
        error = output.errorString();
        return Failed;
    }
    return Saved;
}
