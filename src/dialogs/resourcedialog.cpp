#include "resourcedialog.h"
#include "icon.h"
#include <QApplication>
#include <QClipboard>
#include <QDialogButtonBox>
#include <QDir>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QScreen>
#include <QTreeWidget>
#include <QVBoxLayout>

QString ResourceDialog::reasonText(ResourceDiagnostics::Reason reason)
{
    using D = ResourceDiagnostics;
    switch (reason) {
    case D::Selected: return tr("Selected");
    case D::Alternative: return tr("Alternative");
    case D::Separate: return tr("Separate variant");
    case D::OtherFormat: return tr("Other format");
    case D::OtherMode: return tr("Other day/night mode");
    case D::NewerApi: return tr("Requires newer API");
    case D::NeedsApi26: return tr("Requires API 26");
    case D::PreferMode: return tr("Mode-specific file preferred");
    case D::OtherLocale: return tr("Other language or region");
    case D::PreferLocale: return tr("Closer language match preferred");
    case D::OtherDirection: return tr("Other layout direction");
    case D::PreferDirection: return tr("Direction-specific file preferred");
    case D::Inherited: return tr("Inherited");
    case D::Resolved: return tr("Resolved");
    case D::Unresolved: return tr("Unresolved");
    case D::Cycle: return tr("Cycle or depth limit");
    case D::NoMatch: return tr("No matching icon");
    }
    return {};
}

ResourceDialog::ResourceDialog(const Icon *icon, const ResourceDiagnostics &issues, const QString &configuration,
                               QWidget *parent) : QDialog(parent)
{
    setWindowTitle(tr("Resource diagnostics"));
    auto *layout = new QVBoxLayout(this);
    QStringList report;
    const auto label = [&](const QString &text) {
        auto *line = new QLabel(this);
        line->setTextFormat(Qt::PlainText);
        line->setWordWrap(true);
        line->setTextInteractionFlags(Qt::TextSelectableByMouse);
        line->setText(text);
        layout->addWidget(line);
        report << text;
    };
    QStringList title;
    if (icon) title << icon->getEntryRoleTitle() << icon->getTitle();
    title << configuration;
    title.removeAll(QString());
    label(title.join("  /  "));
    if (icon) label(QDir::toNativeSeparators(icon->getFilename()));
    if (icon && icon->isModified()) label(tr("Showing original sources, before edits."));

    auto *tree = new QTreeWidget(this);
    tree->setHeaderLabels({tr("Resolution"), tr("Score"), tr("Source or value")});
    tree->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    tree->setUniformRowHeights(true);
    tree->setIndentation(16);
    tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    layout->addWidget(tree, 1);
    bool hasScores = false;
    const auto populate = [&](const ResourceDiagnostics &data) {
        QHash<QString, QTreeWidgetItem *> groups;
        for (const auto &entry : data.entries) {
            auto *&group = groups[entry.reference];
            if (!group) {
                group = new QTreeWidgetItem(tree, {entry.reference});
                group->setFirstColumnSpanned(true);
                auto font = group->font(0);
                font.setBold(true);
                group->setFont(0, font);
                group->setToolTip(0, "<qt>" + entry.reference.toHtmlEscaped() + "</qt>");
            }
            const auto score = entry.score < 0 ? QString() : QString::number(entry.score);
            hasScores |= entry.score >= 0;
            auto *line = new QTreeWidgetItem(QStringList{reasonText(entry.reason), score, entry.source});
            line->setTextAlignment(1, Qt::AlignCenter);
            line->setToolTip(2, "<qt>" + entry.source.toHtmlEscaped() + "</qt>");
            if (entry.reason == ResourceDiagnostics::Selected || entry.reason == ResourceDiagnostics::NoMatch)
                group->insertChild(0, line);
            else
                group->addChild(line);
        }
        if (data.truncated) {
            auto *notice = new QTreeWidgetItem(tree, {tr("Report truncated.")});
            notice->setFirstColumnSpanned(true);
        }
    };
    if (icon) populate(icon->resourceDiagnostics());
    if (!issues.entries.isEmpty()) {
        auto *heading = new QTreeWidgetItem(tree, {tr("Unrendered icons in this APK")});
        heading->setFirstColumnSpanned(true);
        populate(issues);
    }
    tree->expandAll();
    if (tree->topLevelItemCount()) {
        tree->setColumnHidden(1, !hasScores);
        const auto rowText = [hasScores](const QTreeWidgetItem *row) {
            QStringList fields{row->text(0)};
            if (hasScores) fields << row->text(1);
            return (fields << row->text(2)).join('\t');
        };
        report << "" << rowText(tree->headerItem());
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            const auto *group = tree->topLevelItem(i);
            report << "" << group->text(0);
            for (int j = 0; j < group->childCount(); ++j)
                report << rowText(group->child(j));
        }
        if (hasScores) {
            label(tr("Lowest score wins within a resource. Ties are broken by file path."));
            label(tr("Density preference: anydpi, exact match, nearest higher, nodpi, nearest lower. Unqualified files count as mdpi."));
        }
    } else {
        tree->hide();
        label(tr("No resource details available."));
    }
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    buttons->button(QDialogButtonBox::Close)->setText(tr("Close"));
    auto *copy = buttons->addButton(tr("Copy report"), QDialogButtonBox::ActionRole);
    connect(copy, &QPushButton::clicked, this, [report]() { QApplication::clipboard()->setText(report.join('\n')); });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
    resize(QSize(820, tree->isHidden() ? 200 : 540).boundedTo(screen()->availableGeometry().size() * 0.9));
}
