#pragma once

#include <coreplugin/locator/ilocatorfilter.h>

namespace ArgPresets::Internal {

class ArgPresetsLocatorFilter final : public Core::ILocatorFilter
{
public:
    explicit ArgPresetsLocatorFilter(QObject *parent = nullptr);

private:
    Core::LocatorMatcherTasks matchers() final;
};

} // namespace ArgPresets::Internal
