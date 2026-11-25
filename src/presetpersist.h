#pragma once

#include "preset.h"

#include <QList>
#include <QString>
#include <QVariant>

namespace ArgPresets::Internal {

// Canonical project namedSettings value is a compact JSON array with ids.
// Export files use pretty=true and includeIds=false (name + arguments only).
// Import accepts both shapes; mergeImportedPresets always assigns fresh ids.
QString presetsToJsonString(const QList<Preset> &presets,
                            bool pretty = false,
                            bool includeIds = true);
QList<Preset> presetsFromNamedSettings(const QVariant &raw);

QString templatesToJsonString(const QList<ArgTemplate> &templates);
QList<ArgTemplate> templatesFromVariant(const QVariant &value);
QList<ArgTemplate> templatesFromJsonString(const QString &json);

QString newItemId();

// Fresh ids (file ids are ignored) and unique names against existing.
// Empty incoming names are skipped. PresetStore::mergeImportedPresets persists this list.
QList<Preset> presetsPreparedForImport(const QList<Preset> &existing,
                                       const QList<Preset> &incoming);

// Case-insensitive, trimmed. Empty names are not considered taken.
// exceptId may keep its own name (rename).
template<typename Container>
bool isNameTaken(const QString &candidate, const QString &exceptId, const Container &items)
{
    const QString key = candidate.trimmed();
    if (key.isEmpty())
        return false;
    for (const auto &item : items) {
        if (item.id == exceptId)
            continue;
        if (QString::compare(item.name.trimmed(), key, Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

// First free name: base, then "base (2)", "base (3)", …
// Empty / whitespace desiredName → empty string.
template<typename Container>
QString uniqueItemName(const QString &desiredName, const Container &items)
{
    const QString base = desiredName.trimmed();
    if (base.isEmpty())
        return {};
    if (!isNameTaken(base, {}, items))
        return base;
    for (int n = 2;; ++n) {
        const QString candidate = QStringLiteral("%1 (%2)").arg(base).arg(n);
        if (!isNameTaken(candidate, {}, items))
            return candidate;
    }
}

} // namespace ArgPresets::Internal
