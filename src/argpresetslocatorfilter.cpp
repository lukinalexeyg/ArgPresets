#include "argpresetslocatorfilter.h"

#include "argpresetsconstants.h"
#include "preset.h"
#include "presetcontroller.h"
#include "presetstore.h"
#include "projectpresets.h"

#include <projectexplorer/project.h>
#include <projectexplorer/runconfiguration.h>
#include <projectexplorer/runconfigurationaspects.h>

#include <QtTaskTree/QTaskTree>

using namespace Core;
using namespace ProjectExplorer;
using namespace QtTaskTree;

namespace ArgPresets::Internal {

static ArgumentsAspect *activeArgumentsAspect()
{
    auto *store = PresetStore::instance();
    if (!store)
        return nullptr;
    Project *project = store->startupProject();
    if (!project)
        return nullptr;
    RunConfiguration *rc = project->activeRunConfiguration();
    if (!rc)
        return nullptr;
    return rc->aspect<ArgumentsAspect>();
}

static void applyLocatorSelection(const QString &presetId)
{
    ArgumentsAspect *args = activeArgumentsAspect();
    if (!args)
        return;
    auto *store = PresetStore::instance();
    PresetController controller(args, store ? store->presetsFor(store->startupProject()) : nullptr);
    if (presetId.isEmpty())
        controller.applyNone();
    else
        controller.applyPreset(presetId);
}

static LocatorFilterEntry makeEntry(const QString &displayName,
                                    const QString &extraInfo,
                                    const QString &presetId,
                                    const QString &input)
{
    LocatorFilterEntry entry;
    entry.displayName = displayName;
    entry.extraInfo = extraInfo;
    entry.acceptor = [presetId] {
        applyLocatorSelection(presetId);
        return AcceptResult();
    };
    if (!input.isEmpty()) {
        const int index = displayName.indexOf(input, 0, Qt::CaseInsensitive);
        if (index >= 0)
            entry.highlightInfo = LocatorFilterEntry::HighlightInfo(index, input.size());
    }
    return entry;
}

ArgPresetsLocatorFilter::ArgPresetsLocatorFilter(QObject *parent)
    : ILocatorFilter(parent)
{
    setId(Constants::LOCATOR_FILTER_ID);
    setDisplayName(QStringLiteral("Argument Presets"));
    setDescription(QStringLiteral("Applies a named argument preset to Command line arguments "
                          "of the active Run Configuration."));
    setDefaultShortcutString(QLatin1String(Constants::LOCATOR_FILTER_SHORTCUT));
    setDefaultIncludedByDefault(false);

    const auto updateEnabled = [this] {
        auto *store = PresetStore::instance();
        setEnabled(store && store->startupProject());
    };
    if (auto *store = PresetStore::instance())
        connect(store, &PresetStore::startupProjectChanged, this, updateEnabled);
    updateEnabled();
}

LocatorMatcherTasks ArgPresetsLocatorFilter::matchers()
{
    const bool canApply = activeArgumentsAspect() != nullptr;
    const QList<Preset> presets = [&] {
        auto *store = PresetStore::instance();
        ProjectPresets *projectPresets = store ? store->presetsFor(store->startupProject()) : nullptr;
        return projectPresets ? projectPresets->sortedByName() : QList<Preset>{};
    }();

    const auto onSetup = [canApply, presets] {
        const LocatorStorage &storage = *LocatorStorage::storage();
        if (!canApply) {
            storage.reportOutput({});
            return;
        }

        const QString input = storage.input();
        LocatorFilterEntries entries;

        const QString noneName = QStringLiteral("None");
        if (input.isEmpty() || noneName.contains(input, Qt::CaseInsensitive))
            entries.append(makeEntry(noneName, {}, {}, input));

        for (const Preset &preset : presets) {
            if (!input.isEmpty() && !preset.name.contains(input, Qt::CaseInsensitive))
                continue;
            entries.append(makeEntry(preset.name, preset.arguments, preset.id, input));
        }

        storage.reportOutput(entries);
    };
    return {QSyncTask(onSetup)};
}

} // namespace ArgPresets::Internal
