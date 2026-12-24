#ifndef APKUNPACKER_H
#define APKUNPACKER_H

#include "apkfile.h"
#include <QThread>
#include <functional>

namespace Apk {

    class Unpacker : public QObject
    {
        Q_OBJECT

    public:
        explicit Unpacker(QObject *parent = 0);
        ~Unpacker() override;
        static bool requestsSplitResources(const QDomElement &manifest, const QString &baseContentsPath);
        void unpack(QString filepath, QString destination, QString apktoolPath, QString frameworks, bool smali,
                    bool disabled = false);
        void loadDisabled(Apk::File *file);
        void preview(const Apk::File *file, ResourceConfiguration configuration, bool disabled);
        void cancel();

    private:
        void schedule(std::function<void()> work, std::function<void()> complete);
        void report(quint64 id, short progress, const QString &message);
        QThread *active = nullptr;
        std::function<void()> pending;
        quint64 generation = 0;

    signals:
        void unpacked(Apk::File *apk) const;
        void disabledLoaded() const;
        void previewReady(Apk::File::Prepared data) const;
        void loading(short percentage, QString text = QString()) const;
        void error(QString message, QString details = QString()) const;
    };
}

#endif // APKUNPACKER_H
