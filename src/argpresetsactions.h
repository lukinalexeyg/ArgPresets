#pragma once

#include <QString>

class QWidget;

namespace ProjectExplorer { class Project; }

namespace ArgPresets::Internal {

namespace Actions {

// project == nullptr means the startup project.
bool pickAndFillTemplate(QString *outArguments,
                         QWidget *parent,
                         ProjectExplorer::Project *project = nullptr);
void showRunSettings();
void exportPresets(QWidget *parent = nullptr, ProjectExplorer::Project *project = nullptr);
void importPresets(QWidget *parent = nullptr, ProjectExplorer::Project *project = nullptr);
void showHelp(QWidget *parent = nullptr);

} // namespace Actions
} // namespace ArgPresets::Internal
