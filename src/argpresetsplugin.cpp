#include "argpresetsplugin.h"

#include "argpresetsactions.h"
#include "argpresetsaspect.h"
#include "argpresetsconstants.h"
#include "argpresetslocatorfilter.h"
#include "presetstore.h"
#include "targetselectorpresets.h"

#include <coreplugin/actionmanager/actioncontainer.h>
#include <coreplugin/actionmanager/actionmanager.h>
#include <coreplugin/actionmanager/command.h>
#include <coreplugin/coreconstants.h>

#include <utils/id.h>

#include <QAction>
#include <QKeySequence>
#include <QMenu>

using namespace Core;

namespace ArgPresets::Internal {

void ArgPresetsPlugin::initialize()
{
    PresetStore::create(this);
    ArgPresetsAspect::registerOnRunConfigurations();
    setupActions();
    new ArgPresetsLocatorFilter(this);
}

void ArgPresetsPlugin::extensionsInitialized()
{
    ArgPresetsAspect::attachToExistingRunConfigurations();
    TargetSelectorPresets::install(this);
}

ExtensionSystem::IPlugin::ShutdownFlag ArgPresetsPlugin::aboutToShutdown()
{
    if (PresetStore::instance())
        PresetStore::instance()->saveAll();
    return SynchronousShutdown;
}

void ArgPresetsPlugin::setupActions()
{
    ActionContainer *menu = ActionManager::createMenu(Constants::MENU_ID);
    menu->menu()->setTitle(QStringLiteral("Argument Presets"));
    menu->setOnAllDisabledBehavior(ActionContainer::Show);
    ActionManager::actionContainer(Core::Constants::M_TOOLS)->addMenu(menu);

    ActionBuilder(this, Constants::ACTION_OPEN_RUN_SETTINGS)
        .addToContainer(Constants::MENU_ID)
        .setText(QStringLiteral("Open Run Settings"))
        .setToolTip(QStringLiteral("Open Projects → Run Settings, where argument presets sit next to Command line arguments."))
        .setDefaultKeySequence(QKeySequence(QStringLiteral("Alt+Shift+A")))
        .addOnTriggered(this, [] { Actions::showRunSettings(); });

    menu->addSeparator();

    ActionBuilder(this, Constants::ACTION_EXPORT_PRESETS)
        .addToContainer(Constants::MENU_ID)
        .setText(QStringLiteral("Export Presets..."))
        .setToolTip(QStringLiteral("Export this project's named argument presets to a JSON file "
                           "(also on Projects → Run Settings)."))
        .addOnTriggered(this, [] { Actions::exportPresets(); });

    ActionBuilder(this, Constants::ACTION_IMPORT_PRESETS)
        .addToContainer(Constants::MENU_ID)
        .setText(QStringLiteral("Import Presets..."))
        .setToolTip(QStringLiteral("Import named argument presets from a JSON file into this project "
                           "(also on Projects → Run Settings)."))
        .addOnTriggered(this, [] { Actions::importPresets(); });

    menu->addSeparator();

    ActionBuilder(this, Constants::ACTION_HELP)
        .addToContainer(Constants::MENU_ID)
        .setText(QStringLiteral("Help"))
        .setToolTip(QStringLiteral("Show help for Argument Presets."))
        .addOnTriggered(this, [] { Actions::showHelp(); });

    // Open Run Settings / Export / Import require an open project.
    const auto updateProjectActionsEnabled = [] {
        auto *store = PresetStore::instance();
        const bool hasProject = store && store->project();
        const Utils::Id projectActionIds[] = {
            Constants::ACTION_OPEN_RUN_SETTINGS,
            Constants::ACTION_EXPORT_PRESETS,
            Constants::ACTION_IMPORT_PRESETS,
        };
        for (const Utils::Id &id : projectActionIds) {
            if (Command *cmd = ActionManager::command(id)) {
                if (QAction *action = cmd->action())
                    action->setEnabled(hasProject);
            }
        }
    };
    if (auto *store = PresetStore::instance())
        connect(store, &PresetStore::projectChanged, this, updateProjectActionsEnabled);
    updateProjectActionsEnabled();
}

} // namespace ArgPresets::Internal
