#include "presetcontroller.h"

#include "projectpresets.h"

#include <projectexplorer/runconfigurationaspects.h>

using namespace ProjectExplorer;

namespace ArgPresets::Internal {

PresetController::PresetController(ArgumentsAspect *arguments, ProjectPresets *presets)
    : m_arguments(arguments)
    , m_presets(presets)
{
}

bool PresetController::applyPreset(const QString &id)
{
    if (!m_arguments || !m_presets || id.isEmpty())
        return false;
    const Preset preset = m_presets->presetById(id);
    if (preset.isNull())
        return false;
    m_arguments->setArguments(preset.arguments);
    return true;
}

bool PresetController::applyNone()
{
    if (!m_arguments)
        return false;
    m_arguments->setArguments({});
    return true;
}

} // namespace ArgPresets::Internal
