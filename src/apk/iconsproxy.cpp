#include "iconsproxy.h"
#include <QDate>
#include <QFont>

IconsProxy::IconsProxy(QObject *parent) : QAbstractProxyModel(parent) {}
IconsProxy::~IconsProxy() = default;

void IconsProxy::setSourceModel(QAbstractItemModel *model)
{
    if (sourceModel()) disconnect(sourceModel(), nullptr, this, nullptr);
    QAbstractProxyModel::setSourceModel(model);
    if (model) {
        connect(model, &QAbstractItemModel::modelReset, this, &IconsProxy::rebuild);
        connect(model, &QAbstractItemModel::layoutChanged, this, &IconsProxy::rebuild);
        connect(model, &QAbstractItemModel::rowsInserted, this, &IconsProxy::rebuild);
        connect(model, &QAbstractItemModel::rowsRemoved, this, &IconsProxy::rebuild);
        connect(model, &QAbstractItemModel::dataChanged, this, [this](const QModelIndex &first, const QModelIndex &last) {
            for (int row = first.row(); row <= last.row(); ++row) {
                const QModelIndex mapped = mapFromSource(sourceModel()->index(row, 0));
                if (!mapped.isValid()) continue;
                emit dataChanged(mapped, mapped);
                for (Node *ancestor = node(mapped)->parent; ancestor != &root; ancestor = ancestor->parent) {
                    if (ancestor->previewSource == mapToSource(mapped)) {
                        const QModelIndex header = nodeIndex(ancestor);
                        emit dataChanged(header, header, { Qt::DecorationRole });
                    }
                }
            }
        });
        connect(model, &QObject::destroyed, this, [this]() { rebuild(); });
    }
    rebuild();
}

void IconsProxy::rebuild()
{
    beginResetModel();
    qDeleteAll(root.children);
    root.children.clear();
    leaves.clear();
    QHash<QString, Node *> families;
    QHash<Node *, Node *> adaptiveGroups;
    QHash<Node *, Node *> legacyGroups;
    QHash<QString, Node *> calendars;
    QHash<QString, Node *> days;
    const int today = QDate::currentDate().day();
    if (sourceModel()) {
        for (int row = 0; row < sourceModel()->rowCount(); ++row) {
            const QModelIndex source = sourceModel()->index(row, 0);
            Icon *icon = static_cast<Icon *>(source.internalPointer());
            if (!icon || (!showActivities && icon->getScope() == Icon::ScopeActivity)) continue;
            if (icon->isDisabledLauncher() && !showDisabledLaunchers) continue;
            Node *parent = &root;
            if (icon->isCalendarDay()) {
                const auto &day = icon->calendarDay();
                const QString key = day.arrays.firstKey();
                auto &calendar = calendars[key];
                if (!calendar) {
                    calendar = new Node;
                    calendar->parent = &root;
                    calendar->expanded = root.children.isEmpty();
                    root.children << calendar;
                }
                auto &date = days[key + ':' + day.label()];
                if (!date) {
                    date = new Node;
                    date->parent = calendar;
                    calendar->children << date;
                }
                parent = date;
                if (day.number == today || date == calendar->children.first()) calendar->previewSource = source;
            } else if (icon->isAdaptiveIcon() || icon->isLegacyIcon() || icon->isXmlDrawableIcon() || icon->isDisabledLauncher()) {
                const QString key = QString::number(icon->getEntryRole()) + ':' + icon->getResourceRef()
                        + ':' + icon->getFamilyPath() + ':' + icon->getLauncherComponent();
                Node *family = families.value(key);
                if (!family) {
                    family = new Node;
                    family->parent = &root;
                    family->expanded = root.children.isEmpty();
                    root.children << family;
                    families.insert(key, family);
                }
                parent = family;
                if (icon->isAdaptiveIcon() || icon->isLegacyIcon()) {
                    QHash<Node *, Node *> &groups = icon->isAdaptiveIcon() ? adaptiveGroups : legacyGroups;
                    parent = groups.value(family);
                    if (!parent) {
                        parent = new Node;
                        parent->parent = family;
                        parent->expanded = icon->isAdaptiveIcon();
                        family->children << parent;
                        groups.insert(family, parent);
                    }
                }
            }
            Node *leaf = new Node;
            leaf->parent = parent;
            leaf->source = source;
            parent->children << leaf;
            // Source rows are density-sorted; use the largest variant for each branch.
            if (parent != &root) parent->previewSource = source;
            leaves.insert(icon, leaf);
        }
    }
    for (Node *calendar : calendars) {
        for (auto *date : calendar->children)
            date->expanded = calendar->expanded && date->previewSource == calendar->previewSource;
    }
    for (Node *family : families) {
        Node *previewGroup = adaptiveGroups.value(family, legacyGroups.value(family));
        if (!previewGroup) continue;
        family->previewSource = previewGroup->previewSource;
        if (!adaptiveGroups.contains(family)) {
            previewGroup->expanded = true;
        }
    }
    endResetModel();
}

IconsProxy::Node *IconsProxy::node(const QModelIndex &index) const
{
    return index.isValid() ? static_cast<Node *>(index.internalPointer()) : const_cast<Node *>(&root);
}

QModelIndex IconsProxy::nodeIndex(Node *item) const
{
    return item && item->parent ? createIndex(item->parent->children.indexOf(item), 0, item) : QModelIndex();
}

QModelIndex IconsProxy::mapToSource(const QModelIndex &index) const
{
    return index.isValid() && index.model() == this ? QModelIndex(node(index)->source) : QModelIndex();
}

QModelIndex IconsProxy::mapFromSource(const QModelIndex &index) const
{
    return index.isValid() && index.model() == sourceModel()
            ? nodeIndex(leaves.value(static_cast<Icon *>(index.internalPointer()))) : QModelIndex();
}

QModelIndex IconsProxy::index(int row, int column, const QModelIndex &parent) const
{
    if (!hasIndex(row, column, parent)) return QModelIndex();
    return createIndex(row, column, node(parent)->children.at(row));
}

QModelIndex IconsProxy::parent(const QModelIndex &child) const
{
    return child.isValid() ? nodeIndex(node(child)->parent) : QModelIndex();
}

int IconsProxy::rowCount(const QModelIndex &parent) const
{
    return parent.column() > 0 ? 0 : node(parent)->children.count();
}

int IconsProxy::columnCount(const QModelIndex &) const { return 1; }

QString IconsProxy::headerTitle(const Node *item) const
{
    // Translate on demand so changing language does not reset selection or expanded branches.
    if (!item->previewSource.isValid()) return {};
    const auto *icon = static_cast<const Icon *>(item->previewSource.internalPointer());
    if (icon->isCalendarDay()) {
        if (item->parent != &root) return icon->getEntryRoleTitle();
        return tr("Dynamic") + QString(" (%1)\n@array/").arg(item->children.size()) + icon->calendarDay().arrays.firstKey();
    }
    if (item->parent == &root) {
        QString title = icon->getEntryRoleTitle();
        if (icon->isXmlDrawableIcon() && icon->getScope() == Icon::ScopeActivity) {
            title += ": " + icon->getLauncherComponent().section('.', -1);
        }
        return title + "\n" + icon->getResourceRef();
    }

    QString title = icon->isAdaptiveIcon() ? tr("Adaptive XML") : tr("Bitmap - Legacy");
    title += QString(" (%1)").arg(item->children.count());
    if (icon->isLegacyIcon() && item->parent->children.size() == 1) {
        title += "\n" + tr("Adaptive preview unavailable");
    }
    return title;
}

QVariant IconsProxy::data(const QModelIndex &index, int role) const
{
    if (!index.isValid()) return QVariant();
    const Node *item = node(index);
    if (role == DefaultExpandedRole) return item->expanded;
    if (item->source.isValid()) {
        Icon *icon = static_cast<Icon *>(item->source.internalPointer());
        if (role == Qt::DisplayRole && device) return device->getIconTitle(*icon);
        return item->source.data(role);
    }
    if (role == Qt::ToolTipRole && item->previewSource.isValid()) {
        const auto *icon = static_cast<const Icon *>(item->previewSource.internalPointer());
        const auto detail = icon->oemToolTip();
        return detail.isEmpty() ? headerTitle(item) : headerTitle(item) + "\n\n" + detail;
    }
    if (role == Qt::DisplayRole) return headerTitle(item);
    if (role == Qt::DecorationRole) return item->previewSource.data(role);
    if (role == Qt::FontRole) {
        QFont font;
        font.setBold(true);
        return font;
    }
    return QVariant();
}

Qt::ItemFlags IconsProxy::flags(const QModelIndex &index) const
{
    if (!index.isValid()) return Qt::NoItemFlags;
    return node(index)->source.isValid() ? Qt::ItemIsEnabled | Qt::ItemIsSelectable : Qt::ItemIsEnabled;
}

QModelIndex IconsProxy::defaultIcon() const
{
    Node *item = const_cast<Node *>(&root);
    if (!item->children.isEmpty()) {
        const auto &preview = item->children.first()->previewSource;
        if (preview.isValid() && static_cast<Icon *>(preview.internalPointer())->isCalendarDay())
            return mapFromSource(preview);
    }
    while (!item->children.isEmpty()) {
        if (item->children.first()->source.isValid() && item != &root) {
            item = item->children.last();
        } else {
            item = item->children.first();
        }
    }
    return item->source.isValid() ? nodeIndex(item) : QModelIndex();
}

void IconsProxy::setDevice(Device *value)
{
    device = value;
    for (Node *leaf : leaves) {
        const QModelIndex changed = nodeIndex(leaf);
        emit dataChanged(changed, changed);
    }
}

void IconsProxy::setShowActivities(bool show)
{
    showActivities = show;
    rebuild();
}

void IconsProxy::setShowDisabledLaunchers(bool show)
{
    if (showDisabledLaunchers == show) return;
    showDisabledLaunchers = show;
    rebuild();
}
