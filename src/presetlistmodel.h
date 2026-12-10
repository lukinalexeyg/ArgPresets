#pragma once

#include "preset.h"

#include <QAbstractListModel>
#include <QList>
#include <QPointer>

namespace ArgPresets::Internal {

class ProjectPresets;

// Rows of the presets list, shared by the Run Settings combo and the kit selector.
//   Combo:    (custom), then named presets sorted by name.
//   Selector: None, then (custom) only when there are no named presets, then named presets.
class PresetListModel final : public QAbstractListModel
{
    Q_OBJECT

public:
    enum class Mode { Combo, Selector };
    enum class RowKind { Custom, None, Preset };

    enum Role {
        PresetIdRole = Qt::UserRole + 1,
        RowKindRole,
        ArgumentsRole,
    };

    explicit PresetListModel(Mode mode, QObject *parent = nullptr);

    Mode mode() const { return m_mode; }
    void setPresets(ProjectPresets *presets);
    ProjectPresets *presets() const { return m_presets; }

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Empty id means (custom) on the combo / None on the selector.
    static QString selectionIdFor(const QList<Preset> &presets,
                                  const QString &previousId,
                                  const QString &currentArguments);

    int rowForId(const QString &id) const;
    int rowForSelection(const QString &previousId, const QString &currentArguments) const;

private:
    struct Row
    {
        RowKind kind = RowKind::Preset;
        QString id;
        QString text;
        QString toolTip;
        QString arguments;
    };

    void rebuild();

    Mode m_mode;
    QPointer<ProjectPresets> m_presets;
    QList<Row> m_rows;
};

} // namespace ArgPresets::Internal
