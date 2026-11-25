#include "argpresetsactions.h"

#include "argpresetsdialogs.h"
#include "presetpersist.h"
#include "presetstore.h"
#include "templateflowdialog.h"

#include <coreplugin/icore.h>
#include <coreplugin/modemanager.h>

#include <projectexplorer/project.h>
#include <projectexplorer/projectexplorer.h>
#include <projectexplorer/projectexplorerconstants.h>

#include <QFile>
#include <QFileDialog>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QUrl>
#include <QWidget>

using namespace Core;
using namespace ProjectExplorer;

namespace ArgPresets::Internal::Actions {

static QWidget *dialogParent(QWidget *parent)
{
    return parent ? parent : ICore::dialogParent();
}

static QString presetsFileFilter()
{
    return QStringLiteral("JSON files (*.json);;All files (*)");
}

static QString defaultPresetsDirectory()
{
    if (auto *store = PresetStore::instance()) {
        if (Project *project = store->project())
            return project->projectDirectory().toUserOutput();
    }
    return {};
}

static QString defaultExportPath()
{
    const QString dir = defaultPresetsDirectory();
    const QString name = QStringLiteral("argpresets.json");
    if (dir.isEmpty())
        return name;
    return dir + QLatin1Char('/') + name;
}

bool pickAndFillTemplate(QString *outArguments, QWidget *parent)
{
    if (!outArguments)
        return false;

    TemplateFlowDialog dialog(dialogParent(parent));
    if (!dialog.run())
        return false;

    *outArguments = dialog.resultArguments();
    if (dialog.saveAsPresetRequested()) {
        if (auto *store = PresetStore::instance())
            store->addPreset(dialog.presetName(), *outArguments);
    }
    return true;
}

void showRunSettings()
{
    Core::ModeManager::activateMode(ProjectExplorer::Constants::MODE_SESSION);
    if (auto *plugin = ProjectExplorerPlugin::instance()) {
        plugin->handleLink(QUrl(QString::fromLatin1("%1:%2")
                                    .arg(QLatin1String(ProjectExplorer::Constants::URL_HANDLER_SCHEME),
                                         QLatin1String(ProjectExplorer::Constants::ACTIVE_RUN_CONFIG_PATH))));
    }
}

void exportPresets(QWidget *parent)
{
    QWidget *dlgParent = dialogParent(parent);
    auto *store = PresetStore::instance();
    if (!store || !store->project()) {
        Dialogs::showInformation(dlgParent,
                                 QStringLiteral("Argument Presets"),
                                 QStringLiteral("Open a project first, then use Export from "
                                        "Projects → Run Settings or Tools → Argument Presets."));
        return;
    }
    if (store->presets().isEmpty()) {
        Dialogs::showInformation(dlgParent,
                                 QStringLiteral("Argument Presets"),
                                 QStringLiteral("Nothing to export. Save a named preset first "
                                        "(Projects → Run Settings → Argument Presets)."));
        return;
    }

    const QString path = QFileDialog::getSaveFileName(dlgParent,
                                                      QStringLiteral("Export Presets"),
                                                      defaultExportPath(),
                                                      presetsFileFilter());
    if (path.isEmpty())
        return;

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        Dialogs::showWarning(dlgParent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("Could not write presets to \"%1\".").arg(path));
        return;
    }

    // Export omits ids — they are project-internal only. Import assigns new ones.
    const QByteArray json = presetsToJsonString(store->presets(), true, false).toUtf8();
    if (file.write(json) != json.size()) {
        Dialogs::showWarning(dlgParent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("Could not write presets to \"%1\".").arg(path));
        return;
    }
}

void importPresets(QWidget *parent)
{
    QWidget *dlgParent = dialogParent(parent);
    auto *store = PresetStore::instance();
    if (!store || !store->project()) {
        Dialogs::showInformation(dlgParent,
                                 QStringLiteral("Argument Presets"),
                                 QStringLiteral("Open a project first, then use Import from "
                                        "Projects → Run Settings or Tools → Argument Presets."));
        return;
    }

    const QString path = QFileDialog::getOpenFileName(dlgParent,
                                                      QStringLiteral("Import Presets"),
                                                      defaultPresetsDirectory(),
                                                      presetsFileFilter());
    if (path.isEmpty())
        return;

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        Dialogs::showWarning(dlgParent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("Could not read presets from \"%1\".").arg(path));
        return;
    }

    const QByteArray data = file.readAll();
    if (data.trimmed().isEmpty()) {
        Dialogs::showWarning(dlgParent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("The selected file is empty. No presets were imported."));
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || (!doc.isArray() && !doc.isObject())) {
        Dialogs::showWarning(dlgParent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("The selected file is not valid presets JSON. "
                                    "No presets were imported."));
        return;
    }

    const QList<Preset> imported = presetsFromNamedSettings(QString::fromUtf8(data));
    if (imported.isEmpty()) {
        Dialogs::showWarning(dlgParent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("No presets found in the selected file. "
                                    "No presets were imported."));
        return;
    }

    // Fresh ids only (mergeImportedPresets ignores JSON ids) so Delete cannot
    // remove an existing preset that shared a colliding file id.
    const int added = store->mergeImportedPresets(imported);
    if (added == 0) {
        Dialogs::showWarning(dlgParent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("No presets could be imported from the selected file."));
    }
}

void showHelp(QWidget *parent)
{
    Dialogs::showHelp(dialogParent(parent));
}

} // namespace ArgPresets::Internal::Actions
