#pragma once

#include <QString>

class QLineEdit;
class QVBoxLayout;
class QWidget;

namespace ProjectExplorer { class Project; }

namespace ArgPresets::Internal::Dialogs {

void addButtonBoxSpacing(QVBoxLayout *layout);
void installPasswordVisibilityToggle(QLineEdit *edit);

bool confirmDelete(QWidget *parent, const QString &message);
QString presetNameError(ProjectExplorer::Project *project,
                        const QString &name,
                        const QString &exceptId = {});
QString templateNameError(const QString &name, const QString &exceptId = {});
bool promptPreset(QWidget *parent,
                  ProjectExplorer::Project *project,
                  const QString &title,
                  const QString &nameLabel,
                  const QString &exceptId,
                  QString *name,
                  QString *arguments);
void showInformation(QWidget *parent, const QString &title, const QString &text);
void showWarning(QWidget *parent, const QString &title, const QString &text);
void showHelp(QWidget *parent);

} // namespace ArgPresets::Internal::Dialogs
