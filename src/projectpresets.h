#pragma once

#include "preset.h"

#include <QList>
#include <QObject>

namespace ArgPresets::Internal {

class PresetsBackend;

// Named presets of one project. The backend is not owned and must outlive this object.
class ProjectPresets final : public QObject
{
    Q_OBJECT

public:
    explicit ProjectPresets(PresetsBackend *backend, QObject *parent = nullptr);

    QList<Preset> presets() const { return m_presets; }
    // Display order only: locale-aware, case-insensitive name. Stored order is unchanged.
    QList<Preset> sortedByName() const;
    Preset presetById(const QString &id) const;
    int indexById(const QString &id) const;

    bool isNameTaken(const QString &name, const QString &exceptId = {}) const;
    // base, or "base (2)", "base (3)", … against the current presets.
    QString uniqueName(const QString &desiredName) const;

    QString add(const QString &name, const QString &arguments);
    bool update(const QString &id, const QString &name, const QString &arguments);
    bool remove(const QString &id);
    // Always assigns fresh ids and uniquifies names; one save, one changed().
    // Returns how many presets were added.
    int mergeImported(const QList<Preset> &incoming);

    // Re-read from the backend; ignored while this object is saving itself.
    void reload();
    // Write current presets through the backend.
    void save(bool writeUserFile);

signals:
    void changed();

private:
    void load();

    PresetsBackend *m_backend = nullptr;
    QList<Preset> m_presets;
    bool m_saving = false;
};

} // namespace ArgPresets::Internal
