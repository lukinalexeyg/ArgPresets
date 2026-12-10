#pragma once

#include "templateengine.h"

#include <QString>

class QWidget;

namespace ProjectExplorer {
class Project;
class RunConfiguration;
} // namespace ProjectExplorer

namespace ArgPresets::Internal {

namespace Actions {

// Quoting for the OS of the run configuration's run device (where Qt Creator
// splits the Arguments line); the host OS when the device is unknown.
TemplateEngine::Quoting quotingFor(const ProjectExplorer::RunConfiguration *runConfiguration);

// project == nullptr means the startup project.
bool pickAndFillTemplate(QString *outArguments,
                         QWidget *parent,
                         ProjectExplorer::Project *project,
                         TemplateEngine::Quoting quoting);
void showRunSettings();
void exportPresets(QWidget *parent = nullptr, ProjectExplorer::Project *project = nullptr);
void importPresets(QWidget *parent = nullptr, ProjectExplorer::Project *project = nullptr);
void showHelp(QWidget *parent = nullptr);

} // namespace Actions
} // namespace ArgPresets::Internal
