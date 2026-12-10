#include "presetlistmodel.h"

#include "projectpresets.h"

namespace ArgPresets::Internal {

PresetListModel::PresetListModel(Mode mode, QObject *parent)
    : QAbstractListModel(parent)
    , m_mode(mode)
{
    rebuild();
}

void PresetListModel::setPresets(ProjectPresets *presets)
{
    if (m_presets == presets)
        return;
    beginResetModel();
    if (m_presets)
        disconnect(m_presets, nullptr, this, nullptr);
    m_presets = presets;
    if (m_presets) {
        const auto resetRows = [this] {
            beginResetModel();
            rebuild();
            endResetModel();
        };
        connect(m_presets, &ProjectPresets::changed, this, resetRows);
        connect(m_presets, &QObject::destroyed, this, resetRows);
    }
    rebuild();
    endResetModel();
}

// Out of line: QPointer<T>::data() needs the complete ProjectPresets type,
// and qmake's moc_presetlistmodel.cpp sees only the forward declaration.
ProjectPresets *PresetListModel::presets() const
{
    return m_presets;
}

int PresetListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_rows.size());
}

QVariant PresetListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return {};
    const Row &row = m_rows.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        return row.text;
    case Qt::ToolTipRole:
        return row.toolTip;
    case PresetIdRole:
        return row.id;
    case RowKindRole:
        return int(row.kind);
    case ArgumentsRole:
        return row.arguments;
    default:
        return {};
    }
}

QHash<int, QByteArray> PresetListModel::roleNames() const
{
    QHash<int, QByteArray> names = QAbstractListModel::roleNames();
    names.insert(PresetIdRole, "presetId");
    names.insert(RowKindRole, "rowKind");
    names.insert(ArgumentsRole, "arguments");
    return names;
}

QString PresetListModel::selectionIdFor(const QList<Preset> &presets,
                                        const QString &previousId,
                                        const QString &currentArguments)
{
    const Preset *previous = nullptr;
    const Preset *firstMatch = nullptr;
    for (const Preset &preset : presets) {
        if (!previousId.isEmpty() && preset.id == previousId)
            previous = &preset;
        if (!firstMatch && preset.arguments == currentArguments)
            firstMatch = &preset;
    }

    if (previous && previous->arguments == currentArguments)
        return previousId;
    // Vanished named selection: stay on (custom)/None, do not pick another match.
    if (!previousId.isEmpty() && !previous)
        return {};
    // Empty arguments: a named empty preset must not steal the selection.
    if (currentArguments.isEmpty())
        return {};
    return firstMatch ? firstMatch->id : QString();
}

int PresetListModel::rowForId(const QString &id) const
{
    if (id.isEmpty())
        return -1;
    for (int row = 0; row < m_rows.size(); ++row) {
        if (m_rows.at(row).kind == RowKind::Preset && m_rows.at(row).id == id)
            return row;
    }
    return -1;
}

int PresetListModel::rowForSelection(const QString &previousId, const QString &currentArguments) const
{
    const QList<Preset> presets = m_presets ? m_presets->presets() : QList<Preset>{};
    const int row = rowForId(selectionIdFor(presets, previousId, currentArguments));
    return row >= 0 ? row : 0;
}

void PresetListModel::rebuild()
{
    m_rows.clear();
    const QList<Preset> presets = m_presets ? m_presets->sortedByName() : QList<Preset>{};

    const auto customRow = [] {
        Row row;
        row.kind = RowKind::Custom;
        row.text = QStringLiteral("(custom)");
        row.toolTip = QStringLiteral("Leave arguments unchanged");
        return row;
    };

    if (m_mode == Mode::Combo) {
        m_rows.append(customRow());
    } else {
        Row none;
        none.kind = RowKind::None;
        none.text = QStringLiteral("None");
        none.toolTip = QStringLiteral("No arguments");
        m_rows.append(none);
        if (presets.isEmpty())
            m_rows.append(customRow());
    }

    for (const Preset &preset : presets) {
        Row row;
        row.kind = RowKind::Preset;
        row.id = preset.id;
        row.text = preset.name;
        row.toolTip = preset.arguments;
        row.arguments = preset.arguments;
        m_rows.append(row);
    }
}

} // namespace ArgPresets::Internal
