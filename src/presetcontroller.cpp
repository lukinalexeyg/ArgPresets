#include "presetcontroller.h"

#include "presetstore.h"

#include <projectexplorer/runconfigurationaspects.h>

using namespace ProjectExplorer;

namespace ArgPresets::Internal {

PresetController::PresetController(ArgumentsAspect *arguments, PresetStore *store)
    : m_arguments(arguments)
    , m_store(store ? store : PresetStore::instance())
{
}

bool PresetController::applyPreset(const QString &id)
{
    if (!m_arguments || !m_store || id.isEmpty())
        return false;
    const Preset preset = m_store->presetById(id);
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

QString PresetController::selectionIdFor(const QString &previousId,
                                         const QString &currentArguments) const
{
    if (!m_store)
        return {};
    return selectionIdFor(m_store->presets(), previousId, currentArguments);
}

} // namespace ArgPresets::Internal
