#pragma once

#include <QString>
#include <QVariant>
#include <QVariantList>

namespace ArgPresets::Internal {

// Persistence of one project's presets. The Qt Creator implementation wraps
// Project::namedSettings; tests use an in-memory fake.
class PresetsBackend
{
public:
    virtual ~PresetsBackend() = default;

    // Raw payload as understood by presetsFromNamedSettings (Store values already flattened).
    virtual QVariant load() = 0;
    // Stores the compact JSON array. writeUserFile also flushes it to disk.
    virtual void save(const QString &json, bool writeUserFile) = 0;
};

// Key/value access inside the ArgPresets settings group.
class TemplateSettings
{
public:
    virtual ~TemplateSettings() = default;

    virtual QVariant value(const QString &key) const = 0;
    virtual void setValue(const QString &key, const QVariant &value) = 0;
    virtual bool contains(const QString &key) const = 0;
    virtual void remove(const QString &key) = 0;
    // Entries (id, name, pattern maps) of an old QSettings array stored under key.
    virtual QVariantList readArray(const QString &key) const = 0;
    virtual void sync() {}
};

} // namespace ArgPresets::Internal
