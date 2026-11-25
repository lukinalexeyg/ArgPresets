#pragma once

#include <QString>

class QWidget;

namespace ArgPresets::Internal {

namespace Actions {

bool pickAndFillTemplate(QString *outArguments, QWidget *parent);
void showRunSettings();
void exportPresets(QWidget *parent = nullptr);
void importPresets(QWidget *parent = nullptr);
void showHelp(QWidget *parent = nullptr);

} // namespace Actions
} // namespace ArgPresets::Internal
