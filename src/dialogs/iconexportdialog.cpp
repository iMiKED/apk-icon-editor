#include "iconexportdialog.h"
#include "drawarea.h"
#include "globals.h"
#include "iconsproxy.h"
#include "resourceresolver.h"
#include <QCheckBox>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QHash>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QScreen>
#include <QStandardPaths>
#include <QStyle>
#include <QTemporaryFile>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>
#include <QtEndian>

namespace {

QString densityName(const Icon &icon)
{
    const auto density = ResourceResolver::qualifierForType(icon.getType());
    if (!density.isEmpty()) return density;
    for (const auto &part : icon.getQualifiers()) {
        if (part.endsWith("dpi")) return part;
    }
    return "default";
}

QString fileStem(const Icon &icon, const QString &variant, bool preview, const QSize &size)
{
    static const QStringList roles = {"app", "app-round", "activity", "activity-round", "alias", "alias-round"};
    QString name = roles.value(icon.getEntryRole(), "icon");
    if (icon.isDisabledLauncher()) name += "-disabled";
    if (icon.isCalendarDay()) name += "-day" + icon.calendarDay().label();
    if (icon.getType() == Icon::TvBanner) name += "-banner";
    QString resource = icon.getResourceRef().section('/', -1);
    if (resource.isEmpty()) resource = QFileInfo(icon.getFilename()).completeBaseName();
    static const QRegularExpression unsafe("[^a-zA-Z0-9_-]+");
    if (!resource.isEmpty()) name += "-" + resource.left(48);
    name += "-" + variant + "-" + densityName(icon).left(12);
    name.replace(unsafe, "_");
    return name + QString("-%1x%2").arg(size.width()).arg(size.height()) + (preview ? "-preview" : "");
}

// Both temporary files and finished archives are published without overwriting.
template<typename File>
QString publish(File &file, const QFileInfo &target)
{
    const auto base = target.dir().filePath(target.completeBaseName());
    for (int n = 1; n <= 10000; ++n) {
        const auto suffix = n == 1 ? QString() : "-" + QString::number(n);
        const auto path = base + suffix + "." + target.suffix();
        if (QFileInfo::exists(path)) continue;
        if (file.rename(path)) return {};
        if (!QFileInfo::exists(path)) return file.errorString();
    }
    return target.fileName();
}

QString saveExport(const LayerSource &source, bool xml, const QString &directory, const QString &stem)
{
    const QDir output(directory);
    if (!output.mkpath(".")) return QDir::toNativeSeparators(directory);
    QTemporaryFile file(output.filePath(".icon-XXXXXX"));
    if (!file.open()) return file.errorString();
    if (xml) {
        const auto data = source.xmlData();
        if (data.isEmpty()) return QDir::toNativeSeparators(source.path);
        if (file.write(data) != data.size()) return file.errorString();
    } else if (!source.pngImage().save(&file, "PNG")) {
        return file.errorString();
    }
    if (!file.flush()) return file.errorString();
    file.close();
    const auto error = publish(file, QFileInfo(output, stem + (xml ? ".xml" : ".png")));
    if (error.isEmpty()) file.setAutoRemove(false);
    return error;
}

QString jarExecutable()
{
    const auto home = qEnvironmentVariable("JAVA_HOME");
    if (!home.isEmpty()) {
        const auto jar = QStandardPaths::findExecutable("jar", {QDir(home).filePath("bin")});
        if (!jar.isEmpty()) return jar;
    }
    return QStandardPaths::findExecutable("jar");
}

bool addArchiveComment(const QString &path)
{
    const auto comment = QStringLiteral("Made with %1 %2 %3")
            .arg(QCoreApplication::applicationName(), QCoreApplication::applicationVersion(), Url::WEBSITE)
            .toUtf8();
    // jar ends a new archive with a 22-byte end record and an empty ZIP comment.
    constexpr int endSize = 22;
    QFile file(path);
    if (comment.size() > 65535 || !file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly)
            || file.size() < endSize || !file.seek(file.size() - endSize))
        return false;
    const auto end = file.read(endSize);
    if (end.size() != endSize || !end.startsWith("PK\x05\x06")
            || qFromLittleEndian<quint16>(end.constData() + 20) != 0)
        return false;

    char length[2];
    qToLittleEndian<quint16>(quint16(comment.size()), length);
    return file.seek(file.size() - 2) && file.write(length, 2) == 2
            && file.write(comment) == comment.size() && file.flush();
}

QTreeWidgetItem *option(QTreeWidgetItem *parent, const QString &label)
{
    auto *item = new QTreeWidgetItem(parent, {label});
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable | Qt::ItemIsAutoTristate);
    item->setCheckState(0, Qt::Checked);
    item->setExpanded(true);
    return item;
}

QTreeWidget *tree(QWidget *parent)
{
    auto *view = new QTreeWidget(parent);
    view->setHeaderHidden(true);
    view->setIndentation(16);
    view->setSelectionMode(QAbstractItemView::NoSelection);
    view->setIconSize(QSize(20, 20));
    return view;
}

} // namespace

IconExportDialog::IconExportDialog(const IconsProxy &icons, const DrawArea &preview, const QString &apkPath,
                                   QTime time, QDate date, QWidget *parent)
    : QDialog(parent), preview(preview), time(time), date(date)
{
    setWindowTitle(tr("Export All Icons"));
    auto *layout = new QVBoxLayout(this);
    options = new QWidget(this);
    layout->addWidget(options, 1);
    auto *fields = new QVBoxLayout(options);
    fields->setContentsMargins(0, 0, 0, 0);
    auto *modes = new QHBoxLayout;
    auto *originals = new QRadioButton(tr("Original images"), options);
    originals->setChecked(true);
    previews = new QRadioButton(tr("Previews"), options);
    previews->setObjectName("exportPreviews");
    layers = new QRadioButton(tr("Layers"), options);
    layers->setObjectName("exportLayers");
    modes->addWidget(originals);
    modes->addWidget(previews);
    modes->addWidget(layers);
    modes->addStretch();
    fields->addLayout(modes);

    auto *lists = new QHBoxLayout;
    auto *branches = tree(options);
    auto *filters = tree(options);
    lists->addWidget(branches, 2);
    lists->addWidget(filters, 1);
    fields->addLayout(lists, 1);
    auto *root = option(branches->invisibleRootItem(), tr("Branches"));
    auto *variants = option(filters->invisibleRootItem(), tr("Variants"));
    auto *layerGroup = option(filters->invisibleRootItem(), tr("Layers"));
    auto *densities = option(filters->invisibleRootItem(), tr("Densities"));
    for (auto *group : {root, variants, densities, layerGroup}) {
        auto font = group->font(0);
        font.setBold(true);
        group->setFont(0, font);
    }
    QHash<QModelIndex, QTreeWidgetItem *> days;
    QHash<QString, QTreeWidgetItem *> types;
    QMap<IconLayer, QTreeWidgetItem *> layerTypes;
    QHash<QString, QTreeWidgetItem *> sizes;
    const auto variant = [&](const QString &key, const QString &label) {
        auto *&item = types[key];
        if (!item) {
            item = option(variants, label);
            item->setData(0, Qt::UserRole, key);
        }
        return item;
    };
    // Visit every exposed leaf, including collapsed groups, never header thumbnails.
    const auto collect = [&](auto &&visit, const QModelIndex &index, QTreeWidgetItem *branch) -> void {
        const QModelIndex source = icons.mapToSource(index);
        auto *icon = static_cast<Icon *>(source.internalPointer());
        if (!icon) {
            for (int row = 0; row < icons.rowCount(index); ++row)
                visit(visit, icons.index(row, 0, index), branch);
            return;
        }
        if (icon->getPixmap().isNull()) return;
        if (icon->isCalendarDay()) {
            auto *&day = days[index.parent()];
            if (!day) {
                day = option(branch, icon->getEntryRoleTitle());
                day->setIcon(0, qvariant_cast<QPixmap>(index.parent().data(Qt::DecorationRole)));
                branch->setExpanded(false);
            }
            branch = day;
        }
        const QString dpi = densityName(*icon);
        if (!sizes.contains(dpi)) {
            const auto label = dpi == "default" ? QCoreApplication::translate("MainWindow", "Default") : dpi;
            sizes[dpi] = option(densities, label);
        }
        QTreeWidgetItem *type;
        if (icon->isCalendarDay() || icon->hasClockPreview() || icon->hasCalendarPreview())
            type = variant("dynamic", tr("Dynamic"));
        else if (icon->isAdaptiveIcon())
            type = variant("adaptive", tr("Adaptive"));
        else if (icon->isLegacyIcon())
            type = variant("legacy", tr("Legacy"));
        else
            type = variant("standard", tr("Standard"));
        items.append({icon, branch, type, sizes[dpi], false});
        if (icon->hasThemedPixmap())
            items.append({icon, branch, variant("monochrome", tr("Monochrome")), sizes[dpi], true});
        if (icon->isAdaptiveIcon()) {
            for (auto id : {IconLayer::Foreground, IconLayer::Background, IconLayer::Monochrome}) {
                if (icon->layerSource(id).image.isNull()) continue;
                auto *&filter = layerTypes[id];
                if (!filter) {
                    filter = option(layerGroup, Icon::layerName(id));
                    filter->setData(0, Qt::UserRole, Icon::layerKey(id));
                }
                items.append({icon, branch, filter, sizes[dpi], false, id});
            }
        }
    };
    for (int row = 0; row < icons.rowCount(); ++row) {
        const auto index = icons.index(row, 0);
        const auto *icon = static_cast<const Icon *>(icons.mapToSource(index).internalPointer());
        const auto label = icon ? icon->getEntryRoleTitle() + " / " + index.data().toString()
                                : index.data().toString();
        auto *branch = option(root, label);
        branch->setToolTip(0, "<qt>" + label.toHtmlEscaped().replace('\n', "<br>") + "</qt>");
        branch->setIcon(0, qvariant_cast<QPixmap>(index.data(Qt::DecorationRole)));
        const auto before = items.size();
        collect(collect, index, branch);
        if (items.size() == before) delete branch;
    }
    filters->header()->setStretchLastSection(false);
    filters->resizeColumnToContents(0);
    filters->setMinimumWidth(filters->columnWidth(0) + 2 * filters->frameWidth()
                            + style()->pixelMetric(QStyle::PM_ScrollBarExtent));
    filters->header()->setStretchLastSection(true);
    destination = new QWidget(this);
    auto *path = new QHBoxLayout(destination);
    path->setContentsMargins(0, 0, 0, 0);
    auto *pathLabel = new QLabel(tr("Folder:"), destination);
    path->addWidget(pathLabel);
    const QFileInfo apk(apkPath);
    const auto defaultFolder = QDir::toNativeSeparators(apk.dir().filePath(apk.completeBaseName() + "-icons"));
    outputPath = new QLineEdit(defaultFolder, destination);
    path->addWidget(outputPath, 1);
    auto *browse = new QToolButton(destination);
    browse->setIcon(QIcon(":/gfx/actions/explore.png"));
    browse->setToolTip(tr("Choose folder"));
    path->addWidget(browse);
    zip = new QCheckBox(tr("ZIP archive"), destination);
    zip->setObjectName("exportZip");
    path->addWidget(zip);
    includeXml = new QCheckBox(tr("Include layer XML"), options);
    includeXml->setObjectName("includeLayerXml");
    includeXml->hide();
    modes->addWidget(includeXml);
    layers->setVisible(!layerTypes.isEmpty());
    layerGroup->setHidden(true);
    connect(layers, &QRadioButton::toggled, this, [this, variants, layerGroup](bool enabled) {
        variants->setHidden(enabled);
        layerGroup->setHidden(!enabled);
        includeXml->setVisible(enabled);
        updateSelection();
    });
    connect(includeXml, &QCheckBox::toggled, this, &IconExportDialog::updateSelection);
    layout->addWidget(destination);
    connect(zip, &QCheckBox::toggled, this, [this, pathLabel, browse, otherPath = defaultFolder + ".zip"](bool checked) mutable {
        pathLabel->setText(checked ? tr("File:") : tr("Folder:"));
        browse->setToolTip(checked ? tr("Save ZIP archive") : tr("Choose folder"));
        const auto previous = outputPath->text();
        outputPath->setText(otherPath);
        otherPath = previous;
    });
    connect(browse, &QToolButton::clicked, this, [this]() {
        const auto current = QDir::fromNativeSeparators(outputPath->text());
        QString path;
        if (zip->isChecked()) {
            path = QFileDialog::getSaveFileName(this, tr("Save ZIP archive"), current, "ZIP (*.zip)",
                                                nullptr, QFileDialog::DontConfirmOverwrite);
        } else {
            path = QFileDialog::getExistingDirectory(this, tr("Choose folder"),
                                                     QDir(current).exists() ? current : QFileInfo(current).absolutePath());
        }
        if (!path.isEmpty()) outputPath->setText(QDir::toNativeSeparators(path));
    });

    progress = new QProgressBar(this);
    progress->setFormat("%v / %m");
    progress->hide();
    layout->addWidget(progress);
    auto *footer = new QHBoxLayout;
    status = new QLabel(this);
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    footer->addWidget(status, 1);
    auto *buttons = new QDialogButtonBox(this);
    exportButton = buttons->addButton(tr("Export"), QDialogButtonBox::AcceptRole);
    openButton = buttons->addButton(tr("Open folder"), QDialogButtonBox::ActionRole);
    openButton->hide();
    connect(openButton, &QPushButton::clicked, this, [this]() {
        const auto path = QDir::fromNativeSeparators(outputPath->text());
        const auto folder = zip->isChecked() ? QFileInfo(path).absolutePath() : QDir(path).absolutePath();
        QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    });
    cancelButton = buttons->addButton(tr("Cancel"), QDialogButtonBox::RejectRole);
    footer->addWidget(buttons);
    layout->addLayout(footer);
    connect(branches, &QTreeWidget::itemChanged, this, &IconExportDialog::updateSelection);
    connect(filters, &QTreeWidget::itemChanged, this, &IconExportDialog::updateSelection);
    connect(outputPath, &QLineEdit::textChanged, this, [this]() {
        exportButton->setEnabled(!selected.isEmpty() && !outputPath->text().trimmed().isEmpty());
    });
    connect(buttons, &QDialogButtonBox::accepted, this, &IconExportDialog::start);
    connect(buttons, &QDialogButtonBox::rejected, this, &IconExportDialog::reject);
    connect(&icons, &IconsProxy::modelAboutToBeReset, this, &IconExportDialog::reject);
    connect(&writer, &QFutureWatcher<QString>::finished, this, [this]() {
        const auto error = writer.result();
        if (!error.isEmpty()) {
            finish(error);
            return;
        }
        progress->setValue(progress->value() + 1);
        writeNext();
    });
    connect(&archiver, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) finish(archiver.errorString());
    });
    connect(&archiver, &QProcess::finished, this, [this](int code, QProcess::ExitStatus exit) {
        if (stopping) {
            finish();
            return;
        }
        QFile archive(staging->filePath("icons.zip"));
        if (exit != QProcess::NormalExit || code != 0 || !addArchiveComment(archive.fileName())) {
            finish(tr("Could not create ZIP archive.") + " " + QString::fromLocal8Bit(archiver.readAllStandardError()).trimmed().left(300));
            return;
        }
        const auto error = publish(archive, QFileInfo(outputPath->text()));
        if (error.isEmpty()) outputPath->setText(QDir::toNativeSeparators(archive.fileName()));
        finish(error);
    });
    updateSelection();
    const int line = fontMetrics().height();
    resize(QSize(38 * line, 26 * line).boundedTo(screen()->availableSize() * 0.9));
}

void IconExportDialog::updateSelection()
{
    selected.clear();
    bool hasXml = false;
    for (const auto &item : std::as_const(items)) {
        if (layers->isChecked() != (item.layer != IconLayer::Composite)) continue;
        if (item.branch->checkState(0) == Qt::Checked && item.variant->checkState(0) == Qt::Checked
                && item.density->checkState(0) == Qt::Checked) {
            selected.append(item);
            if (layers->isChecked() && item.icon && item.icon->layerSource(item.layer).hasXml()) {
                hasXml = true;
                if (includeXml->isChecked()) {
                    auto xml = item;
                    xml.xml = true;
                    selected.append(xml);
                }
            }
        }
    }
    includeXml->setEnabled(hasXml);
    status->setText((layers->isChecked() ? tr("Files: %1") : tr("PNG files: %1")).arg(selected.size()));
    exportButton->setEnabled(!selected.isEmpty() && !outputPath->text().trimmed().isEmpty());
}

void IconExportDialog::start()
{
    if (running || selected.isEmpty() || outputPath->text().trimmed().isEmpty()) return;
    if (options->isEnabled()) {
        const auto now = QDateTime::currentDateTime();
        if (!time.isValid()) time = now.time();
        if (!date.isValid()) date = now.date();
        options->setEnabled(false);
        progress->setRange(0, selected.size());
        progress->setValue(0);
        progress->show();
    }
    running = true;
    destination->setEnabled(false);
    status->setText((layers->isChecked() ? tr("Files: %1") : tr("PNG files: %1")).arg(selected.size()));
    exportButton->hide();
    if (zip->isChecked()) {
        const auto jar = jarExecutable();
        if (jar.isEmpty()) {
            finish(tr("ZIP export requires the jar tool from the JDK."));
            return;
        }
        archiver.setProgram(jar);
        auto path = QDir::fromNativeSeparators(outputPath->text().trimmed());
        if (!path.endsWith(".zip", Qt::CaseInsensitive)) path += ".zip";
        const QFileInfo target(path);
        outputPath->setText(QDir::toNativeSeparators(target.absoluteFilePath()));
        const auto parent = target.absoluteDir();
        if (target.completeBaseName().isEmpty() || !parent.mkpath(".")) {
            finish(outputPath->text());
            return;
        }
        // Stage beside the target so publishing the complete ZIP is a local rename.
        staging = std::make_unique<QTemporaryDir>(parent.filePath(".icons-XXXXXX"));
        if (!staging->isValid()) {
            finish(staging->errorString());
            return;
        }
    }
    writeNext();
}

void IconExportDialog::writeNext()
{
    if (stopping || progress->value() == selected.size()) {
        if (!stopping && staging) {
            createArchive();
            return;
        }
        finish();
        return;
    }
    const auto &item = selected.at(progress->value());
    const auto *icon = item.icon.data();
    if (!icon) {
        stopping = true;
        finish();
        return;
    }

    LayerSource source;
    if (item.layer != IconLayer::Composite)
        source = icon->layerSource(item.layer);
    else if (previews->isChecked())
        source.image = preview.previewFor(*icon, item.monochrome, time, date).toImage();
    else if (item.monochrome)
        source.image = icon->getAdaptiveDescriptor().monochromeMask;
    else
        source.image = icon->getPixmap().toImage();

    const auto variant = (layers->isChecked() ? QStringLiteral("layer-") : QString())
            + item.variant->data(0, Qt::UserRole).toString();
    const auto stem = fileStem(*icon, variant, previews->isChecked(), source.image.size());
    // Keep Qt widgets and pixmaps on the GUI thread. Only one file is in flight.
    const auto directory = staging ? staging->filePath("png") : QDir::fromNativeSeparators(outputPath->text());
    writer.setFuture(QtConcurrent::run(saveExport, source, item.xml, directory, stem));
}

void IconExportDialog::createArchive()
{
    status->setText(tr("Creating ZIP archive..."));
    progress->setRange(0, 0);
    // PNGs are already compressed. Omit JAR metadata and store only the selected files.
    archiver.setWorkingDirectory(staging->path());
    archiver.setArguments({"--create", "--file", "icons.zip", "--no-manifest", "--no-compress", "-C", "png", "."});
    archiver.start();
}

void IconExportDialog::finish(const QString &error)
{
    running = false;
    const auto count = progress->maximum() ? progress->value() : selected.size();
    staging.reset();
    if (zip->isChecked()) {
        progress->setRange(0, selected.size());
        progress->setValue(stopping || !error.isEmpty() ? 0 : count);
    }
    if (!error.isEmpty() && !stopping) {
        status->setText(tr("Export failed after %1 files: %2").arg(count).arg(error));
        destination->setEnabled(true);
        zip->setEnabled(progress->value() == 0);
        exportButton->setText(tr("Retry"));
        exportButton->show();
        outputPath->setFocus();
        return;
    }
    if (layers->isChecked() && !(zip->isChecked() && stopping))
        status->setText((count < selected.size() ? tr("Export stopped. Files saved: %1") : tr("Files saved: %1")).arg(count));
    else if (zip->isChecked())
        status->setText(stopping ? tr("Export stopped. No ZIP archive was saved.") : tr("PNG files in ZIP: %1").arg(count));
    else if (count < selected.size())
        status->setText(tr("Export stopped. PNG files saved: %1").arg(count));
    else
        status->setText(tr("PNG files saved: %1").arg(count));
    openButton->setVisible(progress->value() > 0);
    cancelButton->setText(tr("Close"));
    cancelButton->setEnabled(true);
    cancelButton->setFocus();
    cancelButton->setDefault(true);
}

void IconExportDialog::reject()
{
    if (!running) {
        QDialog::reject();
        return;
    }
    stopping = true;
    cancelButton->setEnabled(false);
    if (archiver.state() != QProcess::NotRunning) archiver.kill();
}
