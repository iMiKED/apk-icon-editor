#ifndef APKPACKER_H
#define APKPACKER_H

#include "apkfile.h"
#include "apkoutput.h"
#include <QProcess>
#include <QPointer>
#include <QTemporaryDir>
#include <QTimer>
#include <memory>

namespace Apk {

    class Packer : public QObject
    {
        Q_OBJECT

    public:
        explicit Packer(QObject *parent = 0);
        ~Packer() override;

        void pack(Apk::File *file, const QString &temp, const QString &destination);
        void cancel();

        void saveAppTitle(QString contents, QString title) const;
        void saveAppVersion(QString contents, QString code, QString name) const;
        bool saveStrings(QList<Apk::String> strings) const;

    private:
        enum Step { Build, Align, Sign, VerifySignature, VerifyAlignment };
        void runNext();
        void toolFinished(int code, QProcess::ExitStatus status);
        void writeNext();
        void fail(const QString &message, const QString &details);
        QString reset();
        bool removeMissingAndroidManifestAttributes(const QString &manifestPath, const QString &errorText) const;
        bool removeAndroidManifestAttributes(const QString &manifestPath, const QStringList &names, const QString &reason) const;

        Apk::File *apk = nullptr;
        QPointer<IconsModel> stagedIcons;
        File::IconCheckpoint checkpoint;
        QString outputPath, frameworks, packagePath, nextPath, stepName;
        QList<Step> steps;
        std::unique_ptr<QTemporaryDir> work;
        std::unique_ptr<OutputFile> output;
        QProcess process;
        QTimer writeTimer;
        bool cancelled = false;
        bool retriedMissingManifestAttributes = false;

    signals:
        void packed(Apk::File *apk, QString message) const;
        void loading(short percentage, QString text = QString()) const;
        void error(QString message, QString details = QString()) const;
    };
}

#endif // APKPACKER_H

