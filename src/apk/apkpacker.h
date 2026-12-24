#ifndef APKPACKER_H
#define APKPACKER_H

#include "apkfile.h"
#include "apkoutput.h"
#include <QProcess>
#include <QPointer>
#include <QTemporaryDir>
#include <QTimer>
#include <functional>
#include <memory>

namespace Apk {

    class Packer : public QObject
    {
        Q_OBJECT

    public:
        explicit Packer(QObject *parent = 0);
        ~Packer() override;

        static QString adaptiveSdkMessage(int minimum);
        struct Check {
            QStringList errors;
            QStringList warnings;
        };
        static Check preflight(File &file, const QString &temp, const QString &destination);
        using ConfirmCleanup = std::function<bool(const QString &warning)>;
        ConfirmCleanup confirmCleanup;
        void pack(Apk::File *file, const QString &temp, const QString &destination);
        void cancel();

    private:
        static QString zipalignPath();
        static QStringList compatibilityAttributes();
        static QStringList manifestAttributes(QDomDocument &doc, const QStringList &names, bool remove);
        static QString cleanupWarning(const QStringList &names);
        enum Step { Build, Align, Sign, VerifySignature, VerifyAlignment };
        void runNext();
        void toolFinished(int code, QProcess::ExitStatus status);
        void writeNext();
        void fail(const QString &message, const QString &details);
        QString reset();
        bool removeMissingAndroidManifestAttributes(const QString &errorText);
        bool cleanManifest(const QStringList &names, const QString &reason, bool requireMatch);
        QString finishManifestBuild();

        Apk::File *apk = nullptr;
        QPointer<IconsModel> staged;
        File::PackCheckpoint checkpoint;
        QString manifestPath, signatureDir;
        bool building = false;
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

