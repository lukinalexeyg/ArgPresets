#pragma once

#include <extensionsystem/iplugin.h>

namespace ArgPresets::Internal {

class ArgPresetsPlugin final : public ExtensionSystem::IPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QtCreatorPlugin" FILE "ArgPresets.json")

public:
    ArgPresetsPlugin() = default;
    ~ArgPresetsPlugin() final = default;

    void initialize() final;
    void extensionsInitialized() final;
    ShutdownFlag aboutToShutdown() final;

private:
    void setupActions();
};

} // namespace ArgPresets::Internal
