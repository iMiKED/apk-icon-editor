#include <QtTest>
#include <QAbstractItemModelTester>
#include <QCheckBox>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QProgressBar>
#include <QFileDialog>
#include <QLabel>
#include <QPainter>
#include <QPlainTextEdit>
#include <QSlider>
#include <QPushButton>
#include <QRadioButton>
#include <QScopeGuard>
#include <QSpinBox>
#include <QTemporaryDir>
#include <QProcess>
#include <QTreeView>
#include <QTreeWidget>
#include <QTranslator>
#include <QFontDatabase>
#include "decorationdelegate.h"
#include "apkfile.h"
#include "adaptiveicon.h"
#include "resourcearsc.h"
#include "androidvectorrenderer.h"
#include "iconsproxy.h"
#include "iconexportdialog.h"
#include "adaptivereplacementdialog.h"
#include "resourcedialog.h"
#include "drawarea.h"
#include "layerbutton.h"
#include "layereditor.h"
#include "reviewdialog.h"
#include "previewmask.h"

class TestDecorationDelegate : public DecorationDelegate
{
public:
    using DecorationDelegate::DecorationDelegate;
    using DecorationDelegate::initStyleOption;
};

class TestIconVariants : public QObject
{
    Q_OBJECT
    using Mode = ResourceConfiguration::Mode;
    static void write(const QString &path, const QByteArray &bytes)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        QVERIFY(file.open(QFile::WriteOnly));
        QCOMPARE(file.write(bytes), bytes.size());
    }
    static QByteArray read(const QString &path)
    {
        QFile file(path);
        if (!file.open(QFile::ReadOnly)) return QByteArray();
        return file.readAll();
    }
    static QPixmap solid(QColor color, int size = 192)
    {
        QPixmap pixmap(size, size);
        pixmap.fill(color);
        return pixmap;
    }
    static QPixmap artwork()
    {
        QPixmap icon = solid(Qt::transparent, 288);
        QPainter painter(&icon);
        painter.fillRect(72, 72, 144, 144, Qt::blue);
        painter.fillRect(96, 96, 2, 96, Qt::red);
        return icon;
    }
    static void fixture(const QString &root, bool adaptive = true, bool shared = false)
    {
        write(root + "/AndroidManifest.xml", "<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\" package=\"test.icons\"><application android:icon=\"@mipmap/launcher\"/></manifest>");
        for (const QString &density : { QString("mdpi"), QString("xxxhdpi") }) {
            const QString path = root + "/res/mipmap-" + density + "/launcher.png";
            QDir().mkpath(QFileInfo(path).absolutePath());
            QVERIFY(solid(Qt::green, density == "mdpi" ? 48 : 192).save(path));
        }
        if (adaptive) {
            write(root + "/res/mipmap-anydpi-v26/launcher.xml",
                  "<adaptive-icon xmlns:android=\"http://schemas.android.com/apk/res/android\"><background android:drawable=\"@android:color/white\"/><foreground android:drawable=\""
                  + QByteArray(shared ? "@mipmap/launcher" : "@drawable/foreground") + "\"/></adaptive-icon>");
            write(root + "/res/drawable/foreground.xml", "<vector xmlns:android=\"http://schemas.android.com/apk/res/android\" android:width=\"108dp\" android:height=\"108dp\" android:viewportWidth=\"108\" android:viewportHeight=\"108\"><path android:fillColor=\"#ffff0000\" android:pathData=\"M0,0 L108,0 L108,108 L0,108 Z\"/></vector>");
        }
    }
    static bool apktool(const QStringList &args)
    {
        QProcess process;
        process.start("java", QStringList({ "-jar", qEnvironmentVariable("APKTOOL_JAR") }) + args);
        if (!process.waitForStarted(10000)) return false;
        if (!process.waitForFinished(180000)) {
            process.kill();
            process.waitForFinished();
            return false;
        }
        if (process.exitCode() != 0) qWarning().noquote() << process.readAllStandardError();
        return process.exitStatus() == QProcess::NormalExit && process.exitCode() == 0;
    }

    static QList<Icon *> adaptiveIcons(IconsModel &model)
    {
        QList<Icon *> result;
        for (int row = 0; row < model.rowCount(); ++row) {
            Icon *icon = static_cast<Icon *>(model.index(row, 0).internalPointer());
            if (icon->isAdaptiveIcon()) result << icon;
        }
        return result;
    }

    static QImage vectorImage(const ResourceResolver &resolver, const QByteArray &paths, const QByteArray &attrs = {})
    {
        QDomDocument doc;
        const QByteArray xml = "<vector xmlns:android='http://schemas.android.com/apk/res/android' xmlns:aapt='http://schemas.android.com/aapt' "
                               "android:viewportWidth='48' android:viewportHeight='48' " + attrs + ">" + paths + "</vector>";
        if (!doc.setContent(xml)) return {};
        return AndroidVectorRenderer::render(resolver, doc.documentElement(), QSize(48, 48));
    }

    static int decisions(const ResourceDiagnostics &report, ResourceDiagnostics::Reason reason,
                         const QString &reference, const QString &source)
    {
        return std::count_if(report.entries.cbegin(), report.entries.cend(), [&](const auto &entry) {
            return entry.reason == reason && entry.reference == reference
                    && QDir::fromNativeSeparators(entry.source).contains(source);
        });
    }

private slots:
    void preflightDetectsOutsideBitmapChanges()
    {
        QTemporaryDir dir;
        fixture(dir.path(), false);
        write(dir.filePath("apktool.yml"), "sdkInfo:\n  minSdkVersion: 26\n");
        Apk::File file(dir.path());
        auto *icon = file.iconsModel.first();
        const auto path = icon->getFilename();
        const auto before = read(path);
        QVERIFY(icon->replace(artwork()));
        QVERIFY(solid(Qt::blue, 48).save(path));
        const auto outside = read(path);
        QCOMPARE(file.checkResources().conflicts, QStringList{path});
        QVERIFY(!file.saveIcons());
        QCOMPARE(read(path), outside);
        write(path, before);
        QVERIFY(file.checkResources().conflicts.isEmpty());
        QVERIFY(file.saveIcons());
        QVERIFY(file.checkResources().conflicts.isEmpty());
    }

    void preflightDoesNotStageIcons()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        write(dir.filePath("apktool.yml"), "sdkInfo:\n  minSdkVersion: 26\n");
        Apk::File file(dir.path());
        auto &model = file.iconsModel;
        auto *source = adaptiveIcons(model).last();
        const auto &desc = source->getAdaptiveDescriptor();
        const auto before = read(desc.xmlPath);
        QVERIFY(model.replaceAdaptive(source, artwork(), {Qt::yellow, {}}, false));
        QVERIFY(file.checkResources().conflicts.isEmpty());
        QVERIFY(!QFile::exists(desc.fullForegroundPath));
        QVERIFY(!QFile::exists(desc.fullBackgroundPath));
        QCOMPARE(read(desc.xmlPath), before);
        QVERIFY(model.savedState().isEmpty());
        QVERIFY(!model.changes().isEmpty());

        const auto collision = desc.fullForegroundPath.chopped(4) + ".webp";
        write(collision, "other file");
        QCOMPARE(file.checkResources().conflicts, QStringList{collision});
        QCOMPARE(read(collision), "other file");
        QVERIFY(QFile::remove(collision));
        write(desc.xmlPath, before + "\n");
        QCOMPARE(file.checkResources().conflicts, QStringList{desc.xmlPath});
        QCOMPARE(read(desc.xmlPath), before + "\n");
        write(desc.xmlPath, before);
        QVERIFY(file.checkResources().conflicts.isEmpty());
        QVERIFY(file.saveIcons());
        const auto first = read(desc.fullForegroundPath);
        QVERIFY(!first.isEmpty());
        QVERIFY(file.checkResources().conflicts.isEmpty());
        write(desc.fullForegroundPath, "outside change");
        QCOMPARE(file.checkResources().conflicts, QStringList{desc.fullForegroundPath});
        QCOMPARE(read(desc.fullForegroundPath), "outside change");
    }

    void reviewChanges()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto manifest = dir.filePath("AndroidManifest.xml");
        write(manifest, read(manifest).replace("<application ", "<application android:label=\"@string/app_name\" "));
        const auto xml = dir.filePath("res/values/strings.xml");
        write(xml, "<resources><string name='app_name'>Original</string></resources>");
        write(dir.filePath("res/values-ru/strings.xml"), read(xml));
        const auto original = read(xml);
        Apk::File file(dir.path());
        DrawArea area;
        auto &model = file.iconsModel;
        QVERIFY(model.changes().isEmpty());
        {
            ReviewDialog empty(file, &area);
            QVERIFY(!empty.findChild<QPushButton *>("reviewPack")->isEnabled());
            QCOMPARE(empty.findChild<QTreeWidget *>()->topLevelItemCount(), 0);
        }
        auto *source = adaptiveIcons(model).last();
        const auto old = source->originalPreview().toImage();
        LayerEdits edit;
        edit.foreground.scale = 82;
        edit.background.kind = LayerEdit::Solid;
        edit.background.color = QColor("#195c98");
        edit.monochrome.kind = LayerEdit::Image;
        edit.monochrome.image = artwork().toImage();
        QVERIFY(model.applyLayers(source, edit, true));
        QCOMPARE(model.changes().size(), 3 * 7 + 2);
        const auto version = file.manifestModel.index(ManifestModel::VersionName, 0);
        QVERIFY(file.manifestModel.setData(version, "1.5"));
        file.titlesModel.applyToAll("<b>New & improved</b>");
        ReviewDialog review(file, &area);
        auto *tree = review.findChild<QTreeWidget *>("reviewTree");
        auto *density = review.findChild<QComboBox *>("reviewDensity");
        auto *layer = review.findChild<QPushButton *>("reviewLayer");
        auto *divider = review.findChild<QSlider *>("reviewComparison");
        auto *pack = review.findChild<QPushButton *>("reviewPack");
        QVERIFY(tree && density && layer && divider && pack);
        review.show();
        QVERIFY(QTest::qWaitForWindowExposed(&review));
        QCOMPARE(tree->topLevelItemCount(), 3);
        QCOMPARE(tree->topLevelItem(0)->childCount(), 4);
        QCOMPARE(tree->topLevelItem(1)->childCount(), 1);
        QCOMPARE(tree->topLevelItem(2)->childCount(), 2);
        QCOMPARE(density->count(), 7);
        QVERIFY(density->currentText().contains("192 px"));
        QVERIFY(divider->height() > 180);
        const auto pos = tree->visualItemRect(tree->currentItem()).center();
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, pos);
        QVERIFY(layer->isChecked());
        QVERIFY(density->currentText().contains("432 px"));
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, pos);
        QVERIFY(!layer->isChecked());
        density->setCurrentIndex(2);
        tree->setCurrentItem(tree->topLevelItem(0)->child(1));
        QCOMPARE(density->currentIndex(), 2);
        review.findChild<QToolButton *>("reviewSplit")->click();
        QTest::mousePress(divider, Qt::LeftButton, Qt::NoModifier, divider->rect().center() - QPoint(40, 0));
        QVERIFY(divider->value() < 50);
        QTest::mouseMove(divider, divider->rect().center() + QPoint(40, 0));
        QTest::mouseRelease(divider, Qt::LeftButton);
        QVERIFY(divider->value() > 50);
        const auto click = [&](QTreeWidgetItem *item) {
            tree->scrollToItem(item);
            QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, tree->visualItemRect(item).center());
        };
        click(tree->topLevelItem(1)->child(0));
        auto *after = review.findChild<QPlainTextEdit *>("reviewAfter");
        QVERIFY(after->isVisible() && !density->isVisible());
        QCOMPARE(after->toPlainText(), "1.5");
        click(tree->topLevelItem(2)->child(0));
        QCOMPARE(review.findChild<QPlainTextEdit *>("reviewBefore")->toPlainText(), "Original");
        QCOMPARE(after->toPlainText(), "<b>New & improved</b>");
        click(tree->topLevelItem(0));
        QVERIFY(!tree->topLevelItem(0)->isExpanded());
        click(tree->topLevelItem(0));
        QVERIFY(tree->topLevelItem(0)->isExpanded());
        click(tree->topLevelItem(0)->child(3));
        QCOMPARE(density->count(), 2);
        QVERIFY(!layer->isVisible());
        pack->click();
        QCOMPARE(review.result(), int(QDialog::Accepted));
        QCOMPARE(read(xml), original);
        QCOMPARE(model.changes().size(), 23);
        const auto packed = source->getPixmap().toImage();
        model.acceptChanges();
        QVERIFY(model.changes().isEmpty());
        edit.foreground.scale = 91;
        QVERIFY(model.applyLayers(source, edit, false));
        QCOMPARE(model.changes().size(), 7);
        for (const auto &change : model.changes()) {
            QCOMPARE(change.layer, IconLayer::Foreground);
            QCOMPARE(change.before.adjustments.value(change.layer).scale, 82.);
            QCOMPARE(change.after.adjustments.value(change.layer).scale, 91.);
        }
        QVERIFY(model.revert(source));
        const auto changes = model.changes();
        QVERIFY(!changes.isEmpty());
        bool found = false;
        for (const auto &change : changes) {
            if (change.icon != source || change.layer != IconLayer::Foreground) continue;
            QCOMPARE(change.before.preview.toImage(), packed);
            QCOMPARE(change.after.preview.toImage(), old);
            found = true;
        }
        QVERIFY(found);
    }

    void reviewAddedAndRemovedIcons()
    {
        QTemporaryDir dir;
        fixture(dir.path(), false);
        Apk::File file(dir.path());
        auto &model = file.iconsModel;
        const auto path = dir.filePath("res/mipmap-hdpi/new.png");
        QDir().mkpath(QFileInfo(path).path());
        QVERIFY(solid(Qt::red, 72).save(path));
        model.add(path, Icon::Hdpi);
        QCOMPARE(model.changes().size(), 1);
        QVERIFY(model.changes().first().before.preview.isNull());
        auto *added = static_cast<Icon *>(model.index(1, 0).internalPointer());
        QCOMPARE(added->getFilename(), path);
        QVERIFY(model.remove(added));
        QVERIFY(model.changes().isEmpty());
        auto *existing = model.first();
        const QString removed = existing->getFilename();
        QVERIFY(model.remove(existing));
        const auto changes = model.changes();
        QCOMPARE(changes.size(), 1);
        QVERIFY(!changes.first().icon && !changes.first().before.preview.isNull());
        QCOMPARE(changes.first().path, removed);
        model.add(removed);
        QVERIFY(model.changes().isEmpty());
    }

    void reviewRestoreLayers()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File file(dir.path());
        auto &model = file.iconsModel;
        auto *source = adaptiveIcons(model).last();
        const auto legacy = model.legacyAlternatives(source);
        const auto xml = source->getAdaptiveXmlPath();
        const auto originalXml = read(xml);
        QVERIFY(legacy.first()->replace(artwork()));
        legacy.first()->setAngle(90);
        const auto manual = legacy.first()->getPixmap().toImage();
        LayerEdits edit;
        edit.foreground.scale = 48;
        edit.foreground.offset = {2, -3};
        edit.background.kind = LayerEdit::Solid;
        edit.background.color = QColor("#195c98");
        edit.monochrome.kind = LayerEdit::Image;
        edit.monochrome.image = artwork().toImage();
        QVERIFY(model.applyLayers(source, edit, true));
        QVERIFY(legacy.last()->replace(solid(Qt::yellow)));
        const auto current = source->getPixmap().toImage();
        const auto mask = source->themedMask();
        const auto first = model.changes().first();
        QCOMPARE(first.layer, IconLayer::Foreground);
        auto step = model.restoreChanges({first});
        for (auto *icon : adaptiveIcons(model)) {
            QVERIFY(!icon->layerEdits().foreground.changed());
            QCOMPARE(icon->layerEdits().background.color, edit.background.color);
        }
        QCOMPARE(source->themedMask(), mask);
        QVERIFY(legacy.first()->isLinkedLegacy());
        QCOMPARE(legacy.last()->getPixmap().toImage().pixelColor(0, 0), QColor(Qt::yellow));
        QCOMPARE(read(xml), originalXml);
        const auto remaining = source->getPixmap().toImage();
        QVERIFY(current != remaining);
        model.exchange(step);
        QCOMPARE(source->getPixmap().toImage(), current);
        QVERIFY(source->layerEdits() == edit);
        model.exchange(step);
        QCOMPARE(source->getPixmap().toImage(), remaining);
        auto bg = model.restoreChanges({model.changes().first()});
        QCOMPARE(source->getPixmap().toImage(), source->originalPreview().toImage());
        QCOMPARE(legacy.first()->getPixmap().toImage(), manual);
        QCOMPARE(legacy.first()->getAngle(), 90);
        QVERIFY(!legacy.first()->isLinkedLegacy());
        QCOMPARE(source->themedMask(), mask);
        model.exchange(bg);
        QVERIFY(legacy.first()->isLinkedLegacy());
        QVERIFY(file.saveIcons());
        QVERIFY(read(xml).contains("@drawable/foreground"));
        QVERIFY(read(xml).contains(QFileInfo(source->getAdaptiveDescriptor().fullBackgroundPath).baseName().toUtf8()));
        QVERIFY(read(xml).contains("monochrome"));
    }

    void reviewRestoreMatchingLegacy()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File file(dir.path());
        auto &model = file.iconsModel;
        auto *source = adaptiveIcons(model).last();
        auto *legacy = model.legacyAlternatives(source).last();
        const auto original = legacy->getPixmap();
        QVERIFY(legacy->replace(artwork()));
        QVERIFY(model.replaceAdaptive(source, original, {}, true));
        QVERIFY(legacy->isLinkedLegacy());
        auto all = model.restoreChanges(model.changes(), true);
        QVERIFY(model.changes().isEmpty());
        QCOMPARE(legacy->getPixmap().toImage(), original.toImage());
        model.exchange(all);
        QVERIFY(legacy->isLinkedLegacy());
        model.restoreChanges({model.changes().first()});
        QCOMPARE(legacy->getPixmap().toImage(), artwork().toImage());
    }

    void reviewRestoreCheckpoint()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File file(dir.path());
        auto &model = file.iconsModel;
        auto *icon = adaptiveIcons(model).last();
        LayerEdits layers;
        layers.foreground.kind = LayerEdit::Image;
        layers.foreground.image = artwork().toImage();
        layers.foreground.scale = 71;
        layers.background.kind = LayerEdit::Solid;
        layers.background.color = Qt::cyan;
        QVERIFY(model.applyLayers(icon, layers, true));
        Apk::File::PackCheckpoint checkpoint;
        QVERIFY(file.saveIcons(nullptr, &checkpoint));
        file.acceptPack(checkpoint);
        const auto committed = icon->getPixmap().toImage();
        const auto xml = read(icon->getAdaptiveXmlPath());
        const auto oldLegacy = model.legacyAlternatives(icon).last()->getPixmap().toImage();
        auto next = layers;
        next.foreground.scale = 133;
        next.background.color = Qt::yellow;
        QVERIFY(model.applyLayers(icon, next, true));
        model.restoreChanges({model.changes().first()});
        QVERIFY(icon->layerEdits().foreground == layers.foreground);
        QCOMPARE(icon->layerEdits().background.color, next.background.color);
        model.restoreChanges({model.changes().first()});
        QCOMPARE(icon->getPixmap().toImage(), committed);
        QCOMPARE(model.legacyAlternatives(icon).last()->getPixmap().toImage(), oldLegacy);
        QVERIFY(model.changes().isEmpty());
        QVERIFY(model.revert(icon));
        QVERIFY(!model.changes().isEmpty());
        auto step = model.restoreChanges(model.changes());
        QVERIFY(model.changes().isEmpty());
        model.exchange(step);
        QVERIFY(!icon->isModified());
        model.exchange(step);
        QCOMPARE(icon->getPixmap().toImage(), committed);
        QVERIFY(file.saveIcons());
        QCOMPARE(read(icon->getAdaptiveXmlPath()), xml);
    }

    void reviewRestoreBitmaps()
    {
        QTemporaryDir dir;
        fixture(dir.path(), false);
        Apk::File file(dir.path());
        auto &model = file.iconsModel;
        IconsProxy proxy;
        proxy.setSourceModel(&model);
        QAbstractItemModelTester tester(&model);
        QAbstractItemModelTester proxyTester(&proxy);
        auto *icon = model.first();
        const auto removed = icon->getFilename();
        const auto bytes = read(removed);
        const auto added = dir.filePath("res/mipmap-hdpi/launcher.png");
        file.removeIcon(icon);
        QVERIFY(file.addIcon(Icon::Hdpi));
        QVERIFY(!QFile::exists(added));
        QCOMPARE(read(removed), bytes);
        QCOMPARE(model.changes().size(), 2);
        auto restore = model.restoreChanges(model.changes());
        QVERIFY(model.changes().isEmpty());
        QCOMPARE(model.first(), icon);
        model.exchange(restore);
        QCOMPARE(model.changes().size(), 2);
        QVERIFY(!QFile::exists(added));
        QCOMPARE(read(removed), bytes);
        write(removed, "external change");
        QString failed;
        QVERIFY(!file.saveIcons(&failed));
        QCOMPARE(failed, removed);
        QCOMPARE(read(removed), "external change");
        write(removed, bytes);
        Apk::File::PackCheckpoint attempt;
        QVERIFY(file.saveIcons(&failed, &attempt));
        QVERIFY(!QFile::exists(removed));
        QVERIFY(QFile::exists(added));
        QVERIFY(file.rollbackIcons(attempt, &failed));
        QCOMPARE(read(removed), bytes);
        QVERIFY(!QFile::exists(added));
        QVERIFY(file.saveIcons(&failed, &attempt));
        file.acceptPack(attempt);
        QVERIFY(model.changes().isEmpty());
        QVERIFY(file.saveIcons());
        QVERIFY(!QFile::exists(removed));
        QVERIFY(QFile::exists(added));
        QVERIFY(model.first()->replace(artwork()));
        QVERIFY(file.saveIcons());
    }

    void reviewRestoreSingleDensityCheckpoint()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File file(dir.path());
        auto &model = file.iconsModel;
        const auto family = adaptiveIcons(model);
        auto *source = family.last();
        QVERIFY(source->replace(artwork()));
        source->setAngle(90);
        const auto saved = source->layerSource(IconLayer::Foreground).image;
        Apk::File::PackCheckpoint checkpoint;
        QVERIFY(file.saveIcons(nullptr, &checkpoint));
        file.acceptPack(checkpoint);

        LayerEdits layers;
        layers.foreground.scale = 75;
        layers.background.kind = LayerEdit::Solid;
        layers.background.color = Qt::yellow;
        QVERIFY(model.applyLayers(source, layers, false));
        auto step = model.restoreChanges({model.changes().first()});
        QCOMPARE(source->layerSource(IconLayer::Foreground).image, saved);
        QCOMPARE(source->getAngle(), 90);
        for (auto *icon : family) QCOMPARE(icon->layerEdits().background.color, layers.background.color);
        model.exchange(step);
        QCOMPARE(source->getAngle(), 0);
        model.exchange(step);
        QVERIFY(file.saveIcons());
        Apk::File reopened(dir.path());
        const auto result = adaptiveIcons(reopened.iconsModel);
        QCOMPARE(result.size(), family.size());
        for (int i = 0; i < family.size(); ++i)
            QCOMPARE(result[i]->getPixmap().toImage(), family[i]->getPixmap().toImage());
    }

    void reviewRestoreNewLauncher()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("AndroidManifest.xml");
        const QByteArray original = "<manifest xmlns:android='http://schemas.android.com/apk/res/android'><application>"
            "<activity android:name='Main'><intent-filter><category android:name='android.intent.category.LAUNCHER'/>"
            "</intent-filter></activity></application></manifest>";
        write(path, original);
        Apk::File file(dir.path());
        QVERIFY(file.addIcon(Icon::Hdpi));
        QVERIFY(file.addIcon(Icon::TvBanner));
        auto &model = file.iconsModel;
        QCOMPARE(model.changes().size(), 2);
        QCOMPARE(read(path), original);
        auto step = model.restoreChanges(model.changes());
        QVERIFY(file.saveIcons());
        QCOMPARE(read(path), original);
        model.exchange(step);
        Apk::File::PackCheckpoint attempt;
        QVERIFY(file.saveIcons(nullptr, &attempt));
        QVERIFY(read(path).contains("@drawable/icon_custom"));
        QVERIFY(read(path).contains("@drawable/banner_custom"));
        QVERIFY(read(path).contains("LEANBACK_LAUNCHER"));
        QVERIFY(attempt.metadata.rollback().isEmpty());
        QVERIFY(file.rollbackIcons(attempt, nullptr));
        QCOMPARE(read(path), original);
    }

    void reviewRestoreHistory()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File file(dir.path());
        auto &model = file.iconsModel;
        auto *source = adaptiveIcons(model).last();
        QVERIFY(model.replaceAdaptive(source, artwork(), {Qt::cyan, {}}, true));
        const auto version = file.manifestModel.index(ManifestModel::VersionName, 0);
        QVERIFY(file.manifestModel.setData(version, "1.5"));
        const auto sdk = file.manifestModel.index(ManifestModel::TargetSdk, 0);
        QVERIFY(file.manifestModel.setData(sdk, 33));
        file.titlesModel.add(dir.filePath("res/values/strings.xml"), "app", "First");
        file.titlesModel.add(dir.filePath("res/values-de/strings.xml"), "app", "Second");
        file.titlesModel.applyToAll("Review");
        DrawArea area;
        ReviewDialog review(file, &area);
        review.show();
        QVERIFY(QTest::qWaitForWindowExposed(&review));
        auto *tree = review.findChild<QTreeWidget *>("reviewTree");
        const auto click = [&](int group, int row = -1) {
            auto *item = tree->topLevelItem(group);
            if (row >= 0) item = item->child(row);
            auto *button = qobject_cast<QToolButton *>(tree->itemWidget(item, 1));
            QVERIFY(button && button->isVisible());
            QTest::mouseClick(button, Qt::LeftButton);
        };
        const auto confirm = [](bool yes) {
            QTimer::singleShot(0, [yes]() {
                auto *box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
                QVERIFY(box);
                box->button(yes ? QMessageBox::Yes : QMessageBox::Cancel)->click();
            });
        };
        auto *undo = review.findChild<QToolButton *>("reviewUndo");
        auto *redo = review.findChild<QToolButton *>("reviewRedo");
        auto *all = review.findChild<QPushButton *>("reviewRestoreAll");
        auto *branch = review.findChild<QPushButton *>("reviewRestoreBranch");
        QVERIFY(!undo->isEnabled() && !redo->isEnabled() && branch->isVisible());
        click(2, 0);
        QCOMPARE(file.titlesModel.title(0).getValue(), "First");
        QCOMPARE(file.titlesModel.title(1).getValue(), "Review");
        QTest::keyClick(tree, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(file.titlesModel.title(0).getValue(), "Review");
        QTest::keyClick(tree, Qt::Key_Y, Qt::ControlModifier);
        QCOMPARE(file.titlesModel.title(0).getValue(), "First");
        undo->click();
        confirm(false);
        click(1);
        QCOMPARE(version.data().toString(), "1.5");
        QVERIFY(redo->isEnabled());
        confirm(true);
        click(1);
        QVERIFY(!redo->isEnabled());
        QCOMPARE(sdk.data().toInt(), 0);
        QVERIFY(version.data().toString().isEmpty());
        undo->click();
        QCOMPARE(version.data().toString(), "1.5");
        QCOMPARE(sdk.data().toInt(), 33);
        tree->setCurrentItem(tree->topLevelItem(0)->child(0));
        confirm(true);
        branch->click();
        QVERIFY(model.changes().isEmpty());
        QVERIFY(review.hasChanges());
        undo->click();
        QVERIFY(source->hasReplacementBackground());
        click(0, 1);
        QVERIFY(!source->hasReplacementBackground());
        QVERIFY(source->layerEdits().foreground.changed());
        QVERIFY(!source->layerEdits().background.changed());
        confirm(true);
        all->click();
        QVERIFY(!review.hasChanges());
        QVERIFY(!all->isEnabled() && !review.findChild<QPushButton *>("reviewPack")->isEnabled());
        auto *bringBack = review.findChild<QPushButton *>("reviewBringBack");
        QVERIFY(bringBack->isVisible());
        bringBack->click();
        QVERIFY(review.hasChanges());
        QVERIFY(!source->layerEdits().background.changed());
        QCOMPARE(file.titlesModel.title(0).getValue(), "Review");
        QVERIFY(redo->isEnabled());
        review.activateWindow();
        QTRY_VERIFY(review.isActiveWindow());
        QTest::keyClick(tree, Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);
        QVERIFY(!review.hasChanges());
        QVERIFY(model.changes().isEmpty());
        QCOMPARE(file.titlesModel.title(1).getValue(), "Second");
    }

    void reviewOneDensity()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File file(dir.path());
        DrawArea preview;
        auto &model = file.iconsModel;
        auto *source = adaptiveIcons(model).last();
        auto foreground = artwork();
        QPainter cutout(&foreground);
        cutout.setCompositionMode(QPainter::CompositionMode_Clear);
        cutout.fillRect(112, 112, 64, 64, Qt::transparent);
        cutout.end();
        QVERIFY(source->replace(foreground));
        const auto changes = model.changes();
        QCOMPARE(changes.size(), 1);
        QVERIFY(changes.first().after.foregroundOnly);
        ReviewDialog review(file, &preview);
        auto *density = review.findChild<QComboBox *>("reviewDensity");
        QCOMPARE(density->count(), 1);
        QVERIFY(density->currentText().contains("XXXHDPI"));
        QVERIFY(density->currentText().contains("192 px"));
        review.show();
        QVERIFY(QTest::qWaitForWindowExposed(&review));
        auto *comparison = review.findChild<QSlider *>("reviewComparison");
        const auto image = comparison->grab().toImage();
        // The original white background must show through the hole at the centre.
        const auto scale = image.devicePixelRatio();
        const int right = (comparison->width() * 3 / 4 - 6) * scale;
        const int centre = (comparison->height() + comparison->fontMetrics().height() + 8) * scale / 2;
        QCOMPARE(image.pixelColor(right, centre), QColor(Qt::white));
        review.findChild<QPushButton *>("reviewLayer")->click();
        QVERIFY(density->currentText().contains("288 px"));
        review.reject();
        QVERIFY(model.revert(source));
        QVERIFY(model.changes().isEmpty());
    }

    void snapToCentersAndGrid()
    {
        LayerSnap snap;
        QCOMPARE(snap.position({1, 4}, 5, true, 0), QPointF(0, 4));
        QVERIFY(snap.vertical && !snap.horizontal);
        QCOMPARE(snap.position({1.8, -1}, 5, true, 0), QPointF());
        QVERIFY(snap.vertical && snap.horizontal);
        QCOMPARE(snap.position({2.5, -4}, 5, true, 0), QPointF(2.5, -4));
        QVERIFY(!snap.vertical && !snap.horizontal);
        QCOMPARE(snap.position({-1.6, 8}, 5, true, 0), QPointF(-1.6, 8));
        QCOMPARE(snap.position({3.6, -7.2}, 4, false, 6), QPointF(6, -6));
        QCOMPARE(snap.position({1, -7}, 4, true, 6), QPointF(0, -6));
        QVERIFY(snap.vertical && !snap.horizontal);
        QCOMPARE(snap.position({1, -7}, 4, false, 0), QPointF(1, -7));
        QVERIFY(!snap.vertical && !snap.horizontal);
    }

    void canvasZoomKeepsSourceDetail()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        // A 0.2 dp stripe is subpixel at 192 px, but two pixels wide at 375%.
        const auto path = dir.filePath("res/drawable/foreground.xml");
        write(path, read(path).replace("M0,0 L108,0 L108,108 L0,108 Z", "M54,0 H54.2 V108 H54 Z"));
        Apk::File file(dir.path());
        auto *icon = adaptiveIcons(file.iconsModel).last();
        const auto original = icon->originalPreview();
        QCOMPARE(original.size(), QSize(192, 192));
        LayerCanvas canvas(nullptr);
        canvas.shape = DrawArea::PreviewShapeNone;
        canvas.resize(580, 540);
        canvas.display(*icon, IconLayer::Foreground, {}, {}, original, original, true);
        canvas.show();
        canvas.setZoom(375);
        const auto ratio = canvas.devicePixelRatioF();
        const auto center = (canvas.artworkRect().center() * ratio).toPoint();
        const auto image = canvas.grab().toImage();
        QVERIFY(image.pixelColor(center).green() < 15);
        QVERIFY(image.pixelColor(center + QPoint(1, 0)).green() < 15);
        QVERIFY(image.pixelColor(center + QPoint(2, 0)).green() > 240);
        canvas.setZoom(100);
        QCOMPARE(qRound(canvas.artworkRect().width() * ratio), 192);
        QVERIFY(!icon->isModified());
    }

    void layerEditorGestures()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File file(dir.path());
        const auto family = adaptiveIcons(file.iconsModel);
        QVERIFY(!family.isEmpty());
        auto *icon = family.last();
        DrawArea preview;
        LayerEditor editor(family, file.iconsModel.legacyAlternatives(icon), icon,
                           IconLayer::Foreground, &preview, nullptr);
        editor.resize(980, 670);
        editor.show();
        QTest::qWait(50);
        auto *canvas = editor.findChild<LayerCanvas *>();
        QVERIFY(canvas && canvas->guides && !canvas->grid);
        auto *grid = editor.findChild<QCheckBox *>("snapGrid");
        auto *undo = editor.findChild<QToolButton *>("undo-2");
        auto *redo = editor.findChild<QToolButton *>("redo-2");
        auto *compare = editor.findChild<QToolButton *>("columns-2");
        QVERIFY(grid && undo && redo && compare);
        const auto start = canvas->artworkRect().center().toPoint();
        auto *level = editor.findChild<QSpinBox *>("canvasZoom");
        auto *fit = editor.findChild<QToolButton *>("scan");
        auto *plus = editor.findChild<QToolButton *>("plus");
        auto *minus = editor.findChild<QToolButton *>("minus");
        QVERIFY(level && fit && plus && minus && !fit->isChecked());
        QCOMPARE(level->value(), 100);
        QCOMPARE(qRound(canvas->artworkRect().width() * canvas->devicePixelRatioF()), icon->launcherSize().width());
        const auto menus = editor.menus();
        QCOMPARE(menus.size(), 3);
        QVERIFY(menus[1]->actions().contains(undo->defaultAction()));
        QVERIFY(menus[2]->actions().contains(plus->defaultAction()));
        plus->defaultAction()->trigger();
        QCOMPARE(level->value(), 110);
        plus->click();
        QCOMPARE(level->value(), 120);
        minus->click();
        minus->click();
        QCOMPARE(level->value(), 100);
        minus->click();
        QCOMPARE(level->value(), 90);
        level->setValue(238);
        plus->click();
        QCOMPARE(level->value(), 240);
        level->setValue(238);
        minus->click();
        QCOMPARE(level->value(), 230);
        level->setValue(238);
        level->stepUp();
        QCOMPARE(level->value(), 240);
        level->selectAll();
        QTest::keyClicks(level, "137");
        QTest::keyClick(level, Qt::Key_Return);
        QCOMPARE(canvas->zoomPercent(), 137);
        QWheelEvent spinWheel(start, level->mapToGlobal(start), {}, QPoint(0, -120),
                              Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(level, &spinWheel);
        QCOMPARE(level->value(), 130);
        fit->click();
        QVERIFY(fit->isChecked());
        const int fitLevel = level->value();
        const auto fitted = canvas->artworkRect();
        plus->click();
        QCOMPARE(level->value(), (fitLevel / 10 + 1) * 10);
        QVERIFY(!fit->isChecked() && fitted.width() < canvas->artworkRect().width());
        level->setValue(1200);
        QCOMPARE(canvas->zoomPercent(), 1200);
        QTest::mousePress(canvas, Qt::MiddleButton, {}, start);
        QTest::mouseRelease(canvas, Qt::MiddleButton, {}, start + QPoint(35, 18));
        QVERIFY(canvas->artworkRect().center().x() > start.x());
        const auto scroll = [&](int delta) {
            QWheelEvent wheel(start, canvas->mapToGlobal(start), {}, QPoint(0, delta),
                              Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
            QApplication::sendEvent(canvas, &wheel);
        };
        scroll(-60);
        QCOMPARE(level->value(), 1200);
        scroll(-60);
        QCOMPARE(level->value(), 1190);
        scroll(120);
        QCOMPARE(level->value(), 1200);
        auto *density = editor.findChild<QComboBox *>("layerDensity");
        QVERIFY(density && density->count() == family.size());
        density->setCurrentIndex(0);
        QCOMPARE(level->value(), 1200);
        QCOMPARE(qRound(canvas->artworkRect().width() * canvas->devicePixelRatioF()),
                 family.first()->launcherSize().width() * 12);
        density->setCurrentIndex(density->count() - 1);
        level->setValue(1);
        plus->click();
        QCOMPARE(level->value(), 10);
        level->setValue(LayerCanvas::maxZoom);
        QVERIFY(!plus->isEnabled());
        scroll(120);
        QCOMPARE(level->value(), LayerCanvas::maxZoom);
        fit->click();
        QCOMPARE(canvas->artworkRect(), fitted);
        QVERIFY(!editor.changed() && !undo->isEnabled());
        QCOMPARE(editor.edits().foreground.scale, 100.);
        const int unit = qRound(canvas->artworkRect().width() / 12.);
        grid->click();
        QCOMPARE(canvas->grid, 6);
        QTest::mousePress(canvas, Qt::LeftButton, {}, start);
        QTest::mouseMove(canvas, start + QPoint(4, 4));
        QVERIFY(!editor.changed());
        QTest::mouseMove(canvas, start + QPoint(unit * 2, 4));
        QTest::mouseRelease(canvas, Qt::LeftButton, {}, start + QPoint(unit, 3));
        QCOMPARE(editor.edits().foreground.offset, QPointF(6, 0));
        undo->defaultAction()->trigger();
        QVERIFY(!editor.changed() && !undo->isEnabled());
        redo->click();
        QCOMPARE(editor.edits().foreground.offset, QPointF(6, 0));
        compare->click();
        QVERIFY(canvas->compare);
        QTest::mouseClick(canvas, Qt::LeftButton, {}, start + QPoint(unit, 0));
        QVERIFY(canvas->divider > 0.55);
        QCOMPARE(editor.edits().foreground.offset, QPointF(6, 0));
        compare->click();
        QTest::mousePress(canvas, Qt::LeftButton, {}, start);
        QTest::mouseRelease(canvas, Qt::LeftButton, Qt::AltModifier, start + QPoint(3, -3));
        QVERIFY(editor.edits().foreground.offset.y() < 0);
        QVERIFY(editor.edits().foreground.offset.x() > 6);
        QVERIFY(!icon->isModified());
    }

    void layerEditorWheelAndRepeat()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File file(dir.path());
        const auto family = adaptiveIcons(file.iconsModel);
        auto *icon = family.last();
        DrawArea preview;
        LayerEditor editor(family, {}, icon, IconLayer::Foreground, &preview, nullptr);
        editor.resize(980, 670);
        editor.show();
        QTest::qWait(50);
        auto *canvas = editor.findChild<LayerCanvas *>();
        auto *scale = editor.findChild<QDoubleSpinBox *>("layerScale");
        auto *layer = editor.findChild<QPushButton *>("viewMode1");
        auto *plus = editor.findChild<QToolButton *>("plus");
        auto *minus = editor.findChild<QToolButton *>("minus");
        auto *undo = editor.findChild<QToolButton *>("undo-2");
        auto *redo = editor.findChild<QToolButton *>("redo-2");
        auto *compare = editor.findChild<QToolButton *>("columns-2");
        auto *background = editor.findChild<QPushButton *>("layer-background");
        QVERIFY(canvas && layer && scale && plus && minus && undo && redo && compare && background);
        const auto pixels = [=] { return qRound(canvas->artworkRect().width() * canvas->devicePixelRatioF()); };
        QCOMPARE(pixels(), 192);
        layer->click();
        QCOMPARE(pixels(), 432);
        QCOMPARE(canvas->zoomPercent(), 100);
        for (auto *button : {plus, minus}) {
            const int start = canvas->zoomPercent();
            QTest::mousePress(button, Qt::LeftButton);
            QTRY_VERIFY_WITH_TIMEOUT(qAbs(canvas->zoomPercent() - start) >= 20, 1500);
            QTest::mouseRelease(button, Qt::LeftButton);
            const int end = canvas->zoomPercent();
            QVERIFY(button == plus ? end > start : end < start);
            QTest::qWait(button->autoRepeatInterval() * 2);
            QCOMPARE(canvas->zoomPercent(), end);
        }
        canvas->setZoom(100);
        QVERIFY(!editor.changed());
        const auto wheel = [canvas](QPoint delta, Qt::KeyboardModifiers modifiers) {
            const auto pt = canvas->rect().center();
            QWheelEvent event(pt, canvas->mapToGlobal(pt), {}, delta, Qt::NoButton,
                              modifiers, Qt::NoScrollPhase, false);
            QApplication::sendEvent(canvas, &event);
        };
        const auto scroll = [&](int delta, Qt::KeyboardModifiers modifiers = Qt::AltModifier) {
            wheel(QPoint(0, delta), modifiers);
        };
        wheel(QPoint(120, 0), Qt::NoModifier);
        QCOMPARE(canvas->zoomPercent(), 100);
        QCOMPARE(scale->value(), 100.);
#ifdef Q_OS_WIN
        // The Windows platform plugin puts a vertical wheel tick on X when Alt is down.
        wheel(QPoint(120, 0), Qt::AltModifier);
        QCOMPARE(scale->value(), 101.);
        wheel(QPoint(-120, 0), Qt::AltModifier);
        QCOMPARE(scale->value(), 100.);
        QCOMPARE(canvas->zoomPercent(), 100);
#endif
        scroll(60, Qt::NoModifier);
        scroll(60);
        QCOMPARE(scale->value(), 100.);
        scroll(60);
        QCOMPARE(scale->value(), 101.);
        scroll(240);
        QCOMPARE(editor.edits().foreground.scale, 103.);
        QCOMPARE(pixels(), 432);
        QCOMPARE(canvas->zoomPercent(), 100);
        undo->click();
        QVERIFY(!editor.changed() && !undo->isEnabled());
        QCOMPARE(canvas->view, LayerCanvas::Single);
        redo->click();
        QCOMPARE(scale->value(), 103.);
        scroll(-120);
        QCOMPARE(scale->value(), 102.);
        undo->click();
        QCOMPARE(scale->value(), 103.);
        scroll(120, Qt::NoModifier);
        QCOMPARE(canvas->zoomPercent(), 110);
        QCOMPARE(scale->value(), 103.);
        compare->click();
        scroll(120);
        QVERIFY(canvas->compare);
        QCOMPARE(scale->value(), 103.);
        compare->click();
        scale->setValue(299.5);
        scroll(240);
        QCOMPARE(scale->value(), 300.);
        scale->setValue(10.);
        scroll(-120);
        QCOMPARE(scale->value(), 10.);
        background->click();
        scroll(120);
        QCOMPARE(canvas->zoomPercent(), 110);
        QCOMPARE(editor.edits().background.scale, 100.);
        const auto image = dir.filePath("backdrop.png");
        QVERIFY(solid(Qt::blue).save(image));
        QVERIFY(editor.importImage(image));
        scroll(120);
        QCOMPARE(editor.edits().background.scale, 101.);
        QCOMPARE(editor.edits().foreground.scale, 10.);
        QCOMPARE(canvas->zoomPercent(), 110);
        QVERIFY(!icon->isModified());
    }

    void independentAdaptiveLayers()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File file(dir.path());
        auto &model = file.iconsModel;
        const auto family = adaptiveIcons(model);
        QCOMPARE(family.size(), 7);
        auto *source = family.last();
        const auto xml = source->getAdaptiveXmlPath();
        const auto original = read(xml);
        const auto vector = source->layerSource(IconLayer::Foreground).xmlData();
        auto *legacy = model.legacyAlternatives(source).first();
        LayerEdits edit;
        edit.background.kind = LayerEdit::Solid;
        edit.background.color = Qt::yellow;
        QVERIFY(model.applyLayers(source, edit, false));
        QVERIFY(file.saveIcons());
        QVERIFY(read(xml).contains("@drawable/foreground"));
        for (auto *icon : family) {
            QCOMPARE(icon->layerSource(IconLayer::Foreground).xmlData(), vector);
            QVERIFY(!QFile::exists(icon->getAdaptiveDescriptor().fullForegroundPath));
            QVERIFY(QFile::exists(icon->getAdaptiveDescriptor().fullBackgroundPath));
        }
        QVERIFY(!legacy->isModified());
        edit.foreground.kind = LayerEdit::Image;
        edit.foreground.image = artwork().toImage();
        edit.foreground.offset = QPointF(9, -9);
        edit.foreground.scale = 75;
        edit.monochrome = edit.foreground;
        QVERIFY(model.applyLayers(source, edit, true));
        QVERIFY(source->layerEdits() == edit);
        QCOMPARE(source->getPixmap().toImage().pixelColor(1, 1), QColor(Qt::yellow));
        QCOMPARE(legacy->getPixmap().toImage().pixelColor(1, 1), QColor(Qt::yellow));
        QVERIFY(file.saveIcons());
        {
            Apk::File reopened(dir.path());
            const auto saved = adaptiveIcons(reopened.iconsModel);
            QCOMPARE(saved.size(), family.size());
            for (int i = 0; i < saved.size(); ++i) {
                QCOMPARE(saved[i]->getPixmap().toImage(), family[i]->getPixmap().toImage());
                QCOMPARE(saved[i]->themedMask(), family[i]->themedMask());
            }
        }
        edit.background = {};
        QVERIFY(model.applyLayers(source, edit, false));
        QVERIFY(file.saveIcons());
        QVERIFY(read(xml).contains("@android:color/white"));
        QVERIFY(!QFile::exists(source->getAdaptiveDescriptor().fullBackgroundPath));
        QCOMPARE(source->getPixmap().toImage().pixelColor(1, 1), QColor(Qt::white));
        auto invalid = edit;
        invalid.monochrome.image = solid(Qt::transparent).toImage();
        invalid.foreground.offset = {};
        QVERIFY(!model.applyLayers(source, invalid, true));
        QVERIFY(source->layerEdits() == edit);
        QVERIFY(model.revert(source));
        QVERIFY(file.saveIcons());
        QCOMPARE(read(xml), original);
        family.last()->setPreviewOnly();
        QVERIFY(!model.applyLayers(family.first(), edit, true));
        for (auto *icon : family) QVERIFY(!icon->isModified());
    }

    void inspectAdaptiveLayers()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto xml = dir.filePath("res/mipmap-anydpi-v26/launcher.xml");
        const auto foreground = dir.filePath("res/drawable/foreground.xml");
        const auto vector = read(foreground);
        const auto original = read(xml).replace("</adaptive-icon>",
            "<monochrome><vector android:width='108dp' android:height='108dp' "
            "android:viewportWidth='108' android:viewportHeight='108'>"
            "<path android:fillColor='#ff00ff00' android:pathData='M0,0H12V108H0Z'/>"
            "</vector></monochrome></adaptive-icon>");
        write(xml, original);
        Apk::File apk(dir.path());
        const auto icons = adaptiveIcons(apk.iconsModel);
        QCOMPARE(icons.size(), 7);
        auto *icon = icons.last();
        const auto fg = icon->layerSource(IconLayer::Foreground);
        QCOMPARE(fg.image.size(), QSize(432, 432));
        QCOMPARE(fg.xmlData(), vector);
        const auto bg = icon->layerSource(IconLayer::Background);
        QCOMPARE(bg.kind, LayerSource::Color);
        QCOMPARE(bg.image.pixelColor(0, 0), QColor(Qt::white));
        QVERIFY(!bg.hasXml());
        const auto mono = icon->layerSource(IconLayer::Monochrome);
        QCOMPARE(mono.kind, LayerSource::InlineXml);
        QDomDocument doc;
#if QT_VERSION >= QT_VERSION_CHECK(6, 5, 0)
        QVERIFY(doc.setContent(mono.xmlData(), QDomDocument::ParseOption::UseNamespaceProcessing));
#else
        QVERIFY(doc.setContent(mono.xmlData(), true));
#endif
        QCOMPARE(doc.documentElement().tagName(), QString("vector"));
        QCOMPARE(doc.documentElement().attributeNS("http://schemas.android.com/apk/res/android", "width"), QString("108dp"));
        // This strip is outside the visible launcher viewport, but part of the full mask.
        QVERIFY(!icon->hasThemedPixmap());
        QCOMPARE(mono.pngImage().pixelColor(4, 8), QColor(Qt::black));
        QCOMPARE(mono.pngImage().pixelColor(100, 8).alpha(), 0);
        DrawArea area;
        area.setPreviewShape(DrawArea::PreviewShapeCircle);
        area.setIcon(icon);
        area.setLayer(IconLayer::Foreground);
        QCOMPARE(area.previewPixmap().toImage().pixelColor(0, 0), QColor(Qt::red));
        area.setIcon(icons.at(1));
        QCOMPARE(area.previewPixmap().size(), QSize(108, 108));
        area.setLayer(IconLayer::Monochrome);
        QCOMPARE(area.previewPixmap().toImage().pixelColor(1, 1), QColor(Qt::black));
        area.setIcon(nullptr);
        QCOMPARE(area.layer(), IconLayer::Composite);
        QVERIFY(!icon->isModified());
        QCOMPARE(read(xml), original);

        QVERIFY(apk.iconsModel.replaceAdaptive(icon, artwork(), {Qt::yellow, {}}, false));
        QVERIFY(!icon->layerSource(IconLayer::Foreground).hasXml());
        QCOMPARE(icon->layerSource(IconLayer::Background).image.pixelColor(0, 0), QColor(Qt::yellow));
        QCOMPARE(icon->layerSource(IconLayer::Monochrome).xmlData(), mono.xmlData());
        QVERIFY(apk.iconsModel.revert(icon));
        QCOMPARE(icon->layerSource(IconLayer::Foreground).xmlData(), vector);
    }

    void layerPopup()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File apk(dir.path());
        auto *icon = adaptiveIcons(apk.iconsModel).last();
        DrawArea area;
        area.resize(410, 450);
        area.setIcon(icon);
        area.show();
        auto *button = area.layerButton();
        QVERIFY(button->isVisible());
        connect(button, &LayerButton::layerSelected, &area, &DrawArea::setLayer);
        QSignalSpy saves(button, &LayerButton::saveRequested);
        area.setLayer(IconLayer::Background);
        button->click();
        auto *menu = QApplication::activePopupWidget();
        QVERIFY(menu);
        auto action = [&menu](const QString &name) { return menu->findChild<QAbstractButton *>(name); };
        QVERIFY(action("choose-background") && action("choose-background")->isChecked());
        QVERIFY(action("png-background") && !action("xml-background"));
        QVERIFY(action("png-combined") && !action("xml-combined"));
        QVERIFY(!action("choose-monochrome"));
        QVERIFY(!action("revertMonochrome"));
        QVERIFY(action("png-foreground") && action("xml-foreground"));
        QCOMPARE(action("edit-combined")->x(), action("edit-foreground")->x());
        QCOMPARE(action("png-background")->x(), action("png-foreground")->x());
        QVERIFY(action("edit-background")->x() - action("choose-background")->geometry().right() <= 6);
        for (auto *item : {action("png-combined"), action("png-foreground"), action("xml-foreground")}) {
            QTest::mouseClick(item, Qt::LeftButton);
            QCOMPARE(area.layer(), IconLayer::Background);
            QCOMPARE(QApplication::activePopupWidget(), menu);
        }
        QCOMPARE(saves.size(), 3);
        QCOMPARE(saves[0][0].value<IconLayer>(), IconLayer::Composite);
        QCOMPARE(saves[1][0].value<IconLayer>(), IconLayer::Foreground);
        QVERIFY(!saves[1][1].toBool());
        QCOMPARE(saves[2][0].value<IconLayer>(), IconLayer::Foreground);
        QVERIFY(saves[2][1].toBool());
        QCOMPARE(icon->layerSource(IconLayer::Composite).pngImage(), icon->getPixmap().toImage());
        QTest::mouseClick(action("choose-foreground"), Qt::LeftButton);
        QCOMPARE(area.layer(), IconLayer::Foreground);
        QVERIFY(!QApplication::activePopupWidget());
        button->click();
        menu = QApplication::activePopupWidget();
        QVERIFY(menu);
        QTRY_COMPARE(menu->focusWidget(), action("choose-foreground"));
        QTest::keyClick(menu->focusWidget(), Qt::Key_Right);
        QCOMPARE(menu->focusWidget(), action("xml-foreground"));
        QTest::keyClick(menu->focusWidget(), Qt::Key_Right);
        QCOMPARE(menu->focusWidget(), action("edit-foreground"));
        QTest::keyClick(menu->focusWidget(), Qt::Key_Right);
        QCOMPARE(menu->focusWidget(), action("png-foreground"));
        QTest::keyClick(menu->focusWidget(), Qt::Key_Home);
        QTest::keyClick(menu->focusWidget(), Qt::Key_Return);
        QCOMPARE(area.layer(), IconLayer::Composite);
        QVERIFY(!QApplication::activePopupWidget());
        QVERIFY(!icon->isModified());
        QVERIFY(apk.iconsModel.replaceAdaptive(icon, {}, {}, false, {}, {MonochromeEdit::Image, artwork().toImage()}));
        QSignalSpy revert(button, &LayerButton::revertMonochromeRequested);
        button->click();
        menu = QApplication::activePopupWidget();
        QVERIFY(menu && action("revertMonochrome"));
        QTest::mouseClick(action("revertMonochrome"), Qt::LeftButton);
        QCOMPARE(revert.size(), 1);
        QVERIFY(!QApplication::activePopupWidget());
        Icon bitmap("legacy.png", solid(Qt::red), {});
        button->click();
        QVERIFY(QApplication::activePopupWidget());
        area.setIcon(&bitmap);
        QVERIFY(!QApplication::activePopupWidget());
        QVERIFY(!button->isVisible());
        area.setIcon(nullptr);
        QVERIFY(!button->isVisible());
    }

    void rasterLayerUsesOriginalSize()
    {
        QTemporaryDir dir;
        fixture(dir.path(), true, true);
        Apk::File apk(dir.path());
        auto *icon = adaptiveIcons(apk.iconsModel).first();
        DrawArea area;
        area.setIcon(icon);
        area.setLayer(IconLayer::Monochrome);
        QCOMPARE(area.layer(), IconLayer::Composite);
        area.setLayer(IconLayer::Foreground);
        QCOMPARE(area.previewPixmap().size(), QSize(48, 48));
        QVERIFY(!icon->layerSource(IconLayer::Foreground).hasXml());
        QVERIFY(icon->replace(solid(Qt::blue, 64)));
        QCOMPARE(area.previewPixmap().size(), QSize(64, 64));
        QCOMPARE(area.previewPixmap().toImage().pixelColor(2, 2), QColor(Qt::blue));
        Icon bitmap("legacy.png", solid(Qt::red), {});
        area.setIcon(&bitmap);
        QCOMPARE(area.layer(), IconLayer::Composite);
    }

    void exportAdaptiveLayers()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File apk(dir.path());
        IconsProxy icons;
        icons.setSourceModel(&apk.iconsModel);
        DrawArea area;
        auto *icon = adaptiveIcons(apk.iconsModel).last();
        area.setIcon(icon);
        area.setLayer(IconLayer::Background);
        const QDir output(dir.filePath("sample-icons"));
        const auto name = QStringLiteral("app-launcher-layer-foreground-xxxhdpi-432x432");
        const auto vector = read(dir.filePath("res/drawable/foreground.xml"));
        for (const bool zip : {false, true}) {
            IconExportDialog dialog(icons, area, dir.filePath("sample.apk"), {}, {});
            dialog.show();
            auto *layers = dialog.findChild<QRadioButton *>("exportLayers");
            auto *xml = dialog.findChild<QCheckBox *>("includeLayerXml");
            QVERIFY(layers && layers->isVisible() && xml);
            layers->click();
            auto *filters = dialog.findChildren<QTreeWidget *>().last();
            auto *sizes = filters->topLevelItem(2);
            for (int i = 0; i < sizes->childCount(); ++i)
                if (sizes->child(i)->text(0) != "xxxhdpi") sizes->child(i)->setCheckState(0, Qt::Unchecked);
            auto *group = filters->topLevelItem(1);
            QCOMPARE(group->childCount(), 2);
            group->child(1)->setCheckState(0, Qt::Unchecked);
            QVERIFY(xml->isEnabled());
            xml->click();
            if (zip) dialog.findChild<QCheckBox *>("exportZip")->click();
            dialog.findChild<QDialogButtonBox *>()->accepted();
            auto *progress = dialog.findChild<QProgressBar *>();
            if (zip) {
                const auto archive = output.path() + ".zip";
                QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(archive), 15000);
                QProcess jar;
                jar.setWorkingDirectory(dir.path());
                jar.start("jar", {"xf", archive});
                QVERIFY(jar.waitForFinished());
                QCOMPARE(jar.exitCode(), 0);
                QCOMPARE(read(dir.filePath(name + ".xml")), vector);
                QCOMPARE(read(dir.filePath(name + ".png")), read(output.filePath(name + ".png")));
            } else {
                QTRY_COMPARE(progress->value(), 2);
                QCOMPARE(output.entryList(QDir::Files).size(), 2);
                QCOMPARE(read(output.filePath(name + ".xml")), vector);
                QCOMPARE(QImage(output.filePath(name + ".png")).pixelColor(0, 0), QColor(Qt::red));
            }
            QVERIFY(!icon->isModified());
            QCOMPARE(area.layer(), IconLayer::Background);
        }
    }

    void batchExport()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto apk = dir.filePath("sample.apk");
        const QDir output(dir.filePath("sample-icons"));
        IconsModel model;
        IconsProxy icons;
        AdaptiveIconDescriptor adaptive;
        adaptive.xmlPath = "res/mipmap-anydpi/icon.xml";
        adaptive.resourceRef = "@mipmap/icon";
        adaptive.monochromeMask = QImage(48, 48, QImage::Format_Alpha8);
        adaptive.monochromeMask.fill(Qt::transparent);
        memset(adaptive.monochromeMask.scanLine(24), 255, 48);
        LegacyIconDescriptor legacy { adaptive.resourceRef, adaptive.xmlPath, true };
        auto *small = new Icon(adaptive.xmlPath, solid(Qt::red, 48), {}, adaptive, Icon::Mdpi);
        auto *large = new Icon(adaptive.xmlPath, solid(Qt::blue), {}, Icon::Xxxhdpi);
        auto *old = new Icon("res/mipmap-mdpi/icon.png", solid(Qt::green, 48).toImage(), legacy,
                             Icon::Mdpi, Icon::ScopeApplication, Icon::EntryApplicationIcon);
        auto *hidden = new Icon("res/drawable/hidden.png", solid(Qt::gray), {}, Icon::Tvdpi,
                                Icon::ScopeDisabledLauncher, Icon::EntryActivityAliasIcon);
        hidden->setLauncherDetails("test.disabled", "@drawable/unsafe:*?");
        small->setPreviewOnly();
        model.addIcons({ small, large, old, hidden });
        icons.setSourceModel(&model);
        DrawArea area;
        area.setIcon(small);
        area.setPreviewShape(DrawArea::PreviewShapeCircle);
        area.setMonochromePalette(DrawArea::PaletteCustom);
        area.setCustomColors({Qt::red, Qt::cyan});
        const QString base = "app-icon-adaptive-mdpi-48x48";
        const QString mono = "app-icon-monochrome-mdpi-48x48";
        const QString oldName = "app-icon-legacy-mdpi-48x48";
        write(output.filePath(base + ".png"), "existing");
        IconExportDialog raw(icons, area, apk, {}, {});
        raw.show();
        const auto button = [](QDialog &dialog, QDialogButtonBox::ButtonRole role) -> QAbstractButton * {
            const auto *buttons = dialog.findChild<QDialogButtonBox *>();
            for (auto *button : buttons->buttons())
                if (buttons->buttonRole(button) == role) return button;
            return nullptr;
        };
        auto *start = button(raw, QDialogButtonBox::AcceptRole);
        QVERIFY(start && start->isEnabled());
        start->click();
        auto *progress = raw.findChild<QProgressBar *>();
        QCOMPARE(progress->maximum(), 4);
        QTRY_COMPARE(progress->value(), 4);
        QCOMPARE(output.entryList(QDir::Files | QDir::Hidden).size(), 5);
        QCOMPARE(read(output.filePath(base + ".png")), QByteArray("existing"));
        QCOMPARE(QImage(output.filePath(base + "-2.png")).pixelColor(0, 0), QColor(Qt::red));
        QCOMPARE(QImage(output.filePath(mono + ".png")).pixelColor(0, 0).alpha(), 0);
        QCOMPARE(QImage(output.filePath(mono + ".png")).pixelColor(24, 24).alpha(), 255);
        QCOMPARE(QImage(output.filePath(oldName + ".png")).pixelColor(0, 0), QColor(Qt::green));
        raw.close();

        icons.setShowDisabledLaunchers(true);
        IconExportDialog masked(icons, area, apk, {}, {});
        masked.show();
        const auto trees = masked.findChildren<QTreeWidget *>();
        QCOMPARE(trees.size(), 2);
        auto *root = trees.first()->topLevelItem(0);
        auto *filters = trees.last();
        root->setCheckState(0, Qt::Unchecked);
        QVERIFY(!button(masked, QDialogButtonBox::AcceptRole)->isEnabled());
        root->setCheckState(0, Qt::Checked);
        auto *densities = filters->topLevelItem(2);
        for (int i = 0; i < densities->childCount(); ++i)
            if (densities->child(i)->text(0) == "xxxhdpi") densities->child(i)->setCheckState(0, Qt::Unchecked);
        auto *variants = filters->topLevelItem(0);
        for (int i = 0; i < variants->childCount(); ++i)
            if (variants->child(i)->data(0, Qt::UserRole) == "legacy") variants->child(i)->setCheckState(0, Qt::Unchecked);
        masked.findChild<QRadioButton *>("exportPreviews")->click();
        button(masked, QDialogButtonBox::AcceptRole)->click();
        progress = masked.findChild<QProgressBar *>();
        QCOMPARE(progress->maximum(), 3);
        QTRY_COMPARE(progress->value(), 3);
        QVERIFY(QImage(output.filePath(base + "-preview.png")) == area.previewPixmap().toImage().convertToFormat(QImage::Format_ARGB32));
        const QImage themed(output.filePath(mono + "-preview.png"));
        QCOMPARE(themed.pixelColor(0, 0).alpha(), 0);
        QCOMPARE(themed.pixelColor(24, 24), QColor(Qt::red));
        QCOMPARE(themed.pixelColor(24, 28), QColor(Qt::cyan));
        QVERIFY(!output.exists(oldName + "-preview.png"));
        QCOMPARE(output.entryList({"alias-disabled-unsafe_-standard-tvdpi-*-preview.png"}).size(), 1);
        QCOMPARE(area.getIcon(), small);
        QVERIFY(!area.usesThemedPreview());
        QVERIFY(!small->isModified() && !old->isModified());
    }

    void batchExportZip()
    {
        const auto name = QCoreApplication::applicationName();
        const auto version = QCoreApplication::applicationVersion();
        const auto restore = qScopeGuard([&]() {
            QCoreApplication::setApplicationName(name);
            QCoreApplication::setApplicationVersion(version);
        });
        QCoreApplication::setApplicationName("Icon export test");
        QCoreApplication::setApplicationVersion("1.2.3");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto stem = dir.filePath(QString::fromUtf8("Иконки 1.2"));
        IconsModel model;
        IconsProxy icons;
        AdaptiveIconDescriptor adaptive;
        adaptive.xmlPath = "res/drawable/icon.xml";
        adaptive.resourceRef = "@drawable/icon";
        auto *first = new Icon(adaptive.xmlPath, solid(Qt::red), {}, adaptive, Icon::Xxxhdpi);
        adaptive.xmlPath = "res/mipmap/icon.xml";
        adaptive.resourceRef = "@mipmap/icon";
        auto *second = new Icon(adaptive.xmlPath, solid(Qt::blue), {}, adaptive, Icon::Xxxhdpi);
        auto *small = new Icon("res/mipmap/icon.png", solid(Qt::green, 48), {}, Icon::Mdpi);
        model.addIcons({first, second, small});
        icons.setSourceModel(&model);
        DrawArea area;
        area.setPreviewShape(DrawArea::PreviewShapeCircle);
        IconExportDialog dialog(icons, area, stem + ".apk", {}, {});
        dialog.show();
        auto *path = dialog.findChild<QLineEdit *>();
        auto *zip = dialog.findChild<QCheckBox *>("exportZip");
        QVERIFY(zip && !zip->isChecked());
        const auto folder = path->text();
        zip->click();
        QCOMPARE(path->text(), folder + ".zip");
        path->setText(stem);
        zip->click();
        QCOMPARE(path->text(), folder);
        zip->click();
        QCOMPARE(path->text(), stem);
        auto *densities = dialog.findChildren<QTreeWidget *>().last()->topLevelItem(2);
        for (int i = 0; i < densities->childCount(); ++i)
            if (densities->child(i)->text(0) == "mdpi") densities->child(i)->setCheckState(0, Qt::Unchecked);
        dialog.findChild<QRadioButton *>("exportPreviews")->click();
        auto *buttons = dialog.findChild<QDialogButtonBox *>();
        auto *progress = dialog.findChild<QProgressBar *>();
        write(stem + ".zip", "existing");
        write(dir.filePath("blocked"), "keep");
        path->setText(dir.filePath("blocked/test.zip"));
        buttons->accepted();
        QTRY_VERIFY(path->isEnabled());
        QCOMPARE(progress->value(), 0);
        QCOMPARE(read(dir.filePath("blocked")), QByteArray("keep"));
        path->setText(stem);
        buttons->accepted();
        QTRY_VERIFY_WITH_TIMEOUT(QFile::exists(stem + "-2.zip"), 15000);
        QCOMPARE(QDir::fromNativeSeparators(path->text()), stem + "-2.zip");
        QCOMPARE(progress->value(), 2);
        QCOMPARE(progress->maximum(), 2);
        QCOMPARE(read(stem + ".zip"), QByteArray("existing"));
        const auto bytes = read(stem + "-2.zip");
        const QByteArray comment = "Made with Icon export test 1.2.3 https://github.com/iMiKED/apk-icon-editor";
        const auto end = bytes.lastIndexOf("PK\x05\x06");
        QVERIFY(end >= 0);
        QCOMPARE(bytes.mid(end + 20), QByteArray(1, char(comment.size())) + '\0' + comment);
        QCOMPARE(QDir(dir.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).size(), 3);
        QTemporaryDir extracted;
        QVERIFY(extracted.isValid());
        QProcess reader;
        reader.setWorkingDirectory(extracted.path());
        reader.start("jar", {"xf", stem + "-2.zip"});
        QVERIFY(reader.waitForFinished());
        QCOMPARE(reader.exitCode(), 0);
        const QDir output(extracted.path());
        const auto names = output.entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
        const QString base = "app-icon-adaptive-xxxhdpi-192x192-preview";
        QCOMPARE(names.size(), 2);
        QVERIFY(names.contains(base + ".png"));
        QVERIFY(names.contains(base + "-2.png"));
        QList<QColor> colors;
        for (const auto &name : names) {
            const QImage image(output.filePath(name));
            QCOMPARE(image.size(), QSize(192, 192));
            QCOMPARE(image.pixelColor(0, 0).alpha(), 0);
            colors << image.pixelColor(96, 96);
        }
        QVERIFY(colors.contains(Qt::red) && colors.contains(Qt::blue));
    }

    void batchExportCancellation()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto apk = dir.filePath("date.apk");
        QDir output(dir.filePath("date-icons"));
        IconsModel model;
        IconsProxy icons;
        DrawArea area;
        for (int i = 1; i <= 31; ++i) {
            auto *date = new Icon("day.png", solid(Qt::red), {}, Icon::Xxxhdpi, Icon::ScopeCalendar);
            date->setCalendarDay({i, {{"days", "arrays.xml"}}});
            model.addIcons({date});
        }
        icons.setSourceModel(&model);
        IconExportDialog dialog(icons, area, apk, {}, {});
        dialog.show();
        auto *progress = dialog.findChild<QProgressBar *>();
        connect(progress, &QProgressBar::valueChanged, &dialog, [&](int value) {
            if (value == 2) QTest::keyClick(&dialog, Qt::Key_Escape);
        });
        auto *buttons = dialog.findChild<QDialogButtonBox *>();
        buttons->accepted();
        QCOMPARE(progress->maximum(), 31);
        QTRY_COMPARE(progress->value(), 2);
        QCOMPARE(output.entryList(QDir::Files | QDir::Hidden).size(), 2);
        QVERIFY(output.exists("app-day01-day-dynamic-xxxhdpi-192x192.png"));
        QVERIFY(output.exists("app-day02-day-dynamic-xxxhdpi-192x192.png"));
        dialog.close();

        for (int stopAt : {2, 31}) {
            IconExportDialog archived(icons, area, apk, {}, {});
            archived.show();
            archived.findChild<QCheckBox *>("exportZip")->click();
            auto *bar = archived.findChild<QProgressBar *>();
            connect(bar, &QProgressBar::valueChanged, &archived, [&](int value) {
                if (value != stopAt) return;
                if (stopAt == 31)
                    QTimer::singleShot(0, &archived, [&]() { QTest::keyClick(&archived, Qt::Key_Escape); });
                else
                    QTest::keyClick(&archived, Qt::Key_Escape);
            });
            archived.findChild<QDialogButtonBox *>()->accepted();
            QTRY_VERIFY(archived.findChild<QLabel *>()->text().contains("No ZIP"));
            QVERIFY(!QFile::exists(dir.filePath("date-icons.zip")));
            QCOMPARE(QDir(dir.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot),
                     QStringList{"date-icons"});
        }

        write(dir.filePath("blocked"), "keep");
        IconExportDialog failed(icons, area, apk, {}, {});
        failed.show();
        auto *days = failed.findChild<QTreeWidget *>()->topLevelItem(0)->child(0);
        QCOMPARE(days->childCount(), 31);
        days->setCheckState(0, Qt::Unchecked);
        days->child(30)->setCheckState(0, Qt::Checked);
        QCOMPARE(days->checkState(0), Qt::PartiallyChecked);
        failed.findChild<QLineEdit *>()->setText(dir.filePath("blocked"));
        failed.findChild<QDialogButtonBox *>()->accepted();
        QTRY_VERIFY(failed.findChild<QLabel *>()->text().contains("failed"));
        QCOMPARE(read(dir.filePath("blocked")), QByteArray("keep"));
        QCOMPARE(failed.findChild<QProgressBar *>()->value(), 0);
        QVERIFY(failed.findChild<QLineEdit *>()->isEnabled());
        failed.findChild<QLineEdit *>()->setText(output.path());
        failed.findChild<QDialogButtonBox *>()->accepted();
        QTRY_COMPARE(failed.findChild<QProgressBar *>()->value(), 1);
        QCOMPARE(output.entryList(QDir::Files | QDir::Hidden).size(), 3);
        QVERIFY(output.exists("app-day31-day-dynamic-xxxhdpi-192x192.png"));
    }

    void resourceDiagnostics()
    {
        using D = ResourceDiagnostics;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        fixture(root.path());
        const auto split = root.filePath("_splits/config.xxxhdpi");
        const auto ref = QStringLiteral("@drawable/foreground");
        const auto file = read(root.filePath("res/drawable/foreground.xml"));
        write(split + "/res/drawable-xxxhdpi/foreground.xml", file);
        write(root.filePath("res/drawable-night/foreground.xml"), file);
        write(root.filePath("res/drawable-v35/foreground.xml"), file);
        const auto model = Apk::File::previewIcons(Apk::File::prepare(root.path(), {split}, Qt::LeftToRight, false, {34, Mode::Day}));
        const auto icons = adaptiveIcons(*model);
        QCOMPARE(icons.size(), 7);
        for (const auto *icon : icons) {
            const auto &trace = icon->resourceDiagnostics();
            QCOMPARE(decisions(trace, D::NewerApi, ref, "drawable-v35/foreground.xml"), 1);
            QCOMPARE(decisions(trace, D::OtherMode, ref, "[base] res/drawable-night/foreground.xml"), 1);
            QCOMPARE(decisions(trace, D::Selected, "@mipmap/launcher", "[base] res/mipmap-anydpi-v26/launcher.xml"), 1);
            QCOMPARE(decisions(trace, D::OtherFormat, "@mipmap/launcher", "launcher.png"), 2);
            const bool small = icon->getType() == Icon::Ldpi || icon->getType() == Icon::Mdpi;
            QCOMPARE(decisions(trace, small ? D::Alternative : D::Selected, ref, "[split:config.xxxhdpi]"), 1);
            QCOMPARE(decisions(trace, small ? D::Selected : D::Alternative, ref, "[base] res/drawable/foreground.xml"), 1);
            int selected = -1, alternative = -1;
            for (const auto &entry : trace.entries) {
                if (entry.reference != ref) continue;
                if (entry.reason == D::Selected) selected = entry.score;
                if (entry.reason == D::Alternative) alternative = entry.score;
            }
            QVERIFY(selected >= 0 && selected < alternative);
        }
        ResourceDialog dialog(icons.first(), model->resourceIssues(), "34 / Day", nullptr);
        auto *tree = dialog.findChild<QTreeWidget *>();
        QVERIFY(tree);
        QVERIFY(tree->findItems(ref, Qt::MatchExactly).size() == 1);
        const auto *group = tree->findItems(ref, Qt::MatchExactly).first();
        QCOMPARE(group->childCount(), 4);
        QCOMPARE(group->child(0)->text(0), QString("Selected"));
        if (QGuiApplication::platformName() == "offscreen") {
            for (auto *button : dialog.findChildren<QPushButton *>())
                if (button->text() == "Copy report") button->click();
            const auto report = QApplication::clipboard()->text();
            QVERIFY(report.contains("34 / Day"));
            QVERIFY(report.contains("[split:config.xxxhdpi]"));
            QVERIFY(report.contains(ref));
        }
    }

    void diagnosticFallbacks()
    {
        using D = ResourceDiagnostics;
        QTemporaryDir root;
        QVERIFY(root.isValid());
        fixture(root.path());
        const auto legacy = Apk::File::previewIcons(Apk::File::prepare(root.path(), {}, Qt::LeftToRight, false, {25, Mode::Night}));
        QCOMPARE(legacy->rowCount(), 2);
        const auto &trace = legacy->first()->resourceDiagnostics();
        QCOMPARE(decisions(trace, D::NewerApi, "@mipmap/launcher", "launcher.xml"), 1);
        QCOMPARE(decisions(trace, D::Separate, "@mipmap/launcher", "launcher.png"), 1);
        QCOMPARE(decisions(trace, D::Selected, "@mipmap/launcher", "launcher.png"), 1);
        QVERIFY(legacy->resourceIssues().entries.isEmpty());

        write(root.filePath("AndroidManifest.xml"),
              "<manifest xmlns:android='http://schemas.android.com/apk/res/android' package='test.app'>"
              "<application android:theme='@style/App.Blue' android:icon='@drawable/test'/></manifest>");
        write(root.filePath("res/values/styles.xml"),
              "<resources><style name='App.Blue'/><style name='App'><item name='logo'>?attr/missing</item></style></resources>");
        write(root.filePath("res/drawable/test.xml"),
              "<adaptive-icon xmlns:android='http://schemas.android.com/apk/res/android'>"
              "<foreground android:drawable='?attr/logo'/></adaptive-icon>");
        Apk::File failed(root.path());
        QCOMPARE(failed.iconsModel.rowCount(), 0);
        const auto &issues = failed.iconsModel.resourceIssues();
        QCOMPARE(decisions(issues, D::NoMatch, "@drawable/test", {}), 1);
        QCOMPARE(decisions(issues, D::Unresolved, "?attr/missing", "@style/App.Blue"), 1);
        QCOMPARE(decisions(issues, D::Inherited, "@style/App.Blue / logo", "-> App"), 1);
        QCOMPARE(decisions(issues, D::Resolved, "?attr/logo", "?attr/missing"), 1);
        ResourceDialog dialog(nullptr, issues, "All resources", nullptr);
        const auto *tree = dialog.findChild<QTreeWidget *>();
        QVERIFY(tree && tree->isColumnHidden(1));
        QVERIFY(!tree->findItems("?attr/missing", Qt::MatchExactly).isEmpty());
    }

    void diagnosticTieAndCycle()
    {
        using D = ResourceDiagnostics;
        QTemporaryDir root;
        write(root.filePath("res/values/a.xml"), "<resources><color name='brand'>#ffff00</color></resources>");
        write(root.filePath("res/values/b.xml"), "<resources><color name='brand'>#00ffff</color>"
              "<color name='loop'>@color/loop</color></resources>");
        const ResourceResolver resolver(root.path());
        resolver.beginDiagnostics();
        const ResourceRef ref("@color/brand");
        QCOMPARE(resolver.resolveColor(ref).color, QColor(Qt::yellow));
        QCOMPARE(resolver.resolveColor(ref).color, QColor(Qt::yellow));
        QVERIFY(!resolver.resolveColor(ResourceRef("@color/loop")).found);
        const auto trace = resolver.takeDiagnostics();
        QCOMPARE(decisions(trace, D::Selected, ref.original(), "[base] res/values/a.xml"), 1);
        QCOMPARE(decisions(trace, D::Alternative, ref.original(), "[base] res/values/b.xml"), 1);
        QCOMPARE(decisions(trace, D::Cycle, "@color/loop", "@color/loop"), 1);
        resolver.beginDiagnostics();
        QVERIFY(resolver.takeDiagnostics().entries.isEmpty());
    }

    void diagnosticValues()
    {
        using D = ResourceDiagnostics;
        QTemporaryDir root;
        const auto ref = QStringLiteral("@color/tint");
        write(root.filePath("res/values/colors.xml"), "<resources><color name='tint'>#ff0000</color></resources>");
        write(root.filePath("res/values-v31/colors.xml"),
              "<resources><color name='tint'>@android:color/white</color></resources>");
        write(root.filePath("res/values-night/colors.xml"), "<resources><color name='tint'>#ff00ff</color></resources>");
        for (const int api : {30, 31}) {
            const ResourceResolver resolver(root.path(), {}, {}, Qt::LeftToRight, {api, Mode::Day});
            resolver.beginDiagnostics();
            const auto color = resolver.resolveColor(ResourceRef(ref));
            QCOMPARE(color.color, QColor(api == 30 ? Qt::red : Qt::white));
            const auto trace = resolver.takeDiagnostics();
            QCOMPARE(decisions(trace, api == 30 ? D::Selected : D::Alternative, ref, "values/colors.xml"), 1);
            QCOMPARE(decisions(trace, api == 30 ? D::NewerApi : D::Selected, ref, "values-v31/colors.xml"), 1);
            QCOMPARE(decisions(trace, D::OtherMode, ref, "values-night/colors.xml"), 1);
        }
    }

    void launcherThemes()
    {
        QTemporaryDir dir, split;
        write(dir.filePath("AndroidManifest.xml"),
              "<manifest xmlns:android='http://schemas.android.com/apk/res/android' package='test.app'>"
              "<application android:theme='@style/App' android:icon='@drawable/main'>"
              "<activity android:name='.Main' android:theme='@style/Activity' android:icon='@drawable/other'>"
              "<intent-filter><category android:name='android.intent.category.LAUNCHER'/></intent-filter></activity>"
              "<activity-alias android:name='.Shortcut' android:targetActivity='test.app.Main' android:icon='@drawable/shortcut'>"
              "<intent-filter><category android:name='android.intent.category.LAUNCHER'/></intent-filter></activity-alias>"
              "</application></manifest>");
        write(dir.filePath("res/values/styles.xml"),
              "<resources><style name='App'><item name='brand'>#ff0000</item></style>"
              "<style name='Activity' parent='Extra'/></resources>");
        write(split.filePath("res/values/styles.xml"),
              "<resources><style name='Extra'><item name='brand'>@android:color/holo_blue_dark</item></style></resources>");
        for (auto name : {"main", "other", "shortcut"})
            write(dir.filePath(QString("res/drawable/%1.xml").arg(name)),
                  "<shape xmlns:android='http://schemas.android.com/apk/res/android'><solid android:color='?attr/brand'/></shape>");
        Apk::File apk(dir.path(), {split.path()});
        QCOMPARE(apk.iconsModel.rowCount(), 21);
        for (int i = 0; i < apk.iconsModel.rowCount(); ++i) {
            const auto icon = static_cast<Icon *>(apk.iconsModel.index(i, 0).internalPointer());
            const bool app = icon->getScope() == Icon::ScopeApplication;
            QCOMPARE(icon->getPixmap().toImage().pixelColor(12, 12), QColor(app ? "#ff0000" : "#0099cc"));
            QCOMPARE(icon->isReadOnly(), !app);
        }
    }

    void themedAdaptiveReplacement()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto manifest = dir.filePath("AndroidManifest.xml");
        write(manifest, read(manifest).replace("<application ", "<application android:theme='@style/App' "));
        const auto xml = dir.filePath("res/mipmap-anydpi-v26/launcher.xml");
        const auto originalXml = read(xml).replace("@drawable/foreground", "@drawable/logo")
                                          .replace("@android:color/white", "?attr/paper");
        write(xml, originalXml);
        const auto styles = dir.filePath("res/values/styles.xml");
        write(styles, "<resources><style name='App'><item name='paper'>@android:color/holo_red_light</item>"
                      "<item name='art'>@drawable/shared</item></style><drawable name='logo'>?art</drawable></resources>");
        const auto path = dir.filePath("res/drawable/shared.png");
        QVERIFY(solid(Qt::blue).save(path));
        const auto originalImage = read(path);
        const auto originalStyles = read(styles);
        Apk::File apk(dir.path());
        const auto icons = adaptiveIcons(apk.iconsModel);
        QCOMPARE(icons.size(), 7);
        const auto &layer = icons.first()->getAdaptiveDescriptor();
        QCOMPARE(layer.backgroundColor, QColor("#ff4444"));
        QCOMPARE(layer.foregroundPath, path);
        QVERIFY(layer.needsXmlPatch());
        QVERIFY(apk.iconsModel.replaceAdaptive(icons.first(), solid(Qt::green), {}, false));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(path), originalImage);
        QCOMPARE(read(styles), originalStyles);
        Apk::File reopened(dir.path());
        const auto edited = adaptiveIcons(reopened.iconsModel);
        QCOMPARE(edited.size(), 7);
        QCOMPARE(edited.first()->getPixmap().toImage().pixelColor(18, 18), QColor(Qt::green));
        QVERIFY(apk.iconsModel.revert(icons.first()));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(xml), originalXml);
    }

    void frameworkColors()
    {
        QTemporaryDir dir;
        write(dir.filePath("res/values/colors.xml"),
              "<resources><color name='brand'>@android:color/holo_blue_dark</color>"
              "<color name='private_tone'>#ff0000</color></resources>");
        const ResourceResolver resolver(dir.path());
        QCOMPARE(resolver.resolveColor(ResourceRef("@color/brand")).color, QColor("#0099cc"));
        QCOMPARE(resolver.resolveColor(ResourceRef("@android:color/transparent")).color, QColor(Qt::transparent));
        QCOMPARE(resolver.resolveColor(ResourceRef("#8abc")).color, QColor("#88aabbcc"));
        QVERIFY(!resolver.resolveColor(ResourceRef("@android:color/private_tone")).found);
        const ResourceRef neutral("@android:color/system_neutral2_600");
        QCOMPARE(resolver.resolveColor(neutral).color, QColor("#5c5e67"));
        const ResourceResolver old(dir.path(), {}, {}, Qt::LeftToRight, {30, Mode::Day});
        QVERIFY(!old.resolveColor(neutral).found);
        const ResourceRef surface("@android:color/system_on_surface_dark");
        const ResourceResolver api33(dir.path(), {}, {}, Qt::LeftToRight, {33, Mode::Night});
        const ResourceResolver api34(dir.path(), {}, {}, Qt::LeftToRight, {34, Mode::Day});
        QVERIFY(!api33.resolveColor(surface).found);
        QCOMPARE(api34.resolveColor(surface).color, QColor("#e2e2e9"));
        QVERIFY(!resolver.resolveColor(ResourceRef("@android:color/system_accent1_999")).found);
    }

    void styleColors()
    {
        QTemporaryDir dir;
        write(dir.filePath("res/values/app.xml"),
              "<resources><style name='Base' parent='@android:style/Theme.Material.Light.NoActionBar'>"
              "<item name='android:colorAccent'>@android:color/holo_red_dark</item>"
              "<item name='colorAccent'>?attr/brand</item><item name='brand'>#ff0000</item></style>"
              "<style name='Base.Dark'><item name='brand'>@color/link</item></style>"
              "<style name='Base.Dark.Child' parent='@style/Base'/><style name='Base.Empty' parent=''/>"
              "<item name='Alias' type='style'>@style/Base.Dark</item>"
              "<color name='link'>#3366cc</color><color name='fill'>?colorAccent</color>"
              "<style name='Paint'><item name='android:fillColor'>@color/fill</item></style></resources>");
        write(dir.filePath("res/values-night-v33/overrides.xml"),
              "<resources><style name='Base.Dark'><item name='brand'>#00ff00</item></style></resources>");
        write(dir.filePath("res/color/tint.xml"),
              "<selector xmlns:android='http://schemas.android.com/apk/res/android'>"
              "<item android:state_pressed='true' android:color='#000000'/>"
              "<item android:color='?attr/colorAccent' android:alpha='0.5'/></selector>");
        ResourceResolver resolver(dir.path(), {}, {}, Qt::LeftToRight, {33, Mode::Day});
        resolver.setTheme("@style/Alias");
        QCOMPARE(resolver.resolveColor(ResourceRef("?android:attr/colorAccent")).color, QColor("#cc0000"));
        QCOMPARE(resolver.resolveColor(ResourceRef("?android:colorBackground")).color, QColor("#fafafa"));
        QCOMPARE(resolver.resolveColor(ResourceRef("?attr/colorAccent")).color, QColor("#3366cc"));
        const QByteArray path = "<path style='@style/Paint' android:pathData='M0,0H48V48H0Z'/>";
        QCOMPARE(vectorImage(resolver, path).pixelColor(24, 24), QColor("#3366cc"));
        const auto tinted = vectorImage(resolver, path, "android:tint='@color/tint'").pixelColor(24, 24);
        QVERIFY(qAbs(tinted.alpha() - 128) <= 1 && qAbs(tinted.blue() - 204) <= 1);
        resolver.setTheme("@style/Base.Dark.Child");
        QCOMPARE(resolver.resolveColor(ResourceRef("@color/fill")).color, QColor(Qt::red));
        resolver.setTheme("@style/Base.Empty");
        QVERIFY(!resolver.resolveColor(ResourceRef("?brand")).found);
        for (int api : {32, 33}) {
            ResourceResolver night(dir.path(), {}, {}, Qt::LeftToRight, {api, Mode::Night});
            night.setTheme("@style/Base.Dark");
            QCOMPARE(vectorImage(night, path).pixelColor(24, 24), QColor(api == 33 ? "#00ff00" : "#3366cc"));
        }
    }

    void styleCycles()
    {
        QTemporaryDir dir;
        write(dir.filePath("res/values/themes.xml"),
              "<resources><style name='One' parent='Two'><item name='a'>?b</item></style>"
              "<style name='Two' parent='One'><item name='b'>@color/c</item></style>"
              "<color name='c'>?attr/a</color></resources>");
        write(dir.filePath("res/color/loop.xml"), "<selector><item color='@color/loop'/></selector>");
        ResourceResolver resolver(dir.path());
        resolver.setTheme("@style/One");
        for (auto value : {"?missing", "?attr/a", "?b", "@color/c", "@color/loop", "@color/missing"})
            QVERIFY2(!resolver.resolveColor(ResourceRef(value)).found, value);
    }

    void themedPaint()
    {
        QTemporaryDir dir;
        write(dir.filePath("res/values/styles.xml"),
              "<resources><style name='App'><item name='paint'>@style/Paint</item></style>"
              "<style name='Paint'><item name='android:fillColor'>#ff0000</item></style>"
              "<style name='Night'><item name='android:fillColor'>@color/shading</item></style></resources>");
        write(dir.filePath("res/values-night/aliases.xml"),
              "<resources><item name='Paint' type='style'>@style/Night</item></resources>");
        write(dir.filePath("res/color/shading.xml"),
              "<gradient xmlns:android='http://schemas.android.com/apk/res/android' android:endX='48'"
              " android:startColor='@android:color/black' android:endColor='?android:colorAccent'/>");
        write(dir.filePath("res/values/parent.xml"),
              "<resources><style name='Theme' parent='@style/App'><item name='android:colorAccent'>#0000ff</item></style></resources>");
        const QByteArray path = "<path style='?attr/paint' android:pathData='M0,0H48V48H0Z'/>";
        ResourceResolver resolver(dir.path());
        resolver.setTheme("@style/Theme");
        QCOMPARE(vectorImage(resolver, path).pixelColor(24, 24), QColor(Qt::red));
        ResourceResolver night(dir.path(), {}, {}, Qt::LeftToRight, {34, Mode::Night});
        night.setTheme("@style/Theme");
        const auto image = vectorImage(night, path);
        QVERIFY(image.pixelColor(4, 24).blue() < 30);
        QVERIFY(image.pixelColor(43, 24).blue() > 220);
        const auto direct = QByteArray(path).replace("<path ", "<path android:fillColor='#00ff00' ");
        QCOMPARE(vectorImage(night, direct).pixelColor(24, 24), QColor(Qt::green));
    }

    void protonTheme()
    {
        const auto input = qEnvironmentVariable("PROTON_APK");
        if (input.isEmpty()) QSKIP("Set PROTON_APK to Proton Calendar 2.34.2");
        QTemporaryDir dir;
        const auto root = dir.filePath("app");
        QVERIFY(apktool({ "d", input, "-s", "--res-resolve-mode", "greedy", "-o", root, "-p", dir.filePath("framework") }));
        const Manifest manifest(root + "/AndroidManifest.xml", root + "/apktool.yml");
        ResourceResolver resolver(root);
        resolver.setTheme(manifest.applicationTheme());
        QCOMPARE(resolver.resolveColor(ResourceRef("?colorPrimary")).color, QColor("#6d4aff"));
        const auto node = resolver.xmlRoot(root + "/res/drawable/ic_calendar_checkmark.xml");
        const auto checkmark = AndroidVectorRenderer::render(resolver, node, QSize(192, 192));
        QCOMPARE(checkmark.pixelColor(96, 30), QColor("#6d4aff"));
    }

    void androidApiLevels()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto defaults = ResourceConfiguration::apiLevels(dir.filePath("missing.ini"));
        QCOMPARE(defaults.value(21), QStringLiteral("5.0 (Lollipop)"));
        QCOMPARE(defaults.value(32), QStringLiteral("12L (Snow Cone)"));
        QCOMPARE(defaults.value(34), QStringLiteral("14 (Upside Down Cake)"));
        QCOMPARE(defaults.value(37), QStringLiteral("17 (Cinnamon Bun)"));

        const auto path = dir.filePath("android-api.ini");
        write(path, "[Android]\n38=18 (Test Name)\n26=8.0\n32=12L\n0=bad\n-1=bad\nabc=bad\n39=\n[Other]\n40=20\n");
        const auto levels = ResourceConfiguration::apiLevels(path);
        QCOMPARE(levels.keys(), QList<int>({26, 32, 38}));
        QCOMPARE(levels.value(38), QStringLiteral("18 (Test Name)"));
        QCOMPARE(levels.value(26), QStringLiteral("8.0"));

        const auto invalid = dir.filePath("invalid.ini");
        write(invalid, "[Android]\n0=bad\nfoo=bar\n");
        QCOMPARE(ResourceConfiguration::apiLevels(invalid), defaults);
    }

    void resourceLocales()
    {
        using D = ResourceDiagnostics;
        QCOMPARE(ResourceArsc::localeTag({"mcc310", "en", "rUS", "v26"}), "en-US");
        QCOMPARE(ResourceArsc::localeTag({"b+es+419"}), "es-419");
        QCOMPARE(ResourceArsc::localeTag({"b+fil+PH"}), "fil-PH");
        QCOMPARE(ResourceArsc::localeTag({"iw"}), "he");
        QVERIFY(ResourceArsc::localeTag({"tv", "tvdpi", "ldrtl"}).isEmpty());
        QTemporaryDir root, split;
        QVERIFY(root.isValid() && split.isValid());
        for (const auto &folder : {"drawable", "drawable-en", "drawable-en-rGB", "drawable-ru",
                                   "drawable-b+zh+Hans", "drawable-b+zh+Hant", "drawable-en-rUS-v36"}) {
            write(root.filePath(QString("res/%1/badge.xml").arg(folder)), "<vector/>");
        }
        write(split.filePath("res/drawable-en-rUS/badge.xml"), "<vector/>");
        write(split.filePath("res/values-ar/strings.xml"), "<resources/>");
        const auto badge = ResourceRef("@drawable/badge");
        const auto resolver = [&](const QString &locale) {
            return ResourceResolver(root.path(), {split.path()}, {}, Qt::LeftToRight, {34, Mode::Day, locale});
        };
        const auto us = resolver("en-US");
        QCOMPARE(us.availableLocales(), QStringList({"ar", "en", "en-GB", "en-US", "ru", "zh-Hans", "zh-Hant"}));
        us.beginDiagnostics();
        QCOMPARE(us.resolveXml(badge).filePath, split.filePath("res/drawable-en-rUS/badge.xml"));
        const auto trace = us.takeDiagnostics();
        QCOMPARE(decisions(trace, D::OtherLocale, "@drawable/badge", "drawable-en-rGB/"), 1);
        QCOMPARE(decisions(trace, D::PreferLocale, "@drawable/badge", "drawable-en/"), 1);
        QCOMPARE(decisions(trace, D::NewerApi, "@drawable/badge", "drawable-en-rUS-v36/"), 1);
        QCOMPARE(resolver("en-AU").resolveXml(badge).filePath, root.filePath("res/drawable-en/badge.xml"));
        QCOMPARE(resolver("zh-Hans").resolveXml(badge).filePath, root.filePath("res/drawable-b+zh+Hans/badge.xml"));
        QCOMPARE(resolver("zh-TW").resolveXml(badge).filePath, root.filePath("res/drawable-b+zh+Hant/badge.xml"));
        for (const auto &tag : {"", "ar", "fr-CA"})
            QCOMPARE(resolver(tag).resolveXml(badge).filePath, root.filePath("res/drawable/badge.xml"));
        write(root.filePath("res/drawable-zh-rTW/badge.xml"), "<vector/>");
        QCOMPARE(resolver("zh-Hans-TW").resolveXml(badge).filePath, root.filePath("res/drawable-b+zh+Hans/badge.xml"));
    }

    void localizedThemeAndAlias()
    {
        QTemporaryDir root, split;
        write(root.filePath("res/values/styles.xml"),
              "<resources><style name='App.Base' parent='Palette'/><style name='Palette'>"
              "<item name='brand'>#ff0000</item></style><color name='accent'>#00ff00</color></resources>");
        write(split.filePath("res/values-en/styles.xml"),
              "<resources><style name='Palette'><item name='brand'>@color/accent</item></style></resources>");
        write(split.filePath("res/values-en-rGB/alias.xml"),
              "<resources><color name='accent'>@color/blue</color><color name='blue'>#0000ff</color></resources>");
        const auto brand = [&](const QString &tag) {
            ResourceResolver resolver(root.path(), {split.path()}, {}, Qt::LeftToRight, {34, Mode::Day, tag});
            resolver.setTheme("@style/App.Base");
            return resolver.resolveColor(ResourceRef("?attr/brand")).color;
        };
        QCOMPARE(brand("en-GB"), QColor(Qt::blue));
        QCOMPARE(brand("en-US"), QColor(Qt::green));
        QCOMPARE(brand("ru"), QColor(Qt::red));
    }

    void resourceDirection()
    {
        using D = ResourceDiagnostics;
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        for (const auto &folder : {"drawable", "drawable-night", "drawable-ldrtl", "drawable-ldltr"})
            write(dir.filePath(QString("res/%1/mark.xml").arg(folder)), "<vector/>");
        write(dir.filePath("res/values-night/colors.xml"), "<resources><color name='ink'>#000000</color></resources>");
        write(dir.filePath("res/values-ldrtl/colors.xml"), "<resources><color name='ink'>#0000ff</color></resources>");
        write(dir.filePath("res/values-ar/colors.xml"), "<resources><color name='ink'>#ff0000</color></resources>");
        const ResourceResolver rtl(dir.path(), {}, {}, Qt::LeftToRight, {34, Mode::Night, "ar"});
        const ResourceResolver ltr(dir.path(), {}, {}, Qt::RightToLeft, {34, Mode::Night, "ar", Qt::LeftToRight});
        const ResourceResolver fallback(dir.path(), {}, {}, Qt::RightToLeft, {34, Mode::Night});
        QCOMPARE(rtl.layoutDirection(), Qt::RightToLeft);
        QCOMPARE(ltr.layoutDirection(), Qt::LeftToRight);
        QCOMPARE(fallback.layoutDirection(), Qt::RightToLeft);
        QCOMPARE(rtl.resolveColor(ResourceRef("@color/ink")).color, QColor(Qt::red));
        QCOMPARE(fallback.resolveColor(ResourceRef("@color/ink")).color, QColor(Qt::blue));
        const auto mark = ResourceRef("@drawable/mark");
        rtl.beginDiagnostics();
        QCOMPARE(rtl.resolveXml(mark).filePath, dir.filePath("res/drawable-ldrtl/mark.xml"));
        const auto trace = rtl.takeDiagnostics();
        QCOMPARE(decisions(trace, D::OtherDirection, "@drawable/mark", "drawable-ldltr/"), 1);
        QCOMPARE(decisions(trace, D::PreferDirection, "@drawable/mark", "drawable-night/"), 1);
        QCOMPARE(ltr.resolveXml(mark).filePath, dir.filePath("res/drawable-ldltr/mark.xml"));
        const QByteArray shape = "<path android:pathData='M0,0 H16 V48 H0 Z' android:fillColor='@color/ink'/>";
        const QByteArray mirror = "android:autoMirrored='true'";
        QCOMPARE(vectorImage(rtl, shape), vectorImage(ltr, shape, mirror));
        const auto image = vectorImage(rtl, shape, mirror);
        QCOMPARE(image.pixelColor(42, 24), QColor(Qt::red));
        QCOMPARE(image.pixelColor(6, 24).alpha(), 0);
    }

    void localeBeforeFormat()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        QVERIFY(QDir().mkpath(dir.filePath("res/mipmap-ru-mdpi")));
        QVERIFY(solid(Qt::yellow, 48).save(dir.filePath("res/mipmap-ru-mdpi/launcher.png")));
        const auto preview = [&](const QString &language) {
            return Apk::File::previewIcons(Apk::File::prepare(dir.path(), {}, Qt::LeftToRight, false, {34, Mode::Day, language}));
        };
        const auto russian = preview("ru-RU");
        QCOMPARE(russian->rowCount(), 1);
        QCOMPARE(russian->first()->getPixmap().toImage().pixelColor(12, 12), QColor(Qt::yellow));
        QCOMPARE(adaptiveIcons(*preview("en")).size(), 7);
        QCOMPARE(adaptiveIcons(*preview({})).size(), 7);
    }

    void independentResourceFilters()
    {
        QTemporaryDir root;
        QVERIFY(root.isValid());
        fixture(root.path());
        const auto foreground = read(root.filePath("res/drawable/foreground.xml"));
        const auto variant = [&](const QString &folder, const QByteArray &color) {
            write(root.filePath("res/drawable-" + folder + "/foreground.xml"),
                  QByteArray(foreground).replace("#ffff0000", color));
        };
        variant("ar", "#ffffaa00");
        variant("ldrtl", "#ff00ff00");
        variant("night", "#ff0000ff");
        variant("notnight", "#ff00ffff");
        variant("ar-ldrtl-night-v34", "#ffff00ff");
        const auto preview = [&](ResourceConfiguration config, QColor expected) {
            QVERIFY(config.isPreview());
            const auto view = Apk::File::previewIcons(Apk::File::prepare(root.path(), {}, Qt::LeftToRight, false, config));
            const auto icons = adaptiveIcons(*view);
            QCOMPARE(icons.size(), 7);
            QVERIFY(icons.first()->isReadOnly());
            QCOMPARE(icons.first()->getPixmap().toImage().pixelColor(12, 12), expected);
        };
        QVERIFY(!ResourceConfiguration{}.isPreview());
        preview({34}, Qt::red);
        preview({0, Mode::Day}, Qt::cyan);
        preview({0, Mode::Night}, Qt::blue);
        preview({0, Mode::Default, "ar"}, QColor("#ffaa00"));
        preview({0, Mode::Default, {}, Qt::LeftToRight}, Qt::red);
        preview({0, Mode::Default, {}, Qt::RightToLeft}, Qt::green);
        preview({0, Mode::Night, "ar"}, Qt::magenta);
        preview({33, Mode::Night, "ar"}, QColor("#ffaa00"));
        preview({34, Mode::Night, "ar", Qt::LeftToRight}, QColor("#ffaa00"));
        preview({34, Mode::Night, "ar", Qt::RightToLeft}, Qt::magenta);
    }

    void unrestrictedResourceApi()
    {
        using D = ResourceDiagnostics;
        QTemporaryDir dir;
        const auto badge = ResourceRef("@drawable/badge");
        const auto color = ResourceRef("@color/ink");
        write(dir.filePath("res/drawable/badge.xml"), "<adaptive-icon/>");
        write(dir.filePath("res/drawable-v38/logo.xml"), "<vector/>");
        write(dir.filePath("res/drawable-mdpi/logo.xml"), "<vector/>");
        write(dir.filePath("res/values/refs.xml"), "<resources><color name='ink'>#000000</color></resources>");
        write(dir.filePath("res/values-v38/refs.xml"), "<resources><color name='ink'>#ffffff</color></resources>");
        write(dir.filePath("res/values-ldrtl-night/refs.xml"), "<resources><color name='ink'>#ff0000</color></resources>");
        const ResourceResolver rtl(dir.path(), {}, {}, Qt::LeftToRight, {0, Mode::Default, "ar"});
        QCOMPARE(rtl.resolveColor(color).color, QColor(Qt::white));
        const ResourceResolver all(dir.path(), {}, {}, Qt::LeftToRight, {0, Mode::Day});
        all.beginDiagnostics();
        QVERIFY(all.resolveXml(badge).found);
        QCOMPARE(all.resolveColor(color).color, QColor(Qt::white));
        QCOMPARE(all.resolveXml(ResourceRef("@drawable/logo"), Icon::Mdpi).filePath,
                 dir.filePath("res/drawable-mdpi/logo.xml"));
        const auto trace = all.takeDiagnostics();
        QCOMPARE(decisions(trace, D::NewerApi, "@color/ink", {}), 0);
        QCOMPARE(decisions(trace, D::NeedsApi26, "@drawable/badge", {}), 0);
        const ResourceResolver old(dir.path(), {}, {}, Qt::LeftToRight, {25});
        QVERIFY(!old.resolveXml(badge).found);
        QCOMPARE(old.resolveColor(color).color, QColor(Qt::black));
    }

    void resourceConfigurations()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto layer = ResourceRef("@drawable/badge");
        const auto color = ResourceRef("@color/accent");
        const auto alias = ResourceRef("@drawable/alias");
        for (const auto &folder : {"drawable", "drawable-night-v31", "drawable-night-v34", "drawable-v33",
                                   "drawable-notnight-v34", "drawable-v40"}) {
            write(dir.filePath(QString("res/%1/badge.xml").arg(folder)), "<vector/>");
        }
        write(dir.filePath("res/values/default.xml"),
              "<resources><color name='accent'>#ff0000</color><color name='tint'>#00ff00</color>"
              "<item name='alias' type='drawable'>@drawable/badge</item></resources>");
        write(dir.filePath("res/values-night/refs.xml"),
              "<resources><color name='accent'>@color/tint</color><item name='alias' type='drawable'>@drawable/moon</item></resources>");
        write(dir.filePath("res/values-night-v33/refs.xml"), "<resources><color name='accent'>#0000ff</color></resources>");
        write(dir.filePath("res/drawable-night/moon.xml"), "<vector/>");
        const ResourceResolver day(dir.path(), {}, {}, Qt::LeftToRight, {33, Mode::Day});
        const ResourceResolver night(dir.path(), {}, {}, Qt::LeftToRight, {33, Mode::Night});
        const ResourceResolver older(dir.path(), {}, {}, Qt::LeftToRight, {30, Mode::Night});
        const ResourceResolver newer(dir.path(), {}, {}, Qt::LeftToRight, {37, Mode::Day});
        QCOMPARE(day.resolveXml(layer).filePath, dir.filePath("res/drawable-v33/badge.xml"));
        QCOMPARE(night.resolveXml(layer).filePath, dir.filePath("res/drawable-night-v31/badge.xml"));
        QCOMPARE(older.resolveXml(layer).filePath, dir.filePath("res/drawable/badge.xml"));
        QCOMPARE(newer.resolveXml(layer).filePath, dir.filePath("res/drawable-notnight-v34/badge.xml"));
        QCOMPARE(day.resolveColor(color).color, QColor(Qt::red));
        QCOMPARE(older.resolveColor(color).color, QColor(Qt::green));
        QCOMPARE(night.resolveColor(color).color, QColor(Qt::blue));
        QCOMPARE(day.resolveXml(alias).filePath, day.resolveXml(layer).filePath);
        QCOMPARE(night.resolveXml(alias).filePath, dir.filePath("res/drawable-night/moon.xml"));
        QVERIFY(!day.resolveXml(ResourceRef("@drawable/moon")).found);
    }

    void resourceModeBeforeFormat()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        fixture(dir.path());
        const auto preview = [&](int api, Mode mode) {
            return Apk::File::previewIcons(Apk::File::prepare(dir.path(), {}, Qt::LeftToRight, false, {api, mode}));
        };
        QVERIFY(QDir().mkpath(dir.filePath("res/mipmap-night-mdpi-v31")));
        QVERIFY(solid(Qt::yellow, 48).save(dir.filePath("res/mipmap-night-mdpi-v31/launcher.png")));
        const auto night = preview(31, Mode::Night);
        QCOMPARE(night->rowCount(), 1);
        QCOMPARE(night->first()->getPixmap().toImage().pixelColor(12, 12), QColor(Qt::yellow));
        QCOMPARE(adaptiveIcons(*preview(30, Mode::Night)).size(), 7);
        QCOMPARE(adaptiveIcons(*preview(31, Mode::Day)).size(), 7);
        write(dir.filePath("res/mipmap-notnight-anydpi-v32/launcher.xml"),
              read(dir.filePath("res/mipmap-anydpi-v26/launcher.xml")));
        const auto day = preview(32, Mode::Day);
        QCOMPARE(day->rowCount(), 7);
        QVERIFY(day->first()->getFilename().contains("-notnight-"));
        QVERIFY(!preview(32, Mode::Night)->first()->isAdaptiveIcon());
    }

    void resourcePreview()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        fixture(dir.path());
        const auto xml = dir.filePath("res/mipmap-anydpi-v26/launcher.xml");
        const auto data = read(xml);
        write(dir.filePath("res/mipmap-anydpi-v33/launcher.xml"), data);
        write(dir.filePath("res/drawable-night/foreground.xml"),
              read(dir.filePath("res/drawable/foreground.xml")).replace("#ffff0000", "#ff0000ff"));
        QVERIFY(QDir().mkpath(dir.filePath("res/mipmap-mdpi-v25")));
        QVERIFY(solid(Qt::yellow, 48).save(dir.filePath("res/mipmap-mdpi-v25/launcher.png")));
        const auto preview = [&](int api, Mode mode) {
            return Apk::File::previewIcons(Apk::File::prepare(dir.path(), {}, Qt::LeftToRight, false, {api, mode}));
        };
        Apk::File editor(dir.path());
        const auto old = preview(25, Mode::Night);
        QCOMPARE(old->rowCount(), 2);
        QVERIFY(adaptiveIcons(*old).isEmpty());
        QVERIFY(old->first()->isReadOnly());
        QCOMPARE(old->first()->getPixmap().toImage().pixelColor(12, 12), QColor(Qt::yellow));
        for (int api : {26, 32, 33}) {
            const auto view = preview(api, api == 33 ? Mode::Night : Mode::Day);
            const auto icons = adaptiveIcons(*view);
            QCOMPARE(icons.size(), 7);
            for (auto *icon : icons) {
                QVERIFY(icon->isReadOnly());
                QVERIFY(icon->getFilename().contains(api == 33 ? "v33" : "v26"));
                QCOMPARE(icon->getPixmap().toImage().pixelColor(12, 12), QColor(api == 33 ? Qt::blue : Qt::red));
            }
        }
        QVERIFY(!adaptiveIcons(editor.iconsModel).first()->isReadOnly());
        QCOMPARE(read(xml), data);
        write(dir.filePath("AndroidManifest.xml"), read(dir.filePath("AndroidManifest.xml")).replace("@mipmap/launcher", "@drawable/only"));
        write(dir.filePath("res/drawable/only.xml"), data);
        QCOMPARE(preview(25, Mode::Day)->rowCount(), 0);
        QCOMPARE(preview(26, Mode::Day)->rowCount(), 7);
    }

    void densitySpecificLayers()
    {
        QTemporaryDir dir;
        const auto wrapper = dir.filePath("res/drawable-anydpi/badge.xml");
        write(wrapper, "<bitmap xmlns:android='http://schemas.android.com/apk/res/android' android:src='@drawable/badge'/>");
        const auto bitmap = dir.filePath("res/drawable-mdpi/badge.png");
        QVERIFY(QDir().mkpath(QFileInfo(bitmap).absolutePath()));
        QVERIFY(solid(Qt::blue, 48).save(bitmap));
        write(dir.filePath("res/values/refs.xml"), "<resources><drawable name='logo'>@drawable/badge</drawable></resources>");
        write(dir.filePath("res/values-xhdpi/refs.xml"), "<resources><drawable name='logo'>@drawable/large</drawable></resources>");
        const auto large = dir.filePath("res/drawable/large.xml");
        write(large, "<shape xmlns:android='http://schemas.android.com/apk/res/android'><solid android:color='#ffff0000'/></shape>");
        ResourceResolver resolver(dir.path());
        const ResourceRef ref("@drawable/logo");
        QCOMPARE(resolver.resolveXml(ref, Icon::Mdpi).filePath, wrapper);
        QCOMPARE(resolver.resolveXml(ref, Icon::Xhdpi).filePath, large);
        QCOMPARE(resolver.resolveBest(ResourceRef("@drawable/badge"), Icon::Mdpi).filePath, wrapper);
        const auto rendered = AdaptiveIcon::renderDrawableXml(resolver, wrapper, Icon::Mdpi, QSize(48, 48));
        QCOMPARE(rendered.pixelColor(24, 24), QColor(Qt::blue));
    }

    void standaloneXmlDensities()
    {
        QTemporaryDir base, split;
        const auto manifest = base.filePath("AndroidManifest.xml");
        write(manifest, "<manifest xmlns:android='http://schemas.android.com/apk/res/android'>"
                        "<application android:icon='@drawable/launcher'/></manifest>");
        const auto low = base.filePath("res/drawable/launcher.xml");
        const auto high = base.filePath("res/drawable-xhdpi/launcher.xml");
        write(low, "<shape xmlns:android='http://schemas.android.com/apk/res/android'><solid android:color='#ffff0000'/></shape>");
        write(high, read(low).replace("#ffff0000", "#ff0000ff"));
        Apk::File apk(base.path());
        IconsProxy tree;
        tree.setSourceModel(&apk.iconsModel);
        QCOMPARE(tree.rowCount(), 1);
        QCOMPARE(tree.rowCount(tree.index(0, 0)), 7);
        auto *source = apk.iconsModel.first();
        const auto family = apk.iconsModel.xmlFamily(source);
        QCOMPARE(family.size(), 7);
        for (auto *icon : family) {
            const bool small = icon->getType() <= Icon::Mdpi;
            QCOMPARE(icon->getXmlDrawablePath(), small ? low : high);
            QCOMPARE(icon->getPixmap().toImage().pixelColor(12, 12), QColor(small ? Qt::red : Qt::blue));
            QCOMPARE(icon->drawableReplacement(), source->drawableReplacement());
        }
        QVERIFY(apk.iconsModel.replaceDrawable(source, solid(Qt::green)));
        QVERIFY(apk.saveIcons());
        Apk::File reopened(base.path());
        QCOMPARE(reopened.iconsModel.rowCount(), 7);
        QCOMPARE(reopened.iconsModel.last()->getPixmap().toImage().pixelColor(12, 12), QColor(Qt::green));
        QVERIFY(apk.iconsModel.revert(family.last()));
        QVERIFY(apk.saveIcons());
        Apk::File restored(base.path());
        QCOMPARE(restored.iconsModel.last()->getPixmap().toImage().pixelColor(12, 12), QColor(Qt::blue));
        write(split.filePath("res/drawable-xxxhdpi/launcher.xml"), read(low));
        Apk::File external(base.path(), { split.path() });
        QVERIFY(external.iconsModel.first()->isReadOnly());
        QVERIFY(!external.iconsModel.replaceDrawable(external.iconsModel.first(), solid(Qt::green)));
        QVERIFY(external.iconsModel.last()->save(base.filePath("split.png")));
    }

    void adaptiveXmlDensities()
    {
        QTemporaryDir base, split;
        fixture(base.path(), false);
        const auto low = base.filePath("res/mipmap/launcher.xml");
        const auto high = base.filePath("res/mipmap-xhdpi/launcher.xml");
        write(low, "<adaptive-icon xmlns:android='http://schemas.android.com/apk/res/android'>"
                   "<background android:drawable='@android:color/white'/>"
                   "<foreground android:drawable='@drawable/layer'/></adaptive-icon>");
        write(high, read(low).replace("white", "black"));
        write(base.filePath("res/drawable/layer.xml"),
              "<shape xmlns:android='http://schemas.android.com/apk/res/android'><solid android:color='#ffff0000'/></shape>");
        write(base.filePath("res/drawable-xhdpi/layer.xml"),
              "<vector xmlns:android='http://schemas.android.com/apk/res/android' android:viewportWidth='48' android:viewportHeight='48'>"
              "<path android:fillColor='@color/ink' android:pathData='M0,0 H48 V48 H0 Z'/></vector>");
        write(base.filePath("res/values/colors.xml"), "<resources><color name='ink'>#ffff0000</color></resources>");
        write(base.filePath("res/values-xhdpi/colors.xml"), "<resources><color name='ink'>#ff0000ff</color></resources>");

        Apk::File apk(base.path());
        const auto icons = adaptiveIcons(apk.iconsModel);
        QCOMPARE(icons.size(), 7);
        QCOMPARE(apk.iconsModel.xmlFamily(icons.last()).size(), 7);
        QCOMPARE(apk.iconsModel.legacyAlternatives(icons.last()).size(), 2);
        IconsProxy tree;
        tree.setSourceModel(&apk.iconsModel);
        QCOMPARE(tree.rowCount(), 1);
        QCOMPARE(tree.rowCount(tree.index(0, 0)), 2);
        for (auto *icon : icons) {
            const bool small = icon->getType() <= Icon::Mdpi;
            QCOMPARE(icon->getAdaptiveXmlPath(), small ? low : high);
            QCOMPARE(icon->getPixmap().toImage().pixelColor(12, 12), QColor(small ? Qt::red : Qt::blue));
        }
        const auto originalLow = read(low);
        const auto originalHigh = read(high);
        QVERIFY(apk.iconsModel.replaceAdaptive(icons.last(), solid(Qt::yellow), {}, false));
        QVERIFY(apk.saveIcons());
        QVERIFY(read(low) != originalLow && read(high) != originalHigh);
        Apk::File reopened(base.path());
        const auto changed = adaptiveIcons(reopened.iconsModel);
        QCOMPARE(changed.size(), 7);
        for (auto *icon : changed) QCOMPARE(icon->getPixmap().toImage().pixelColor(12, 12), QColor(Qt::yellow));
        QVERIFY(apk.iconsModel.revert(icons.first()));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(low), originalLow);
        QCOMPARE(read(high), originalHigh);

        // Only the higher-density XML declares a themed icon.
        const auto withMask = QByteArray(originalHigh).replace("</adaptive-icon>",
                "<monochrome android:drawable='@drawable/layer'/></adaptive-icon>");
        write(high, withMask);
        Apk::File masked(base.path());
        const auto variants = adaptiveIcons(masked.iconsModel);
        QCOMPARE(variants.size(), 7);
        QVERIFY(!variants.first()->hasMonochromeLayer() && variants.last()->hasMonochromeLayer());
        QVERIFY(masked.iconsModel.replaceAdaptive(variants.last(), {}, {}, false, {}, {MonochromeEdit::Remove}));
        QVERIFY(masked.saveIcons());
        QCOMPARE(read(low), originalLow);
        QVERIFY(!read(high).contains("monochrome"));
        QVERIFY(masked.iconsModel.revertMonochrome(variants.last()));
        QVERIFY(masked.saveIcons());
        QCOMPARE(read(high), withMask);
        QCOMPARE(read(low), originalLow);

        write(split.filePath("res/mipmap-xxxhdpi/launcher.xml"), originalHigh);
        Apk::File external(base.path(), { split.path() });
        const auto mixed = adaptiveIcons(external.iconsModel);
        QCOMPARE(mixed.size(), 7);
        for (auto *icon : mixed) QVERIFY(icon->isReadOnly());
        QVERIFY(!external.iconsModel.replaceAdaptive(mixed.first(), solid(Qt::green), {}, false));
        QVERIFY(!external.iconsModel.replaceAdaptive(mixed.first(), {}, {}, false, {},
                                                     {MonochromeEdit::Image, artwork().toImage()}));
        QCOMPARE(read(high), withMask);
        QCOMPARE(read(split.filePath("res/mipmap-xxxhdpi/launcher.xml")), originalHigh);
    }

    void colorOsCalendar()
    {
        const auto input = qEnvironmentVariable("COLOROS_APK");
        if (input.isEmpty() || qEnvironmentVariableIsEmpty("APKTOOL_JAR")) QSKIP("Set COLOROS_APK and APKTOOL_JAR");
        QTemporaryDir dir;
        const auto root = dir.filePath("calendar");
        QVERIFY(apktool({ "d", input, "-s", "--res-resolve-mode", "greedy", "-o", root, "-p", dir.filePath("framework") }));
        Apk::File apk(root);
        auto *source = apk.iconsModel.getLargestIcon();
        QVERIFY(source && source->isXmlDrawableIcon());
        const auto family = apk.iconsModel.xmlFamily(source);
        QCOMPARE(family.size(), 7);
        for (auto *icon : family) {
            const bool low = icon->getType() == Icon::Ldpi || icon->getType() == Icon::Mdpi;
            const auto path = low ? "/res/drawable/ic_launcher_os13.xml" : "/res/drawable-xhdpi/ic_launcher_os13.xml";
            QCOMPARE(icon->getXmlDrawablePath(), root + path);
            QVERIFY(!icon->getPixmap().isNull());
            const QDir output(qEnvironmentVariable("COLOROS_PREVIEWS", dir.path()));
            const auto png = output.filePath(ResourceResolver::qualifierForType(icon->getType()) + ".png");
            QVERIFY(icon->save(png));
            QCOMPARE(QImage(png).convertToFormat(QImage::Format_ARGB32_Premultiplied),
                     icon->getPixmap().toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied));
        }
    }

    void resourceTableDensities()
    {
        QCOMPARE(ResourceArsc::densityQualifier(0xfffe), "anydpi");
        QCOMPARE(ResourceArsc::densityQualifier(0xffff), "nodpi");
        QCOMPARE(ResourceArsc::densityQualifier(0), QString());
        int type = Icon::Ldpi;
        for (int dpi : { 120, 160, 213, 240, 320, 480, 640 }) {
            const auto qualifier = ResourceArsc::densityQualifier(dpi);
            QCOMPARE(ResourceResolver::typeFromQualifiers({ qualifier }), Icon::Type(type++));
        }
    }

    void densitySelection()
    {
        QTemporaryDir dir;
        for (const QString &file : { "drawable/default", "drawable-xhdpi/default", "drawable-mdpi/badge",
                                     "drawable-tvdpi/badge", "drawable-hdpi/badge", "drawable-hdpi/logo",
                                     "drawable-anydpi/logo", "drawable-nodpi/logo", "drawable-nodpi/plain" })
            write(dir.filePath("res/" + file + ".png"), {});
        write(dir.filePath("res/values/refs.xml"), "<resources><item type='drawable' name='alias'>@drawable/default</item></resources>");
        write(dir.filePath("res/values-xhdpi/refs.xml"), "<resources><item type='drawable' name='alias'>@drawable/badge</item></resources>");
        const ResourceResolver resolver(dir.path());
        const auto folder = [&](const QString &name, Icon::Type density) {
            const auto bitmap = resolver.resolveBitmap(ResourceRef("@drawable/" + name), density);
            return QFileInfo(bitmap.filePath).dir().dirName();
        };
        QCOMPARE(folder("badge", Icon::Tvdpi), "drawable-tvdpi");
        QCOMPARE(folder("badge", Icon::Xhdpi), "drawable-hdpi");
        QCOMPARE(folder("badge", Icon::Ldpi), "drawable-mdpi");
        QCOMPARE(folder("default", Icon::Mdpi), "drawable");
        QCOMPARE(folder("default", Icon::Tvdpi), "drawable-xhdpi");
        QCOMPARE(folder("logo", Icon::Hdpi), "drawable-anydpi");
        QCOMPARE(folder("plain", Icon::Mdpi), "drawable-nodpi");
        QCOMPARE(resolver.resolveAlias(ResourceRef("@drawable/alias"), Icon::Mdpi).name(), "default");
        QCOMPARE(resolver.resolveAlias(ResourceRef("@drawable/alias"), Icon::Hdpi).name(), "badge");
    }

    void samsungClock()
    {
        QTemporaryDir dir;
        const QString app = dir.filePath("AndroidManifest.xml");
        const QByteArray manifest =
            "<manifest xmlns:android='http://schemas.android.com/apk/res/android' package='sample.clock'>"
            "<application android:icon='@mipmap/clock'><meta-data android:name='LiveIconSupport' android:value='true'/>"
            "</application></manifest>";
        write(app, manifest);
        const auto path = dir.filePath("res/mipmap-mdpi/");
        write(dir.filePath("res/mipmap-anydpi/clock.xml"),
              "<adaptive-icon xmlns:android='http://schemas.android.com/apk/res/android'>"
              "<background android:drawable='@mipmap/clock_adaptive_bg'/>"
              "<foreground android:drawable='@mipmap/clock_adaptive_fg'/></adaptive-icon>");
        QVERIFY(QDir().mkpath(path));
        QVERIFY(solid(Qt::blue, 108).save(path + "clock_adaptive_fg.png"));
        QVERIFY(solid(Qt::white, 108).save(path + "clock_adaptive_bg.png"));
        QVERIFY(solid(Qt::white, 108).save(path + "clock_adaptive_bg_default.png"));
        QVERIFY(solid(Qt::gray, 108).save(path + "clock_adaptive_dial_default.png"));
        const auto hand = [](const QColor &color, int length) {
            auto layer = solid(Qt::transparent, 108);
            QPainter painter(&layer);
            painter.fillRect(52, 54 - length, 4, length, color);
            painter.end();
            return layer;
        };
        QVERIFY(hand(Qt::red, 17).save(path + "clock_adaptive_hour_default.png"));
        {
            Apk::File partial(dir.path());
            auto *icon = partial.iconsModel.getLargestIcon();
            QVERIFY(icon && !icon->hasClockPreview());
            QVERIFY(icon->getToolTip().contains("No compatible live layers"));
            QCOMPARE(icon->getPixmap().toImage().pixelColor(96, 96), QColor(Qt::blue));
        }
        QVERIFY(hand(Qt::black, 26).save(path + "clock_adaptive_min_default.png"));
        Apk::File apk(dir.path());
        auto *icon = apk.iconsModel.getLargestIcon();
        QVERIFY(icon && icon->hasClockPreview());
        QVERIFY(icon->getToolTip().contains("Samsung LiveIconSupport"));
        QVERIFY(!icon->hasCalendarPreview());
        DrawArea area;
        area.setIcon(icon);
        area.setClockTime(QTime(3, 0));
        const auto three = area.previewPixmap().toImage();
        QCOMPARE(three.pixelColor(130, 96), QColor(Qt::red));
        QCOMPARE(three.pixelColor(96, 40), QColor(Qt::black));
        area.setClockTime(QTime(15, 0, 52));
        QCOMPARE(area.previewPixmap().toImage(), three);
        area.setClockTime(QTime(3, 30));
        const auto half = area.previewPixmap().toImage();
        QCOMPARE(half.pixelColor(130, 105), QColor(Qt::red));
        QCOMPARE(half.pixelColor(96, 150), QColor(Qt::black));
        QVERIFY(!icon->isModified());
        QCOMPARE(icon->getPixmap().toImage().pixelColor(96, 96), QColor(Qt::blue));
        QVERIFY(apk.iconsModel.replaceAdaptive(icon, solid(Qt::green), {}, false));
        QVERIFY(!icon->hasClockPreview());
        QVERIFY(apk.iconsModel.revert(icon));
        QCOMPARE(area.previewPixmap().toImage(), half);
        write(app, QByteArray(manifest).replace("true", "false"));
        Apk::File disabled(dir.path());
        auto *fallback = disabled.iconsModel.getLargestIcon();
        QVERIFY(fallback && !fallback->hasClockPreview() && fallback->oemToolTip().isEmpty());
    }

    void samsungCalendar()
    {
        // The Windows offscreen plugin has no system font database.
        const auto previousFont = qApp->font();
        const int fontId = QFontDatabase::addApplicationFont(":/fonts/OpenSans-Light.ttf");
        QVERIFY(fontId >= 0);
        qApp->setFont(QFont(QFontDatabase::applicationFontFamilies(fontId).first(), 10));
        const auto restoreFont = qScopeGuard([&] {
            qApp->setFont(previousFont);
            QFontDatabase::removeApplicationFont(fontId);
        });
        QTemporaryDir dir;
        const QString app = dir.filePath("AndroidManifest.xml");
        write(app, "<manifest xmlns:android='http://schemas.android.com/apk/res/android' package='test.calendar'>"
              "<application android:icon='@mipmap/calendar'><meta-data android:name='LiveIconSupport' android:value='1'/>"
              "</application></manifest>");
        write(dir.filePath("res/mipmap-anydpi/calendar.xml"),
              "<adaptive-icon xmlns:android='http://schemas.android.com/apk/res/android'>"
              "<background android:drawable='@mipmap/ic_calendar_background'/>"
              "<foreground android:drawable='@mipmap/ic_calendar_foreground'/>"
              "<monochrome android:drawable='@mipmap/ic_calendar_monochrome'/></adaptive-icon>");
        const auto path = dir.filePath("res/mipmap-xhdpi/");
        QVERIFY(QDir().mkpath(path));
        QVERIFY(solid(Qt::yellow).save(path + "ic_calendar_background.png"));
        QVERIFY(solid(Qt::red).save(path + "ic_calendar_foreground.png"));
        QVERIFY(solid(Qt::black).save(path + "ic_calendar_monochrome.png"));
        auto face = solid(Qt::white);
        QPainter painter(&face);
        painter.fillRect(0, 0, 192, 75, Qt::darkCyan);
        painter.end();
        const auto live = path + "ic_calendar_foreground_live.png";
        QVERIFY(face.save(live));
        const auto original = read(live);
        auto mask = solid(Qt::transparent);
        painter.begin(&mask);
        painter.fillRect(0, 0, 192, 75, Qt::black);
        painter.end();
        QVERIFY(mask.save(path + "ic_calendar_monochrome_live.png"));
        Apk::File apk(dir.path());
        auto *icon = apk.iconsModel.getLargestIcon();
        QVERIFY(icon && icon->hasCalendarPreview() && !icon->isCalendarDay());
        QVERIFY(icon->getToolTip().contains("Date and weekday"));
        IconsProxy tree;
        tree.setSourceModel(&apk.iconsModel);
        QCOMPARE(tree.rowCount(), 1);
        QVERIFY(tree.index(0, 0).data(Qt::ToolTipRole).toString().contains("LiveIconSupport"));
        QVERIFY(!tree.index(0, 0).data().toString().contains("Dynamic"));
        DrawArea area;
        area.setLocale(QLocale("en"));
        area.setIcon(icon);
        area.setCalendarDate(QDate(2024, 2, 29));
        const QImage leap = area.previewPixmap().toImage();
        QCOMPARE(leap.size(), QSize(192, 192));
        QCOMPARE(leap.pixelColor(3, 3), QColor(Qt::darkCyan));
        area.setCalendarDate(QDate(2024, 3, 29));
        const QImage friday = area.previewPixmap().toImage();
        QVERIFY(leap.copy(0, 0, 192, 60) != friday.copy(0, 0, 192, 60));
        QCOMPARE(leap.copy(0, 60, 192, 132), friday.copy(0, 60, 192, 132));
        area.setCalendarDate(QDate(2024, 3, 22));
        QVERIFY(area.previewPixmap().toImage() != friday);
        area.setAdaptivePreviewMode(DrawArea::AdaptivePreviewThemed);
        const auto themed = area.previewPixmap().toImage();
        area.setCalendarDate(QDate(2024, 3, 23));
        QVERIFY(themed != area.previewPixmap().toImage());
        area.setPreviewShape(DrawArea::PreviewShapeCircle);
        QCOMPARE(area.previewPixmap().toImage().pixelColor(0, 0).alpha(), 0);
        QVERIFY(!icon->isModified());
        QCOMPARE(icon->getPixmap().toImage().pixelColor(96, 96), QColor(Qt::red));
        QVERIFY(apk.iconsModel.replaceAdaptive(icon, solid(Qt::green), {}, false));
        QVERIFY(!icon->hasCalendarPreview());
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(live), original);
        QVERIFY(apk.iconsModel.revert(icon));
        QVERIFY(icon->hasCalendarPreview());
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(live), original);

        QVERIFY(QFile::remove(path + "ic_calendar_background.png"));
        Apk::File incomplete(dir.path());
        const auto *fallback = incomplete.iconsModel.getLargestIcon();
        QVERIFY(fallback && !fallback->hasCalendarPreview());
        QVERIFY(fallback->getToolTip().contains("No compatible live layers"));
        QCOMPARE(fallback->getPixmap().toImage().pixelColor(96, 96), QColor(Qt::red));
    }

    void oemDiagnostics()
    {
        QTemporaryDir dir;
        const auto file = dir.filePath("AndroidManifest.xml");
        const auto manifest = [](const QByteArray &package, const QByteArray &name) {
            return "<manifest xmlns:android='http://schemas.android.com/apk/res/android' package='" + package
                    + "'><application android:icon='@drawable/static_icon'><meta-data android:name='" + name
                    + "' android:value='true'/></application></manifest>";
        };
        const auto path = dir.filePath("res/drawable-xxhdpi/");
        QVERIFY(QDir().mkpath(path));
        QVERIFY(solid(Qt::red).save(path + "static_icon.png"));
        write(file, manifest("test", "support_fancy_icon"));
        Apk::File fancy(dir.path());
        auto *icon = fancy.iconsModel.getLargestIcon();
        QVERIFY(icon && icon->getToolTip().contains("support_fancy_icon"));
        QVERIFY(!icon->hasCalendarPreview() && !icon->hasClockPreview());
        write(file, manifest("com.android.calendar", "com.miui.maml.sdk"));
        Apk::File miui(dir.path());
        QVERIFY(miui.iconsModel.getLargestIcon()->getToolTip().contains("MIUI"));
        write(file, manifest("com.android.calendar", "miui.dynamic_dpi_relaunch"));
        Apk::File ordinary(dir.path());
        QVERIFY(ordinary.iconsModel.getLargestIcon()->oemToolTip().isEmpty());
    }

    void clockPreview()
    {
        QTemporaryDir dir;
        const auto manifest = dir.filePath("AndroidManifest.xml");
        QByteArray xml =
            "<manifest xmlns:android='http://schemas.android.com/apk/res/android'><application android:icon='@drawable/face'>"
            "<meta-data android:name='com.android.launcher3.LEVEL_PER_TICK_ICON_ROUND' android:resource='@drawable/face'/>"
            "<meta-data android:name='com.android.launcher3.HOUR_LAYER_INDEX' android:value='0'/>"
            "<meta-data android:name='com.android.launcher3.MINUTE_LAYER_INDEX' android:value='1'/>"
            "<meta-data android:name='com.android.launcher3.DEFAULT_HOUR' android:value='10'/>"
            "<meta-data android:name='com.android.launcher3.DEFAULT_MINUTE' android:value='10'/>"
            "</application></manifest>";
        write(manifest, xml);
        const QByteArray face =
            "<adaptive-icon xmlns:android='http://schemas.android.com/apk/res/android'>"
            "<background android:drawable='@android:color/white'/><foreground><layer-list>"
            "<item><rotate android:fromDegrees='300' android:toDegrees='5300'><vector android:viewportWidth='108' android:viewportHeight='108'>"
            "<path android:pathData='M52,33h4v21h-4z' android:fillColor='#ff0000'/></vector></rotate></item>"
            "<item><rotate android:fromDegrees='60' android:toDegrees='60060'><vector android:viewportWidth='108' android:viewportHeight='108'>"
            "<path android:pathData='M52,24h4v30h-4z' android:fillColor='#0000ff'/></vector></rotate></item>"
            "</layer-list></foreground></adaptive-icon>";
        write(dir.filePath("res/drawable/face.xml"), face);
        Apk::File apk(dir.path());
        auto *icon = apk.iconsModel.getLargestIcon();
        QVERIFY(icon && icon->hasClockPreview());
        DrawArea area;
        area.setIcon(icon);
        area.setClockTime(QTime(3, 0));
        const QImage preview = area.previewPixmap().toImage();
        QCOMPARE(preview.pixelColor(130, 96), QColor(Qt::red));
        QCOMPARE(preview.pixelColor(96, 40), QColor(Qt::blue));
        area.setClockTime(QTime(15, 0));
        QCOMPARE(area.previewPixmap().toImage(), preview);
        area.setClockTime(QTime(6, 15));
        QCOMPARE(area.previewPixmap().toImage().pixelColor(145, 96), QColor(Qt::blue));
        QVERIFY(!icon->isModified());
        QVERIFY(apk.iconsModel.replaceAdaptive(icon, solid(Qt::green), {}, false));
        QVERIFY(!icon->hasClockPreview());
        QCOMPARE(area.previewPixmap().toImage(), icon->getPixmap().toImage());
        QVERIFY(apk.iconsModel.revert(icon));
        QVERIFY(icon->hasClockPreview());
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(dir.filePath("res/drawable/face.xml")), face);
        write(manifest, xml.replace("android:value='1'", "android:value='99'"));
        Apk::File fallback(dir.path());
        QVERIFY(!fallback.iconsModel.getLargestIcon()->hasClockPreview());
    }

    void realClockPreview()
    {
        const auto path = qEnvironmentVariable("CLOCK_ROOT");
        if (path.isEmpty()) QSKIP("Set CLOCK_ROOT to a decoded Google Clock APK");
        Apk::File apk(path);
        auto *icon = apk.iconsModel.getLargestIcon();
        QVERIFY(icon && icon->hasClockPreview());
        const auto original = icon->getPixmap().toImage();
        DrawArea area;
        area.setIcon(icon);
        area.setClockTime(QTime(0, 0));
        const auto midnight = area.previewPixmap().toImage();
        area.setClockTime(QTime(12, 0));
        QCOMPARE(area.previewPixmap().toImage(), midnight);
        area.setClockTime(QTime(9, 15, 30));
        const auto morning = area.previewPixmap().toImage();
        QVERIFY(morning != midnight);
        area.setClockTime(QTime(9, 15, 45));
        QVERIFY(morning != area.previewPixmap().toImage());
        area.setPreviewShape(DrawArea::PreviewShapeCircle);
        QCOMPARE(area.previewPixmap().toImage().pixelColor(0, 0).alpha(), 0);
        area.setAdaptivePreviewMode(DrawArea::AdaptivePreviewThemed);
        const auto themed = area.previewPixmap().toImage();
        area.setClockTime(QTime(0, 0));
        QVERIFY(themed != area.previewPixmap().toImage());
        area.setPreviewMask(PreviewMasks::fromData("M0 0H50V100H0Z"));
        const auto custom = area.previewPixmap().toImage();
        QCOMPARE(custom.pixelColor(3 * custom.width() / 4, custom.height() / 2).alpha(), 0);
        QVERIFY(custom.pixelColor(custom.width() / 4, custom.height() / 2).alpha() > 0);
        area.setClockTime(QTime(9, 15, 45));
        QVERIFY(custom != area.previewPixmap().toImage());
        QTemporaryDir dir;
        const auto title = dir.filePath("clock.png");
        QVERIFY(themed.save(title));
        QCOMPARE(QImage(title).convertToFormat(themed.format()), themed);
        IconsProxy proxy;
        proxy.setSourceModel(&apk.iconsModel);
        IconExportDialog batch(proxy, area, dir.filePath("clock.apk"), QTime(9, 15, 45), {});
        batch.show();
        batch.findChild<QRadioButton *>("exportPreviews")->click();
        batch.findChild<QDialogButtonBox *>()->accepted();
        const auto *progress = batch.findChild<QProgressBar *>();
        QVERIFY(progress->maximum() > 0);
        QTRY_COMPARE(progress->value(), progress->maximum());
        const QDir output(dir.filePath("clock-icons"));
        const auto matches = [&](const QString &variant) {
            const auto paths = output.entryList({"*-" + variant + "-xxxhdpi-192x192-preview.png"});
            const auto expected = area.previewPixmap().toImage();
            return paths.size() == 1 && QImage(output.filePath(paths.first())).convertToFormat(expected.format()) == expected;
        };
        QVERIFY(matches("monochrome"));
        area.setAdaptivePreviewMode(DrawArea::AdaptivePreviewNormal);
        QVERIFY(matches("dynamic"));
        QCOMPARE(original, icon->getPixmap().toImage());
        QVERIFY(!icon->isModified());
        area.setIcon(nullptr);
        QVERIFY(area.previewPixmap().isNull());
    }

    void adaptiveMinimumSdk()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto yaml = dir.filePath("apktool.yml");
        const QByteArray original = "sdkInfo:\n  minSdkVersion: 26\n  targetSdkVersion: 37\n";
        write(yaml, original);
        Apk::File file(dir.path());
        auto &model = file.manifestModel;
        const auto minimum = model.index(ManifestModel::MinimumSdk, 0);
        const auto target = model.index(ManifestModel::TargetSdk, 0);
        QVERIFY(model.setData(target, 36));
        QVERIFY(model.setData(minimum, 24));
        // The adaptive launcher is v26 and has legacy alternatives.
        QVERIFY(file.adaptiveSdkConflict().isEmpty());
        const auto icon = read(dir.filePath("res/mipmap-anydpi-v26/launcher.xml"));
        write(dir.filePath("res/drawable-night-v33/shortcut.xml"), icon);
        write(dir.filePath("res/drawable/label.xml"), "<!-- <adaptive-icon/> --><shape/>");
        write(dir.filePath("res/xml/ignored.xml"), icon);
        QVERIFY(file.adaptiveSdkConflict().isEmpty());
        const QString shortcut = "res/drawable-night-v24/new_event.xml";
        write(dir.filePath(shortcut), icon);
        QCOMPARE(file.adaptiveSdkConflict(), shortcut);
        QCOMPARE(read(yaml), original);
        QVERIFY(model.setData(minimum, model.savedValue(ManifestModel::MinimumSdk)));
        QVERIFY(file.adaptiveSdkConflict().isEmpty());
        QCOMPARE(minimum.data().toInt(), 26);
        QCOMPARE(target.data().toInt(), 36);
        QCOMPARE(read(yaml), original);
    }

    void calendarDayBindings_data()
    {
        QTest::addColumn<bool>("multipleXml");
        QTest::newRow("single") << false;
        QTest::newRow("density-specific") << true;
    }

    void calendarDayBindings()
    {
        QFETCH(bool, multipleXml);
        QTemporaryDir dir;
        const auto root = dir.path();
        fixture(root, !multipleXml);
        if (multipleXml) {
            const QByteArray xml = "<adaptive-icon xmlns:android='http://schemas.android.com/apk/res/android'>"
                                   "<background android:drawable='@android:color/white'/>"
                                   "<foreground android:drawable='@drawable/foreground'/></adaptive-icon>";
            write(dir.filePath("res/mipmap/launcher.xml"), xml);
            write(dir.filePath("res/mipmap-xhdpi/launcher.xml"), QByteArray(xml).replace("white", "black"));
            write(dir.filePath("res/drawable/foreground.xml"),
                  "<shape xmlns:android='http://schemas.android.com/apk/res/android'><solid android:color='#ffff0000'/></shape>");
        }
        QByteArray manifest =
            "<manifest xmlns:android='http://schemas.android.com/apk/res/android' package='test.icons'>"
            "<application android:icon='@mipmap/launcher' android:roundIcon='@mipmap/launcher'>"
            "<activity-alias android:name='.Calendar'>"
            "<intent-filter><action android:name='android.intent.action.MAIN'/><category android:name='android.intent.category.LAUNCHER'/></intent-filter>"
            "<meta-data android:name='test.icons.dynamic_icons' android:resource='@array/days'/>"
            "<meta-data android:name='test.icons.dynamic_icons_nexus_round' android:resource='@array/round'/>"
            "</activity-alias>"
            "</application></manifest>";
        const QString path = dir.filePath("res/values/calendar.xml");
        const QByteArray dates = "<item>@mipmap/launcher</item><item>@null</item><item>@mipmap/launcher</item>";
        const QByteArray arrays = "<resources><array name='days'>" + dates + "</array><array name='round'>" + dates + "</array></resources>";
        write(path, arrays);
        write(dir.filePath("AndroidManifest.xml"), manifest);
        Apk::File apk(root);
        IconsProxy proxy;
        proxy.setSourceModel(&apk.iconsModel);
        QAbstractItemModelTester tester(&proxy);
        const auto group = proxy.index(0, 0);
        QCOMPARE(proxy.rowCount(group), 2);
        auto *first = static_cast<Icon *>(proxy.mapToSource(proxy.index(6, 0, proxy.index(0, 0, group))).internalPointer());
        auto *third = static_cast<Icon *>(proxy.mapToSource(proxy.index(6, 0, proxy.index(1, 0, group))).internalPointer());
        QVERIFY(first && third);
        QCOMPARE(first->calendarDay().number, 1);
        QCOMPARE(third->calendarDay().number, 3);
        QCOMPARE(first->calendarDay().arrays.size(), 2);
        QCOMPARE(apk.iconsModel.xmlFamily(first).size(), 7);
        const auto xml = first->getAdaptiveXmlPath();
        const auto original = read(xml);
        const auto base = apk.iconsModel.getLargestIcon();
        QVERIFY(base && !base->isCalendarDay());
        QCOMPARE(apk.iconsModel.legacyAlternatives(base).size(), 2);
        QVERIFY(apk.iconsModel.legacyAlternatives(first).isEmpty());
        QVERIFY(apk.iconsModel.replaceAdaptive(first, solid(Qt::blue), {}, false));
        QVERIFY(apk.iconsModel.replaceAdaptive(third, solid(Qt::red), {Qt::yellow, {}}, false));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(path).count(first->drawableReplacement().toUtf8()), 2);
        QCOMPARE(read(path).count(third->drawableReplacement().toUtf8()), 2);
        for (auto *icon : apk.iconsModel.xmlFamily(first)) {
            const auto dir = QFileInfo(icon->getAdaptiveDescriptor().writePath()).dir().dirName();
            QVERIFY(dir.endsWith("-v26"));
            if (multipleXml) QVERIFY(dir.contains("-" + ResourceResolver::qualifierForType(icon->getType()) + "-"));
        }
        QCOMPARE(read(xml), original);
        QCOMPARE(read(dir.filePath("AndroidManifest.xml")), manifest);
        if (multipleXml) {
            const auto family = apk.iconsModel.xmlFamily(first);
            const auto small = family.first()->getAdaptiveDescriptor().writePath();
            const auto large = family.last()->getAdaptiveDescriptor().writePath();
            QVERIFY(small != large);
            QVERIFY(read(small).contains("@android:color/white"));
            QVERIFY(read(large).contains("@android:color/black"));
        }
        QVERIFY(apk.iconsModel.revert(first));
        QVERIFY(apk.saveIcons());
        QVERIFY(!QFileInfo::exists(first->getFamilyPath()));
        QCOMPARE(read(path).count(first->drawableReplacement().toUtf8()), 0);
        QCOMPARE(read(path).count(third->drawableReplacement().toUtf8()), 2);
        QVERIFY(apk.iconsModel.revert(third));
        QVERIFY(apk.iconsModel.replaceAdaptive(base, solid(Qt::green), {}, false));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(path), arrays);
        QCOMPARE(read(xml), original);
        QCOMPARE(read(dir.filePath("AndroidManifest.xml")).count(base->drawableReplacement().toUtf8()), 2);
        QVERIFY(QFileInfo(base->getAdaptiveDescriptor().writePath()).dir().dirName().endsWith("-v26"));
        QVERIFY(apk.iconsModel.revert(base));
        QVERIFY(apk.saveIcons());
        QVERIFY(!QFileInfo::exists(base->getAdaptiveDescriptor().writePath()));
        QCOMPARE(read(xml), original);
        write(path, "<resources/>");
        QVERIFY(apk.iconsModel.replaceAdaptive(first, solid(Qt::blue), {}, false));
        QVERIFY(!apk.saveIcons());
        QVERIFY(!QFileInfo::exists(first->getFamilyPath()));
        write(path, arrays);
        write(dir.filePath("AndroidManifest.xml"), manifest.replace("test.icons.dynamic_icons", "other.dynamic_icons"));
        Apk::File unrelated(root);
        QVERIFY(!unrelated.iconsModel.first()->isCalendarDay());
    }

    void calendarBitmapAndSplit()
    {
        QTemporaryDir base, split;
        const auto root = base.path();
        fixture(root, false);
        write(base.filePath("AndroidManifest.xml"),
            "<manifest xmlns:android='http://schemas.android.com/apk/res/android' package='sample.calendar'>"
            "<application android:icon='@mipmap/launcher'><activity android:name='.Main'>"
            "<intent-filter><action android:name='android.intent.action.MAIN'/><category android:name='android.intent.category.LAUNCHER'/></intent-filter>"
            "<meta-data android:name='sample.calendar.dynamic_icons' android:resource='@array/days'/>"
            "<meta-data android:name='sample.calendar.dynamic_icons_nexus_round' android:resource='@array/round'/>"
            "</activity></application></manifest>");
        const QByteArray arrays = "<resources><array name='days'><item>@drawable/day</item><item>@drawable/partial</item></array>"
                                  "<array name='round'><item>@drawable/day</item></array></resources>";
        const auto file = base.filePath("res/values/arrays.xml");
        write(file, arrays);
        QVERIFY(QDir().mkpath(base.filePath("res/drawable-mdpi")));
        QVERIFY(QDir().mkpath(split.filePath("res/drawable-xxxhdpi")));
        QVERIFY(solid(Qt::blue, 48).save(base.filePath("res/drawable-mdpi/day.png")));
        QVERIFY(solid(Qt::green, 48).save(base.filePath("res/drawable-mdpi/partial.png")));
        QVERIFY(solid(Qt::white).save(split.filePath("res/drawable-xxxhdpi/partial.png")));
        Apk::File apk(root, {split.path()});
        IconsProxy proxy;
        proxy.setSourceModel(&apk.iconsModel);
        auto date = [&](int group, int item) {
            auto parent = proxy.index(item, 0, proxy.index(group, 0));
            return static_cast<Icon *>(proxy.mapToSource(proxy.index(0, 0, parent)).internalPointer());
        };
        auto first = date(0, 0);
        auto other = date(1, 0);
        auto partial = date(0, 1);
        QVERIFY(first && other && partial);
        QVERIFY(first->isCalendarDay() && other->isCalendarDay());
        QCOMPARE(first->calendarDay().arrays.firstKey(), QString("days"));
        QCOMPARE(other->calendarDay().arrays.firstKey(), QString("round"));
        QCOMPARE(apk.iconsModel.xmlFamily(first).size(), 7);
        for (auto *icon : apk.iconsModel.xmlFamily(partial)) QVERIFY(icon->isReadOnly());
        QVERIFY(partial->save(base.filePath("split.png")));
        QVERIFY(!apk.iconsModel.replaceDrawable(partial, solid(Qt::red)));
        QVERIFY(apk.iconsModel.replaceDrawable(first, solid(Qt::red)));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(file).count(first->drawableReplacement().toUtf8()), 1);
        QVERIFY(!other->isModified());
        Apk::File reopened(root, {split.path()});
        proxy.setSourceModel(&reopened.iconsModel);
        QCOMPARE(date(0, 0)->getPixmap().toImage().pixelColor(16, 16), QColor(Qt::red));
        QCOMPARE(date(1, 0)->getPixmap().toImage().pixelColor(16, 16), QColor(Qt::blue));
        QVERIFY(apk.iconsModel.revert(first));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(file), arrays);
    }

    void realCalendarRoundTrip()
    {
        const QString input = qEnvironmentVariable("CALENDAR_APK");
        if (input.isEmpty() || qEnvironmentVariableIsEmpty("APKTOOL_JAR")) QSKIP("Set CALENDAR_APK and APKTOOL_JAR");
        QTemporaryDir dir;
        const auto root = dir.filePath("calendar");
        const auto frameworks = dir.filePath("framework");
        const auto packed = dir.filePath("out.apk");
        const auto second = dir.filePath("reopened");
        QVERIFY(apktool({ "d", input, "-s", "--res-resolve-mode", "greedy", "-o", root, "-p", frameworks }));
        Apk::File apk(root);
        auto &properties = apk.manifestModel;
        const auto minimum = properties.index(ManifestModel::MinimumSdk, 0);
        if (minimum.data().toInt() >= 26 && QFileInfo::exists(root + "/res/drawable/logo_calendar_25_adaptive.xml")) {
            QVERIFY(properties.setData(minimum, 24));
            QVERIFY(!apk.adaptiveSdkConflict().isEmpty());
            QVERIFY(properties.setData(minimum, properties.savedValue(ManifestModel::MinimumSdk)));
            QVERIFY(apk.adaptiveSdkConflict().isEmpty());
        }
        IconsProxy proxy;
        proxy.setSourceModel(&apk.iconsModel);
        const auto group = proxy.index(0, 0);
        QCOMPARE(proxy.rowCount(group), 31);
        const auto selected = static_cast<Icon *>(proxy.mapToSource(proxy.defaultIcon()).internalPointer());
        QVERIFY(selected);
        QCOMPARE(selected->calendarDay().number, QDate::currentDate().day());
        QCOMPARE(selected->getType(), Icon::Xxxhdpi);
        const auto dates = [](IconsModel &model) {
            QMap<int, Icon *> result;
            for (auto *icon : adaptiveIcons(model)) {
                if (icon->isCalendarDay() && icon->getType() == Icon::Xxxhdpi)
                    result.insert(icon->calendarDay().number, icon);
            }
            return result;
        };
        const auto days = dates(apk.iconsModel);
        QCOMPARE(days.size(), 31);
        QSet<QByteArray> unique;
        for (auto *icon : days) {
            const QString png = dir.filePath(icon->calendarDay().label() + ".png");
            QVERIFY(icon->save(png));
            unique.insert(read(png));
        }
        QCOMPARE(unique.size(), 31);
        const auto app = apk.iconsModel.getLargestIcon();
        QVERIFY(app);
        const QImage original = app->getPixmap().toImage();
        QCOMPARE(days[31]->getPixmap().toImage(), original);
        QVERIFY(apk.iconsModel.replaceAdaptive(days[31], solid(Qt::blue), {Qt::white, {}}, false));
        QVERIFY(apk.saveIcons());
        QVERIFY(apktool({ "b", root, "-o", packed, "-p", frameworks }));
        QVERIFY(apktool({ "d", packed, "-s", "--res-resolve-mode", "greedy", "-o", second, "-p", frameworks }));
        Apk::File reopened(second);
        const auto actual = dates(reopened.iconsModel);
        QCOMPARE(actual.size(), 31);
        QCOMPARE(actual[31]->getPixmap().toImage().pixelColor(96, 96), QColor(Qt::blue));
        QCOMPARE(actual[31]->calendarDay().arrays.size(), 2);
        QCOMPARE(reopened.iconsModel.getLargestIcon()->getPixmap().toImage(), original);
        for (int day = 1; day < 31; ++day)
            QCOMPARE(actual[day]->getPixmap().toImage(), days[day]->getPixmap().toImage());
    }

    void vectorFillAndStrokeAlpha()
    {
        QTemporaryDir dir;
        ResourceResolver resolver(dir.path());
        const auto image = vectorImage(resolver,
                "<path android:pathData='M8,8H40V26H8Z' android:fillColor='#80ff0000' android:fillAlpha='0.5'"
                " android:strokeColor='#8000ff00' android:strokeWidth='6' android:strokeAlpha='0.25'/>"
                "<path android:pathData='M4,36H44' android:fillColor='#00000000' android:fillAlpha='0'"
                " android:strokeColor='@android:color/white' android:strokeWidth='4' android:strokeAlpha='0.6'/>"
                "<path android:pathData='M4,42H44' android:strokeColor='#ffffff' android:strokeWidth='4' android:strokeAlpha='0'/>");
        QVERIFY(!image.isNull());
        QVERIFY(qAbs(image.pixelColor(20, 15).alpha() - 64) <= 1);
        QVERIFY(qAbs(image.pixelColor(20, 6).alpha() - 32) <= 1);
        QVERIFY(qAbs(image.pixelColor(20, 9).alpha() - 88) <= 1);
        QVERIFY(qAbs(image.pixelColor(20, 36).alpha() - 153) <= 1);
        QCOMPARE(image.pixelColor(20, 42).alpha(), 0);

        const auto overlap = vectorImage(resolver,
                "<path android:pathData='M0,0H32V48H0Z' android:fillColor='#ff0000'/>"
                "<path android:pathData='M16,0H48V48H16Z' android:fillColor='#0000ff'/>", "android:alpha='0.5'");
        QVERIFY(qAbs(overlap.pixelColor(8, 24).alpha() - 128) <= 1);
        QCOMPARE(overlap.pixelColor(24, 24), overlap.pixelColor(40, 24));
        QCOMPARE(overlap.pixelColor(24, 24).blue(), 255);
    }

    void vectorFillRules()
    {
        QTemporaryDir dir;
        ResourceResolver resolver(dir.path());
        for (const QByteArray &rule : { QByteArray(), QByteArray("nonZero"), QByteArray("evenOdd") }) {
            const auto image = vectorImage(resolver,
                    "<path android:pathData='M0,0H48V48H0Z M8,8H40V40H8Z' android:fillColor='#8f00' "
                    + (rule.isEmpty() ? QByteArray() : "android:fillType='" + rule + "'") + "/>");
            QCOMPARE(image.pixelColor(4, 4).alpha(), 136);
            QCOMPARE(image.pixelColor(24, 24).alpha(), rule == "evenOdd" ? 0 : 136);
        }
    }

    void vectorStrokeGeometry()
    {
        QTemporaryDir dir;
        ResourceResolver resolver(dir.path());
        const auto line = [&](const QByteArray &attrs) {
            return vectorImage(resolver, "<path android:pathData='M16,16H32V40' android:strokeWidth='12' "
                               "android:strokeColor='#ffffff' " + attrs + "/>");
        };
        const auto defaults = line({});
        QCOMPARE(defaults.pixelColor(13, 16).alpha(), 0);
        QCOMPARE(defaults.pixelColor(37, 10).alpha(), 255);
        const auto round = line("android:strokeLineCap='round' android:strokeLineJoin='round'");
        QCOMPARE(round.pixelColor(13, 16).alpha(), 255);
        QCOMPARE(round.pixelColor(10, 10).alpha(), 0);
        QCOMPARE(round.pixelColor(37, 10).alpha(), 0);
        QVERIFY(round.pixelColor(35, 12).alpha() > 200);
        const auto square = line("android:strokeLineCap='square' android:strokeLineJoin='bevel'");
        QCOMPARE(square.pixelColor(10, 10).alpha(), 255);
        QCOMPARE(square.pixelColor(35, 12).alpha(), 0);
        const auto shortMiter = line("android:strokeLineJoin='miter' android:strokeMiterLimit='1'");
        QCOMPARE(shortMiter.pixelColor(37, 10).alpha(), 0);

        const auto clipped = vectorImage(resolver,
                "<group android:scaleX='2' android:scaleY='2'><clip-path android:pathData='M0,0H12V24H0Z'/>"
                "<path android:pathData='M0,12H24' android:strokeWidth='2.5' android:strokeColor='#ff0000'/></group>");
        QVERIFY(clipped.pixelColor(12, 21).alpha() > 0);
        QCOMPARE(clipped.pixelColor(12, 20).alpha(), 0);
        QCOMPARE(clipped.pixelColor(30, 24).alpha(), 0);
    }

    void vectorHairlineAndTransparentFill()
    {
        QTemporaryDir dir;
        const auto image = vectorImage(ResourceResolver(dir.path()),
                "<group android:scaleX='3' android:scaleY='3'>"
                "<path android:pathData='M2,4H14' android:strokeColor='#ff0000' android:strokeWidth='0'/>"
                "<path android:pathData='M2,10H14' android:fillColor='@android:color/transparent'"
                " android:strokeColor='#00ff00' android:strokeWidth='2'/>"
                "</group>");
        int coverage = 0;
        for (int y = 9; y <= 15; ++y) coverage += image.pixelColor(24, y).alpha();
        QVERIFY(qAbs(coverage - 255) <= 2);
        QCOMPARE(image.pixelColor(24, 27), QColor(Qt::green));
        QCOMPARE(image.pixelColor(24, 26).alpha(), 0);
    }

    void vectorGradientAlpha()
    {
        QTemporaryDir dir;
        write(dir.filePath("res/values/colors.xml"), "<resources><color name='end'>#80ff0000</color></resources>");
        write(dir.filePath("res/drawable/fade.xml"),
              "<gradient xmlns:android='http://schemas.android.com/apk/res/android' android:startX='0' android:endX='48'"
              " android:startY='0' android:endY='0'><item android:offset='0' android:color='#00000000'/>"
              "<item android:offset='1' android:color='@color/end'/></gradient>");
        const auto image = vectorImage(ResourceResolver(dir.path()),
                "<path android:pathData='M0,0H48V20H0Z' android:fillColor='@drawable/fade' android:fillAlpha='0.5'/>"
                "<path android:pathData='M0,32H48' android:strokeColor='@drawable/fade' android:strokeWidth='4' android:strokeAlpha='0.25'/>");
        QVERIFY(qAbs(image.pixelColor(24, 10).alpha() - 33) <= 1);
        QVERIFY(qAbs(image.pixelColor(24, 32).alpha() - 16) <= 1);
        QVERIFY(image.pixelColor(45, 32).red() > 245);
    }

    void vectorTintModes_data()
    {
        QTest::addColumn<QByteArray>("mode");
        QTest::addColumn<QRgb>("expected");
        // Premultiplied channels for 50% red tint over 50% green.
        QTest::newRow("default") << QByteArray() << qRgba(64, 0, 0, 64);
        QTest::newRow("src_in") << QByteArray("src_in") << qRgba(64, 0, 0, 64);
        QTest::newRow("src_over") << QByteArray("src_over") << qRgba(128, 64, 0, 192);
        QTest::newRow("src_atop") << QByteArray("src_atop") << qRgba(64, 64, 0, 128);
        QTest::newRow("multiply") << QByteArray("multiply") << qRgba(0, 0, 0, 64);
        QTest::newRow("screen") << QByteArray("screen") << qRgba(128, 128, 0, 192);
        QTest::newRow("add") << QByteArray("add") << qRgba(128, 128, 0, 255);
    }

    void vectorTintModes()
    {
        QFETCH(QByteArray, mode);
        QFETCH(QRgb, expected);
        QTemporaryDir dir;
        write(dir.filePath("res/values/colors.xml"), "<resources><color name='red'>#80ff0000</color></resources>");
        const auto image = vectorImage(ResourceResolver(dir.path()),
                "<path android:pathData='M8,8H40V40H8Z' android:fillColor='#8000ff00'/>",
                "android:tint='@color/red' android:tintMode='" + mode + "'").convertToFormat(QImage::Format_ARGB32_Premultiplied);
        const auto actual = image.pixel(24, 24);
        QVERIFY(qAbs(qAlpha(actual) - qAlpha(expected)) <= 1);
        QVERIFY(qAbs(qGreen(actual) - qGreen(expected)) <= 1);
        QVERIFY(qAbs(qRed(actual) - qRed(expected)) <= 1);
        QCOMPARE(qBlue(actual), 0);
        if (mode == "multiply" || mode == "src_atop" || mode == "src_in" || mode.isEmpty())
            QCOMPARE(image.pixelColor(0, 0).alpha(), 0);
    }

    void vectorTintSelector()
    {
        QTemporaryDir dir, split;
        write(split.filePath("res/color/icon_tint.xml"),
              "<selector xmlns:android='http://schemas.android.com/apk/res/android'>"
              "<item android:state_pressed='true' android:color='#ff0000'/>"
              "<item android:color='#00ff00' android:alpha='0.5'/></selector>");
        ResourceResolver resolver(dir.path(), { split.path() });
        const auto image = vectorImage(resolver, "<path android:pathData='M0,0H48V48H0Z' android:fillColor='#ffffff'/>",
                                       "android:tint='@color/icon_tint' android:alpha='0.5'");
        QVERIFY(resolver.usedSplitResources());
        QCOMPARE(image.pixelColor(24, 24).green(), 255);
        QVERIFY(qAbs(image.pixelColor(24, 24).alpha() - 64) <= 1);
    }

    void vectorTrimRange()
    {
        QTemporaryDir dir;
        const ResourceResolver resolver(dir.path());
        const auto line = [&](const QByteArray &trim) {
            return vectorImage(resolver, "<path android:pathData='M4,12H12H44 M4,32H44' android:strokeColor='#ffffff'"
                               " android:strokeWidth='4' " + trim + "/>");
        };
        const auto middle = line("android:trimPathStart='0.25' android:trimPathEnd='0.75'");
        QCOMPARE(middle.pixelColor(13, 12).alpha(), 0);
        QCOMPARE(middle.pixelColor(14, 12).alpha(), 255);
        QCOMPARE(middle.pixelColor(33, 12).alpha(), 255);
        QCOMPARE(middle.pixelColor(34, 12).alpha(), 0);
        QCOMPARE(middle.pixelColor(24, 32).alpha(), 0);

        const auto wrap = line("android:trimPathStart='0.75' android:trimPathEnd='0.25'");
        QCOMPARE(wrap.pixelColor(6, 12).alpha(), 255);
        QCOMPARE(wrap.pixelColor(24, 12).alpha(), 0);
        QCOMPARE(wrap.pixelColor(42, 12).alpha(), 255);
        QCOMPARE(wrap, line("android:trimPathEnd='0.5' android:trimPathOffset='0.75'"));
        QCOMPARE(line("android:trimPathOffset='0.5'"), line({}));
        QCOMPARE(line("android:trimPathEnd='0'").pixelColor(20, 12).alpha(), 0);
        QCOMPARE(line("android:trimPathStart='0.5' android:trimPathEnd='0.5'").pixelColor(20, 12).alpha(), 0);
    }

    void vectorTrimCurvesAndFill()
    {
        QTemporaryDir dir;
        const auto image = vectorImage(ResourceResolver(dir.path()),
                "<path android:pathData='M4,8 C4,8 4,8 44,8' android:strokeColor='#ff0000' android:strokeWidth='4'"
                " android:trimPathStart='0.25' android:trimPathEnd='0.75'/>"
                "<path android:pathData='M4,16H36V40H4Z' android:fillColor='#00ff00' android:trimPathEnd='0.5'/>");
        // This cubic is straight, but its position is proportional to t cubed, not t.
        QCOMPARE(image.pixelColor(12, 8).alpha(), 0);
        QCOMPARE(image.pixelColor(16, 8), QColor(Qt::red));
        QCOMPARE(image.pixelColor(32, 8), QColor(Qt::red));
        QCOMPARE(image.pixelColor(36, 8).alpha(), 0);
        QCOMPARE(image.pixelColor(32, 20), QColor(Qt::green));
        QCOMPARE(image.pixelColor(8, 36).alpha(), 0);

        const auto arc = vectorImage(ResourceResolver(dir.path()),
                "<path android:pathData='M4,24 A20,20 0,0 1,44,24' android:strokeColor='#ffffff' android:strokeWidth='4'"
                " android:trimPathStart='0.25' android:trimPathEnd='0.75'/>");
        QCOMPARE(arc.pixelColor(24, 4).alpha(), 255);
        QCOMPARE(arc.pixelColor(4, 22).alpha(), 0);
        QCOMPARE(arc.pixelColor(43, 22).alpha(), 0);
        QCOMPARE(arc.pixelColor(24, 10).alpha(), 0);
    }

    void vectorAutoMirror()
    {
        QTemporaryDir dir;
        const ResourceResolver resolver(dir.path());
        const QByteArray path = "<path android:pathData='M2,6H14V32H2Z' android:fillColor='#ffff00'/>";
        const auto previous = QGuiApplication::layoutDirection();
        QGuiApplication::setLayoutDirection(Qt::LeftToRight);
        const auto ltr = vectorImage(resolver, path, "android:autoMirrored='true'");
        QGuiApplication::setLayoutDirection(Qt::RightToLeft);
        const auto rtl = vectorImage(resolver, path, "android:autoMirrored='true'");
        const auto disabled = vectorImage(resolver, path, "android:autoMirrored='false'");
        const auto omitted = vectorImage(resolver, path);
        QGuiApplication::setLayoutDirection(previous);
        QCOMPARE(ltr.pixelColor(4, 10), QColor(Qt::yellow));
        QCOMPARE(rtl, ltr.mirrored(true, false));
        QCOMPARE(disabled, ltr);
        QCOMPARE(omitted, ltr);
    }

    void vectorInlineGradients()
    {
        QTemporaryDir dir, split;
        write(split.filePath("res/values/colors.xml"), "<resources><color name='mid'>#00ff00</color></resources>");
        const QByteArray gradient =
                "<gradient xmlns:android='http://schemas.android.com/apk/res/android' android:endX='48'"
                " android:startColor='#ff0000' android:centerColor='@color/mid' android:endColor='#0000ff'/>";
        write(dir.filePath("res/color/ramp.xml"), gradient);
        ResourceResolver resolver(dir.path(), { split.path() });
        const QByteArray path = "<path android:pathData='M0,4H48V44H0Z' android:strokeWidth='4' android:strokeAlpha='0.5'";
        const auto embedded = vectorImage(resolver, path + ">"
                "<aapt:attr name='android:fillColor'>" + gradient + "</aapt:attr>"
                "<aapt:attr name='android:strokeColor'>" + gradient + "</aapt:attr></path>");
        QVERIFY(resolver.usedSplitResources());
        QVERIFY(embedded.pixelColor(1, 24).red() > 230);
        QVERIFY(embedded.pixelColor(24, 24).green() > 240);
        QVERIFY(embedded.pixelColor(46, 24).blue() > 230);
        QVERIFY(qAbs(embedded.pixelColor(24, 3).alpha() - 128) <= 1);
        QVERIFY(embedded.pixelColor(24, 3).green() > 240);
        QCOMPARE(embedded, vectorImage(resolver, path + " android:fillColor='@color/ramp' android:strokeColor='@color/ramp'/>"));
    }

    void vectorGradientTypes()
    {
        QTemporaryDir dir;
        const ResourceResolver resolver(dir.path());
        const auto gradient = [&](const QByteArray &attrs) {
            return vectorImage(resolver, "<path android:pathData='M0,0H48V48H0Z'><aapt:attr name='android:fillColor'>"
                               "<gradient android:centerX='24' android:centerY='24' android:startColor='#ff0000'"
                               " android:endColor='#0000ff' " + attrs + "/></aapt:attr></path>");
        };
        const auto radial = gradient("android:type='radial' android:gradientRadius='12'");
        QVERIFY(radial.pixelColor(24, 24).red() > 225);
        QCOMPARE(radial.pixelColor(40, 24), QColor(Qt::blue));
        const auto sweep = gradient("android:type='sweep'");
        QVERIFY(sweep.pixelColor(44, 24).red() > 240);
        QVERIFY(sweep.pixelColor(24, 44).red() > 180);
        QVERIFY(sweep.pixelColor(24, 4).blue() > 180);
        QVERIFY(sweep.pixelColor(44, 23).blue() > 240);
        const auto repeat = gradient("android:endX='12' android:tileMode='repeat'");
        QVERIFY(repeat.pixelColor(13, 24).red() > 210);
        const auto mirror = gradient("android:endX='12' android:tileMode='mirror'");
        QVERIFY(mirror.pixelColor(13, 24).blue() > 210);
        QVERIFY(mirror.pixelColor(22, 24).red() > 210);
        const auto clamp = gradient("android:endX='12'");
        QCOMPARE(clamp.pixelColor(22, 24), QColor(Qt::blue));
    }

    void vectorGradientStops()
    {
        QTemporaryDir dir;
        const ResourceResolver resolver(dir.path());
        const auto gradient = [&](const QByteArray &attrs) {
            return vectorImage(resolver,
                    "<path android:pathData='M0,0H48V48H0Z'><aapt:attr name='android:fillColor'>"
                    "<gradient android:startColor='#000000' android:endColor='#000000' " + attrs + ">"
                    "<item android:offset='0' android:color='#ff0000'/><item android:offset='0.5' android:color='#ff0000'/>"
                    "<item android:offset='0.5' android:color='#0000ff'/><item android:offset='1' android:color='#0000ff'/>"
                    "</gradient></aapt:attr></path>");
        };
        const auto linear = gradient("android:endX='48'");
        QCOMPARE(linear.pixelColor(23, 24), QColor(Qt::red));
        QCOMPARE(linear.pixelColor(24, 24), QColor(Qt::blue));
        const auto sweep = gradient("android:type='sweep' android:centerX='24' android:centerY='24'");
        QCOMPARE(sweep.pixelColor(5, 24), QColor(Qt::red));
        QCOMPARE(sweep.pixelColor(5, 23), QColor(Qt::blue));
    }

    void vectorTrimmedGradientExport()
    {
        QTemporaryDir dir;
        const auto screenshots = qEnvironmentVariable("ICON_VARIANTS_SCREENSHOTS", dir.path());
        QVERIFY(QDir().mkpath(screenshots));
        write(dir.filePath("AndroidManifest.xml"),
              "<manifest xmlns:android='http://schemas.android.com/apk/res/android' package='test.vector'>"
              "<application android:icon='@drawable/arc'/></manifest>");
        const auto xml = dir.filePath("res/drawable/arc.xml");
        const QByteArray vector =
                "<vector xmlns:android='http://schemas.android.com/apk/res/android' xmlns:aapt='http://schemas.android.com/aapt'"
                " android:viewportWidth='48' android:viewportHeight='48' android:autoMirrored='true'>"
                "<path android:pathData='M42,24 A18,18 0,1 1,6,24 A18,18 0,1 1,42,24 Z' android:strokeWidth='6'"
                " android:strokeLineCap='round' android:trimPathStart='0.125' android:trimPathEnd='0.875'>"
                "<aapt:attr name='android:strokeColor'><gradient android:type='sweep' android:centerX='24' android:centerY='24'"
                " android:startColor='#009eff' android:centerColor='#38bd83' android:endColor='#ff9700'/></aapt:attr>"
                "</path></vector>";
        write(xml, vector);
        const auto previous = QGuiApplication::layoutDirection();
        const auto restore = qScopeGuard([previous] { QGuiApplication::setLayoutDirection(previous); });
        QMap<Icon::Type, QImage> originals;
        for (const auto direction : {Qt::LeftToRight, Qt::RightToLeft}) {
            QGuiApplication::setLayoutDirection(direction);
            Apk::File apk(dir.path());
            QCOMPARE(apk.iconsModel.rowCount(), 7);
            for (auto *icon : apk.iconsModel.xmlFamily(apk.iconsModel.first())) {
                const auto preview = icon->getPixmap().toImage().convertToFormat(QImage::Format_ARGB32);
                const bool rtl = direction == Qt::RightToLeft;
                const auto file = icon->getType() == Icon::Xxxhdpi
                        ? screenshots + (rtl ? "/arc-rtl.png" : "/arc-ltr.png") : dir.filePath("export.png");
                QVERIFY(icon->save(file));
                QCOMPARE(QImage(file).convertToFormat(QImage::Format_ARGB32), preview);
                if (rtl) {
                    QCOMPARE(preview, originals.value(icon->getType()).mirrored(true, false));
                } else {
                    originals.insert(icon->getType(), preview);
                    QCOMPARE(preview.pixelColor(preview.width() / 8, preview.height() / 2).alpha(), 255);
                    QCOMPARE(preview.pixelColor(preview.width() * 7 / 8, preview.height() / 2).alpha(), 0);
                }
            }
        }
        QCOMPARE(originals.size(), 7);
        QCOMPARE(read(xml), vector);
    }

    void adaptiveIsDefault()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File apk(dir.path());
        const auto icons = adaptiveIcons(apk.iconsModel);
        QCOMPARE(icons.size(), 7);
        QCOMPARE(icons.last()->getPixmap().toImage().pixelColor(96, 96), QColor(Qt::red));
        QCOMPARE(apk.iconsModel.legacyAlternatives(icons.last()).size(), 2);
        IconsProxy proxy;
        Device device;
        proxy.setDevice(&device);
        proxy.setSourceModel(&apk.iconsModel);
        QAbstractItemModelTester tester(&proxy, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QCOMPARE(proxy.rowCount(), 1);
        const QModelIndex family = proxy.index(0, 0);
        QCOMPARE(proxy.rowCount(family), 2);
        const QModelIndex adaptive = proxy.index(0, 0, family);
        const QModelIndex legacy = proxy.index(1, 0, family);
        QVERIFY(adaptive.data(IconsProxy::DefaultExpandedRole).toBool());
        QVERIFY(!legacy.data(IconsProxy::DefaultExpandedRole).toBool());
        QCOMPARE(proxy.rowCount(adaptive), 7);
        QCOMPARE(proxy.rowCount(legacy), 2);
        QCOMPARE(qvariant_cast<QPixmap>(family.data(Qt::DecorationRole)).toImage(), icons.last()->getPixmap().toImage());
        QCOMPARE(qvariant_cast<QPixmap>(adaptive.data(Qt::DecorationRole)).toImage(), icons.last()->getPixmap().toImage());
        QCOMPARE(qvariant_cast<QPixmap>(legacy.data(Qt::DecorationRole)).toImage().pixelColor(96, 96), QColor(Qt::green));
        TestDecorationDelegate delegate(QSize(32, 32));
        QStyleOptionViewItem option;
        delegate.initStyleOption(&option, family);
        QCOMPARE(option.decorationSize, QSize(16, 16));
        delegate.initStyleOption(&option, legacy);
        QCOMPARE(option.decorationSize, QSize(16, 16));
        delegate.initStyleOption(&option, proxy.defaultIcon());
        QCOMPARE(option.decorationSize, QSize(32, 32));
        QCOMPARE(proxy.mapToSource(proxy.defaultIcon()).internalPointer(), static_cast<void *>(icons.last()));
        QCOMPARE(icons.first()->width(), 36);
        QVERIFY(!proxy.mapToSource(family).isValid());
        const QString exported = dir.path() + "/export.png";
        QVERIFY(icons.last()->save(exported));
        QCOMPARE(QImage(exported).pixelColor(96, 96), QColor(Qt::red));
    }

    void switchLanguageWithOpenApk()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File apk(dir.path());
        IconsProxy proxy;
        proxy.setSourceModel(&apk.iconsModel);
        QTreeView view;
        view.setModel(&proxy);
        const auto family = proxy.index(0, 0);
        const auto adaptive = proxy.index(0, 0, family);
        const auto legacy = proxy.index(1, 0, family);
        view.expand(family);
        view.expand(legacy);
        const QPersistentModelIndex selected = proxy.index(0, 0, legacy);
        view.setCurrentIndex(selected);
        const QString original = family.data().toString();
        QTranslator translator;
        QVERIFY(translator.load(QFINDTESTDATA("../../../deploy/general/lang/apk-icon-editor.ru.qm")));
        QVERIFY(qApp->installTranslator(&translator));
        auto remove = qScopeGuard([&]() { qApp->removeTranslator(&translator); });
        QVERIFY(family.data().toString() != original);
        QCOMPARE(family.data().toString().section('\n', 0, 0), translator.translate("Icon", "Application icon"));
        QCOMPARE(adaptive.data().toString(), translator.translate("IconsProxy", "Adaptive XML") + " (7)");
        QCOMPARE(legacy.data(Qt::ToolTipRole).toString(), translator.translate("IconsProxy", "Bitmap - Legacy") + " (2)");
        const auto description = translator.translate("Icon", "composed XML layers with AOSP-style layer inset");
        QVERIFY(!description.isEmpty());
        QVERIFY(proxy.defaultIcon().data(Qt::ToolTipRole).toString().contains(description));
        QVERIFY(view.isExpanded(legacy));
        QVERIFY(selected.isValid() && selected == view.currentIndex());
        QVERIFY(qApp->removeTranslator(&translator));
        remove.dismiss();
        QCOMPARE(family.data().toString(), original);
    }

    void branchPreviewsTrackChanges()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File apk(dir.path());
        IconsProxy proxy;
        proxy.setSourceModel(&apk.iconsModel);
        QAbstractItemModelTester tester(&proxy, QAbstractItemModelTester::FailureReportingMode::QtTest);
        const QModelIndex family = proxy.index(0, 0);
        const QModelIndex adaptive = proxy.index(0, 0, family);
        const QModelIndex legacy = proxy.index(1, 0, family);
        Icon *source = adaptiveIcons(apk.iconsModel).last();
        Icon *legacySource = apk.iconsModel.legacyAlternatives(source).last();
        QSignalSpy changed(&proxy, &IconsProxy::dataChanged);
        const auto headerChanged = [&changed](const QModelIndex &header) {
            for (const auto &arguments : changed) {
                if (arguments.at(0).value<QModelIndex>() == header
                        && arguments.at(2).value<QList<int>>().contains(Qt::DecorationRole)) return true;
            }
            return false;
        };
        QVERIFY(source->replace(solid(Qt::blue)));
        QVERIFY(headerChanged(family));
        QVERIFY(headerChanged(adaptive));
        QVERIFY(!headerChanged(legacy));
        QCOMPARE(qvariant_cast<QPixmap>(family.data(Qt::DecorationRole)).toImage().pixelColor(96, 96), QColor(Qt::blue));
        QCOMPARE(qvariant_cast<QPixmap>(legacy.data(Qt::DecorationRole)).toImage().pixelColor(96, 96), QColor(Qt::green));

        changed.clear();
        QVERIFY(legacySource->replace(solid(Qt::yellow)));
        QVERIFY(headerChanged(legacy));
        QVERIFY(!headerChanged(family));
        QCOMPARE(qvariant_cast<QPixmap>(legacy.data(Qt::DecorationRole)).toImage().pixelColor(96, 96), QColor(Qt::yellow));

        changed.clear();
        QVERIFY(source->revert());
        QVERIFY(headerChanged(family));
        QVERIFY(headerChanged(adaptive));
        QCOMPARE(qvariant_cast<QPixmap>(family.data(Qt::DecorationRole)).toImage().pixelColor(96, 96), QColor(Qt::red));

        for (Icon *icon : adaptiveIcons(apk.iconsModel)) QVERIFY(apk.iconsModel.remove(icon));
        const QModelIndex fallbackFamily = proxy.index(0, 0);
        QCOMPARE(proxy.rowCount(fallbackFamily), 1);
        QCOMPARE(qvariant_cast<QPixmap>(fallbackFamily.data(Qt::DecorationRole)).toImage().pixelColor(96, 96), QColor(Qt::yellow));
    }

    void everyLauncherBranchHasItsOwnPreview()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File apk(dir.path());
        const AdaptiveIconDescriptor descriptor = adaptiveIcons(apk.iconsModel).last()->getAdaptiveDescriptor();
        const QList<QColor> colors = { Qt::red, Qt::green, Qt::blue, Qt::cyan, Qt::magenta, Qt::yellow };
        IconsModel model;
        for (int role = Icon::EntryApplicationIcon; role <= Icon::EntryActivityAliasRoundIcon; ++role) {
            const Icon::Scope scope = role <= Icon::EntryApplicationRoundIcon ? Icon::ScopeApplication : Icon::ScopeActivity;
            model.addIcons({ new Icon(descriptor.xmlPath, solid(colors.at(role)), QStringList(), descriptor,
                                      Icon::Xxxhdpi, scope, static_cast<Icon::EntryRole>(role)) });
        }
        IconsProxy proxy;
        proxy.setSourceModel(&model);
        QCOMPARE(proxy.rowCount(), 2);
        proxy.setShowActivities(true);
        QCOMPARE(proxy.rowCount(), colors.size());
        for (int row = 0; row < proxy.rowCount(); ++row) {
            const QModelIndex family = proxy.index(row, 0);
            const QImage preview = qvariant_cast<QPixmap>(family.data(Qt::DecorationRole)).toImage();
            QCOMPARE(preview.pixelColor(96, 96), colors.at(row));
            QCOMPARE(qvariant_cast<QPixmap>(proxy.index(0, 0, family).data(Qt::DecorationRole)).toImage(), preview);
        }
    }

    void disabledLauncherSelection()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath("AndroidManifest.xml");
        write(path,
            "<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\">"
            "<application android:icon=\"@drawable/main\" android:roundIcon=\"@drawable/main_round\">"
            "<activity-alias android:name=\".Hidden\" android:enabled=\"false\" android:icon=\"@drawable/shared\" android:roundIcon=\"@drawable/main_round\">"
            "<intent-filter><category android:name=\"android.intent.category.LAUNCHER\"/></intent-filter>"
            "</activity-alias>"
            "<activity android:name=\".Visible\" android:icon=\"@drawable/shared\">"
            "<intent-filter><category android:name=\"android.intent.category.LAUNCHER\"/></intent-filter>"
            "</activity>"
            "<activity android:name=\".NoLauncher\" android:enabled=\"false\" android:icon=\"@drawable/unrelated\"/>"
            "<activity android:name=\".Other\" android:enabled=\"false\" android:icon=\"@drawable/other\" android:roundIcon=\"@drawable/round\">"
            "<intent-filter><category android:name=\"android.intent.category.LAUNCHER\"/></intent-filter>"
            "</activity>"
            "</application></manifest>");
        Manifest manifest(path, dir.filePath("apktool.yml"));
        const auto active = manifest.getLauncherIconEntries();
        const auto disabled = manifest.getLauncherIconEntries(true);
        QCOMPARE(active.size(), 1);
        QCOMPARE(active.first().component, ".Visible");
        QCOMPARE(disabled.size(), 2);
        QVERIFY(disabled.last().round);
        QVERIFY(!disabled.first().alias);
        QCOMPARE(disabled.last().value, "@drawable/round");

        const QString folder = dir.filePath("res/drawable-xxxhdpi/");
        QVERIFY(QDir().mkpath(folder));
        for (const QString &name : QStringList{"main", "shared", "other", "round"}) {
            QVERIFY(solid(Qt::green).save(folder + name + ".png"));
        }
        Apk::File apk(dir.path());
        IconsProxy proxy;
        proxy.setSourceModel(&apk.iconsModel);
        QAbstractItemModelTester tester(&proxy, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QCOMPARE(proxy.rowCount(), 1);
        apk.loadDisabledLaunchers();
        QCOMPARE(proxy.rowCount(), 1);
        proxy.setShowDisabledLaunchers(true);
        QCOMPARE(proxy.rowCount(), 3);
        proxy.setShowActivities(true);
        QCOMPARE(proxy.rowCount(), 4);
        const QModelIndex family = proxy.index(2, 0);
        QVERIFY(family.data().toString().contains("Other (disabled)"));
        Icon *other = static_cast<Icon *>(proxy.mapToSource(proxy.index(0, 0, family)).internalPointer());
        QVERIFY(other);
        QVERIFY(other->replace(solid(Qt::blue)));
        apk.iconsModel.clone(other);
        proxy.setShowDisabledLaunchers(false);
        QCOMPARE(proxy.rowCount(), 2);
        apk.iconsModel.clone(apk.iconsModel.first());
        apk.saveIcons();
        QCOMPARE(QImage(folder + "other.png").pixelColor(0, 0), QColor(Qt::blue));
        QCOMPARE(QImage(folder + "round.png").pixelColor(0, 0), QColor(Qt::green));
        QCOMPARE(QImage(folder + "main.png").pixelColor(0, 0), QColor(Qt::green));
    }

    void disabledVectorReplacement()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const QString path = dir.filePath("AndroidManifest.xml");
        write(path, "<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\">"
              "<application android:icon=\"@mipmap/launcher\">"
              "<activity android:name=\".Autumn\" android:enabled=\"false\" android:icon=\"@drawable/autumn\">"
              "<intent-filter><category android:name=\"android.intent.category.LAUNCHER\"/></intent-filter>"
              "</activity></application></manifest>");
        const QString xml = dir.filePath("res/drawable/autumn.xml");
        QVERIFY(QFile::copy(dir.filePath("res/drawable/foreground.xml"), xml));
        const QByteArray vector = read(xml);
        const QString reserved = dir.filePath("res/drawable/aie_drawable_autumn.png");
        QVERIFY(solid(Qt::yellow).save(reserved));
        Apk::File apk(dir.path());
        apk.loadDisabledLaunchers();
        Icon *source = apk.iconsModel.last();
        QVERIFY(source->isDisabledLauncher() && source->isXmlDrawableIcon());
        QVERIFY(!source->isReadOnly());
        QVERIFY(source->save(dir.filePath("autumn.png")));
        QCOMPARE(read(xml), vector);
        QVERIFY(source->replace(solid(Qt::blue)));
        apk.iconsModel.updateXmlFamily(source);
        apk.saveIcons();
        QCOMPARE(QImage(reserved).pixelColor(0, 0), QColor(Qt::yellow));
        Apk::File reopened(dir.path());
        reopened.loadDisabledLaunchers();
        QCOMPARE(reopened.iconsModel.last()->getPixmap().toImage().pixelColor(96, 96), QColor(Qt::blue));
        QCOMPARE(read(dir.filePath("res/drawable/foreground.xml")), vector);
        QCOMPARE(read(xml), vector);
    }

    void standaloneLauncherIsolation()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const QString path = dir.filePath("AndroidManifest.xml");
        const QByteArray manifest = "<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\">"
              "<application android:icon=\"@drawable/foreground\" android:roundIcon=\"@drawable/round\" android:label=\"Test\">"
              "<activity android:name=\".Main\" android:icon=\"@drawable/active\" android:roundIcon=\"@drawable/active_round\">"
              "<intent-filter><category android:name=\"android.intent.category.LAUNCHER\"/></intent-filter>"
              "</activity>"
              "<activity-alias android:name=\".Alias\" android:icon=\"@drawable/alias\" android:roundIcon=\"@drawable/alias_round\">"
              "<intent-filter><category android:name=\"android.intent.category.LAUNCHER\"/></intent-filter>"
              "</activity-alias>"
              "<activity android:name=\".Unrelated\" android:icon=\"@drawable/foreground\"/>"
              "</application></manifest>";
        write(path, manifest);
        const QString xml = dir.filePath("res/drawable/foreground.xml");
        const QByteArray original = read(xml);
        const QString values = dir.filePath("res/values/drawables.xml");
        const QByteArray aliases = "<resources>"
              "<drawable name=\"aie_drawable_foreground\">#ffffffff</drawable>"
              "<drawable name=\"round\">@drawable/foreground</drawable>"
              "<drawable name=\"active\">@drawable/foreground</drawable>"
              "<drawable name=\"active_round\">@drawable/foreground</drawable>"
              "<drawable name=\"alias\">@drawable/foreground</drawable>"
              "<drawable name=\"alias_round\">@drawable/foreground</drawable>"
              "</resources>";
        write(values, aliases);
        Apk::File apk(dir.path());
        IconsProxy proxy;
        proxy.setSourceModel(&apk.iconsModel);
        proxy.setShowActivities(true);
        QCOMPARE(proxy.rowCount(), 6);
        QList<Icon *> entries;
        QSet<QString> targets;
        for (int i = 0; i < 6; ++i) {
            const QModelIndex family = proxy.index(i, 0);
            QCOMPARE(proxy.rowCount(family), 7);
            auto *icon = static_cast<Icon *>(proxy.mapToSource(proxy.index(0, 0, family)).internalPointer());
            QVERIFY(icon->isXmlDrawableIcon() && !icon->isReadOnly());
            QCOMPARE(int(icon->getEntryRole()), i);
            QCOMPARE(icon->getType(), Icon::Ldpi);
            QVERIFY(icon->drawableReplacement() != "@drawable/aie_drawable_foreground");
            targets.insert(icon->drawableReplacement());
            entries.append(icon);
        }
        QCOMPARE(targets.size(), 6);
        Icon *source = entries.first();
        QPixmap imported = solid(Qt::blue);
        QPainter paint(&imported);
        paint.fillRect(0, 0, 1, 1, Qt::yellow);
        paint.end();
        AdaptiveReplacementDialog dialog(source, imported, 7, {});
        QVERIFY(!dialog.findChild<QCheckBox *>("updateLegacyCheck"));
        QVERIFY(!dialog.updateLegacy());
        dialog.reject();
        QVERIFY(source->save(dir.filePath("export.png")));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(path), manifest);
        QCOMPARE(read(xml), original);

        QVERIFY(apk.iconsModel.replaceDrawable(source, imported));
        QCOMPARE(apk.iconsModel.xmlFamily(source).last()->getPixmap().toImage(), imported.toImage());
        for (Icon *other : entries.mid(1)) QVERIFY(!other->isModified());
        QVERIFY(apk.saveIcons());
        QDomDocument doc;
        QVERIFY(doc.setContent(read(path)));
        auto app = doc.documentElement().firstChildElement("application");
        QCOMPARE(app.attribute("android:icon"), source->drawableReplacement());
        QCOMPARE(app.attribute("android:roundIcon"), "@drawable/round");
        QCOMPARE(app.firstChildElement("activity").attribute("android:icon"), "@drawable/active");
        QCOMPARE(app.lastChildElement("activity").attribute("android:icon"), "@drawable/foreground");
        for (Icon *other : entries.mid(1)) QVERIFY(apk.iconsModel.replaceDrawable(other, solid(Qt::green)));
        QVERIFY(apk.manifestModel.setData(apk.manifestModel.index(ManifestModel::ApplicationLabel, 0), "Updated"));
        QVERIFY(apk.saveIcons());
        QVERIFY(doc.setContent(read(path)));
        app = doc.documentElement().firstChildElement("application");
        QCOMPARE(app.attribute("android:label"), "Updated");
        QCOMPARE(app.attribute("android:icon"), source->drawableReplacement());
        QCOMPARE(app.attribute("android:roundIcon"), entries.at(1)->drawableReplacement());
        QCOMPARE(app.firstChildElement("activity").attribute("android:icon"), entries.at(2)->drawableReplacement());
        QCOMPARE(app.firstChildElement("activity").attribute("android:roundIcon"), entries.at(3)->drawableReplacement());
        QCOMPARE(app.firstChildElement("activity-alias").attribute("android:icon"), entries.at(4)->drawableReplacement());
        QCOMPARE(app.firstChildElement("activity-alias").attribute("android:roundIcon"), entries.at(5)->drawableReplacement());
        QPixmap wide(120, 60);
        wide.fill(Qt::blue);
        QVERIFY(apk.iconsModel.replaceDrawable(source, wide));
        QCOMPARE(source->getPixmap().toImage().pixelColor(0, 0), QColor(Qt::transparent));
        QCOMPARE(source->getPixmap().toImage().pixelColor(18, 18), QColor(Qt::blue));
        QCOMPARE(read(xml), original);
        QCOMPARE(read(values), aliases);
        const auto generatedFile = [&](Icon *entry) {
            return dir.filePath("res/drawable-ldpi/" + entry->drawableReplacement().section('/', -1) + ".png");
        };
        QVERIFY(QFile::exists(generatedFile(source)));
        QVERIFY(apk.iconsModel.revert(source));
        QVERIFY(apk.saveIcons());
        QVERIFY(!QFile::exists(generatedFile(source)));
        QVERIFY(QFile::exists(generatedFile(entries.at(1))));
        Manifest restored(path, dir.filePath("apktool.yml"));
        QCOMPARE(restored.getApplicationIcon(), "@drawable/foreground");
        QCOMPARE(restored.getApplicationRoundIcon(), entries.at(1)->drawableReplacement());
    }

    void sharedStandaloneResource()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const QString path = dir.filePath("AndroidManifest.xml");
        write(path, "<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\">"
              "<application android:icon=\"@drawable/foreground\" android:roundIcon=\"@drawable/foreground\">"
              "<activity android:name=\".Home\" android:icon=\"@drawable/foreground\">"
              "<intent-filter><category android:name=\"android.intent.category.LAUNCHER\"/></intent-filter></activity>"
              "<activity-alias android:name=\".Winter\" android:enabled=\"false\" android:icon=\"@drawable/foreground\">"
              "<intent-filter><category android:name=\"android.intent.category.LAUNCHER\"/></intent-filter></activity-alias>"
              "</application></manifest>");
        Apk::File apk(dir.path());
        apk.loadDisabledLaunchers();
        QCOMPARE(apk.iconsModel.rowCount(), 28);
        auto *winter = apk.iconsModel.last();
        QVERIFY(winter->isDisabledLauncher());
        QCOMPARE(apk.iconsModel.xmlFamily(winter).size(), 7);
        QVERIFY(winter->replace(solid(Qt::blue)));
        apk.iconsModel.clone(winter);
        QVERIFY(!apk.iconsModel.first()->isModified());
        QVERIFY(apk.saveIcons());
        QDomDocument doc;
        QVERIFY(doc.setContent(read(path)));
        const auto app = doc.documentElement().firstChildElement("application");
        QCOMPARE(app.attribute("android:icon"), "@drawable/foreground");
        QCOMPARE(app.attribute("android:roundIcon"), "@drawable/foreground");
        QCOMPARE(app.firstChildElement("activity").attribute("android:icon"), "@drawable/foreground");
        const auto alias = app.firstChildElement("activity-alias");
        QCOMPARE(alias.attribute("android:enabled"), "false");
        QCOMPARE(alias.attribute("android:icon"), winter->drawableReplacement());
    }

    void standaloneSplitReadOnly()
    {
        QTemporaryDir base, split;
        write(base.filePath("AndroidManifest.xml"), "<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\">"
              "<application android:icon=\"@drawable/external\" android:roundIcon=\"@drawable/local\"/></manifest>");
        write(split.filePath("res/drawable/external.xml"), "<shape xmlns:android=\"http://schemas.android.com/apk/res/android\"><solid android:color=\"#ff112233\"/></shape>");
        write(base.filePath("res/drawable/local.xml"), "<bitmap xmlns:android=\"http://schemas.android.com/apk/res/android\" android:src=\"@drawable/layer\"/>");
        QVERIFY(solid(Qt::blue).save(split.filePath("res/drawable/layer.png")));
        Apk::File apk(base.path(), { split.path() });
        QCOMPARE(apk.iconsModel.rowCount(), 14);
        for (Icon *icon : { apk.iconsModel.first(), apk.iconsModel.last() }) {
            QVERIFY(icon->isXmlDrawableIcon() && icon->isReadOnly());
            QVERIFY(!apk.iconsModel.replaceDrawable(icon, solid(Qt::green)));
            QVERIFY(icon->save(base.filePath("preview.png")));
        }
    }

    void standaloneFailedWrite()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const QString path = dir.filePath("AndroidManifest.xml");
        const QByteArray manifest = "<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\"><application android:icon=\"@drawable/foreground\"/></manifest>";
        write(path, manifest);
        Apk::File apk(dir.path());
        QVERIFY(apk.iconsModel.replaceDrawable(apk.iconsModel.first(), solid(Qt::green)));
        const QString blocker = dir.filePath("res/drawable-xxxhdpi");
        write(blocker, "not a directory");
        const auto firstImage = dir.filePath("res/drawable-ldpi/" + apk.iconsModel.first()->drawableReplacement().section('/', -1) + ".png");
        QString failed;
        QVERIFY(!apk.saveIcons(&failed));
        QVERIFY(failed.startsWith(blocker + '/'));
        QVERIFY(!QFileInfo::exists(firstImage));
        QCOMPARE(read(path), manifest);
        QVERIFY(QFile::remove(blocker));
        const QByteArray edited = QByteArray(manifest).replace("@drawable/foreground", "@drawable/other");
        write(path, edited);
        QVERIFY(!apk.saveIcons(&failed));
        QCOMPARE(failed, path);
        QCOMPARE(read(path), edited);
        QVERIFY(!QFileInfo::exists(firstImage));
        write(path, manifest);
        QVERIFY(apk.saveIcons());
        Apk::File reopened(dir.path());
        QCOMPARE(reopened.iconsModel.rowCount(), 7);
        QCOMPARE(reopened.iconsModel.last()->getPixmap().toImage().pixelColor(96, 96), QColor(Qt::green));
    }

    void disabledAdaptiveAliasRoundTrip()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const QByteArray manifest =
            "<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\">"
            "<application android:icon=\"@mipmap/launcher\" android:roundIcon=\"@mipmap/launcher\">"
            "<activity-alias android:name=\"test.LauncherWinter\" android:enabled=\"false\" android:icon=\"@mipmap/winter\" android:roundIcon=\"@mipmap/winter\">"
            "<intent-filter><action android:name=\"android.intent.action.MAIN\"/><category android:name=\"android.intent.category.LAUNCHER\"/></intent-filter>"
            "</activity-alias>"
            "</application></manifest>";
        const QString manifestPath = dir.filePath("AndroidManifest.xml");
        write(manifestPath, manifest);
        const QString xml = dir.filePath("res/mipmap-anydpi-v26/winter.xml");
        write(xml,
            "<adaptive-icon xmlns:android=\"http://schemas.android.com/apk/res/android\">"
            "<background android:drawable=\"@android:color/white\"/>"
            "<foreground><inset android:drawable=\"@drawable/foreground\" android:inset=\"25%\"/></foreground>"
            "<monochrome android:drawable=\"@drawable/foreground\"/>"
            "</adaptive-icon>");
        const QString legacy = dir.filePath("res/mipmap-mdpi/winter.png");
        QVERIFY(solid(Qt::yellow, 48).save(legacy));
        const auto originalXml = read(xml);
        const auto originalBitmap = read(legacy);
        Apk::File apk(dir.path());
        IconsProxy proxy;
        proxy.setSourceModel(&apk.iconsModel);
        QAbstractItemModelTester tester(&proxy, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QVERIFY(apk.hasPendingDisabledLaunchers());
        QCOMPARE(adaptiveIcons(apk.iconsModel).size(), 7);
        proxy.setShowActivities(true);
        QCOMPARE(proxy.rowCount(), 1);
        proxy.setShowActivities(false);
        apk.loadDisabledLaunchers();
        QVERIFY(!apk.hasPendingDisabledLaunchers());
        apk.loadDisabledLaunchers();
        QCOMPARE(adaptiveIcons(apk.iconsModel).size(), 14);
        QCOMPARE(proxy.rowCount(), 1);
        proxy.setShowDisabledLaunchers(true);
        QCOMPARE(proxy.rowCount(), 2);
        const QModelIndex family = proxy.index(1, 0);
        QVERIFY(family.data().toString().contains("LauncherWinter (disabled)"));
        QVERIFY(!family.data(IconsProxy::DefaultExpandedRole).toBool());
        QCOMPARE(proxy.rowCount(family), 2);
        const QModelIndex adaptive = proxy.index(0, 0, family);
        QCOMPARE(proxy.rowCount(adaptive), 7);
        const QModelIndex leaf = proxy.index(6, 0, adaptive);
        Icon *winter = static_cast<Icon *>(proxy.mapToSource(leaf).internalPointer());
        QVERIFY(winter && winter->isDisabledLauncher());
        QCOMPARE(winter->getType(), Icon::Xxxhdpi);
        QCOMPARE(winter->getEntryRole(), Icon::EntryActivityAliasIcon);
        QVERIFY(leaf.data(Qt::ToolTipRole).toString().contains("test.LauncherWinter"));
        const QString output = dir.filePath("export.png");
        QVERIFY(winter->save(output));
        QCOMPARE(QImage(output).pixelColor(96, 96), QColor(Qt::red));
        apk.saveIcons();
        QCOMPARE(read(xml), originalXml);
        QVERIFY(winter->replace(solid(Qt::blue)));
        apk.iconsModel.updateXmlFamily(winter);
        proxy.setShowDisabledLaunchers(false);
        apk.saveIcons();
        QCOMPARE(read(manifestPath), manifest);
        QCOMPARE(read(legacy), originalBitmap);
        QDomDocument doc;
        QVERIFY(doc.setContent(read(xml)));
        const auto root = doc.documentElement();
        QCOMPARE(root.firstChildElement("monochrome").attribute("android:drawable"), "@drawable/foreground");
        const auto foreground = root.firstChildElement("foreground");
        QVERIFY(!foreground.hasAttribute("android:drawable"));
        QCOMPARE(foreground.firstChildElement("inset").attribute("android:inset"), "25%");
        Apk::File reopened(dir.path());
        reopened.loadDisabledLaunchers();
        const auto icons = adaptiveIcons(reopened.iconsModel);
        QCOMPARE(icons.size(), 14);
        for (Icon *icon : icons) {
            const QImage image = icon->getPixmap().toImage();
            QCOMPARE(image.pixelColor(image.rect().center()), icon->isDisabledLauncher() ? QColor(Qt::blue) : QColor(Qt::red));
            if (icon->isDisabledLauncher()) QCOMPARE(image.pixelColor(0, 0), QColor(Qt::white));
        }
    }

    void unchangedAndAdaptiveOnlyPreserveLegacy()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File apk(dir.path());
        Icon *source = adaptiveIcons(apk.iconsModel).last();
        const auto legacy = apk.iconsModel.legacyAlternatives(source);
        QMap<QString, QByteArray> original;
        for (Icon *icon : legacy) original[icon->getFilename()] = read(icon->getFilename());
        apk.saveIcons();
        for (Icon *icon : legacy) QCOMPARE(read(icon->getFilename()), original.value(icon->getFilename()));
        QVERIFY(source->replace(solid(Qt::blue)));
        apk.iconsModel.updateXmlFamily(source);
        apk.saveIcons();
        for (Icon *icon : legacy) QCOMPARE(read(icon->getFilename()), original.value(icon->getFilename()));
        Apk::File reopened(dir.path());
        QCOMPARE(adaptiveIcons(reopened.iconsModel).last()->getPixmap().toImage().pixelColor(96, 96), QColor(Qt::blue));
    }

    void explicitLegacyUpdate()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File apk(dir.path());
        Icon *source = adaptiveIcons(apk.iconsModel).last();
        QVERIFY(source->replace(solid(Qt::blue)));
        apk.iconsModel.updateXmlFamily(source, true);
        apk.saveIcons();
        for (Icon *icon : apk.iconsModel.legacyAlternatives(source)) {
            const QImage image(icon->getFilename());
            QCOMPARE(image.size(), QSize(icon->width(), icon->height()));
            QCOMPARE(image.pixelColor(0, 0), QColor(Qt::blue));
        }
    }

    void sharedForegroundIsDetached()
    {
        QTemporaryDir dir;
        fixture(dir.path(), true, true);
        Apk::File apk(dir.path());
        Icon *source = adaptiveIcons(apk.iconsModel).last();
        QVERIFY(source->getAdaptiveDescriptor().needsXmlPatch());
        const QString legacyPath = dir.path() + "/res/mipmap-xxxhdpi/launcher.png";
        const QByteArray before = read(legacyPath);
        QVERIFY(source->replace(solid(Qt::blue)));
        apk.iconsModel.updateXmlFamily(source);
        apk.saveIcons();
        QCOMPARE(read(legacyPath), before);
        Apk::File reopened(dir.path());
        QCOMPARE(adaptiveIcons(reopened.iconsModel).last()->getPixmap().toImage().pixelColor(96, 96), QColor(Qt::blue));
    }

    void bitmapOnlyListStaysFlat()
    {
        QTemporaryDir dir;
        fixture(dir.path(), false);
        Apk::File apk(dir.path());
        IconsProxy proxy;
        proxy.setSourceModel(&apk.iconsModel);
        QAbstractItemModelTester tester(&proxy, QAbstractItemModelTester::FailureReportingMode::QtTest);
        QCOMPARE(proxy.rowCount(), 2);
        QCOMPARE(proxy.rowCount(proxy.index(0, 0)), 0);
        QVERIFY(proxy.mapToSource(proxy.defaultIcon()).isValid());
        QVERIFY(!static_cast<Icon *>(proxy.mapToSource(proxy.defaultIcon()).internalPointer())->isLegacyIcon());
    }

    void unavailableAdaptiveHasExplicitFallback()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        QVERIFY(QFile::remove(dir.path() + "/res/drawable/foreground.xml"));
        Apk::File apk(dir.path());
        QVERIFY(adaptiveIcons(apk.iconsModel).isEmpty());
        IconsProxy proxy;
        proxy.setSourceModel(&apk.iconsModel);
        const QModelIndex legacy = proxy.index(0, 0, proxy.index(0, 0));
        QVERIFY(legacy.data().toString().contains("Adaptive preview unavailable"));
        QVERIFY(legacy.data(IconsProxy::DefaultExpandedRole).toBool());
        QCOMPARE(proxy.rowCount(legacy), 2);
        QCOMPARE(qvariant_cast<QPixmap>(legacy.parent().data(Qt::DecorationRole)).toImage().pixelColor(96, 96), QColor(Qt::green));
        QCOMPARE(qvariant_cast<QPixmap>(legacy.data(Qt::DecorationRole)).toImage().pixelColor(96, 96), QColor(Qt::green));
    }

    void replacementDialogIsOptIn()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File apk(dir.path());
        Icon *source = adaptiveIcons(apk.iconsModel).last();
        const QByteArray xml = read(source->getAdaptiveXmlPath());
        AdaptiveReplacementDialog dialog(source, artwork(), 7, apk.iconsModel.legacyAlternatives(source));
        QVERIFY(!dialog.replacementBackground().isValid());
        auto *full = dialog.findChild<QRadioButton *>("replaceEntireIcon");
        auto *preview = dialog.findChild<QLabel *>("replacementPreview");
        QVERIFY(full && preview);
        full->click();
        QCOMPARE(dialog.replacementBackground().color, QColor(Qt::white));
        QCOMPARE(preview->pixmap().toImage().pixelColor(0, 0), QColor(Qt::white));
        QCOMPARE(preview->pixmap().toImage().pixelColor(56, 56), QColor(Qt::blue));
        QVERIFY(!dialog.updateLegacy());
        auto check = dialog.findChild<QCheckBox *>("updateLegacyCheck");
        QVERIFY(check);
        QVERIFY(check->isEnabled());
        check->setChecked(true);
        QVERIFY(dialog.updateLegacy());
        dialog.reject();
        QCOMPARE(read(source->getAdaptiveXmlPath()), xml);
        QCOMPARE(source->getPixmap().toImage().pixelColor(96, 96), QColor(Qt::red));
        AdaptiveReplacementDialog next(source, solid(Qt::blue), 7, apk.iconsModel.legacyAlternatives(source));
        QVERIFY(!next.updateLegacy());
        QVERIFY(!next.replacementBackground().isValid());
    }

    void monochromePalettes()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto xml = dir.filePath("res/mipmap-anydpi-v26/launcher.xml");
        write(xml, read(xml).replace("</adaptive-icon>",
                  "<monochrome android:drawable='@drawable/mono'/></adaptive-icon>"));
        QImage layer(288, 288, QImage::Format_ARGB32_Premultiplied);
        layer.fill(Qt::transparent);
        QPainter painter(&layer);
        painter.fillRect(120, 96, 72, 96, Qt::red);
        painter.fillRect(96, 96, 24, 96, QColor(0, 0, 255, 128));
        painter.end();
        const auto mono = dir.filePath("res/drawable/mono.png");
        QVERIFY(layer.save(mono));
        const auto originalXml = read(xml);
        const auto originalMono = read(mono);
        Apk::File apk(dir.path());
        const auto icons = adaptiveIcons(apk.iconsModel);
        QVERIFY(!icons.isEmpty());
        auto *icon = icons.last();
        QVERIFY(icon->hasThemedPixmap());
        const auto original = icon->getPixmap().toImage();
        DrawArea area;
        QVERIFY(area.previewPixmap().isNull());
        area.setIcon(icon);
        QCOMPARE(area.previewPixmap().toImage(), original);
        area.setAdaptivePreviewMode(DrawArea::AdaptivePreviewThemed);
        area.setBackground(Qt::yellow);
        area.setPalette(QPalette(Qt::white));
        const auto light = area.previewPixmap().toImage();
        QCOMPARE(light.size(), QSize(192, 192));
        QCOMPARE(light.pixelColor(96, 96), QColor("#3c4043"));
        QCOMPARE(light.pixelColor(0, 0), QColor("#e8eaed"));
        area.setPalette(QPalette(Qt::black));
        const auto dark = area.previewPixmap().toImage();
        QCOMPARE(dark.pixelColor(96, 96), light.pixelColor(0, 0));
        QCOMPARE(dark.pixelColor(0, 0), light.pixelColor(96, 96));
        area.setMonochromePalette(DrawArea::PaletteLight);
        QCOMPARE(area.previewPixmap().toImage(), light);
        area.setMonochromePalette(DrawArea::PaletteDark);
        area.setPalette(QPalette(Qt::white));
        QCOMPARE(area.previewPixmap().toImage(), dark);
        area.setMonochromePalette(DrawArea::PaletteCustom);
        area.setCustomColors({Qt::white, Qt::black});
        area.setPreviewShape(DrawArea::PreviewShapeCircle);
        const auto custom = area.previewPixmap().toImage();
        QCOMPARE(custom.pixelColor(96, 96), QColor(Qt::white));
        QCOMPARE(custom.pixelColor(12, 96), QColor(Qt::black));
        QCOMPARE(custom.pixelColor(60, 96), QColor(128, 128, 128));
        QCOMPARE(custom.pixelColor(0, 0).alpha(), 0);
        const auto normal = dir.filePath("original.png");
        QVERIFY(icon->save(normal));
        QCOMPARE(QImage(normal).convertToFormat(original.format()), original);
        QVERIFY(!icon->isModified());
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(xml), originalXml);
        QCOMPARE(read(mono), originalMono);
        area.setAdaptivePreviewMode(DrawArea::AdaptivePreviewNormal);
        area.setPreviewShape(DrawArea::PreviewShapeNone);
        QCOMPARE(area.previewPixmap().toImage(), original);
    }

    void adaptivePreviewMasks()
    {
        DrawArea area;
        area.setAdaptivePreviewMode(DrawArea::AdaptivePreviewThemed);
        AdaptiveIconDescriptor descriptor;
        descriptor.xmlPath = "launcher.xml";
        descriptor.usesReadOnlySplitResources = true;
        Icon icon("launcher.xml", solid(Qt::red), {}, descriptor);
        QVERIFY(!icon.hasThemedPixmap());
        area.setIcon(&icon);
        QCOMPARE(area.previewPixmap().toImage(), icon.getPixmap().toImage());
        QList<QImage> previews;
        for (auto shape : {DrawArea::PreviewShapeCircle, DrawArea::PreviewShapeRoundedSquare,
                           DrawArea::PreviewShapeSquircle, DrawArea::PreviewShapeTeardrop,
                           DrawArea::PreviewShapeHexagon, DrawArea::PreviewShapeOctagon}) {
            area.setPreviewShape(shape);
            const auto preview = area.previewPixmap().toImage();
            QCOMPARE(preview.size(), QSize(192, 192));
            QCOMPARE(preview.pixelColor(96, 96), QColor(Qt::red));
            QCOMPARE(preview.pixelColor(0, 0).alpha(), 0);
            QCOMPARE(preview.pixelColor(191, 0).alpha(), shape == DrawArea::PreviewShapeTeardrop ? 255 : 0);
            QVERIFY(!previews.contains(preview));
            previews << preview;
        }
        Icon legacy("launcher.png", solid(Qt::green), {});
        area.setIcon(&legacy);
        QCOMPARE(area.previewPixmap().toImage(), legacy.getPixmap().toImage());
    }

    void importPreviewMasks()
    {
        QTemporaryDir dir;
        const auto source = dir.filePath("alpha.png");
        QImage alpha(40, 40, QImage::Format_ARGB32);
        alpha.fill(Qt::transparent);
        QPainter paint(&alpha);
        paint.fillRect(0, 0, 20, 40, QColor(0, 0, 255, 128));
        paint.end();
        QVERIFY(alpha.save(source));
        const auto mask = PreviewMasks::fromFile(source);
        QCOMPARE(mask.size(), QSize(1024, 1024));
        QCOMPARE(mask.pixelColor(256, 512), QColor(255, 255, 255, 128));
        QCOMPARE(mask.pixelColor(768, 512).alpha(), 0);

        const auto svg = PreviewMasks::fromData(
            "<svg xmlns='http://www.w3.org/2000/svg' viewBox='10 20 80 40'>"
            "<g transform='translate(10 20)'><rect width='80' height='40' opacity='0.5'/></g></svg>");
        QVERIFY(!svg.isNull());
        QCOMPARE(svg.pixelColor(512, 32).alpha(), 0);
        QVERIFY(qAbs(svg.pixelColor(512, 512).alpha() - 128) <= 1);
        const auto raw = PreviewMasks::fromData("  M10,10 h80 v80 H10 z \n");
        QVERIFY(!raw.isNull());
        QCOMPARE(raw.pixelColor(50, 512).alpha(), 0);
        QCOMPARE(raw.pixelColor(512, 512).alpha(), 255);
        QCOMPARE(PreviewMasks::fromData(
            "<resources><string name='ignore'>irrelevant</string>"
            "<string name='config_icon_mask'>\"M10,10 H90 V90 H10Z\"</string></resources>"), raw);
        QCOMPARE(PreviewMasks::fromData("<path android:pathData='M10 10L90 10 90 90 10 90Z'/>"), raw);
        QCOMPARE(PreviewMasks::fromData("android:pathData = \"M10 10H90V90H10Z\""), raw);
        QCOMPARE(PreviewMasks::fromData("config_icon_mask='M10,10H90V90H10Z'"), raw);
        QCOMPARE(PreviewMasks::fromData("<vector><path pathData='M10 10H90V90H10Z'/></vector>"), raw);
        const auto vector = PreviewMasks::fromData(
            "<vector xmlns:android='http://schemas.android.com/apk/res/android'"
            " android:viewportWidth='20' android:viewportHeight='20'>"
            "<group android:translateX='2'><path android:pathData='M0,2h16v16H0Z'/></group></vector>");
        QCOMPARE(vector, raw);
        const auto ring = PreviewMasks::fromData(
            "<path fillType='evenOdd' pathData='M0 0h100v100H0Z M25 25h50v50H25Z'/>");
        QVERIFY(!ring.isNull());
        QCOMPARE(ring.pixelColor(512, 512).alpha(), 0);
        QCOMPARE(ring.pixelColor(42, 42).alpha(), 255);
        const auto circle = PreviewMasks::fromData("M50,0 A50,50 0 1,1 50,100 A50,50 0 1,1 50,0Z");
        QVERIFY(!circle.isNull());
        QCOMPARE(circle.pixelColor(512, 512).alpha(), 255);
        QCOMPARE(circle.pixelColor(11, 11).alpha(), 0);
    }

    void invalidPreviewMasks()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath("flat.png");
        for (auto color : {Qt::transparent, Qt::red}) {
            QVERIFY(solid(color).save(path));
            QVERIFY(PreviewMasks::fromFile(path).isNull());
        }
        for (auto input : {"", "M", "M0 0V", "M0 0H50V50X1", "M0 0H50V50L3", "M0,0 L. Z",
                           "M0,0Q0,1e999 10,10Z", "M0,0A10 10 0 2 0 20 20", "L1,2H30V40Z",
                           "M0,0h100v100H0Z", "M200 200h100v100H200Z",
                           "<svg><circle r='6'></svg>", "<resources><string name='other'>M0,0H50V50Z</string></resources>",
                           "<svg viewBox='0 0 10 10'><image href='file:///missing'/><circle r='2'/></svg>",
                           "<!DOCTYPE svg [<!ENTITY x '5'>]><svg viewBox='0 0 10 10'><circle r='&x;'/></svg>"}) {
            QVERIFY2(PreviewMasks::fromData(input).isNull(), input);
        }
        QVERIFY(PreviewMasks::fromData(QByteArray(8 * 1024 * 1024 + 1, ' ')).isNull());
    }

    void storedPreviewMasks()
    {
        QTemporaryDir dir;
        const auto original = dir.filePath("inline.txt");
        write(original, "M0 0H50V100H0Z");
        const auto mask = PreviewMasks::fromFile(original);
        QVERIFY(!mask.isNull());
        const QDir folder(dir.filePath("settings/masks"));
        PreviewMasks library(folder);
        QVERIFY(library.names().isEmpty());
        QCOMPARE(library.save("A & B", mask), "A & B");
        QCOMPARE(library.save("A & B", mask), "A & B (2)");
        QVERIFY(library.save("bad", {}).isEmpty());
        QVERIFY(QFile::remove(original));
        PreviewMasks restored(folder);
        QCOMPARE(restored.names().size(), 2);
        QCOMPARE(restored.load("A & B"), mask);
        QVERIFY(!restored.remove("../inline"));
        QVERIFY(restored.remove("A & B"));
        QVERIFY(restored.load("A & B").isNull());
        QCOMPARE(restored.load("A & B (2)"), mask);
    }

    void customMaskOnlyAffectsAdaptivePreview()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto xml = dir.filePath("res/mipmap-anydpi-v26/launcher.xml");
        const auto originalXml = read(xml);
        Apk::File apk(dir.path());
        const auto icons = adaptiveIcons(apk.iconsModel);
        QVERIFY(!icons.isEmpty());
        DrawArea area;
        const auto mask = PreviewMasks::fromData(
            "<svg viewBox='0 0 100 100'><rect width='50' height='100' fill='blue' opacity='0.5'/></svg>");
        QVERIFY(!mask.isNull());
        area.setPreviewMask(mask);
        for (auto *icon : icons) {
            area.setIcon(icon);
            const auto original = icon->getPixmap().toImage();
            const auto preview = area.previewPixmap().toImage();
            QCOMPARE(preview.size(), original.size());
            const auto left = preview.pixelColor(preview.width() / 4, preview.height() / 2);
            QVERIFY(qAbs(left.alpha() - 128) <= 1);
            QCOMPARE(left.red(), 255);
            QCOMPARE(left.blue(), 0);
            QCOMPARE(preview.pixelColor(preview.width() * 3 / 4, preview.height() / 2).alpha(), 0);
            QVERIFY(!icon->isModified());
            const auto file = dir.filePath("original.png");
            QVERIFY(icon->save(file));
            QCOMPARE(QImage(file).convertToFormat(original.format()), original);
        }
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(xml), originalXml);
        Icon legacy("legacy.png", solid(Qt::blue), {});
        area.setIcon(&legacy);
        QCOMPARE(area.previewPixmap().toImage(), legacy.getPixmap().toImage());
        area.setIcon(icons.first());
        area.setPreviewShape(DrawArea::PreviewShapeNone);
        QCOMPARE(area.previewPixmap().toImage(), icons.first()->getPixmap().toImage());
    }

    void sharedAdaptiveXmlAliases()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto manifest = dir.filePath("AndroidManifest.xml");
        write(manifest, read(manifest).replace("<application ", "<application android:roundIcon='@mipmap/round' "));
        const auto aliases = dir.filePath("res/values/refs.xml");
        write(aliases, "<resources><item name='round' type='mipmap'>@mipmap/launcher</item></resources>");
        const auto originalAliases = read(aliases);
        Apk::File file(dir.path());
        const auto icons = adaptiveIcons(file.iconsModel);
        QCOMPARE(icons.size(), 14);
        auto *source = icons.last();
        QCOMPARE(file.iconsModel.xmlFamily(source).size(), 14);
        const auto xml = source->getAdaptiveXmlPath();
        const auto original = read(xml);
        QVERIFY(file.iconsModel.replaceAdaptive(source, artwork(), {}, false, {220, 220},
                                                 {MonochromeEdit::Image, artwork().toImage()}));
        const auto selection = file.iconsModel.changes().first();
        QCOMPARE(selection.layer, IconLayer::Foreground);
        auto step = file.iconsModel.restoreChanges({selection});
        for (const auto *icon : icons) {
            QVERIFY(icon->hasMonochromeEdit());
            QVERIFY(!icon->layerEdits().foreground.changed());
        }
        file.iconsModel.exchange(step);
        QVERIFY(file.saveIcons());
        const auto saved = read(xml);
        QVERIFY(saved != original);
        QCOMPARE(read(aliases), originalAliases);
        const auto path = source->getAdaptiveDescriptor().fullForegroundPath;
        const auto foreground = read(path);
        QCOMPARE(QImage(path).size(), QSize(220, 220));
        for (auto *icon : icons) {
            QVERIFY(icon->hasMonochromeEdit());
            if (icon->getType() == source->getType()) QCOMPARE(icon->getPixmap().size(), QSize(220, 220));
        }
        // A divergent edit of one alias must never win by insertion order.
        QVERIFY(source->replace(solid(Qt::cyan)));
        QString failed;
        QVERIFY(!file.saveIcons(&failed));
        QCOMPARE(failed, path);
        QCOMPARE(read(xml), saved);
        QCOMPARE(read(path), foreground);
        QVERIFY(file.iconsModel.revert(icons.first()));
        QVERIFY(file.saveIcons());
        QCOMPARE(read(xml), original);
        QCOMPARE(read(aliases), originalAliases);
        QVERIFY(!QFile::exists(path));
    }

    void protectedLayersBeforeLoadingAliases()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto xml = dir.filePath("res/mipmap-anydpi-v26/launcher.xml");
        const auto other = dir.filePath("res/mipmap-anydpi-v26/winter.xml");
        const auto night = dir.filePath("res/mipmap-night-anydpi-v26/launcher.xml");
        const auto path = dir.filePath("res/drawable/shared.png");
        QVERIFY(solid(Qt::yellow).save(path));
        const auto bitmap = read(path);
        const auto original = read(xml).replace("@drawable/foreground", "@drawable/shared");
        write(xml, original);
        write(other, original);
        write(night, QByteArray(original).replace("white", "black"));
        const auto nightXml = read(night);
        write(dir.filePath("AndroidManifest.xml"),
              "<manifest xmlns:android='http://schemas.android.com/apk/res/android'>"
              "<application android:icon='@mipmap/launcher'>"
              "<activity-alias android:name='.Winter' android:enabled='false' android:icon='@mipmap/winter'>"
              "<intent-filter><category android:name='android.intent.category.LAUNCHER'/></intent-filter>"
              "</activity-alias></application></manifest>");
        Apk::File file(dir.path());
        QVERIFY(file.hasPendingDisabledLaunchers());
        auto *source = file.iconsModel.first();
        QCOMPARE(source->getAdaptiveXmlPath(), xml);
        QVERIFY(file.iconsModel.replaceAdaptive(source, solid(Qt::blue), {}, false, {},
                                                 {MonochromeEdit::Image, artwork().toImage()}));
        QVERIFY(file.saveIcons());
        QVERIFY(read(xml) != original);
        QCOMPARE(read(path), bitmap);
        QCOMPARE(read(other), original);
        QCOMPARE(read(night), nightXml);
        file.loadDisabledLaunchers();
        auto *winter = file.iconsModel.last();
        QVERIFY(winter->isDisabledLauncher());
        QCOMPARE(winter->getPixmap().toImage().pixelColor(96, 96), QColor(Qt::yellow));
        QVERIFY(file.iconsModel.replaceAdaptive(winter, artwork(), {}, false));
        QVERIFY(file.saveIcons());
        const auto changed = read(other);
        QVERIFY(changed != original);
        QVERIFY(file.iconsModel.revert(source));
        QVERIFY(file.saveIcons());
        QCOMPARE(read(xml), original);
        QCOMPARE(read(other), changed);
        QCOMPARE(read(path), bitmap);
        QCOMPARE(read(night), nightXml);
    }

    void maskConflictAndRetry()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File file(dir.path());
        const auto icons = adaptiveIcons(file.iconsModel);
        QCOMPARE(icons.size(), 7);
        const auto xml = icons.first()->getAdaptiveXmlPath();
        const auto original = read(xml);
        const auto path = icons.first()->getAdaptiveDescriptor().customMonochromePath;
        const MonochromeEdit mask{MonochromeEdit::Image, artwork().toImage()};
        QVERIFY(file.iconsModel.replaceAdaptive(icons.last(), {}, {}, false, {}, mask));
        QString failed;
        write(xml, original + "<!-- manual edit -->");
        QVERIFY(!file.saveIcons(&failed));
        QCOMPARE(failed, xml);
        QCOMPARE(read(xml), original + "<!-- manual edit -->");
        QVERIFY(!QFile::exists(path));
        write(xml, original);
        QVERIFY(icons.last()->revert());
        QVERIFY(!file.saveIcons(&failed));
        QCOMPARE(failed, xml);
        QCOMPARE(read(xml), original);
        QVERIFY(!QFile::exists(path));
        QVERIFY(file.iconsModel.replaceAdaptive(icons.last(), {}, {}, false, {}, mask));
        QVERIFY(file.saveIcons(&failed));
        QVERIFY(failed.isEmpty());
        const auto changed = read(xml);
        const auto saved = read(path);
        QVERIFY(!saved.isEmpty());
        QVERIFY(file.saveIcons());
        QCOMPARE(read(xml), changed);
        QVERIFY(file.iconsModel.revertMonochrome(icons.first()));
        write(path, "external change");
        QVERIFY(!file.saveIcons(&failed));
        QCOMPARE(failed, path);
        QCOMPARE(read(path), "external change");
        QCOMPARE(read(xml), changed);
        write(path, saved);
        QVERIFY(file.saveIcons());
        QCOMPARE(read(xml), original);
        QVERIFY(!QFile::exists(path));
    }

    void maskRevertPreservesColourAndLegacy()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto xml = dir.filePath("res/mipmap-anydpi-v26/launcher.xml");
        const auto original = read(xml).replace("</adaptive-icon>",
                "<monochrome android:drawable='@drawable/foreground'/></adaptive-icon>");
        write(xml, original);
        Apk::File file(dir.path());
        auto *source = file.iconsModel.first();
        const auto before = source->themedMask();
        auto *legacy = file.iconsModel.legacyAlternatives(source).last();
        const auto bitmap = read(legacy->getFilename());
        QVERIFY(file.iconsModel.replaceAdaptive(source, artwork(), {Qt::yellow, {}}, true, {},
                                                 {MonochromeEdit::Foreground}));
        QVERIFY(file.saveIcons());
        const auto colour = source->getPixmap().toImage();
        const auto linked = read(legacy->getFilename());
        QVERIFY(linked != bitmap);
        const auto path = source->getAdaptiveDescriptor().customMonochromePath;
        QVERIFY(QFile::exists(path));
        QVERIFY(file.iconsModel.revertMonochrome(source));
        QVERIFY(file.saveIcons());
        QVERIFY(!QFile::exists(path));
        QCOMPARE(source->themedMask(), before);
        QCOMPARE(source->getPixmap().toImage(), colour);
        QCOMPARE(read(legacy->getFilename()), linked);
        const auto colourXml = read(xml);
        QVERIFY(colourXml.contains("@drawable/foreground"));
        QVERIFY(file.iconsModel.replaceAdaptive(source, {}, {}, false, {}, {MonochromeEdit::Remove}));
        QVERIFY(file.saveIcons());
        QVERIFY(!read(xml).contains("monochrome"));
        QVERIFY(file.iconsModel.revertMonochrome(source));
        QVERIFY(file.saveIcons());
        QCOMPARE(read(xml), colourXml);
        QCOMPARE(read(legacy->getFilename()), linked);
        QVERIFY(file.iconsModel.revert(source));
        QVERIFY(file.saveIcons());
        QCOMPARE(read(xml), original);
        QCOMPARE(read(legacy->getFilename()), bitmap);
    }

    void mixedDensityLayerEdits()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto xml = dir.filePath("res/mipmap-anydpi-v26/launcher.xml");
        const auto original = read(xml).replace("@drawable/foreground", "@drawable/shared");
        write(xml, original);
        const auto layer = dir.filePath("res/drawable/shared.png");
        QVERIFY(artwork().save(layer));
        const auto bitmap = read(layer);
        Apk::File file(dir.path());
        const auto family = adaptiveIcons(file.iconsModel);
        QCOMPARE(family.size(), 7);
        QVERIFY(file.iconsModel.replaceAdaptive(family.first(), {}, {}, false, {},
                                                 {MonochromeEdit::Image, artwork().toImage()}));
        QVERIFY(family.last()->replace(solid(Qt::cyan)));
        const auto mask = file.iconsModel.changes().first();
        QCOMPARE(mask.layer, IconLayer::Monochrome);
        auto step = file.iconsModel.restoreChanges({mask});
        QVERIFY(!family.first()->hasMonochromeEdit());
        QCOMPARE(family.last()->getPixmap().toImage().pixelColor(0, 0), QColor(Qt::cyan));
        file.iconsModel.exchange(step);
        QVERIFY(file.saveIcons());
        QCOMPARE(read(layer), bitmap);
        Apk::File reopened(dir.path());
        const auto result = adaptiveIcons(reopened.iconsModel);
        QCOMPARE(result.size(), family.size());
        for (int i = 0; i < family.size(); ++i) {
            QCOMPARE(result[i]->getPixmap().toImage(), family[i]->getPixmap().toImage());
            QCOMPARE(result[i]->themedMask(), family[i]->themedMask());
        }
    }

    void monochromeOnlyEdits()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto xml = dir.filePath("res/mipmap-anydpi-v26/launcher.xml");
        const auto original = read(xml);
        const auto collision = dir.filePath("res/drawable/aie_mipmap_launcher_mono.png");
        QVERIFY(solid(Qt::red).save(collision));
        const auto existing = read(collision);
        Apk::File apk(dir.path());
        const auto icons = adaptiveIcons(apk.iconsModel);
        QCOMPARE(icons.size(), 7);
        auto *source = icons.last();
        const auto colour = source->getPixmap().toImage();
        const auto vector = source->layerSource(IconLayer::Foreground).xmlData();
        QVERIFY(!source->hasMonochromeLayer());
        QVERIFY(!apk.iconsModel.replaceAdaptive(source, {}, {}, false, {}, {MonochromeEdit::Remove}));
        QVERIFY(apk.iconsModel.replaceAdaptive(source, {}, {}, false, {}, {MonochromeEdit::Image, artwork().toImage()}));
        QCOMPARE(source->getPixmap().toImage(), colour);
        QCOMPARE(source->layerSource(IconLayer::Foreground).xmlData(), vector);
        QVERIFY(apk.saveIcons());
        QDomDocument doc;
        QVERIFY(doc.setContent(read(xml)));
        const auto root = doc.documentElement();
        QCOMPARE(root.firstChildElement("foreground").attribute("android:drawable"), "@drawable/foreground");
        QCOMPARE(root.firstChildElement("monochrome").attribute("android:drawable"), "@drawable/aie_mipmap_launcher_mono_1");
        QCOMPARE(read(collision), existing);
        for (auto *icon : icons) {
            QVERIFY(icon->isModified() && icon->hasMonochromeLayer() && icon->hasThemedPixmap());
            const auto layer = icon->layerSource(IconLayer::Monochrome);
            QVERIFY(!layer.hasXml());
            QCOMPARE(layer.image.format(), QImage::Format_Alpha8);
            QCOMPARE(layer.image.size(), icon->launcherSize() * 1.5 * 1.5);
            const auto &descriptor = icon->getAdaptiveDescriptor();
            QVERIFY(!QFile::exists(descriptor.fullForegroundPath));
            QCOMPARE(QImage(descriptor.customMonochromePath).convertToFormat(QImage::Format_Alpha8), layer.image);
        }
        Apk::File reopened(dir.path());
        const auto after = adaptiveIcons(reopened.iconsModel);
        QCOMPARE(after.size(), icons.size());
        for (int i = 0; i < icons.size(); ++i) {
            QCOMPARE(after[i]->themedMask(), icons[i]->themedMask());
            QCOMPARE(after[i]->getPixmap().toImage(), icons[i]->getPixmap().toImage());
        }
        QVERIFY(apk.iconsModel.replaceAdaptive(source, {}, {}, false, {}, {MonochromeEdit::Remove}));
        QVERIFY(!source->hasThemedPixmap() && !source->isModified());
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(xml), original);
        for (auto *icon : icons) QVERIFY(!QFile::exists(icon->getAdaptiveDescriptor().customMonochromePath));
    }

    void monochromeValidationAndSharedXml()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto xml = dir.filePath("res/mipmap-anydpi-v26/launcher.xml");
        const auto original = read(xml).replace("</adaptive-icon>",
                "<monochrome android:drawable='@drawable/foreground'/></adaptive-icon>");
        write(xml, original);
        Apk::File apk(dir.path());
        auto *source = adaptiveIcons(apk.iconsModel).last();
        const auto shared = source->layerSource(IconLayer::Monochrome).xmlData();
        QVERIFY(!shared.isEmpty());
        auto empty = solid(Qt::transparent).toImage();
        auto opaque = solid(Qt::green).toImage();
        auto cropped = opaque;
        cropped.setPixelColor(0, 0, Qt::transparent);
        QCOMPARE(AdaptiveIcon::prepareMonochrome(empty, {48, 48}).status, MonochromeLayer::Empty);
        QCOMPARE(AdaptiveIcon::prepareMonochrome(opaque, {48, 48}).status, MonochromeLayer::Solid);
        QCOMPARE(AdaptiveIcon::prepareMonochrome(cropped, {48, 48}).status, MonochromeLayer::Solid);
        for (const auto &invalid : {empty, opaque, cropped})
            QVERIFY(!apk.iconsModel.replaceAdaptive(source, artwork(), {Qt::yellow, {}}, true, {},
                                                     {MonochromeEdit::Image, invalid}));
        QVERIFY(!source->isModified());
        for (auto *legacy : apk.iconsModel.legacyAlternatives(source)) QVERIFY(!legacy->isModified());
        QVERIFY(apk.iconsModel.replaceAdaptive(source, {}, {}, false, {}, {MonochromeEdit::Remove}));
        QVERIFY(!source->hasMonochromeLayer());
        QVERIFY(!source->hasThemedPixmap());
        QVERIFY(source->layerSource(IconLayer::Monochrome).image.isNull());
        QCOMPARE(source->layerSource(IconLayer::Foreground).xmlData(), shared);
        QVERIFY(apk.saveIcons());
        QVERIFY(!read(xml).contains("monochrome"));
        QVERIFY(read(xml).contains("@drawable/foreground"));
        QCOMPARE(read(dir.filePath("res/drawable/foreground.xml")), shared);
        QVERIFY(apk.iconsModel.revert(source));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(xml), original);
        QCOMPARE(source->layerSource(IconLayer::Monochrome).xmlData(), shared);
        QVERIFY(apk.iconsModel.replaceAdaptive(source, artwork(), {Qt::yellow, {}}, false, {},
                                               {MonochromeEdit::Foreground}));
        const auto alpha = source->layerSource(IconLayer::Foreground).image.convertToFormat(QImage::Format_Alpha8);
        QCOMPARE(source->layerSource(IconLayer::Monochrome).image, alpha);
        const auto mask = source->themedMask();
        QVERIFY(apk.iconsModel.replaceAdaptive(source, solid(Qt::green), {}, false));
        QCOMPARE(source->themedMask(), mask);
        QVERIFY(apk.saveIcons());
        QVERIFY(!read(xml).contains("@drawable/foreground"));
        QCOMPARE(read(dir.filePath("res/drawable/foreground.xml")), shared);
        QVERIFY(apk.iconsModel.revert(source));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(xml), original);
    }

    void monochromeControls()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File apk(dir.path());
        auto *icon = adaptiveIcons(apk.iconsModel).last();
        AdaptiveReplacementDialog dialog(icon, {}, 7, {});
        dialog.show();
        auto *apply = dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        auto *alpha = dialog.findChild<QRadioButton *>("alphaMonochrome");
        auto *browse = dialog.findChild<QPushButton *>("loadMonochrome");
        QVERIFY(apply && alpha && browse);
        QVERIFY(!dialog.findChild<QRadioButton *>("removeMonochrome"));
        QVERIFY(!apply->isEnabled());
        alpha->click();
        QVERIFY(!apply->isEnabled());
        QVERIFY(dialog.findChild<QLabel *>("monochromeNotice")->isVisible());
        const auto path = dir.filePath("mask.png");
        QVERIFY(artwork().save(path));
        QTimer::singleShot(0, &dialog, [path] {
            if (auto *picker = qobject_cast<QFileDialog *>(QApplication::activeModalWidget())) {
                picker->selectFile(path);
                QMetaObject::invokeMethod(picker, "accept");
            }
        });
        browse->click();
        QVERIFY(apply->isEnabled());
        QCOMPARE(dialog.monochromeEdit().mode, MonochromeEdit::Image);
        dialog.reject();
        QVERIFY(!icon->isModified());
        AdaptiveReplacementDialog replace(icon, artwork(), 7, {});
        QCOMPARE(replace.monochromeEdit().mode, MonochromeEdit::Keep);
        replace.findChild<QRadioButton *>("alphaMonochrome")->click();
        QCOMPARE(replace.monochromeEdit().mode, MonochromeEdit::Foreground);
        QVERIFY(replace.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->isEnabled());
    }

    void emptyMonochromeUsesNormalPreview()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto xml = dir.filePath("res/mipmap-anydpi-v26/launcher.xml");
        write(xml, read(xml).replace("</adaptive-icon>",
                  "<monochrome android:drawable='@drawable/empty'/></adaptive-icon>"));
        QVERIFY(solid(Qt::transparent).save(dir.filePath("res/drawable/empty.png")));
        Apk::File apk(dir.path());
        const auto icons = adaptiveIcons(apk.iconsModel);
        QVERIFY(!icons.isEmpty());
        for (auto *icon : icons) {
            QVERIFY(!icon->hasThemedPixmap());
            QCOMPARE(icon->getThemedPixmap().toImage(), icon->getPixmap().toImage());
        }
    }

    void fullAdaptiveReplacement()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto xml = dir.filePath("res/mipmap-anydpi-v26/launcher.xml");
        const auto shared = dir.filePath("res/drawable/shared.png");
        const auto manifest = dir.filePath("AndroidManifest.xml");
        write(manifest, read(manifest).replace("<application ", "<application android:roundIcon=\"@mipmap/round\" "));
        QVERIFY(solid(Qt::yellow).save(shared));
        const auto other = dir.filePath("res/mipmap-anydpi-v26/round.xml");
        write(xml, "<adaptive-icon xmlns:android=\"http://schemas.android.com/apk/res/android\">"
                   "<background android:drawable=\"@drawable/shared\"/>"
                   "<foreground><inset android:drawable=\"@drawable/foreground\" android:inset=\"25%\"/></foreground>"
                   "<monochrome android:drawable=\"@drawable/foreground\"/></adaptive-icon>");
        write(other, read(xml));
        const auto before = read(xml);
        const auto originalBg = read(shared);
        const auto originalFg = read(dir.filePath("res/drawable/foreground.xml"));
        const auto oldManifest = read(manifest);
        const auto legacy = dir.filePath("res/mipmap-mdpi/launcher.png");
        const auto originalLegacy = read(legacy);
        const auto collision = dir.filePath("res/drawable/aie_mipmap_launcher_fg.png");
        QVERIFY(solid(Qt::cyan).save(collision));
        const auto occupied = read(collision);
        Apk::File apk(dir.path());
        auto *source = adaptiveIcons(apk.iconsModel).first();
        QCOMPARE(source->getType(), Icon::Ldpi);
        const auto family = apk.iconsModel.xmlFamily(source);
        QCOMPARE(family.size(), 7);
        const auto themed = family.last()->getThemedPixmap().toImage();
        const AdaptiveBackground bg{ QColor("#206942"), {} };
        QVERIFY(apk.iconsModel.replaceAdaptive(source, artwork(), bg, false));
        QCOMPARE(read(xml), before);
        QVERIFY(!QFile::exists(source->getAdaptiveDescriptor().fullBackgroundPath));
        const auto large = family.last()->getPixmap().toImage();
        QCOMPARE(large.size(), QSize(192, 192));
        QCOMPARE(large.pixelColor(0, 0), bg.color);
        QCOMPARE(large.pixelColor(96, 96), QColor(Qt::blue));
        QCOMPARE(family.last()->getThemedPixmap().toImage(), themed);
        QVERIFY(family.last()->save(dir.filePath("export.png")));
        QCOMPARE(QImage(dir.filePath("export.png")).pixelColor(0, 0), bg.color);
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(legacy), originalLegacy);
        QCOMPARE(read(manifest), oldManifest);
        QCOMPARE(read(other), before);
        QCOMPARE(read(shared), originalBg);
        QCOMPARE(read(collision), occupied);
        QCOMPARE(read(dir.filePath("res/drawable/foreground.xml")), originalFg);
        QDomDocument doc;
        QVERIFY(doc.setContent(read(xml)));
        const auto root = doc.documentElement();
        QCOMPARE(root.firstChildElement("monochrome").attribute("android:drawable"), "@drawable/foreground");
        QVERIFY(root.firstChildElement("foreground").firstChildElement().isNull());
        QCOMPARE(root.firstChildElement("foreground").attribute("android:drawable"), "@drawable/aie_mipmap_launcher_fg_1");
        QCOMPARE(root.firstChildElement("background").attribute("android:drawable"), "@drawable/aie_mipmap_launcher_bg");
        const QImage fg(family.last()->getAdaptiveDescriptor().fullForegroundPath);
        QCOMPARE(fg.size(), QSize(432, 432));
        QCOMPARE(fg.pixelColor(0, 0), QColor(Qt::transparent));
        QCOMPARE(fg.pixelColor(168, 188), QColor(Qt::red));
        QCOMPARE(fg.pixelColor(170, 188), QColor(Qt::blue));
        Apk::File reopened(dir.path());
        const auto reopenedFamily = reopened.iconsModel.xmlFamily(adaptiveIcons(reopened.iconsModel).first());
        QCOMPARE(reopenedFamily.size(), family.size());
        for (int i = 0; i < family.size(); ++i) {
            QCOMPARE(reopenedFamily.at(i)->getPixmap().toImage(), family.at(i)->getPixmap().toImage());
        }
        QCOMPARE(reopenedFamily.last()->getThemedPixmap().toImage(), themed);

        QVERIFY(apk.iconsModel.replaceAdaptive(source, artwork(), { Qt::magenta, {} }, false));
        QVERIFY(apk.saveIcons());
        QCOMPARE(QImage(source->getAdaptiveDescriptor().fullBackgroundPath).pixelColor(0, 0), QColor(Qt::magenta));
        for (Icon *icon : family) QVERIFY(icon->revert());
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(xml), before);
        QCOMPARE(read(legacy), originalLegacy);
    }

    void fullAdaptiveBackgroundControls_data()
    {
        QTest::addColumn<QString>("style");
        QTest::newRow("default") << QString();
        QTest::newRow("dark") << QString(
            "QDialog { background: #2d2d30; } QLabel, QCheckBox, QRadioButton { color: #f1f1f1; }"
            "QPushButton, QToolButton { background-color: #3f3f46; color: #f1f1f1; border: 1px solid #66666d;"
            " border-radius: 3px; padding: 4px 8px; }");
    }

    void fullAdaptiveBackgroundControls()
    {
        if (QGuiApplication::platformName() != "offscreen") QSKIP("Use QT_QPA_PLATFORM=offscreen for modal dialog automation");
        const auto font = qEnvironmentVariable("ICON_VARIANTS_FONT");
        if (!font.isEmpty()) {
            const int id = QFontDatabase::addApplicationFont(font);
            if (id >= 0) qApp->setFont(QFont(QFontDatabase::applicationFontFamilies(id).first(), 10));
        }
        QTranslator russian;
        const auto translation = qEnvironmentVariable("ICON_VARIANTS_RUSSIAN");
        if (!translation.isEmpty()) {
            QVERIFY(russian.load(translation));
            qApp->installTranslator(&russian);
        }
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File apk(dir.path());
        Icon *source = adaptiveIcons(apk.iconsModel).last();
        QFETCH(QString, style);
        QWidget parent;
        parent.setStyleSheet(style);
        AdaptiveReplacementDialog dialog(source, artwork(), 7, apk.iconsModel.legacyAlternatives(source), &parent);
        dialog.show();
        auto *full = dialog.findChild<QRadioButton *>("replaceEntireIcon");
        auto *color = dialog.findChild<QPushButton *>("backgroundColor");
        auto *image = dialog.findChild<QPushButton *>("backgroundImage");
        auto *clear = dialog.findChild<QPushButton *>("clearBackgroundImage");
        auto *preview = dialog.findChild<QLabel *>("replacementPreview");
        QVERIFY(full && color && image && clear && preview);
        QVERIFY(!color->isVisible());
        full->click();
        QVERIFY(color->isVisible());
        QVERIFY(!clear->isEnabled());
        QCOMPARE(clear->height(), color->height());
        QCOMPARE(clear->height(), image->height());
        QCOMPARE(clear->width(), clear->height());
        for (auto mode : { QIcon::Disabled, QIcon::Normal }) {
            const auto cross = clear->icon().pixmap(QSize(16, 16), mode).toImage();
            QVERIFY(!cross.isNull());
            const auto center = cross.pixelColor(cross.rect().center());
            QVERIFY(center.alpha() > 0 && center.red() > center.green() && center.red() > center.blue());
        }
        QTimer::singleShot(0, &dialog, [] {
            auto *picker = qobject_cast<QColorDialog *>(QApplication::activeModalWidget());
            if (!picker) return;
            picker->setCurrentColor(Qt::yellow);
            picker->accept();
        });
        color->click();
        QCOMPARE(dialog.replacementBackground().color, QColor(Qt::yellow));
        QCOMPARE(preview->pixmap().toImage().pixelColor(0, 0), QColor(Qt::yellow));
        const auto path = dir.filePath("background.png");
        QVERIFY(solid(Qt::magenta).save(path));
        QTimer::singleShot(0, &dialog, [path] {
            auto *picker = qobject_cast<QFileDialog *>(QApplication::activeModalWidget());
            if (!picker) return;
            picker->selectFile(path);
            QMetaObject::invokeMethod(picker, "accept");
        });
        image->click();
        QVERIFY(clear->isEnabled());
        QCoreApplication::processEvents();
        QCOMPARE(clear->height(), color->height());
        QCOMPARE(clear->height(), image->height());
        const auto screenshots = qEnvironmentVariable("ICON_VARIANTS_SCREENSHOTS");
        if (!screenshots.isEmpty()) {
            QVERIFY(QDir().mkpath(screenshots));
            const auto name = QString("/clear-background-%1.png").arg(QTest::currentDataTag());
            QVERIFY(dialog.grab().save(screenshots + name));
        }
        QCOMPARE(preview->pixmap().toImage().pixelColor(0, 0), QColor(Qt::magenta));
        QCOMPARE(preview->pixmap().toImage().pixelColor(56, 56), QColor(Qt::blue));
        QTimer::singleShot(0, &dialog, [] { QApplication::activeModalWidget()->close(); });
        image->click();
        QCOMPARE(preview->pixmap().toImage().pixelColor(0, 0), QColor(Qt::magenta));
        clear->click();
        QVERIFY(dialog.replacementBackground().image.isNull());
        QCOMPARE(preview->pixmap().toImage().pixelColor(0, 0), QColor(Qt::yellow));
        dialog.reject();
        QVERIFY(!source->isModified());
    }

    void fullAdaptiveImageAndLegacy()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File apk(dir.path());
        Icon *source = adaptiveIcons(apk.iconsModel).first();
        QPixmap background(400, 200);
        background.fill(Qt::transparent);
        QPainter paint(&background);
        paint.fillRect(200, 0, 200, 200, Qt::yellow);
        paint.end();
        QPixmap wide(200, 60);
        wide.fill(Qt::blue);
        QVERIFY(apk.iconsModel.replaceAdaptive(source, wide, { Qt::red, background }, true));
        QVERIFY(apk.saveIcons());
        Apk::File reopened(dir.path());
        const auto icons = adaptiveIcons(reopened.iconsModel);
        QCOMPARE(icons.size(), 7);
        const auto legacy = reopened.iconsModel.legacyAlternatives(icons.first());
        QCOMPARE(legacy.size(), 2);
        for (Icon *icon : icons + legacy) {
            const auto image = icon->getPixmap().toImage();
            QCOMPARE(image.pixelColor(0, 0), QColor(Qt::red));
            QCOMPARE(image.pixelColor(image.width() - 1, 0), QColor(Qt::yellow));
            QCOMPARE(image.pixelColor(image.rect().center()), QColor(Qt::blue));
            QCOMPARE(image.pixelColor(1, image.height() / 2), QColor(Qt::blue));
        }
    }

    void fullAdaptiveWriteFailure()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File apk(dir.path());
        const auto icons = adaptiveIcons(apk.iconsModel);
        Icon *source = icons.first();
        const auto original = read(source->getAdaptiveXmlPath());
        QVERIFY(apk.iconsModel.replaceAdaptive(source, artwork(), { Qt::blue, {} }, false));
        const auto blocked = icons.last()->getAdaptiveDescriptor().fullBackgroundPath;
        QVERIFY(QDir().mkpath(blocked));
        QString failedPath;
        QVERIFY(!apk.saveIcons(&failedPath));
        QCOMPARE(failedPath, blocked);
        QVERIFY(!QFile::exists(source->getAdaptiveDescriptor().fullForegroundPath));
        QVERIFY(!QFile::exists(source->getAdaptiveDescriptor().fullBackgroundPath));
        QCOMPARE(read(source->getAdaptiveXmlPath()), original);
        QVERIFY(QDir().rmdir(blocked));
        QVERIFY(apk.saveIcons(&failedPath));
        QVERIFY(failedPath.isEmpty());
        write(source->getAdaptiveXmlPath(), original);
        QVERIFY(!apk.saveIcons(&failedPath));
        QCOMPARE(failedPath, source->getAdaptiveXmlPath());
        QCOMPARE(read(failedPath), original);
    }

    void foregroundFromImport()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File apk(dir.path());
        const auto family = adaptiveIcons(apk.iconsModel);
        QCOMPARE(family.size(), 7);
        auto *source = family.first();
        QCOMPARE(source->getType(), Icon::Ldpi);
        const auto legacy = apk.iconsModel.legacyAlternatives(source);
        const auto imported = artwork();
        const auto xml = source->getAdaptiveXmlPath();
        const auto originalXml = read(xml);
        const auto low = imported.scaled(36, 36, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        QVERIFY(apk.iconsModel.replaceAdaptive(source, imported, {}, true, low.size()));
        for (auto *icon : family + legacy) {
            const QSize size(icon->width(), icon->height());
            QCOMPARE(icon->getPixmap().toImage(), imported.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).toImage());
        }
        QCOMPARE(family.last()->getPixmap().size(), QSize(192, 192));
        QVERIFY(family.last()->getPixmap().toImage() != low.scaled(192, 192, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).toImage());
        QVERIFY(apk.saveIcons());
        QDomDocument doc;
        QVERIFY(doc.setContent(read(xml)));
        QCOMPARE(doc.documentElement().firstChildElement("background").attribute("android:drawable"), "@android:color/white");
        for (auto *icon : family) {
            const QImage saved(icon->getAdaptiveDescriptor().fullForegroundPath);
            QCOMPARE(saved.convertToFormat(QImage::Format_ARGB32_Premultiplied),
                     icon->getPixmap().toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied));
        }
        QVERIFY(apk.iconsModel.revert(family.last()));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(xml), originalXml);
        for (auto *icon : family) QVERIFY(!QFile::exists(icon->getAdaptiveDescriptor().fullForegroundPath));
        for (auto *icon : legacy) {
            QVERIFY(!icon->isModified());
            QCOMPARE(QImage(icon->getFilename()).pixelColor(0, 0), QColor(Qt::green));
        }
    }

    void familyRevertPreservesIndependentEdits_data()
    {
        QTest::addColumn<bool>("entire");
        QTest::addColumn<bool>("fromLegacy");
        QTest::newRow("foreground") << false << false;
        QTest::newRow("entire") << true << false;
        QTest::newRow("linked-legacy") << true << true;
    }

    void familyRevertPreservesIndependentEdits()
    {
        QFETCH(bool, entire);
        QFETCH(bool, fromLegacy);
        QTemporaryDir dir;
        fixture(dir.path());
        Apk::File apk(dir.path());
        const auto family = adaptiveIcons(apk.iconsModel);
        auto *source = family.first();
        const auto legacy = apk.iconsModel.legacyAlternatives(source);
        QCOMPARE(legacy.size(), 2);
        const auto xml = source->getAdaptiveXmlPath();
        const auto original = read(xml);
        const auto before = source->getPixmap().toImage();
        auto *prior = legacy.first();
        auto *later = legacy.last();
        QVERIFY(prior->replace(artwork()));
        prior->setAngle(90);
        const auto priorImage = prior->getPixmap().toImage();
        const AdaptiveBackground bg = entire ? AdaptiveBackground{ Qt::cyan, {} } : AdaptiveBackground{};
        QVERIFY(apk.iconsModel.replaceAdaptive(source, solid(Qt::blue), bg, true));
        QVERIFY(apk.saveIcons());
        QVERIFY(apk.iconsModel.replaceAdaptive(source, solid(Qt::yellow), {}, true));
        QCOMPARE(source->hasReplacementBackground(), entire);
        QCOMPARE(prior->getAngle(), 0);
        const auto state = prior->editState();
        prior->setAngle(45);
        prior->restoreEditState(state);
        QVERIFY(later->replace(solid(Qt::magenta)));
        QVERIFY(apk.saveIcons());
        QVERIFY(apk.iconsModel.revert(fromLegacy ? prior : family.last()));
        QCOMPARE(source->getPixmap().toImage(), before);
        for (auto *icon : family) QVERIFY(!icon->isModified());
        QCOMPARE(prior->getAngle(), 90);
        QVERIFY(prior->isModified());
        QCOMPARE(prior->getPixmap().toImage(), priorImage);
        QVERIFY(apk.saveIcons());
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(xml), original);
        QCOMPARE(QImage(later->getFilename()).pixelColor(0, 0), QColor(Qt::magenta));
        QCOMPARE(QPixmap(prior->getFilename()).toImage(), priorImage);
        for (auto *icon : family) {
            QVERIFY(!QFile::exists(icon->getAdaptiveDescriptor().fullForegroundPath));
            QVERIFY(!QFile::exists(icon->getAdaptiveDescriptor().fullBackgroundPath));
        }
        QVERIFY(apk.iconsModel.revert(later));
        QCOMPARE(later->getPixmap().toImage().pixelColor(0, 0), QColor(Qt::green));
        QVERIFY(apk.saveIcons());
        QCOMPARE(QImage(later->getFilename()).pixelColor(0, 0), QColor(Qt::green));
    }

    void independentAdaptiveBranchesUsingOneBitmap()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto manifest = dir.filePath("AndroidManifest.xml");
        write(manifest, read(manifest).replace("<application ", "<application android:roundIcon=\"@mipmap/round\" "));
        const auto xml = dir.filePath("res/mipmap-anydpi-v26/launcher.xml");
        const auto round = dir.filePath("res/mipmap-anydpi-v26/round.xml");
        const auto originalXml = read(xml).replace("@drawable/foreground", "@drawable/shared");
        write(xml, originalXml);
        write(round, originalXml);
        const auto path = dir.filePath("res/drawable/shared.png");
        QVERIFY(solid(Qt::yellow).save(path));
        const auto originalBitmap = read(path);
        Apk::File apk(dir.path());
        const auto icons = adaptiveIcons(apk.iconsModel);
        QCOMPARE(icons.size(), 14);
        QVERIFY(icons.first()->getAdaptiveDescriptor().needsXmlPatch());
        QVERIFY(icons.last()->getAdaptiveDescriptor().needsXmlPatch());
        QVERIFY(apk.iconsModel.replaceAdaptive(icons.first(), solid(Qt::blue), {}, false));
        QVERIFY(apk.iconsModel.replaceAdaptive(icons.last(), solid(Qt::cyan), {}, false));
        QVERIFY(apk.saveIcons());
        const auto editedRound = read(round);
        QVERIFY(editedRound != originalXml);
        QCOMPARE(read(path), originalBitmap);
        QVERIFY(apk.iconsModel.revert(icons.first()));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(round), editedRound);
        QCOMPARE(read(xml), originalXml);
        QCOMPARE(read(path), originalBitmap);
        Apk::File reopened(dir.path());
        const auto after = adaptiveIcons(reopened.iconsModel);
        QCOMPARE(after.size(), 14);
        QCOMPARE(after.first()->getPixmap().toImage().pixelColor(18, 18), QColor(Qt::yellow));
        QCOMPARE(after.last()->getPixmap().toImage().pixelColor(96, 96), QColor(Qt::cyan));
    }

    void switchFromExistingBitmapToFullReplacement()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto xml = dir.filePath("res/mipmap-anydpi-v26/launcher.xml");
        write(xml, read(xml).replace("@drawable/foreground", "@drawable/bitmap_layer"));
        const auto originalXml = read(xml);
        const auto path = dir.filePath("res/drawable/bitmap_layer.png");
        QVERIFY(solid(Qt::blue, 333).save(path));
        const auto originalBitmap = read(path);
        Apk::File apk(dir.path());
        auto *source = adaptiveIcons(apk.iconsModel).first();
        const auto &descriptor = source->getAdaptiveDescriptor();
        QCOMPARE(descriptor.foregroundPath, path);
        QVERIFY(apk.iconsModel.replaceAdaptive(source, artwork(), {}, false));
        QVERIFY(apk.saveIcons());
        QVERIFY(read(xml).contains("@drawable/aie_mipmap_launcher_fg"));
        QCOMPARE(read(path), originalBitmap);
        QCOMPARE(QImage(descriptor.fullForegroundPath).size(), QSize(36, 36));
        const auto foreground = read(descriptor.fullForegroundPath);
        QVERIFY(apk.iconsModel.replaceAdaptive(source, artwork(), { Qt::white, {} }, false));
        write(descriptor.fullBackgroundPath, "created by someone else");
        QString failed;
        QVERIFY(!apk.saveIcons(&failed));
        QCOMPARE(failed, descriptor.fullBackgroundPath);
        QCOMPARE(read(failed), "created by someone else");
        QCOMPARE(read(descriptor.fullForegroundPath), foreground);
        QCOMPARE(read(path), originalBitmap);
        QVERIFY(QFile::remove(failed));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(path), originalBitmap);
        QVERIFY(read(xml) != originalXml);
        QVERIFY(apk.iconsModel.revert(source));
        QVERIFY(apk.iconsModel.replaceAdaptive(source, solid(Qt::red), {}, false));
        QVERIFY(apk.saveIcons());
        QVERIFY(read(xml).contains("@drawable/aie_mipmap_launcher_fg"));
        QCOMPARE(QImage(descriptor.fullForegroundPath).pixelColor(0, 0), QColor(Qt::red));
        QCOMPARE(read(path), originalBitmap);
        QVERIFY(!QFileInfo::exists(descriptor.fullBackgroundPath));
        QVERIFY(apk.iconsModel.revert(source));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(path), originalBitmap);
        QCOMPARE(read(xml), originalXml);
        QVERIFY(!QFileInfo::exists(descriptor.fullForegroundPath));
    }

    void rollbackOnManifestConflict()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const auto manifest = dir.filePath("AndroidManifest.xml");
        write(manifest, read(manifest).replace("<application ", "<application android:roundIcon=\"@drawable/foreground\" "));
        Apk::File apk(dir.path());
        auto *source = adaptiveIcons(apk.iconsModel).first();
        auto *round = apk.iconsModel.last();
        QVERIFY(round->isXmlDrawableIcon());
        const auto xml = source->getAdaptiveXmlPath();
        const auto legacy = apk.iconsModel.legacyAlternatives(source).first()->getFilename();
        const auto fg = source->getAdaptiveDescriptor().fullForegroundPath;
        const auto bg = source->getAdaptiveDescriptor().fullBackgroundPath;
        const auto roundPng = dir.filePath("res/drawable-ldpi/" + round->drawableReplacement().section('/', -1) + ".png");
        const auto initialManifest = read(manifest);
        const auto initialXml = read(xml);
        const auto initialLegacy = read(legacy);
        const auto unrelated = dir.filePath("res/drawable-ldpi/aie_keep.png");
        write(unrelated, "unrelated");
        QVERIFY(apk.iconsModel.replaceDrawable(round, artwork()));
        QVERIFY(apk.iconsModel.replaceAdaptive(source, artwork(), {Qt::yellow, {}}, true));
        const auto conflict = QByteArray(initialManifest).replace("@drawable/foreground", "@drawable/other");
        write(manifest, conflict);
        QString failed;
        QVERIFY(!apk.saveIcons(&failed));
        QCOMPARE(failed, manifest);
        QCOMPARE(read(manifest), conflict);
        QCOMPARE(read(xml), initialXml);
        QCOMPARE(read(legacy), initialLegacy);
        for (const auto &path : { fg, bg, roundPng }) QVERIFY(!QFileInfo::exists(path));
        write(manifest, initialManifest);
        QVERIFY(apk.saveIcons(&failed));
        const auto appliedManifest = read(manifest);
        QMap<QString, QByteArray> previous;
        for (const auto &path : { fg, bg, xml, roundPng, legacy }) {
            previous[path] = read(path);
            QVERIFY(!previous.value(path).isEmpty());
        }
        // A failed second save must return to the last successful pack, not to the initial APK.
        QVERIFY(apk.iconsModel.revert(source));
        QVERIFY(apk.iconsModel.revert(round));
        write(manifest, conflict);
        QVERIFY(!apk.saveIcons(&failed));
        QCOMPARE(failed, manifest);
        for (auto it = previous.cbegin(); it != previous.cend(); ++it) QCOMPARE(read(it.key()), it.value());
        write(manifest, appliedManifest);
        write(fg, "external change");
        QVERIFY(!apk.saveIcons(&failed));
        QCOMPARE(failed, fg);
        QCOMPARE(read(fg), "external change");
        write(fg, previous.value(fg));
        QVERIFY(apk.saveIcons(&failed));
        QCOMPARE(read(xml), initialXml);
        QCOMPARE(read(legacy), initialLegacy);
        for (const auto &path : { fg, bg, roundPng }) QVERIFY(!QFileInfo::exists(path));
        QCOMPARE(read(unrelated), "unrelated");
    }

    void fullAdaptiveSplitReadOnly()
    {
        QTemporaryDir dir, split;
        fixture(dir.path());
        const auto xml = dir.filePath("res/mipmap-anydpi-v26/launcher.xml");
        write(xml, read(xml).replace("@android:color/white", "@drawable/nested"));
        write(dir.filePath("res/drawable/nested.xml"),
              "<bitmap xmlns:android=\"http://schemas.android.com/apk/res/android\" android:src=\"@drawable/split_bg\"/>");
        QVERIFY(QDir().mkpath(split.filePath("res/drawable")));
        QVERIFY(solid(Qt::cyan).save(split.filePath("res/drawable/split_bg.png")));
        const auto original = read(xml);
        Apk::File apk(dir.path(), { split.path() });
        const auto icons = adaptiveIcons(apk.iconsModel);
        QCOMPARE(icons.size(), 7);
        QVERIFY(icons.first()->isReadOnly());
        QVERIFY(!apk.iconsModel.replaceAdaptive(icons.first(), artwork(), { Qt::blue, {} }, true));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(xml), original);
    }

    void splitLegacyRemainsReadOnly()
    {
        QTemporaryDir dir;
        fixture(dir.path());
        const QString path = dir.path() + "/res/mipmap-mdpi/launcher.png";
        const QByteArray before = read(path);
        LegacyIconDescriptor descriptor;
        descriptor.adaptiveXmlPath = "split/res/mipmap-anydpi/icon.xml";
        descriptor.readOnly = true;
        Icon icon(path, descriptor, Icon::Mdpi);
        QVERIFY(icon.isReadOnly());
        QVERIFY(!icon.replace(solid(Qt::blue)));
        QVERIFY(!icon.resize(192, 192));
        IconFiles::History history;
        IconFiles files(history, nullptr);
        QVERIFY(icon.stageFiles(files, false));
        QVERIFY(files.commit([] { return true; }));
        QVERIFY(history.isEmpty());
        QCOMPARE(read(path), before);
        QVERIFY(icon.save(dir.path() + "/export.png"));
    }

    void modelChangesRemainValid()
    {
        QTemporaryDir dir;
        fixture(dir.path(), false);
        IconsModel model;
        QAbstractItemModelTester sourceTester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        IconsProxy proxy;
        proxy.setSourceModel(&model);
        QAbstractItemModelTester tester(&proxy, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.add(dir.path() + "/res/mipmap-xxxhdpi/launcher.png");
        model.add(dir.path() + "/res/mipmap-mdpi/launcher.png");
        QCOMPARE(proxy.rowCount(), 2);
        QCOMPARE(static_cast<Icon *>(proxy.mapToSource(proxy.defaultIcon()).internalPointer())->getType(), Icon::Mdpi);
        model.remove(model.first());
        QCOMPARE(proxy.rowCount(), 1);
        proxy.setSourceModel(nullptr);
        QCOMPARE(proxy.rowCount(), 0);
    }

    void realLauncherRoundTrip_data()
    {
        QTest::addColumn<QString>("input");
        QTest::addColumn<bool>("vector");
        QTest::newRow("xml") << qEnvironmentVariable("LAUNCHER_XML_APK") << true;
        QTest::newRow("bitmap") << qEnvironmentVariable("LAUNCHER_PNG_APK") << false;
    }

    void realLauncherRoundTrip()
    {
        QFETCH(QString, input);
        QFETCH(bool, vector);
        if (input.isEmpty() || qEnvironmentVariableIsEmpty("APKTOOL_JAR"))
            QSKIP("Set APKTOOL_JAR and LAUNCHER_XML_APK or LAUNCHER_PNG_APK for the System Launcher test");

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString root = dir.filePath("decoded");
        const QString frameworks = dir.filePath("framework");
        QVERIFY(apktool({ "d", input, "-s", "--res-resolve-mode", "greedy", "-o", root, "-p", frameworks }));
        const QString vectorPath = root + "/res/drawable/icon_launcher.xml";
        const auto originalXml = read(vectorPath);
        QVERIFY(originalXml.contains("<vector"));
        Apk::File apk(root);
        QVERIFY(apk.iconsModel.rowCount() > 0);
        Icon *source = apk.iconsModel.first();
        QCOMPARE(source->getEntryRole(), Icon::EntryApplicationIcon);
        QCOMPARE(source->isXmlDrawableIcon(), vector);
        QVERIFY(!source->isReadOnly());
        const QPixmap replacement = solid(Qt::blue);
        if (vector) {
            QCOMPARE(source->getResourceRef(), "@drawable/icon_launcher");
            QCOMPARE(apk.iconsModel.xmlFamily(source).size(), 7);
            QVERIFY(apk.iconsModel.replaceDrawable(source, replacement));
        } else {
            QVERIFY(source->getFilename().endsWith("/res/mipmap/icon_launcher.png"));
            QVERIFY(source->replace(replacement));
        }
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(vectorPath), originalXml);
        const QString packed = dir.filePath("packed.apk");
        QVERIFY(apktool({ "b", root, "-o", packed, "-p", frameworks }));
        const QString decoded = dir.filePath("reopened");
        QVERIFY(apktool({ "d", packed, "-s", "--res-resolve-mode", "greedy", "-o", decoded, "-p", frameworks }));
        Apk::File reopened(decoded);
        const Manifest manifest(decoded + "/AndroidManifest.xml", decoded + "/apktool.yml");
        QCOMPARE(manifest.getApplicationIcon(), vector ? source->drawableReplacement() : QString("@mipmap/icon_launcher"));
        QVERIFY(read(decoded + "/res/drawable/icon_launcher.xml").contains("<vector"));
        QCOMPARE(reopened.iconsModel.rowCount(), vector ? 7 : 1);
        for (int i = 0; i < reopened.iconsModel.rowCount(); ++i) {
            auto *icon = static_cast<Icon *>(reopened.iconsModel.index(i, 0).internalPointer());
            const QImage image = icon->getPixmap().toImage();
            QVERIFY(!image.isNull());
            QCOMPARE(image.pixelColor(image.rect().center()), QColor(Qt::blue));
            if (vector) QCOMPARE(image.size(), Device().getIconSize(icon->getType()).size);
        }
    }

    void realDomRfPreview()
    {
        const auto input = qEnvironmentVariable("DOMRF_APK");
        if (input.isEmpty() || qEnvironmentVariableIsEmpty("APKTOOL_JAR"))
            QSKIP("Set DOMRF_APK (5.12.0) and APKTOOL_JAR for the snowflake test");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto root = dir.filePath("decoded");
        QVERIFY(apktool({ "d", input, "-s", "--res-resolve-mode", "greedy", "-o", root, "-p", dir.filePath("frameworks") }));
        Apk::File apk(root);
        const auto icons = adaptiveIcons(apk.iconsModel);
        QCOMPARE(icons.size(), 14);
        const auto screenshots = qEnvironmentVariable("ICON_VARIANTS_SCREENSHOTS", dir.path());
        QVERIFY(QDir().mkpath(screenshots));
        QMap<Icon::Type, QImage> standard;
        for (auto *icon : icons) {
            const auto preview = icon->getPixmap().toImage();
            QCOMPARE(preview.size(), Device().getIconSize(icon->getType()).size);
            const bool round = icon->getEntryRole() == Icon::EntryApplicationRoundIcon;
            const auto path = icon->getType() == Icon::Xxxhdpi
                    ? screenshots + (round ? "/domrf-round.png" : "/domrf.png")
                    : dir.filePath("export.png");
            QVERIFY(icon->save(path));
            const QImage exported(path);
            QCOMPARE(exported.convertToFormat(QImage::Format_ARGB32), preview.convertToFormat(QImage::Format_ARGB32));
            if (round) QCOMPARE(preview, standard.value(icon->getType()));
            else standard.insert(icon->getType(), preview);
        }
        QCOMPARE(standard.size(), 7);
        const auto large = standard.value(Icon::Xxxhdpi);
        QCOMPARE(large.size(), QSize(192, 192));
        // The snowflake sits to the right of the letter M. Exclude both the lettering and the snow dots.
        int bright = 0;
        for (int y = 43; y <= 70; ++y) {
            for (int x = 151; x <= 175; ++x) {
                if (large.pixelColor(x, y).red() > 100) ++bright;
            }
        }
        qInfo() << "Snowflake: bright pixels in 25x28 area:" << bright;
        QVERIFY(bright > 40 && bright < 240);
        QVERIFY(large.pixelColor(162, 57).red() > 120);
    }

    void realFutubaPreview()
    {
        const QString path = qEnvironmentVariable("FUTUBA_DECODED");
        if (path.isEmpty()) QSKIP("Set FUTUBA_DECODED to an isolated decoded Futuba APK directory");
        Apk::File apk(path);
        const auto icons = adaptiveIcons(apk.iconsModel);
        QCOMPARE(icons.size(), 14);
        ResourceResolver resolver(path);
        const auto rendered = AdaptiveIcon::resolve(resolver, ResourceRef("@mipmap/ic_launcher"), Icon::Xxxhdpi, QSize(192, 192));
        QVERIFY(rendered.valid);
        Icon *app = nullptr;
        for (Icon *icon : icons) {
            if (icon->getEntryRole() == Icon::EntryApplicationIcon && icon->getType() == Icon::Xxxhdpi) app = icon;
        }
        QVERIFY(app);
        QCOMPARE(app->getPixmap().toImage(), QPixmap::fromImage(rendered.image).toImage());
        const auto legacy = apk.iconsModel.legacyAlternatives(app);
        QCOMPARE(legacy.size(), 5);
        QVERIFY(app->getPixmap().toImage() != legacy.last()->getPixmap().toImage());
        const QString screenshots = qEnvironmentVariable("ICON_VARIANTS_SCREENSHOTS");
        if (!screenshots.isEmpty()) {
            QDir().mkpath(screenshots);
            const int fontId = QFontDatabase::addApplicationFont(qEnvironmentVariable("ICON_VARIANTS_FONT"));
            if (fontId >= 0) qApp->setFont(QFont(QFontDatabase::applicationFontFamilies(fontId).first(), 10));
            QTranslator russian;
            const auto translation = qEnvironmentVariable("ICON_VARIANTS_RUSSIAN");
            if (!translation.isEmpty()) QVERIFY(russian.load(translation));
            qApp->installTranslator(&russian);
            Device device;
            IconsProxy proxy;
            proxy.setDevice(&device);
            proxy.setSourceModel(&apk.iconsModel);
            QTreeView tree;
            tree.setHeaderHidden(true);
            tree.setIndentation(16);
            tree.setItemDelegate(new DecorationDelegate(QSize(32, 32), &tree));
            tree.setModel(&proxy);
            tree.resize(420, 520);
            for (int row = 0; row < proxy.rowCount(); ++row) {
                const QModelIndex family = proxy.index(row, 0);
                tree.setExpanded(family, family.data(IconsProxy::DefaultExpandedRole).toBool());
                for (int child = 0; child < proxy.rowCount(family); ++child) {
                    const QModelIndex group = proxy.index(child, 0, family);
                    tree.setExpanded(group, group.data(IconsProxy::DefaultExpandedRole).toBool());
                }
            }
            tree.setCurrentIndex(proxy.defaultIcon());
            tree.show();
            QCoreApplication::processEvents();
            QVERIFY(tree.grab().save(screenshots + "/icons-tree.png"));
            tree.setExpanded(proxy.index(1, 0, proxy.index(0, 0)), true);
            tree.resize(420, 700);
            QCoreApplication::processEvents();
            QVERIFY(tree.grab().save(screenshots + "/icons-tree-legacy.png"));
            AdaptiveReplacementDialog dialog(app, artwork(), 7, legacy);
            dialog.show();
            QCoreApplication::processEvents();
            QVERIFY(dialog.grab().save(screenshots + "/replace-dialog.png"));
            auto *full = dialog.findChild<QRadioButton *>("replaceEntireIcon");
            QVERIFY(full);
            full->click();
            QCoreApplication::processEvents();
            QVERIFY(dialog.grab().save(screenshots + "/replace-full.png"));
            qApp->removeTranslator(&russian);
        }
    }

    void realDisabledLauncherRoundTrip()
    {
        const QString input = qEnvironmentVariable("UBRR_APK");
        if (input.isEmpty() || qEnvironmentVariableIsEmpty("APKTOOL_JAR"))
            QSKIP("Set UBRR_APK (5.62.1) and APKTOOL_JAR for the seasonal launcher test");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString root = dir.filePath("decoded");
        const QString frameworks = dir.filePath("frameworks");
        QVERIFY(apktool({ "d", input, "-s", "--res-resolve-mode", "greedy", "-o", root, "-p", frameworks }));
        Apk::File apk(root);
        IconsProxy proxy;
        proxy.setSourceModel(&apk.iconsModel);
        QCOMPARE(proxy.rowCount(), 1);
        apk.loadDisabledLaunchers();
        proxy.setShowDisabledLaunchers(true);
        QCOMPARE(proxy.rowCount(), 6);
        QMap<QString, QImage> original;
        Icon *winter = nullptr;
        for (Icon *icon : adaptiveIcons(apk.iconsModel)) {
            if (icon->getType() != Icon::Xxxhdpi) continue;
            original.insert(icon->getResourceRef(), icon->getPixmap().toImage());
            if (icon->getLauncherComponent() == "cb.ibank.LauncherNewYear") winter = icon;
        }
        QCOMPARE(original.size(), 6);
        QVERIFY(winter);
        const QString exported = dir.filePath("winter.png");
        QVERIFY(winter->save(exported));
        QCOMPARE(QImage(exported).convertToFormat(QImage::Format_ARGB32), winter->getPixmap().toImage().convertToFormat(QImage::Format_ARGB32));
        const QByteArray manifest = read(root + "/AndroidManifest.xml");
        QVERIFY(winter->replace(solid(Qt::blue)));
        apk.iconsModel.updateXmlFamily(winter);
        apk.saveIcons();
        QCOMPARE(read(root + "/AndroidManifest.xml"), manifest);
        const QString packed = dir.filePath("packed.apk");
        QVERIFY(apktool({ "b", root, "-o", packed, "-p", frameworks }));
        const QString decoded = dir.filePath("reopened");
        QVERIFY(apktool({ "d", packed, "-s", "--res-resolve-mode", "greedy", "-o", decoded, "-p", frameworks }));
        Apk::File reopened(decoded);
        QCOMPARE(adaptiveIcons(reopened.iconsModel).size(), 7);
        reopened.loadDisabledLaunchers();
        int replaced = 0;
        for (Icon *icon : adaptiveIcons(reopened.iconsModel)) {
            if (icon->getLauncherComponent() == "cb.ibank.LauncherNewYear") {
                QVERIFY(icon->isDisabledLauncher());
                const QImage image = icon->getPixmap().toImage();
                QCOMPARE(image.pixelColor(image.rect().center()), QColor(Qt::blue));
                ++replaced;
            } else if (icon->getType() == Icon::Xxxhdpi) {
                QCOMPARE(icon->getPixmap().toImage(), original.take(icon->getResourceRef()));
            }
        }
        QCOMPARE(replaced, 7);
        QCOMPARE(original.keys(), QStringList{ "@drawable/launcher_new_year" });
    }

    void realLayerEditorRoundTrip()
    {
        const auto input = qEnvironmentVariable("FUTUBA_APK");
        if (input.isEmpty() || qEnvironmentVariableIsEmpty("APKTOOL_JAR"))
            QSKIP("Set FUTUBA_APK and APKTOOL_JAR for layer editing");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto root = dir.filePath("decoded");
        const auto frameworks = dir.filePath("framework");
        const auto packed = dir.filePath("packed.apk");
        const auto output = dir.filePath("reopened");
        QVERIFY(apktool({ "d", input, "-s", "--res-resolve-mode", "greedy", "-o", root, "-p", frameworks }));
        Apk::File apk(root);
        const auto before = adaptiveIcons(apk.iconsModel);
        QCOMPARE(before.size(), 14);
        LayerEdits layers;
        layers.foreground.offset = QPointF(6, -6);
        layers.foreground.scale = 75;
        layers.monochrome = layers.foreground;
        layers.background.kind = LayerEdit::Solid;
        layers.background.color = Qt::yellow;
        QVERIFY(apk.iconsModel.applyLayers(before.first(), layers, false));
        LayerEdits round;
        round.background.kind = LayerEdit::Solid;
        round.background.color = QColor("#342989");
        QVERIFY(apk.iconsModel.applyLayers(before.last(), round, false));
        const auto changes = apk.iconsModel.changes();
        const auto background = std::find_if(changes.cbegin(), changes.cend(), [&](const auto &change) {
            return change.icon == before.first() && change.layer == IconLayer::Background;
        });
        QVERIFY(background != changes.cend());
        auto action = apk.iconsModel.restoreChanges({*background});
        apk.iconsModel.exchange(action);
        QCOMPARE(before.first()->layerEdits().background.color, QColor(Qt::yellow));
        apk.iconsModel.exchange(action);
        QVERIFY(!before.first()->layerEdits().background.changed());
        QCOMPARE(before.last()->layerEdits().background.color, round.background.color);
        QVERIFY(apk.saveIcons());
        QVERIFY(apktool({ "b", root, "-o", packed, "-p", frameworks }));
        QVERIFY(apktool({ "d", packed, "-s", "--res-resolve-mode", "greedy", "-o", output, "-p", frameworks }));
        Apk::File reopened(output);
        const auto after = adaptiveIcons(reopened.iconsModel);
        QCOMPARE(after.size(), before.size());
        for (int i = 0; i < before.size(); ++i) {
            const auto *icon = after.at(i);
            const auto application = icon->getEntryRole() == Icon::EntryApplicationIcon;
            const auto untouched = application ? IconLayer::Background : IconLayer::Foreground;
            QVERIFY(icon->layerSource(untouched).hasXml());
            QCOMPARE(icon->layerSource(untouched).image, before.at(i)->layerSource(untouched).image);
            QCOMPARE(icon->layerSource(IconLayer::Monochrome).image, before.at(i)->layerSource(IconLayer::Monochrome).image);
            QCOMPARE(icon->themedMask(), before.at(i)->themedMask());
            if (application) {
                QCOMPARE(icon->getPixmap().toImage(), before.at(i)->getPixmap().toImage());
            } else {
                QCOMPARE(icon->getPixmap().toImage().pixelColor(1, 1), round.background.color);
            }
        }
    }

    void realMonochromeRoundTrip()
    {
        const auto input = qEnvironmentVariable("FUTUBA_APK");
        if (input.isEmpty() || qEnvironmentVariableIsEmpty("APKTOOL_JAR"))
            QSKIP("Set FUTUBA_APK and APKTOOL_JAR for monochrome repacking");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto root = dir.filePath("decoded");
        const auto frameworks = dir.filePath("framework");
        const auto packed = dir.filePath("packed.apk");
        const auto output = dir.filePath("reopened");
        QVERIFY(apktool({ "d", input, "-s", "--res-resolve-mode", "greedy", "-o", root, "-p", frameworks }));
        Apk::File apk(root);
        const auto before = adaptiveIcons(apk.iconsModel);
        QCOMPARE(before.size(), 14);
        QVERIFY(apk.iconsModel.replaceAdaptive(before.first(), artwork(), {Qt::yellow, {}}, false, {},
                                               {MonochromeEdit::Foreground}));
        QVERIFY(apk.iconsModel.replaceAdaptive(before.last(), {}, {}, false, {}, {MonochromeEdit::Remove}));
        QVERIFY(apk.saveIcons());
        QVERIFY(apktool({ "b", root, "-o", packed, "-p", frameworks }));
        QVERIFY(apktool({ "d", packed, "-s", "--res-resolve-mode", "greedy", "-o", output, "-p", frameworks }));
        Apk::File reopened(output);
        const auto after = adaptiveIcons(reopened.iconsModel);
        QCOMPARE(after.size(), before.size());
        for (int i = 0; i < before.size(); ++i) {
            QCOMPARE(after[i]->hasMonochromeLayer(), after[i]->getEntryRole() == Icon::EntryApplicationIcon);
            QCOMPARE(after[i]->getPixmap().toImage(), before[i]->getPixmap().toImage());
            QCOMPARE(after[i]->layerSource(IconLayer::Monochrome).image, before[i]->layerSource(IconLayer::Monochrome).image);
            QCOMPARE(after[i]->themedMask(), before[i]->themedMask());
        }
    }

    void realFullAdaptiveRoundTrip()
    {
        const QString input = qEnvironmentVariable("FUTUBA_APK");
        if (input.isEmpty() || qEnvironmentVariableIsEmpty("APKTOOL_JAR"))
            QSKIP("Set FUTUBA_APK and APKTOOL_JAR for the full adaptive rebuild/reopen test");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const auto root = dir.filePath("decoded");
        const auto frameworks = dir.filePath("frameworks");
        const auto packed = dir.filePath("packed.apk");
        const auto output = dir.filePath("reopened");
        QVERIFY(apktool({ "d", input, "-s", "--res-resolve-mode", "greedy", "-o", root, "-p", frameworks }));
        Apk::File apk(root);
        const auto original = adaptiveIcons(apk.iconsModel);
        QCOMPARE(original.size(), 14);
        auto *source = original.first();
        QCOMPARE(source->getEntryRole(), Icon::EntryApplicationIcon);
        QCOMPARE(source->getType(), Icon::Ldpi);
        QMap<QString, QByteArray> legacy;
        for (auto *icon : apk.iconsModel.legacyAlternatives(source)) {
            legacy[QDir(root).relativeFilePath(icon->getFilename())] = read(icon->getFilename());
        }
        QCOMPARE(legacy.size(), 5);
        const auto round = original.last()->getPixmap().toImage();
        const auto bg = QColor("#98462e");
        QVERIFY(apk.iconsModel.replaceAdaptive(source, artwork(), { bg, {} }, false));
        QVERIFY(apk.saveIcons());
        QVERIFY(apktool({ "b", root, "-o", packed, "-p", frameworks }));
        QVERIFY(apktool({ "d", packed, "-s", "--res-resolve-mode", "greedy", "-o", output, "-p", frameworks }));
        Apk::File reopened(output);
        const auto icons = adaptiveIcons(reopened.iconsModel);
        QCOMPARE(icons.size(), original.size());
        QCOMPARE(icons.last()->getPixmap().toImage(), round);
        for (int i = 0; i < icons.size(); ++i) {
            const auto image = icons.at(i)->getPixmap().toImage();
            QCOMPARE(image, original.at(i)->getPixmap().toImage());
            QCOMPARE(icons.at(i)->getThemedPixmap().toImage(), original.at(i)->getThemedPixmap().toImage());
            if (icons.at(i)->getEntryRole() == Icon::EntryApplicationIcon) {
                QCOMPARE(image.pixelColor(0, 0), bg);
                QCOMPARE(image.pixelColor(image.rect().center()), QColor(Qt::blue));
            }
        }
        for (auto it = legacy.cbegin(); it != legacy.cend(); ++it) QCOMPARE(read(output + '/' + it.key()), it.value());
    }

    void realApkRoundTrip()
    {
        const QString input = qEnvironmentVariable("FUTUBA_APK");
        const QString jar = qEnvironmentVariable("APKTOOL_JAR");
        if (input.isEmpty() || jar.isEmpty()) QSKIP("Set FUTUBA_APK and APKTOOL_JAR for the rebuild/reopen test");
        QTemporaryDir dir;
        const QString root = dir.path() + "/decoded";
        const QString frameworks = dir.path() + "/frameworks";
        QVERIFY(apktool({ "d", input, "-s", "--res-resolve-mode", "greedy", "-o", root, "-p", frameworks }));
        Apk::File apk(root);
        Icon *source = nullptr;
        for (Icon *icon : adaptiveIcons(apk.iconsModel)) {
            if (icon->getEntryRole() == Icon::EntryApplicationIcon && icon->getType() == Icon::Ldpi) source = icon;
        }
        QVERIFY(source);
        const auto family = apk.iconsModel.xmlFamily(source);
        const auto largeBefore = family.last()->getPixmap().toImage();
        const auto originalXml = read(source->getAdaptiveXmlPath());
        QMap<QString, QByteArray> legacyOriginal;
        for (Icon *icon : apk.iconsModel.legacyAlternatives(source)) {
            legacyOriginal[QDir(root).relativeFilePath(icon->getFilename())] = read(icon->getFilename());
        }
        QVERIFY(apk.iconsModel.replaceAdaptive(source, artwork(), {}, false, QSize(36, 36)));
        QVERIFY(apk.saveIcons());
        QCOMPARE(family.last()->getPixmap().toImage(),
                 artwork().scaled(192, 192, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).toImage());
        const QString packed = dir.path() + "/packed.apk";
        QVERIFY(apktool({ "b", root, "-o", packed, "-p", frameworks }));
        const QString reopenedPath = dir.path() + "/reopened";
        QVERIFY(apktool({ "d", packed, "-s", "--res-resolve-mode", "greedy", "-o", reopenedPath, "-p", frameworks }));
        Apk::File reopened(reopenedPath);
        Icon *reopenedSource = nullptr;
        for (Icon *icon : adaptiveIcons(reopened.iconsModel)) {
            if (icon->getEntryRole() == Icon::EntryApplicationIcon && icon->getType() == Icon::Xxxhdpi) reopenedSource = icon;
        }
        QVERIFY(reopenedSource);
        QCOMPARE(reopenedSource->getPixmap().toImage().pixelColor(96, 96), QColor(Qt::blue));
        QCOMPARE(apk.iconsModel.legacyAlternatives(source).size(), 5);
        for (auto it = legacyOriginal.cbegin(); it != legacyOriginal.cend(); ++it) {
            QCOMPARE(read(reopenedPath + '/' + it.key()), it.value());
        }
        // Exercise the opt-in path on the rebuilt APK, including WebP output.
        QVERIFY(reopened.iconsModel.replaceAdaptive(reopenedSource, solid(Qt::red), {}, true));
        QVERIFY(reopened.saveIcons());
        QVERIFY(apktool({ "b", reopenedPath, "-o", dir.path() + "/legacy-updated.apk", "-p", frameworks }));
        for (Icon *icon : reopened.iconsModel.legacyAlternatives(reopenedSource)) {
            const QColor pixel = QImage(icon->getFilename()).pixelColor(0, 0);
            QVERIFY(pixel.red() > 245 && pixel.green() < 10 && pixel.blue() < 10);
        }
        QVERIFY(reopened.iconsModel.revert(reopenedSource));
        QVERIFY(reopened.saveIcons());
        for (auto it = legacyOriginal.cbegin(); it != legacyOriginal.cend(); ++it) {
            QCOMPARE(read(reopenedPath + '/' + it.key()), it.value());
        }
        QVERIFY(apk.iconsModel.revert(family.last()));
        QVERIFY(apk.saveIcons());
        QCOMPARE(read(source->getAdaptiveXmlPath()), originalXml);
        const auto restored = dir.filePath("restored.apk");
        const auto output = dir.filePath("restored");
        QVERIFY(apktool({ "b", root, "-o", restored, "-p", frameworks }));
        QVERIFY(apktool({ "d", restored, "-s", "--res-resolve-mode", "greedy", "-o", output, "-p", frameworks }));
        Apk::File afterUndo(output);
        const auto restoredIcons = adaptiveIcons(afterUndo.iconsModel);
        QVERIFY(!restoredIcons.isEmpty());
        QCOMPARE(afterUndo.iconsModel.xmlFamily(restoredIcons.first()).last()->getPixmap().toImage(), largeBefore);
        for (const auto *member : family) {
            const auto path = QDir(root).relativeFilePath(member->getAdaptiveDescriptor().fullForegroundPath);
            QVERIFY(!QFileInfo::exists(output + '/' + path));
        }
    }
};

QTEST_MAIN(TestIconVariants)
#include "test_iconvariants.moc"
