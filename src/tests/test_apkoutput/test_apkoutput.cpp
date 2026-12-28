#include "apkpacker.h"
#include "apkunpacker.h"
#include <QPainter>
#include <QtEndian>
#include <QtTest>

namespace {

QByteArray sampleZip()
{
    // Small ZIP containing only AndroidManifest.xml with <manifest/>.
    return QByteArray::fromBase64(
        "UEsDBBQAAAAIAAGJkl3tN8mLEwAAAAsAAAATAAAAQW5kcm9pZE1hbmlmZXN0LnhtbLLJTczLTEstLtG3AwAAAP//"
        "AwBQSwECFAAUAAAACAABiZJd7TfJixMAAAALAAAAEwAAAAAAAAAAAAAAAAAAAAAAQW5kcm9pZE1hbmlmZXN0Lnht"
        "bFBLBQYAAAAAAQABAEEAAABEAAAAAAA=");
}

bool writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(bytes) == bytes.size() && file.flush();
}

QByteArray readFile(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

}

class TestApkOutput : public QObject
{
    Q_OBJECT
    using Mode = ResourceConfiguration::Mode;

private slots:
    void preflightChecksOnlySelectedTools()
    {
        QTemporaryDir dir;
        const auto root = dir.filePath("decoded");
        QVERIFY(QDir().mkpath(root));
        QVERIFY(writeFile(root + "/AndroidManifest.xml", "<manifest><application/></manifest>"));
        QVERIFY(writeFile(root + "/apktool.yml", "sdkInfo:\n  minSdkVersion: 26\n  targetSdkVersion: 35\n"));
        Apk::File file(root);
        file.setApktool(dir.filePath("missing.jar"));
        file.setFileKeystore(dir.filePath("private-name.jks"), "test-alias", "store-token", "key-token");
        file.setKeystore(true);
        const auto output = dir.filePath("test.apk");
        const auto check = [&]() { return Apk::Packer::preflight(file, dir.path(), output); };
        auto result = check();
        QVERIFY(result.errors.join(' ').contains("Apktool"));
        QVERIFY(!result.errors.join(' ').contains("KeyStore"));
        QVERIFY(result.warnings.isEmpty());
        file.setSign(true);
        result = check();
        const auto messages = (result.errors + result.warnings).join(' ');
        QVERIFY(messages.contains("KeyStore"));
        QVERIFY(messages.contains("apksigner"));
        for (const auto *value : {"private-name", "test-alias", "store-token", "key-token", "PEM", "PK8"})
            QVERIFY(!messages.contains(value));
        file.setApksigner(true);
        file.setKeystore(false);
        file.setFilePemPk8(dir.filePath("missing.pem"), dir.filePath("empty.pk8"));
        QVERIFY(writeFile(file.getFilePk8(), ""));
        const auto pem = check().errors.join(' ');
        QVERIFY(pem.contains("PEM") && pem.contains("PK8") && !pem.contains("KeyStore"));
        QVERIFY(!QFile::exists(output));
    }

    void preflightPreservesPendingChanges()
    {
        QTemporaryDir dir;
        const auto root = dir.filePath("decoded");
        const auto xml = root + "/AndroidManifest.xml";
        const auto yml = root + "/apktool.yml";
        const auto title = root + "/res/values/strings.xml";
        const auto target = dir.filePath("result.apk");
        const QByteArray manifest = "<manifest xmlns:android='http://schemas.android.com/apk/res/android'>"
                "<application android:label='@string/app' android:zygotePreloadNativeLib='abc'>"
                "<service android:nativeService='true'/><service android:nativeService='true'/>"
                "<meta-data android:name='com.android.vending.splits' android:resource='@xml/splits0'/>"
                "</application></manifest>";
        const QByteArray data = "sdkInfo:\n  minSdkVersion: 26\n  targetSdkVersion: 35\n";
        const QByteArray original = "<resources><string name='app'>Test</string></resources>";
        QVERIFY(QDir().mkpath(root + "/res/values"));
        QVERIFY(QDir().mkpath(root + "/res/xml"));
        const auto splits = root + "/res/xml/splits0.xml";
        QVERIFY(writeFile(splits, "<splits><entry split=''/></splits>"));
        QVERIFY(writeFile(xml, manifest));
        QVERIFY(writeFile(yml, data));
        QVERIFY(writeFile(title, original));
        QVERIFY(writeFile(target, "previous"));
        Apk::File file(root);
        file.setApktool(qEnvironmentVariable("APKTOOL_JAR", xml));
        auto &model = file.manifestModel;
        const auto min = model.index(ManifestModel::MinimumSdk, 0);
        file.titlesModel.applyToAll("Reborn & Co");
        QVERIFY(model.setData(min, 27));
        const auto check = [&]() { return Apk::Packer::preflight(file, dir.path(), target); };
        auto result = check();
        if (Apk::whichJava(JRE)) QVERIFY2(result.errors.isEmpty(), qPrintable(result.errors.join(' ')));
        QCOMPARE(result.warnings.size(), 1);
        QCOMPARE(result.warnings.first().count("android:nativeService"), 1);
        QVERIFY(result.warnings.first().contains("android:zygotePreloadNativeLib"));
        QCOMPARE(readFile(xml), manifest);
        QCOMPARE(readFile(title), original);
        QCOMPARE(readFile(yml), data);
        QCOMPARE(readFile(target), "previous");
        QVERIFY(file.titlesModel.title(0).wasModified());
        QCOMPARE(model.savedValue(ManifestModel::MinimumSdk).toInt(), 26);
        QCOMPARE(min.data().toInt(), 27);
        QVERIFY(writeFile(splits, "<splits><entry split='config.mdpi'/></splits>"));
        QCOMPARE(check().warnings.size(), 2);

        // The user edits the minimum in Properties and the target on disk.
        QVERIFY(writeFile(yml, QByteArray(data).replace("35", "26")));
        const auto mixed = check().errors.join(' ');
        QVERIFY(mixed.contains("26") && mixed.contains("27"));
        QCOMPARE(model.index(ManifestModel::TargetSdk, 0).data().toInt(), 35);
        QCOMPARE(readFile(yml), QByteArray(data).replace("35", "26"));

        QVERIFY(model.setData(min, 36));
        QVERIFY(writeFile(xml + ".orig", "unrelated"));
        QVERIFY(writeFile(title, QByteArray(original).replace("Test", "external")));
        QVERIFY(writeFile(yml, QByteArray(data).replace("26", "25")));
        const auto errors = check().errors.join(' ');
        for (const auto *value : {"36", "35", "AndroidManifest.xml.orig", "strings.xml", "apktool.yml"})
            QVERIFY2(errors.contains(value), qPrintable(errors));
        QCOMPARE(readFile(xml + ".orig"), "unrelated");
        QCOMPARE(readFile(xml), manifest);
        QVERIFY(readFile(title).contains("external"));
        QVERIFY(readFile(yml).contains("25"));
        QCOMPARE(readFile(target), "previous");
        const auto inside = Apk::Packer::preflight(file, dir.path(), root + "/unsafe.apk");
        QVERIFY(inside.errors.join(' ').contains("outside"));
        const auto invalid = Apk::Packer::preflight(file, target, dir.filePath("missing/out.apk"));
        QVERIFY(invalid.errors.join(' ').contains("out.apk"));
        QVERIFY(invalid.errors.join(' ').contains("result.apk"));
        QVERIFY(!QFile::exists(root + "/unsafe.apk"));
        QCOMPARE(readFile(target), "previous");
    }

    void createAndReplace()
    {
        QTemporaryDir dir;
        const QString source = dir.filePath("staged.apk");
        const QString target = dir.filePath("new app.apk");
        for (const QByteArray &comment : {QByteArray(), QByteArray(65535, 'a')}) {
            QByteArray zip = sampleZip();
            qToLittleEndian<quint16>(comment.size(), zip.data() + zip.size() - 2);
            zip.append(comment);
            QVERIFY(writeFile(source, zip));
            Apk::OutputFile output(source, target);
            QCOMPARE(output.writeNext(), Apk::OutputFile::Saved);
            QCOMPARE(readFile(target), zip);
        }
    }

    void rejectBadInput()
    {
        QTemporaryDir dir;
        const QString source = dir.filePath("staged.apk");
        const QString target = dir.filePath("result.apk");
        QVERIFY(writeFile(target, "previous"));
        auto noDirectory = sampleZip();
        noDirectory.remove(noDirectory.indexOf("PK\x01\x02"), 65);
        for (const QByteArray &bad : {QByteArray(), QByteArray(""), QByteArray("not an APK"), noDirectory,
                                      sampleZip().chopped(1), sampleZip() + "unclaimed bytes"}) {
            if (!bad.isNull()) QVERIFY(writeFile(source, bad));
            QVERIFY(!Apk::OutputFile::isPackage(source));
            Apk::OutputFile output(source, target);
            QCOMPARE(output.writeNext(), Apk::OutputFile::Failed);
            QCOMPARE(readFile(target), "previous");
        }
    }

    void invalidDestination()
    {
        QTemporaryDir dir;
        const QString source = dir.filePath("staged.apk");
        QVERIFY(writeFile(source, sampleZip()));
        for (const auto &target : {dir.path(), dir.filePath("missing/output.apk")}) {
            Apk::OutputFile output(source, target);
            QCOMPARE(output.writeNext(), Apk::OutputFile::Failed);
            QVERIFY(!output.errorString().isEmpty());
        }
        QCOMPARE(readFile(source), sampleZip());
    }

    void interruptedCopy()
    {
        QTemporaryDir dir;
        const QString source = dir.filePath("staged.apk");
        const QString target = dir.filePath("result.apk");
        QVERIFY(writeFile(target, "previous"));
        QByteArray zip = sampleZip();
        zip.insert(zip.indexOf("PK\x01\x02"), QByteArray(2 * 1024 * 1024, 'x'));
        qToLittleEndian<quint32>(zip.indexOf("PK\x01\x02"), zip.data() + zip.size() - 6);
        QVERIFY(writeFile(source, zip));
        {
            Apk::OutputFile output(source, target);
            QCOMPARE(output.writeNext(), Apk::OutputFile::More);
            QCOMPARE(readFile(target), "previous");
            // Cancelling the task drops the uncommitted output.
        }
        QCOMPARE(readFile(target), "previous");
        {
            Apk::OutputFile output(source, target);
            QCOMPARE(output.writeNext(), Apk::OutputFile::More);
            QVERIFY(QFile::resize(source, 0));
            QCOMPARE(output.writeNext(), Apk::OutputFile::Failed);
        }
        QCOMPARE(readFile(target), "previous");
        QCOMPARE(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).size(), 2);
        QVERIFY(writeFile(source, zip));
        Apk::OutputFile retry(source, target);
        QCOMPARE(retry.writeNext(), Apk::OutputFile::More);
        QCOMPARE(retry.writeNext(), Apk::OutputFile::More);
        QCOMPARE(retry.writeNext(), Apk::OutputFile::Saved);
        QCOMPARE(readFile(target), zip);
    }

    void titleWriteFailure()
    {
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath("res/values")));
        const QString path = dir.filePath("res/values/strings.xml");
        QVERIFY(writeFile(dir.filePath("AndroidManifest.xml"),
            "<manifest><application label=\"@string/app\"/></manifest>"));
        QVERIFY(writeFile(path, "<resources><string name=\"app\">Title</string><string name=\"other\">Other</string></resources>"));
        Apk::File file(dir.path());
        auto &titles = file.titlesModel;
        QCOMPARE(titles.rowCount(), 1);
        QCOMPARE(titles.index(0, 0).data().toString(), "Title");
        titles.applyToAll("Reborn & Co");
        QVERIFY(QFile::rename(path, path + ".bak"));
        QVERIFY(QDir().mkdir(path));
        QString failed;
        Apk::PackFiles files;
        QVERIFY(!titles.stage(files, &failed));
        QCOMPARE(failed, path);
        QVERIFY(QDir().rmdir(path));
        QVERIFY(QFile::rename(path + ".bak", path));
        QVERIFY(titles.stage(files, &failed));
        QVERIFY(readFile(path).contains("Reborn &amp; Co"));
        QVERIFY(readFile(path).contains(">Other</string>"));
    }

    void metadataRollback()
    {
        QTemporaryDir dir;
        const auto xml = dir.filePath("AndroidManifest.xml");
        const auto yml = dir.filePath("apktool.yml");
        const auto name = dir.filePath("res/values/strings.xml");
        const auto other = dir.filePath("res/values-fr/strings.xml");
        const auto signature = dir.filePath("META-INF/old.SF");
        const auto target = dir.filePath("result.apk");
        const QByteArray manifest = "<manifest xmlns:android='http://schemas.android.com/apk/res/android'>\r\n"
            "<application android:label='@string/app' android:zygotePreloadNativeLib='abc'>"
            "<service android:nativeService='true'/></application>\r\n</manifest>";
        const QByteArray yaml = "sdkInfo:\r\n  minSdkVersion: '21'\r\n  targetSdkVersion: 31\r\n"
                                "versionInfo:\r\n  versionCode: '18'\r\n  versionName: '0.1'\r\n";
        const QByteArray title = "<resources><string name='app'>Test</string></resources>";
        for (const auto &path : {name, other, signature}) QVERIFY(QDir().mkpath(QFileInfo(path).path()));
        QVERIFY(writeFile(signature, "old"));
        QVERIFY(writeFile(target, "previous"));
        QVERIFY(writeFile(xml, manifest));
        QVERIFY(writeFile(yml, yaml));
        QVERIFY(writeFile(name, title));
        QVERIFY(writeFile(other, title));
        Apk::File file(dir.path());
        file.setSign(false);
        file.setZipalign(false);
        auto &model = file.manifestModel;
        QCOMPARE(file.titlesModel.rowCount(), 2);
        file.titlesModel.applyToAll("Reborn & Co");
        QVERIFY(model.setData(model.index(ManifestModel::ApplicationLabel, 0), "Updated"));
        QVERIFY(model.setData(model.index(ManifestModel::VersionName, 0), "dev's: #2"));
        QVERIFY(model.setData(model.index(ManifestModel::VersionCode, 0), 999));
        QVERIFY(model.setData(model.index(ManifestModel::MinimumSdk, 0), 27));
        QVERIFY(model.setData(model.index(ManifestModel::TargetSdk, 0), 35));
        QCOMPARE(readFile(xml), manifest);
        QCOMPARE(readFile(yml), yaml);
        QCOMPARE(readFile(name), title);
        const auto updated = yaml + "extra: keep\r\n";
        QVERIFY(writeFile(yml, updated));
        Apk::Packer packer;
        QSignalSpy errors(&packer, &Apk::Packer::error);
        QSignalSpy saved(&packer, &Apk::Packer::packed);
        int attempts = 0;
        connect(&packer, &Apk::Packer::loading, this, [&](short stage) {
            if (stage != 40) return;
            ++attempts;
            const auto body = readFile(xml);
            QVERIFY(body.contains("Updated"));
            QVERIFY(!body.contains("nativeService") && !body.contains("zygotePreloadNativeLib"));
            const auto data = readFile(yml);
            QVERIFY(data.contains("versionName: 'dev''s: #2'\r\n"));
            QVERIFY(data.contains("versionCode: '999'\r\n") && data.contains("extra: keep"));
            QVERIFY(data.contains("minSdkVersion: '27'") && data.contains("targetSdkVersion: 35"));
            QVERIFY(readFile(name).contains("Reborn &amp; Co"));
            QVERIFY(readFile(other).contains("Reborn &amp; Co"));
            QVERIFY(!QFile::exists(signature));
            if (attempts == 2) QVERIFY(writeFile(name, "outside change"));
            packer.cancel();
        });
        for (int i = 1; i <= 2; ++i) {
            packer.pack(&file, dir.path(), target);
            QCOMPARE(attempts, i);
            QCOMPARE(errors.size(), i - 1);
            QVERIFY(saved.isEmpty());
            QCOMPARE(readFile(xml), manifest);
            QCOMPARE(readFile(yml), updated);
            QCOMPARE(readFile(name), i == 1 ? title : QByteArray("outside change"));
            QCOMPARE(readFile(other), title);
            QCOMPARE(readFile(signature), "old");
            QCOMPARE(readFile(target), "previous");
            QCOMPARE(model.data(model.index(ManifestModel::ApplicationLabel, 0)).toString(), "Updated");
            QCOMPARE(model.data(model.index(ManifestModel::VersionCode, 0)).toInt(), 999);
            QCOMPARE(file.titlesModel.index(0, 0).data().toString(), "Reborn & Co");
        }
        QVERIFY(errors.last().last().toString().contains("strings.xml"));

        // A conflict in the second locale must undo the first locale as well.
        const auto second = dir.filePath("res/" + file.titlesModel.index(1, TitlesModel::Path).data().toString());
        QVERIFY(second == name || second == other);
        const auto first = second == name ? other : name;
        QVERIFY(writeFile(first, title));
        const auto foreign = QByteArray(title).replace("Test", "external");
        QVERIFY(writeFile(second, foreign));
        packer.pack(&file, dir.path(), target);
        QCOMPARE(errors.size(), 2);
        QCOMPARE(attempts, 2);
        QCOMPARE(readFile(first), title);
        QCOMPARE(readFile(second), foreign);
        QCOMPARE(readFile(xml), manifest);
        QCOMPARE(readFile(yml), updated);
        QCOMPARE(readFile(signature), "old");
        QVERIFY(writeFile(second, title));
        const auto competing = QByteArray(yaml).replace("'18'", "'19'");
        QVERIFY(writeFile(yml, competing));
        packer.pack(&file, dir.path(), target);
        QCOMPARE(errors.size(), 3);
        QVERIFY(errors.last().last().toString().contains("apktool.yml"));
        QCOMPARE(readFile(yml), competing);
        QCOMPARE(readFile(xml), manifest);
        QCOMPARE(readFile(signature), "old");
    }

    void preserveExternalSdkAcrossPacks()
    {
        QTemporaryDir dir;
        const auto xml = dir.filePath("AndroidManifest.xml");
        const auto yml = dir.filePath("apktool.yml");
        const QByteArray yaml = "sdkInfo:\n  targetSdkVersion: 33\nversionInfo:\n  versionName: '1.0'\n";
        QVERIFY(writeFile(xml, "<manifest><application/></manifest>"));
        QVERIFY(writeFile(yml, yaml));
        Apk::File file(dir.path());
        auto &model = file.manifestModel;
        const auto version = model.index(ManifestModel::VersionName, 0);
        const auto sdk = model.index(ManifestModel::TargetSdk, 0);
        QCOMPARE(sdk.data().toInt(), 33);
        QVERIFY(model.setData(version, "2.0"));
        QVERIFY(writeFile(yml, QByteArray(yaml).replace("33", "35")));
        Apk::File::PackCheckpoint first;
        QVERIFY(file.stageVersion(first.metadata));
        file.acceptPack(first);
        QCOMPARE(sdk.data().toInt(), 35);
        QCOMPARE(version.data().toString(), "2.0");
        const auto accepted = readFile(yml);
        QVERIFY(accepted.contains("targetSdkVersion: 35"));
        QVERIFY(model.setData(version, "3.0"));
        Apk::File::PackCheckpoint retry;
        QVERIFY(file.stageVersion(retry.metadata));
        QCOMPARE(readFile(yml), QByteArray(accepted).replace("2.0", "3.0"));
        QVERIFY(retry.metadata.rollback().isEmpty());
        QCOMPARE(readFile(yml), accepted);
    }

    void disabledIconReadsSavedBitmap()
    {
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath("res/drawable")));
        QVERIFY(writeFile(dir.filePath("AndroidManifest.xml"),
            "<manifest><application icon=\"@drawable/main\">"
            "<activity name=\".Winter\" enabled=\"false\" icon=\"@drawable/winter\">"
            "<intent-filter><action name=\"android.intent.action.MAIN\"/>"
            "<category name=\"android.intent.category.LAUNCHER\"/></intent-filter>"
            "</activity></application></manifest>"));
        QVERIFY(writeFile(dir.filePath("res/drawable/winter.xml"),
            "<bitmap xmlns:android=\"http://schemas.android.com/apk/res/android\" android:src=\"@drawable/main\"/>"));
        QPixmap icon(48, 48);
        icon.fill(Qt::red);
        QVERIFY(icon.save(dir.filePath("res/drawable/main.png")));
        Apk::File file(dir.path());
        QCOMPARE(file.iconsModel.rowCount(), 1);
        QVERIFY(file.hasPendingDisabledLaunchers());
        icon.fill(Qt::blue);
        QVERIFY(file.iconsModel.first()->replace(icon));
        QVERIFY(file.saveIcons());
        file.loadDisabledLaunchers();
        QVERIFY(file.iconsModel.last()->isDisabledLauncher());
        QCOMPARE(file.iconsModel.last()->getPixmap().toImage().pixelColor(0, 0), QColor(Qt::blue));
    }

    void resourcePreviewAfterCancel()
    {
        QTemporaryDir base, split;
        QVERIFY(QDir().mkpath(base.filePath("res/drawable-mdpi")));
        QVERIFY(QDir().mkpath(split.filePath("res/drawable-night-mdpi-v31")));
        QVERIFY(writeFile(base.filePath("AndroidManifest.xml"),
            "<manifest xmlns:android='http://schemas.android.com/apk/res/android' package='test'>"
            "<application android:icon='@drawable/main'/></manifest>"));
        QImage icon(48, 48, QImage::Format_ARGB32);
        icon.fill(Qt::red);
        QVERIFY(icon.save(base.filePath("res/drawable-mdpi/main.png")));
        icon.fill(Qt::blue);
        QVERIFY(icon.save(split.filePath("res/drawable-night-mdpi-v31/main.png")));
        QVERIFY(QDir().mkpath(split.filePath("res/drawable-ar-ldrtl-mdpi")));
        icon.fill(Qt::yellow);
        QVERIFY(icon.save(split.filePath("res/drawable-ar-ldrtl-mdpi/main.png")));

        Apk::File file(base.path(), {split.path()});
        QCOMPARE(file.resourceLocales(), QStringList{"ar"});
        auto *editor = file.iconsModel.first();
        QVERIFY(editor);
        Apk::Unpacker unpacker;
        int completed = 0;
        std::unique_ptr<IconsModel> preview;
        connect(&unpacker, &Apk::Unpacker::previewReady, this, [&](Apk::File::Prepared data) {
            preview = Apk::File::previewIcons(data);
            ++completed;
        });
        unpacker.preview(&file, {31, Mode::Day}, false);
        unpacker.cancel();
        unpacker.preview(&file, {30, Mode::Night}, false);
        unpacker.preview(&file, {31, Mode::Night}, false);
        QTRY_COMPARE(completed, 1);
        QCOMPARE(preview->rowCount(), 1);
        QCOMPARE(preview->first()->thread(), qApp->thread());
        QVERIFY(preview->first()->isReadOnly());
        QCOMPARE(preview->first()->getPixmap().toImage().pixelColor(0, 0), QColor(Qt::blue));
        unpacker.preview(&file, {0, Mode::Default, "ar"}, false);
        QTRY_COMPARE(completed, 2);
        QCOMPARE(preview->rowCount(), 1);
        QVERIFY(preview->first()->isReadOnly());
        QCOMPARE(preview->first()->getPixmap().toImage().pixelColor(0, 0), QColor(Qt::yellow));
        unpacker.preview(&file, {0, Mode::Night}, false);
        QTRY_COMPARE(completed, 3);
        QCOMPARE(preview->first()->getPixmap().toImage().pixelColor(0, 0), QColor(Qt::blue));
        QCOMPARE(editor, file.iconsModel.first());
        QCOMPARE(editor->getPixmap().toImage().pixelColor(0, 0), QColor(Qt::red));
        QVERIFY(!editor->isReadOnly());
    }

    void disabledLaunchersAfterCancel()
    {
        QTemporaryDir dir;
        QVERIFY(QDir().mkpath(dir.filePath("res/drawable-mdpi")));
        const QByteArray manifest =
            "<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\" package=\"test\">"
            "<application android:icon=\"@drawable/main\" android:label=\"@string/app\">"
            "<activity android:name=\".Winter\" android:enabled=\"false\" android:icon=\"@drawable/winter\">"
            "<intent-filter>"
            "<action android:name=\"android.intent.action.MAIN\"/>"
            "<category android:name=\"android.intent.category.LAUNCHER\"/>"
            "</intent-filter>"
            "</activity>"
            "</application>"
            "</manifest>";
        QVERIFY(writeFile(dir.filePath("AndroidManifest.xml"), manifest));
        QImage icon(48, 48, QImage::Format_ARGB32);
        icon.fill(Qt::red);
        QVERIFY(icon.save(dir.filePath("res/drawable-mdpi/main.png")));
        icon.fill(Qt::blue);
        QVERIFY(icon.save(dir.filePath("res/drawable-mdpi/winter.png")));

        Apk::File file(dir.path());
        QCOMPARE(file.iconsModel.rowCount(), 1);
        const QPersistentModelIndex current = file.iconsModel.index(0, 0);
        QVERIFY(file.hasPendingDisabledLaunchers());
        Apk::Unpacker unpacker;
        QSignalSpy finished(&unpacker, &Apk::Unpacker::disabledLoaded);
        unpacker.loadDisabled(&file);
        unpacker.cancel();
        QCOMPARE(file.iconsModel.rowCount(), 1);
        QVERIFY(file.hasPendingDisabledLaunchers());
        unpacker.loadDisabled(&file);
        QTRY_COMPARE(finished.count(), 1);
        QVERIFY(!file.hasPendingDisabledLaunchers());
        QCOMPARE(current, file.iconsModel.index(0, 0));
        QCOMPARE(file.iconsModel.rowCount(), 2);
        auto *winter = static_cast<Icon *>(file.iconsModel.index(1, 0).internalPointer());
        QCOMPARE(winter->thread(), qApp->thread());
        QVERIFY(winter->isDisabledLauncher());
        QCOMPARE(winter->getPixmap().toImage().pixelColor(0, 0), QColor(Qt::blue));

        Apk::File eager(Apk::File::prepare(dir.path(), {}, Qt::LeftToRight, true));
        QVERIFY(!eager.hasPendingDisabledLaunchers());
        QCOMPARE(eager.iconsModel.rowCount(), file.iconsModel.rowCount());
    }

    void cancelAndReopen_data()
    {
        QTest::addColumn<QString>("input");
        QTest::addColumn<int>("cancelAt");
        QTest::newRow("building icons") << qEnvironmentVariable("PACK_TEST_APK") << 84;
        QTest::newRow("checking splits") << qEnvironmentVariable("SPLIT_TEST_APK") << 72;
    }

    void cancelAndReopen()
    {
        QFETCH(QString, input);
        QFETCH(int, cancelAt);
        const auto jar = qEnvironmentVariable("APKTOOL_JAR");
        const auto next = qEnvironmentVariable("PACK_TEST_APK");
        if (input.isEmpty() || jar.isEmpty() || next.isEmpty())
            QSKIP("Set APKTOOL_JAR, PACK_TEST_APK and optionally SPLIT_TEST_APK");
        QTemporaryDir dir;
        const auto other = dir.filePath("second.apk");
        QVERIFY(QFile::copy(next, other));
        const auto root = dir.filePath("apk");
        const auto frameworks = dir.filePath("framework");
        Apk::Unpacker unpacker;
        QSignalSpy errors(&unpacker, &Apk::Unpacker::error);
        std::unique_ptr<Apk::File> result;
        bool restarted = false;
        int completions = 0;
        connect(&unpacker, &Apk::Unpacker::unpacked, this, [&](Apk::File *file) {
            ++completions;
            result.reset(file);
        });
        connect(&unpacker, &Apk::Unpacker::loading, this, [&](short stage) {
            if (stage != cancelAt || restarted) return;
            restarted = true;
            unpacker.cancel();
            unpacker.unpack(dir.filePath("superseded.apk"), root, jar, frameworks, false);
            unpacker.unpack(other, root, jar, frameworks, false);
        });
        unpacker.unpack(input, root, jar, frameworks, false);
        QTRY_VERIFY_WITH_TIMEOUT(result || !errors.isEmpty(), 120000);
        QVERIFY(errors.isEmpty());
        QVERIFY(restarted);
        QCOMPARE(completions, 1);
        QCOMPARE(result->getFilePath(), other);
        QCOMPARE(result->iconsModel.thread(), qApp->thread());
        QVERIFY(result->iconsModel.rowCount() > 0);
    }

    void cancelRestoresLauncherBindings()
    {
        QTemporaryDir dir;
        const auto manifest = dir.filePath("AndroidManifest.xml");
        const auto xml = dir.filePath("res/drawable/main.xml");
        QVERIFY(QDir().mkpath(QFileInfo(xml).path()));
        QVERIFY(writeFile(manifest, "<manifest xmlns:android='http://schemas.android.com/apk/res/android'>"
                                    "<application android:icon='@drawable/main'/></manifest>"));
        QVERIFY(writeFile(xml, "<shape xmlns:android='http://schemas.android.com/apk/res/android'>"
                               "<solid android:color='#ffff0000'/></shape>"));
        Apk::File file(dir.path());
        auto *icon = file.iconsModel.first();
        QVERIFY(icon && icon->isXmlDrawableIcon());
        const auto before = readFile(manifest);
        QVERIFY(file.manifestModel.setData(file.manifestModel.index(ManifestModel::ApplicationLabel, 0), "New"));
        QPixmap imported(192, 192);
        imported.fill(Qt::blue);
        QVERIFY(file.iconsModel.replaceDrawable(icon, imported));
        const auto check = Apk::Packer::preflight(file, dir.path(), dir.filePath("unused.apk"));
        QCOMPARE(check.warnings.size(), 1);
        QVERIFY(check.warnings.first().contains("@drawable/main"));
        QCOMPARE(readFile(manifest), before);
        Apk::Packer packer;
        QSignalSpy errors(&packer, &Apk::Packer::error);
        int attempts = 0;
        connect(&packer, &Apk::Packer::loading, this, [&](short stage) {
            if (stage != 30) return;
            ++attempts;
            QVERIFY(readFile(manifest).contains(icon->drawableReplacement().toUtf8()));
            packer.cancel();
        });
        for (int i = 1; i <= 2; ++i) {
            packer.pack(&file, dir.path(), dir.filePath("unused.apk"));
            QCOMPARE(attempts, i);
            QVERIFY(errors.isEmpty());
            QCOMPARE(readFile(manifest), before);
            QVERIFY(!readFile(manifest).contains(icon->drawableReplacement().toUtf8()));
            QVERIFY(icon->isModified());
        }
        QVERIFY(file.saveIcons());
        QVERIFY(readFile(manifest).contains(icon->drawableReplacement().toUtf8()));
    }

    void apktoolFailureAndRetry()
    {
        const auto input = qEnvironmentVariable("FUTUBA_APK");
        const auto jar = qEnvironmentVariable("APKTOOL_JAR");
        if (input.isEmpty() || jar.isEmpty()) QSKIP("Set FUTUBA_APK and APKTOOL_JAR");
        QTemporaryDir dir;
        const auto root = dir.filePath("decoded");
        QProcess tool;
        tool.start(Apk::getJavaPath(JRE), {"-jar", jar, "d", input, "-s", "-o", root, "-p", dir.filePath("framework")});
        QVERIFY(tool.waitForFinished(120000) && tool.exitCode() == 0);
        const auto xml = root + "/AndroidManifest.xml";
        const auto yaml = root + "/apktool.yml";
        const auto beforeYaml = readFile(yaml);
        const auto target = dir.filePath("result.apk");
        QVERIFY(writeFile(target, "previous"));
        // Trigger Apktool's temporary @string expansion, then a link error.
        auto valid = readFile(xml);
        valid.replace("android:scheme=\"https\"", "android:scheme=\"@string/app_name\"");
        QVERIFY(valid.contains("android:scheme=\"@string/app_name\""));
        auto invalid = valid;
        invalid.replace("<application ", "<application android:description=\"@string/aie_missing_title\" ");
        QVERIFY(writeFile(xml, invalid));
        Apk::File file(root);
        file.setApktool(jar);
        file.setSign(false);
        file.setZipalign(false);
        const auto version = file.manifestModel.index(ManifestModel::VersionName, 0);
        QVERIFY(file.manifestModel.setData(version, "3.0.9-retry"));
        Apk::Packer packer;
        QSignalSpy errors(&packer, &Apk::Packer::error);
        QSignalSpy saved(&packer, &Apk::Packer::packed);
        packer.pack(&file, dir.path(), target);
        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || !saved.isEmpty(), 120000);
        QCOMPARE(errors.size(), 1);
        QVERIFY2(errors.first().last().toString().contains("aie_missing_title"), qPrintable(errors.first().last().toString()));
        QCOMPARE(readFile(xml), invalid);
        QVERIFY(!QFileInfo::exists(xml + ".orig"));
        QCOMPARE(readFile(yaml), beforeYaml);
        QCOMPARE(readFile(target), "previous");
        QCOMPARE(version.data().toString(), "3.0.9-retry");

        // The retry must clean up an unsupported attribute, then rebuild.
        valid.replace("<application ", "<application android:aieUnknownAndroidFlag=\"true\" ");
        QVERIFY(writeFile(xml, valid));
        errors.clear();
        QString prompt;
        packer.confirmCleanup = [&](const QString &warning) { prompt = warning; return false; };
        packer.pack(&file, dir.path(), target);
        QTRY_VERIFY_WITH_TIMEOUT(!prompt.isEmpty() || !errors.isEmpty(), 120000);
        QVERIFY(prompt.contains("android:aieUnknownAndroidFlag"));
        QVERIFY(errors.isEmpty() && saved.isEmpty());
        QCOMPARE(readFile(xml), valid);
        QCOMPARE(readFile(yaml), beforeYaml);
        QCOMPARE(readFile(target), "previous");
        QCOMPARE(version.data().toString(), "3.0.9-retry");
        packer.confirmCleanup = [](const QString &) { return true; };
        packer.pack(&file, dir.path(), target);
        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || !saved.isEmpty(), 120000);
        if (!errors.isEmpty()) QFAIL(qPrintable(errors.first().last().toString()));
        QCOMPARE(saved.size(), 1);
        QVERIFY(!readFile(xml).contains("aieUnknownAndroidFlag"));
        QVERIFY(readFile(yaml).contains("3.0.9-retry"));
        QVERIFY(Apk::OutputFile::isPackage(target));
    }

    void adaptiveRetryAndReopen()
    {
        const auto original = qEnvironmentVariable("FUTUBA_APK");
        const auto jar = qEnvironmentVariable("APKTOOL_JAR");
        if (original.isEmpty() || jar.isEmpty()) QSKIP("Set FUTUBA_APK and APKTOOL_JAR for adaptive packing");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto root = dir.filePath("decoded");
        const auto target = dir.filePath("result.apk");
        const auto decode = [&](const QString &input, const QString &path) {
            QProcess tool;
            tool.start(Apk::getJavaPath(JRE), {"-jar", jar, "d", input, "-s", "--res-resolve-mode", "greedy",
                                               "-o", path, "-p", dir.filePath("framework")});
            return tool.waitForFinished(120000) && tool.exitCode() == 0;
        };
        QVERIFY(decode(original, root));
        Apk::File file(root);
        file.setFilePath(original);
        file.setApktool(jar);
        file.setSign(true);
        file.setApksigner(true);
        file.setKeystore(false);
        file.setZipalign(true);
        const auto signer = Path::Data::shared() + "signer/";
        file.setFilePemPk8(signer + "missing.pem", signer + "key.pk8");
        auto &model = file.iconsModel;
        auto *source = model.first();
        QVERIFY(source && source->isAdaptiveIcon());
        const auto family = model.xmlFamily(source);
        QCOMPARE(family.size(), 7);
        const auto yaml = root + "/apktool.yml";
        const auto beforeYaml = readFile(yaml);
        auto &properties = file.manifestModel;
        const auto version = properties.index(ManifestModel::VersionName, 0);
        const auto code = properties.index(ManifestModel::VersionCode, 0);
        const auto newCode = code.data().toInt() + 1;
        QVERIFY(properties.setData(version, "3.0.9-test"));
        QVERIFY(properties.setData(code, newCode));
        QVERIFY(file.titlesModel.rowCount() > 0);
        const auto path = root + "/res/" + file.titlesModel.index(0, TitlesModel::Path).data().toString();
        const auto beforeTitle = readFile(path);
        QVERIFY(!beforeTitle.isEmpty());
        file.titlesModel.applyToAll("Reborn Test");
        QCOMPARE(readFile(yaml), beforeYaml);
        QCOMPARE(readFile(path), beforeTitle);
        const auto &layer = source->getAdaptiveDescriptor();
        const auto xml = readFile(layer.xmlPath);
        QImage imported(192, 192, QImage::Format_ARGB32);
        imported.fill(Qt::transparent);
        QPainter painter(&imported);
        painter.fillRect(48, 48, 96, 96, Qt::blue);
        painter.end();
        QVERIFY(model.replaceAdaptive(source, QPixmap::fromImage(imported), {Qt::yellow, {}}, true, {},
                                      {MonochromeEdit::Foreground}));
        Apk::Packer packer;
        QSignalSpy errors(&packer, &Apk::Packer::error);
        QSignalSpy saved(&packer, &Apk::Packer::packed);
        QSignalSpy stages(&packer, &Apk::Packer::loading);
        QVERIFY(writeFile(target, "previous"));
        packer.pack(&file, dir.path(), target);
        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || !saved.isEmpty(), 120000);
        QCOMPARE(errors.size(), 1);
        QCOMPARE(stages.last().first().toInt(), 80);
        QCOMPARE(readFile(target), "previous");
        QCOMPARE(readFile(layer.xmlPath), xml);
        QCOMPARE(readFile(yaml), beforeYaml);
        QCOMPARE(readFile(path), beforeTitle);
        QCOMPARE(version.data().toString(), "3.0.9-test");
        QCOMPARE(properties.savedValue(ManifestModel::VersionCode).toInt(), newCode - 1);
        QVERIFY(file.titlesModel.title(0).wasModified());
        QVERIFY(!model.changes().isEmpty());
        QCOMPARE(file.titlesModel.index(0, 0).data().toString(), "Reborn Test");
        for (auto *icon : family) {
            const auto &item = icon->getAdaptiveDescriptor();
            QVERIFY(!QFile::exists(item.fullForegroundPath) && !QFile::exists(item.fullBackgroundPath));
            QVERIFY(!QFile::exists(item.customMonochromePath));
            QVERIFY(icon->isModified() && icon->hasMonochromeEdit());
        }
        errors.clear();
        file.setFilePemPk8(signer + "certificate.pem", signer + "key.pk8");
        packer.pack(&file, dir.path(), target);
        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || !saved.isEmpty(), 120000);
        if (!errors.isEmpty()) QFAIL(errors.first().last().toByteArray().constData());
        QCOMPARE(saved.size(), 1);
        QVERIFY(model.changes().isEmpty());
        QCOMPARE(properties.savedValue(ManifestModel::VersionCode).toInt(), newCode);
        QVERIFY(!file.titlesModel.title(0).wasModified());
        const auto packed = readFile(target);
        const auto changed = readFile(layer.xmlPath);
        const auto mask = readFile(layer.customMonochromePath);
        QVERIFY(changed != xml && !mask.isEmpty());
        QVERIFY(decode(target, dir.filePath("reopened")));
        Apk::File reopened(dir.filePath("reopened"));
        QCOMPARE(reopened.manifestModel.index(ManifestModel::VersionName, 0).data().toString(), "3.0.9-test");
        QCOMPARE(reopened.manifestModel.index(ManifestModel::VersionCode, 0).data().toInt(), newCode);
        QCOMPARE(reopened.titlesModel.index(0, 0).data().toString(), "Reborn Test");
        const auto after = reopened.iconsModel.xmlFamily(reopened.iconsModel.first());
        QCOMPARE(after.size(), family.size());
        for (int i = 0; i < family.size(); ++i) {
            QCOMPARE(after[i]->getPixmap().toImage(), family[i]->getPixmap().toImage());
            QCOMPARE(after[i]->themedMask(), family[i]->themedMask());
        }
        // Retry the same mixed edits after each cancellation, against the last
        // successful pack rather than the APK first opened.
        const auto savedYaml = readFile(yaml);
        const auto savedTitle = readFile(path);
        QVERIFY(savedYaml != beforeYaml && savedTitle != beforeTitle);
        QVERIFY(properties.setData(version, "3.0.9-next"));
        file.titlesModel.applyToAll("Second Test");
        QVERIFY(model.revertMonochrome(source));
        saved.clear();
        const auto manifest = root + "/AndroidManifest.xml";
        const auto savedManifest = readFile(manifest);
        for (int stop : {20, 30, 40, 60, 80, 85, 90, 95}) {
            const auto check = Apk::Packer::preflight(file, dir.path(), target);
            QVERIFY2(check.errors.isEmpty(), qPrintable(check.errors.join(' ')));
            stages.clear();
            const auto cancel = connect(&packer, &Apk::Packer::loading, this, [&](short stage) {
                if (stage == stop) packer.cancel();
            });
            packer.pack(&file, dir.path(), target);
            QTRY_VERIFY_WITH_TIMEOUT(stages.last().first().toInt() == stop || !errors.isEmpty() || !saved.isEmpty(), 120000);
            disconnect(cancel);
            QVERIFY(errors.isEmpty() && saved.isEmpty());
            QCOMPARE(readFile(target), packed);
            QCOMPARE(readFile(manifest), savedManifest);
            QCOMPARE(readFile(yaml), savedYaml);
            QCOMPARE(readFile(path), savedTitle);
            QCOMPARE(version.data().toString(), "3.0.9-next");
            QCOMPARE(properties.savedValue(ManifestModel::VersionName).toString(), "3.0.9-test");
            QCOMPARE(file.titlesModel.title(0).original(), "Reborn Test");
            QCOMPARE(model.changes().size(), family.size());
            for (const auto &change : model.changes()) QCOMPARE(change.layer, IconLayer::Monochrome);
            QCOMPARE(file.titlesModel.index(0, 0).data().toString(), "Second Test");
            QCOMPARE(readFile(layer.xmlPath), changed);
            QCOMPARE(readFile(layer.customMonochromePath), mask);
            QVERIFY(!source->hasMonochromeEdit() && source->hasReplacementBackground());
        }
        packer.pack(&file, dir.path(), target);
        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || !saved.isEmpty(), 120000);
        QCOMPARE(saved.size(), 1);
        QVERIFY(model.changes().isEmpty());
        QVERIFY(!QFile::exists(layer.customMonochromePath));
        QVERIFY(decode(target, dir.filePath("retried")));
        Apk::File retried(dir.filePath("retried"));
        QCOMPARE(retried.manifestModel.index(ManifestModel::VersionName, 0).data().toString(), "3.0.9-next");
        QCOMPARE(retried.titlesModel.index(0, 0).data().toString(), "Second Test");
        QCOMPARE(retried.iconsModel.first()->themedMask(), source->themedMask());
        QCOMPARE(retried.iconsModel.first()->getPixmap().toImage(), source->getPixmap().toImage());
    }

    void packAndRetry()
    {
        const QString original = qEnvironmentVariable("PACK_TEST_APK");
        const QString jar = qEnvironmentVariable("APKTOOL_JAR");
        if (original.isEmpty() || jar.isEmpty())
            QSKIP("Set PACK_TEST_APK and APKTOOL_JAR and deploy signer and zipalign for integration testing");

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString root = dir.filePath("decoded");
        const QString target = dir.filePath("packed app.apk");
        const QString signer = Path::Data::shared() + "signer/";
        QProcess decode;
        decode.start(Apk::getJavaPath(JRE), {"-jar", jar, "d", original, "-s", "-o", root,
                                             "-p", dir.filePath("framework")});
        QVERIFY(decode.waitForFinished(120000));
        QVERIFY2(decode.exitCode() == 0, decode.readAllStandardError().constData());
        Apk::File file(root);
        file.setFilePath(original);
        file.setApktool(jar);
        file.setSign(true);
        file.setZipalign(true);
        file.setApksigner(true);
        file.setKeystore(false);
        file.setFilePemPk8(signer + "missing.pem", signer + "key.pk8");
        Apk::Packer packer;
        QSignalSpy errors(&packer, &Apk::Packer::error);
        QSignalSpy saved(&packer, &Apk::Packer::packed);
        QList<short> stages;
        connect(&packer, &Apk::Packer::loading, this, [&](short stage) { stages.append(stage); });

        QVERIFY(writeFile(target, "previous"));
        packer.pack(&file, dir.path(), target);
        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || !saved.isEmpty(), 120000);
        QCOMPARE(errors.size(), 1);
        QCOMPARE(stages.last(), 80);
        QCOMPARE(saved.size(), 0);
        QCOMPARE(readFile(target), "previous");
        QCOMPARE(file.getFilePath(), original);
        errors.clear();

        file.setFilePemPk8(signer + "certificate.pem", signer + "key.pk8");
        for (const int check : {85, 90}) {
            // Damage the intermediate file just before each external verifier runs.
            auto corrupt = connect(&packer, &Apk::Packer::loading, this, [&](short stage) {
                if (stage != check) return;
                const auto paths = QDir(dir.path()).entryList({"pack-*"}, QDir::Dirs);
                QCOMPARE(paths.size(), 1);
                const QString signedPath = dir.filePath(paths.first() + "/signed.apk");
                QVERIFY(writeFile(signedPath, check == 85 ? sampleZip() : QByteArray("not a ZIP")));
            });
            packer.pack(&file, dir.path(), target);
            QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || !saved.isEmpty(), 120000);
            disconnect(corrupt);
            QCOMPARE(errors.size(), 1);
            QCOMPARE(stages.last(), check);
            QCOMPARE(saved.size(), 0);
            QCOMPARE(readFile(target), "previous");
            QCOMPARE(file.getFilePath(), original);
            errors.clear();
        }

        auto cancel = connect(&packer, &Apk::Packer::loading, this, [&](short stage) {
            if (stage == 95) packer.cancel();
        });
        packer.pack(&file, dir.path(), target);
        QTRY_VERIFY_WITH_TIMEOUT(stages.last() == 95 || !errors.isEmpty(), 120000);
        disconnect(cancel);
        QVERIFY(errors.isEmpty());
        QCOMPARE(saved.size(), 0);
        QCOMPARE(readFile(target), "previous");
        QCOMPARE(file.getFilePath(), original);

        stages.clear();
        packer.pack(&file, dir.path(), target);
        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || !saved.isEmpty(), 120000);
        if (!errors.isEmpty()) QFAIL(errors.first().last().toByteArray().constData());
        QCOMPARE(saved.size(), 1);
        QCOMPARE(stages, QList<short>({20, 30, 40, 60, 80, 85, 90, 95, 100}));
        QCOMPARE(file.getFilePath(), target);
        QVERIFY(Apk::OutputFile::isPackage(target));
        QVERIFY(QDir(dir.path()).entryList({"pack-*"}, QDir::Dirs).isEmpty());

        file.setSign(false);
        file.setZipalign(false);
        stages.clear();
        saved.clear();
        packer.pack(&file, dir.path(), target);
        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || !saved.isEmpty(), 120000);
        QCOMPARE(saved.size(), 1);
        QCOMPARE(stages, QList<short>({20, 30, 40, 95, 100}));
        QVERIFY(Apk::OutputFile::isPackage(target));

        const QString store = dir.filePath("temporary.jks");
        const QString password = QUuid::createUuid().toString(QUuid::Id128);
        QProcess keytool;
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert("TEST_KEY_PASSWORD", password);
        keytool.setProcessEnvironment(environment);
        keytool.start("keytool", {"-genkeypair", "-alias", "temporary", "-keystore", store,
                                  "-storetype", "JKS", "-keyalg", "RSA", "-dname", "CN=Test",
                                  "-storepass:env", "TEST_KEY_PASSWORD", "-keypass:env", "TEST_KEY_PASSWORD"});
        QVERIFY(keytool.waitForFinished());
        QVERIFY2(keytool.exitCode() == 0, keytool.readAllStandardError().constData());
        file.setSign(true);
        file.setZipalign(true);
        file.setKeystore(true);
        file.setFileKeystore(store, "temporary", password, password);
        saved.clear();
        packer.pack(&file, dir.path(), target);
        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || !saved.isEmpty(), 120000);
        if (!errors.isEmpty()) QFAIL(errors.first().last().toByteArray().constData());
        QCOMPARE(saved.size(), 1);
        const auto verified = readFile(target);
        QVERIFY(!verified.isEmpty());

        // Change only the isolated test fixture. A successful jarsigner exit
        // does not imply that v1 is sufficient for a modern target SDK.
        auto &model = file.manifestModel;
        const auto targetSdk = model.index(ManifestModel::TargetSdk, 0);
        file.setApksigner(false);
        if (model.data(targetSdk).toInt() >= 30) {
            saved.clear();
            packer.pack(&file, dir.path(), target);
            QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || !saved.isEmpty(), 120000);
            QCOMPARE(errors.size(), 1);
            QCOMPARE(stages.last(), 85);
            QCOMPARE(saved.size(), 0);
            QCOMPARE(readFile(target), verified);
            errors.clear();
        }
        QVERIFY(model.setData(model.index(ManifestModel::MinimumSdk, 0), 24));
        QVERIFY(model.setData(targetSdk, 28));
        saved.clear();
        packer.pack(&file, dir.path(), target);
        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || !saved.isEmpty(), 120000);
        if (!errors.isEmpty()) QFAIL(errors.first().last().toByteArray().constData());
        QCOMPARE(saved.size(), 1);
        QVERIFY(Apk::OutputFile::isPackage(target));

        const auto legacy = readFile(target);
        file.setKeystore(false);
        file.setFilePemPk8(signer + "missing.pem", signer + "key.pk8");
        saved.clear();
        packer.pack(&file, dir.path(), target);
        QTRY_VERIFY_WITH_TIMEOUT(!errors.isEmpty() || !saved.isEmpty(), 120000);
        QCOMPARE(errors.size(), 1);
        QCOMPARE(stages.last(), 60);
        QVERIFY(errors.first().first().toString().contains("apksigner"));
        QCOMPARE(saved.size(), 0);
        QCOMPARE(readFile(target), legacy);
    }
};

QTEST_MAIN(TestApkOutput)
#include "test_apkoutput.moc"
