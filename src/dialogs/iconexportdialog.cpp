#include "iconexportdialog.h"
#include "drawarea.h"
#include "iconsproxy.h"
#include "resourceresolver.h"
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
#include <QStyle>
#include <QTemporaryFile>
#include <QToolButton>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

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

// Write in the destination directory. rename() never replaces another file.
QString savePng(const QImage &image, const QString &directory, const QString &stem)
{
    const QDir output(directory);
    if (!output.mkpath(".")) return QDir::toNativeSeparators(directory);
    QTemporaryFile file(output.filePath(".icon-XXXXXX"));
    if (!file.open() || !image.save(&file, "PNG") || !file.flush()) return file.errorString();
    file.close();
    for (int n = 1; n <= 10000; ++n) {
        const auto suffix = n == 1 ? QString() : "-" + QString::number(n);
        const auto path = output.filePath(stem + suffix + ".png");
        if (QFileInfo::exists(path)) continue;
        if (file.rename(path)) {
            file.setAutoRemove(false);
            return {};
        }
        if (!QFileInfo::exists(path)) return file.errorString();
    }
    return stem + ".png";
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
    modes->addWidget(originals);
    modes->addWidget(previews);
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
    auto *densities = option(filters->invisibleRootItem(), tr("Densities"));
    for (auto *group : {root, variants, densities}) {
        auto font = group->font(0);
        font.setBold(true);
        group->setFont(0, font);
    }
    QHash<QModelIndex, QTreeWidgetItem *> days;
    QHash<QString, QTreeWidgetItem *> types;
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
    path->addWidget(new QLabel(tr("Folder:"), destination));
    const QFileInfo apk(apkPath);
    folder = new QLineEdit(QDir::toNativeSeparators(apk.dir().filePath(apk.completeBaseName() + "-icons")), destination);
    path->addWidget(folder, 1);
    auto *browse = new QToolButton(destination);
    browse->setIcon(QIcon(":/gfx/actions/explore.png"));
    browse->setToolTip(tr("Choose folder"));
    path->addWidget(browse);
    layout->addWidget(destination);
    connect(browse, &QToolButton::clicked, this, [this]() {
        QDir dir(folder->text());
        const auto path = QFileDialog::getExistingDirectory(this, tr("Choose folder"),
                                                            dir.exists() ? dir.path() : QFileInfo(dir.path()).absolutePath());
        if (!path.isEmpty()) folder->setText(QDir::toNativeSeparators(path));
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
        QDesktopServices::openUrl(QUrl::fromLocalFile(QDir(folder->text()).absolutePath()));
    });
    cancelButton = buttons->addButton(tr("Cancel"), QDialogButtonBox::RejectRole);
    footer->addWidget(buttons);
    layout->addLayout(footer);
    connect(branches, &QTreeWidget::itemChanged, this, &IconExportDialog::updateSelection);
    connect(filters, &QTreeWidget::itemChanged, this, &IconExportDialog::updateSelection);
    connect(folder, &QLineEdit::textChanged, this, [this]() {
        exportButton->setEnabled(!selected.isEmpty() && !folder->text().trimmed().isEmpty());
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
    updateSelection();
    const int line = fontMetrics().height();
    resize(QSize(38 * line, 26 * line).boundedTo(screen()->availableSize() * 0.9));
}

void IconExportDialog::updateSelection()
{
    selected.clear();
    for (const auto &item : std::as_const(items)) {
        if (item.branch->checkState(0) == Qt::Checked && item.variant->checkState(0) == Qt::Checked
                && item.density->checkState(0) == Qt::Checked)
            selected.append(item);
    }
    status->setText(tr("PNG files: %1").arg(selected.size()));
    exportButton->setEnabled(!selected.isEmpty() && !folder->text().trimmed().isEmpty());
}

void IconExportDialog::start()
{
    if (running || selected.isEmpty() || folder->text().trimmed().isEmpty()) return;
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
    status->setText(tr("PNG files: %1").arg(selected.size()));
    exportButton->hide();
    writeNext();
}

void IconExportDialog::writeNext()
{
    if (progress->value() == selected.size() || stopping) {
        finish();
        return;
    }
    const auto &item = selected.at(progress->value());
    const auto *icon = item.icon.data();
    if (!icon) {
        finish();
        return;
    }

    QImage image;
    if (previews->isChecked())
        image = preview.previewFor(*icon, item.monochrome, time, date).toImage();
    else if (item.monochrome)
        image = icon->getAdaptiveDescriptor().monochromeMask.convertToFormat(QImage::Format_ARGB32);
    else
        image = icon->getPixmap().toImage();

    const auto stem = fileStem(*icon, item.variant->data(0, Qt::UserRole).toString(),
                               previews->isChecked(), image.size());
    // Keep Qt widgets and pixmaps on the GUI thread. Only one file is in flight.
    writer.setFuture(QtConcurrent::run(savePng, image, QDir::fromNativeSeparators(folder->text()), stem));
}

void IconExportDialog::finish(const QString &error)
{
    running = false;
    const auto count = progress->value();
    if (!error.isEmpty() && !stopping) {
        status->setText(tr("Export failed after %1 files: %2").arg(count).arg(error));
        destination->setEnabled(true);
        exportButton->setText(tr("Retry"));
        exportButton->show();
        folder->setFocus();
        return;
    }
    if (count < selected.size())
        status->setText(tr("Export stopped. PNG files saved: %1").arg(count));
    else
        status->setText(tr("PNG files saved: %1").arg(count));
    openButton->setVisible(count > 0);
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
}
