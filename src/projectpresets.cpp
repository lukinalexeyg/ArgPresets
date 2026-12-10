#include "projectpresets.h"

#include "presetpersist.h"
#include "presetsbackend.h"

#include <QCollator>

#include <algorithm>

namespace ArgPresets::Internal {

ProjectPresets::ProjectPresets(PresetsBackend *backend, QObject *parent)
    : QObject(parent)
    , m_backend(backend)
{
    load();
}

QList<Preset> ProjectPresets::sortedByName() const
{
    QList<Preset> result = m_presets;
    QCollator collator;
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(result.begin(), result.end(), [&collator](const Preset &a, const Preset &b) {
        return collator.compare(a.name, b.name) < 0;
    });
    return result;
}

Preset ProjectPresets::presetById(const QString &id) const
{
    const int index = indexById(id);
    return index >= 0 ? m_presets.at(index) : Preset{};
}

int ProjectPresets::indexById(const QString &id) const
{
    if (id.isEmpty())
        return -1;
    for (int i = 0; i < m_presets.size(); ++i) {
        if (m_presets.at(i).id == id)
            return i;
    }
    return -1;
}

bool ProjectPresets::isNameTaken(const QString &name, const QString &exceptId) const
{
    return ArgPresets::Internal::isNameTaken(name, exceptId, m_presets);
}

QString ProjectPresets::uniqueName(const QString &desiredName) const
{
    return uniqueItemName(desiredName, m_presets);
}

QString ProjectPresets::add(const QString &name, const QString &arguments)
{
    if (name.trimmed().isEmpty() || isNameTaken(name))
        return {};

    Preset preset;
    preset.id = newItemId();
    preset.name = name.trimmed();
    preset.arguments = arguments;
    m_presets.append(preset);
    save(true);
    emit changed();
    return preset.id;
}

bool ProjectPresets::update(const QString &id, const QString &name, const QString &arguments)
{
    const int index = indexById(id);
    if (index < 0 || name.trimmed().isEmpty() || isNameTaken(name, id))
        return false;
    m_presets[index].name = name.trimmed();
    m_presets[index].arguments = arguments;
    save(true);
    emit changed();
    return true;
}

bool ProjectPresets::remove(const QString &id)
{
    const int index = indexById(id);
    if (index < 0)
        return false;
    m_presets.removeAt(index);
    save(true);
    emit changed();
    return true;
}

int ProjectPresets::mergeImported(const QList<Preset> &incoming)
{
    if (incoming.isEmpty())
        return 0;

    const QList<Preset> added = presetsPreparedForImport(m_presets, incoming);
    if (added.isEmpty())
        return 0;

    m_presets += added;
    save(true);
    emit changed();
    return added.size();
}

void ProjectPresets::reload()
{
    if (m_saving)
        return;
    load();
    emit changed();
}

void ProjectPresets::save(bool writeUserFile)
{
    if (m_saving || !m_backend)
        return;
    m_saving = true;
    m_backend->save(presetsToJsonString(m_presets), writeUserFile);
    m_saving = false;
}

void ProjectPresets::load()
{
    m_presets = m_backend ? presetsFromNamedSettings(m_backend->load()) : QList<Preset>{};
}

} // namespace ArgPresets::Internal
