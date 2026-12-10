#pragma once

#include "preset.h"

namespace ProjectExplorer {
class ArgumentsAspect;
class Project;
}

namespace ArgPresets::Internal {

class PresetStore;

// Shared apply path for the Run Settings combo and MiniProjectTargetSelector.
// UI-agnostic: writes ArgumentsAspect via PresetStore, does not touch widgets.
//
// Named preset → setArguments(preset.arguments)
// None         → clear arguments; the combo still selects (custom) itself
// (custom)     → not handled here; leave Arguments unchanged
class PresetController
{
public:
    explicit PresetController(ProjectExplorer::ArgumentsAspect *arguments,
                              ProjectExplorer::Project *project = nullptr,
                              PresetStore *store = nullptr);

    bool applyPreset(const QString &id);
    bool applyNone();

    // Empty id means (custom) on the combo / None on the selector.
    static QString selectionIdFor(const QList<Preset> &presets,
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

    QString selectionIdFor(const QString &previousId, const QString &currentArguments) const;

private:
    ProjectExplorer::ArgumentsAspect *m_arguments = nullptr;
    ProjectExplorer::Project *m_project = nullptr;
    PresetStore *m_store = nullptr;
};

} // namespace ArgPresets::Internal
