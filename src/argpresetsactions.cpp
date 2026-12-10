#include "argpresetsactions.h"

#include "argpresetsdialogs.h"
#include "presetpersist.h"
#include "presetstore.h"
#include "projectpresets.h"
#include "templateflowdialog.h"

#include <coreplugin/icore.h>
#include <coreplugin/modemanager.h>

#include <projectexplorer/devicesupport/devicekitaspects.h>
#include <projectexplorer/devicesupport/idevice.h>
#include <projectexplorer/project.h>
#include <projectexplorer/projectexplorer.h>
#include <projectexplorer/projectexplorerconstants.h>
#include <projectexplorer/runconfiguration.h>

#include <utils/hostosinfo.h>

#include <QFile>
#include <QFileDialog>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUrl>
#include <QWidget>

using namespace Core;
using namespace ProjectExplorer;

namespace ArgPresets::Internal::Actions {

// A presets export is a few KB; anything this large is the wrong file.
constexpr qint64 kMaxImportFileSize = 1024 * 1024;

static QWidget *dialogParent(QWidget *parent)
{
    return parent ? parent : ICore::dialogParent();
}

static QString presetsFileFilter()
{
    return QStringLiteral("JSON files (*.json);;All files (*)");
}

static Project *targetProject(Project *project)
{
    if (project)
        return project;
    auto *store = PresetStore::instance();
    return store ? store->startupProject() : nullptr;
}

static QString defaultImportDirectory(Project *project)
{
    return project ? project->projectDirectory().toUserOutput() : QString();
}

// Exports may contain plaintext secrets: do not default into the project tree,
// where the file could be committed by accident.
static QString defaultExportPath()
{
    const QString name = QStringLiteral("argpresets.json");
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (dir.isEmpty())
        return name;
    return dir + QLatin1Char('/') + name;
}

// Qt Creator splits the Arguments line with the OS of the executable's path
// (CommandLine::splitArguments). Ask the path, not IDevice::osType(): the
// Desktop device can carry a stale saved OS (for example Linux on Windows),
// while a local path always reports the host OS.
static Utils::OsType argumentsOsType(const RunConfiguration *runConfiguration)
{
    if (!runConfiguration)
        return Utils::HostOsInfo::hostOs();
    const Utils::FilePath executable = runConfiguration->commandLine().executable();
    if (!executable.isEmpty())
        return executable.osType();
    if (const IDeviceConstPtr device = RunDeviceKitAspect::device(runConfiguration->kit()))
        return device->rootPath().osType();
    return Utils::HostOsInfo::hostOs();
}

TemplateEngine::Quoting quotingFor(const RunConfiguration *runConfiguration)
{
    return argumentsOsType(runConfiguration) == Utils::OsTypeWindows
               ? TemplateEngine::Quoting::Windows
               : TemplateEngine::Quoting::Unix;
}

bool pickAndFillTemplate(QString *outArguments,
                         QWidget *parent,
                         Project *project,
                         TemplateEngine::Quoting quoting)
{
    if (!outArguments)
        return false;

    auto *store = PresetStore::instance();
    if (!store)
        return false;

    ProjectPresets *presets = store->presetsFor(targetProject(project));
    TemplateFlowDialog dialog(store->templates(), presets, quoting, dialogParent(parent));
    if (!dialog.run())
        return false;

    *outArguments = dialog.resultArguments();
    if (dialog.saveAsPresetRequested()) {
        // The caller still applies the arguments; only the preset is missing.
        if (!presets) {
            Dialogs::showWarning(dialogParent(parent),
                                 QStringLiteral("Argument Presets"),
                                 QStringLiteral("The preset was not saved: no project is open. "
                                                "The arguments are still applied."));
        } else if (presets->add(dialog.presetName(), *outArguments).isEmpty()) {
            Dialogs::showWarning(dialogParent(parent),
                                 QStringLiteral("Argument Presets"),
                                 QStringLiteral("The preset \"%1\" could not be saved: the name is "
                                                "empty or already used. The arguments are still "
                                                "applied.")
                                     .arg(dialog.presetName()));
        }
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

void exportPresets(QWidget *parent, Project *project)
{
    QWidget *dlgParent = dialogParent(parent);
    auto *store = PresetStore::instance();
    ProjectPresets *projectPresets = store ? store->presetsFor(targetProject(project)) : nullptr;
    if (!projectPresets) {
        Dialogs::showInformation(dlgParent,
                                 QStringLiteral("Argument Presets"),
                                 QStringLiteral("Open a project first, then use Export from "
                                        "Projects → Run Settings or Tools → Argument Presets."));
        return;
    }
    const QList<Preset> presets = projectPresets->presets();
    if (presets.isEmpty()) {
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

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        Dialogs::showWarning(dlgParent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("Could not write presets to \"%1\".").arg(path));
        return;
    }

    // Export omits ids — they are project-internal only. Import assigns new ones.
    const QByteArray json = presetsToJsonString(presets, true, false).toUtf8();
    if (file.write(json) != json.size() || !file.commit()) {
        Dialogs::showWarning(dlgParent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("Could not write presets to \"%1\".").arg(path));
        return;
    }
}

void importPresets(QWidget *parent, Project *project)
{
    QWidget *dlgParent = dialogParent(parent);
    auto *store = PresetStore::instance();
    project = targetProject(project);
    ProjectPresets *projectPresets = store ? store->presetsFor(project) : nullptr;
    if (!projectPresets) {
        Dialogs::showInformation(dlgParent,
                                 QStringLiteral("Argument Presets"),
                                 QStringLiteral("Open a project first, then use Import from "
                                        "Projects → Run Settings or Tools → Argument Presets."));
        return;
    }

    const QString path = QFileDialog::getOpenFileName(dlgParent,
                                                      QStringLiteral("Import Presets"),
                                                      defaultImportDirectory(project),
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
    if (file.size() > kMaxImportFileSize) {
        Dialogs::showWarning(dlgParent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("The selected file is larger than %1 MB and is not a "
                                            "presets export.")
                                 .arg(kMaxImportFileSize / (1024 * 1024)));
        return;
    }

    const QByteArray data = file.readAll();
    if (data.trimmed().isEmpty()) {
        Dialogs::showWarning(dlgParent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("The selected file is empty."));
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || (!doc.isArray() && !doc.isObject())) {
        Dialogs::showWarning(dlgParent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("The selected file is not valid presets JSON."));
        return;
    }

    const QList<Preset> imported = presetsFromNamedSettings(QString::fromUtf8(data));
    if (imported.isEmpty()) {
        Dialogs::showWarning(dlgParent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("The selected file contains no presets."));
        return;
    }

    // Fresh ids only (mergeImported ignores JSON ids) so Delete cannot
    // remove an existing preset that shared a colliding file id.
    const int added = projectPresets->mergeImported(imported);
    if (added == 0) {
        Dialogs::showWarning(dlgParent,
                             QStringLiteral("Argument Presets"),
                             QStringLiteral("No presets could be imported from the selected file."));
        return;
    }
    Dialogs::showInformation(dlgParent,
                             QStringLiteral("Argument Presets"),
                             added == 1 ? QStringLiteral("Imported 1 preset into %1.")
                                              .arg(project->displayName())
                                        : QStringLiteral("Imported %1 presets into %2.")
                                              .arg(added)
                                              .arg(project->displayName()));
}

void showHelp(QWidget *parent)
{
    Dialogs::showHelp(dialogParent(parent));
}

} // namespace ArgPresets::Internal::Actions
