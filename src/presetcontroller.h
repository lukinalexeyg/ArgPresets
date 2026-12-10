#pragma once

#include <QString>

namespace ProjectExplorer { class ArgumentsAspect; }

namespace ArgPresets::Internal {

class ProjectPresets;

// Shared apply path for the Run Settings combo, the kit selector and the locator.
// UI-agnostic: writes ArgumentsAspect, does not touch widgets.
//
// Named preset → setArguments(preset.arguments)
// None         → clear arguments; the combo still selects (custom) itself
// (custom)     → not handled here; leave Arguments unchanged
class PresetController
{
public:
    PresetController(ProjectExplorer::ArgumentsAspect *arguments, ProjectPresets *presets);

    bool applyPreset(const QString &id);
    bool applyNone();

private:
    ProjectExplorer::ArgumentsAspect *m_arguments = nullptr;
    ProjectPresets *m_presets = nullptr;
};

} // namespace ArgPresets::Internal
