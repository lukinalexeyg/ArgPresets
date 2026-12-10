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
#include <QPointer>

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

    // The context action is the real QAction behind the Command's proxy action;
    // enabling it is what survives context changes.
    QAction *openRunSettingsAction = nullptr;
    QAction *exportAction = nullptr;
    QAction *importAction = nullptr;

    ActionBuilder(this, Constants::ACTION_OPEN_RUN_SETTINGS)
        .addToContainer(Constants::MENU_ID)
        .setText(QStringLiteral("Open Run Settings"))
        .setToolTip(QStringLiteral("Open Projects → Run Settings, where argument presets sit next to Command line arguments."))
        .setDefaultKeySequence(QKeySequence(QStringLiteral("Alt+Shift+A")))
        .bindContextAction(&openRunSettingsAction)
        .addOnTriggered(this, [] { Actions::showRunSettings(); });

    menu->addSeparator();

    ActionBuilder(this, Constants::ACTION_EXPORT_PRESETS)
        .addToContainer(Constants::MENU_ID)
        .setText(QStringLiteral("Export Presets..."))
        .setToolTip(QStringLiteral("Export this project's named argument presets to a JSON file "
                           "(also on Projects → Run Settings)."))
        .bindContextAction(&exportAction)
        .addOnTriggered(this, [] { Actions::exportPresets(); });

    ActionBuilder(this, Constants::ACTION_IMPORT_PRESETS)
        .addToContainer(Constants::MENU_ID)
        .setText(QStringLiteral("Import Presets..."))
        .setToolTip(QStringLiteral("Import named argument presets from a JSON file into this project "
                           "(also on Projects → Run Settings)."))
        .bindContextAction(&importAction)
        .addOnTriggered(this, [] { Actions::importPresets(); });

    menu->addSeparator();

    ActionBuilder(this, Constants::ACTION_HELP)
        .addToContainer(Constants::MENU_ID)
        .setText(QStringLiteral("Help"))
        .setToolTip(QStringLiteral("Show help for Argument Presets."))
        .addOnTriggered(this, [] { Actions::showHelp(); });

    // Open Run Settings / Export / Import require an open project.
    const QList<QPointer<QAction>> projectActions = {
        openRunSettingsAction, exportAction, importAction};
    const auto updateProjectActionsEnabled = [projectActions] {
        auto *store = PresetStore::instance();
        const bool hasProject = store && store->startupProject();
        for (const QPointer<QAction> &action : projectActions) {
            if (action)
                action->setEnabled(hasProject);
        }
    };
    if (auto *store = PresetStore::instance())
        connect(store, &PresetStore::startupProjectChanged, this, updateProjectActionsEnabled);
    updateProjectActionsEnabled();
}

} // namespace ArgPresets::Internal
