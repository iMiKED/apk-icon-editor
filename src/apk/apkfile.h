#ifndef APKFILE_H
#define APKFILE_H

#include "apk.h"
#include "iconsmodel.h"
#include "manifestmodel.h"
#include "packfiles.h"
#include "titlesmodel.h"
#include "device.h"
#include "resourceref.h"
#include "resourceresolver.h"
#include <QDomDocument>
#include <QSet>
#include <memory>

namespace Apk {

    class File {

    public:
        explicit File(const QString &contentsPath, const QStringList &splitContentsPaths = QStringList());
        struct Preparation;
        using Prepared = std::shared_ptr<Preparation>;
        static Prepared prepare(const QString &path, const QStringList &splits, Qt::LayoutDirection direction,
                                bool disabled, ResourceConfiguration configuration = {});
        static std::unique_ptr<IconsModel> previewIcons(const Prepared &data);
        explicit File(Prepared data);
        ~File();

        struct PackCheckpoint {
            IconFiles::History files;
            QSet<QString> refs;
            PackFiles metadata;
        };
        bool saveIcons(QString *failedPath = nullptr, PackCheckpoint *checkpoint = nullptr);
        struct ResourceCheck {
            QStringList conflicts;
            int minimum;
            int target;
        };
        ResourceCheck checkResources();
        QString adaptiveSdkConflict() const;
        QString adaptiveSdkConflict(int minimum) const;
        bool stageVersion(PackFiles &files) { return manifest->stageVersion(files); }
        bool rollbackIcons(const PackCheckpoint &checkpoint, QString *failedPath);
        void acceptPack(const PackCheckpoint &checkpoint);
        void removeFiles();

        bool addIcon(Icon::Type type);
        bool removeIcon(Icon *icon);
        bool hasPendingDisabledLaunchers() const { return bool(pending); }
        Prepared disabledRequest() const;
        static void prepareDisabled(const Prepared &request);
        void applyDisabled(const Prepared &request);
        void loadDisabledLaunchers();

        QString getFilePath() const;
        QString getContentsPath() const;
        const QStringList &splitPaths() const { return splits; }
        const QStringList &resourceLocales() const { return locales; }
        QIcon getThumbnail() const;

        bool getApksigner() const;
        bool getSmali() const;
        bool getSign() const;
        bool getZipalign() const;
        bool getKeystore() const;

        QString getApktool() const;
        QString getFilePem() const;
        QString getFilePk8() const;
        QString getFileKeystore() const;
        QString getPassKeystore() const;
        QString getAlias() const;
        QString getPassAlias() const;

        void setFilePath(QString filePath);
        void setApksigner(bool value);
        void setSmali(bool value);
        void setSign(bool value);
        void setZipalign(bool value);        
        void setKeystore(bool value);

        void setApktool(QString path);
        void setFilePemPk8(QString pem, QString pk8);
        void setFileKeystore(QString filePath, QString alias, QString passKeystore, QString passAlias);

        IconsModel iconsModel;
        ManifestModel manifestModel;
        TitlesModel titlesModel;

    private:
        bool processIcons(PackFiles &metadata, QString *failedPath, PackCheckpoint *checkpoint);
        QString getIconPath(Icon::Type type);
        static void addPreparedIcons(const Prepared &data, IconsModel &model, OemIcon oem, QIcon *thumbnail);

        QString filePath;     ///< APK filename.
        QString contentsPath; ///< Path to APK contents directory.
        QStringList splits;
        QStringList locales;
        QSet<QString> appliedDrawableRefs;
        Prepared pending;

        QIcon thumbnail;
        std::unique_ptr<Manifest> manifest;

        bool isApksigner = false;
        bool isSmali = false;
        bool isSign = false;
        bool isZipalign = false;
        bool isKeystore = false;

        QString apktool;      ///< Path to Apktool.
        QString filePem;      ///< Path to PEM file.
        QString filePk8;      ///< Path to PK8 file.
        QString fileKeystore; ///< Path to KeyStore file.
        QString passKeystore; ///< KeyStore password.
        QString alias;        ///< KeyStore alias.
        QString passAlias;    ///< KeyStore alias password.
    };
}

#endif // APKFILE_H
