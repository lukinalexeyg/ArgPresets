#pragma once

#include <QString>
#include <QList>

namespace ArgPresets::Internal {

struct Preset
{
    QString id;
    QString name;
    QString arguments;

    bool isNull() const { return id.isEmpty(); }
    bool operator==(const Preset &other) const
    {
        return id == other.id && name == other.name && arguments == other.arguments;
    }
};

struct ArgTemplate
{
    QString id;
    QString name;
    QString pattern;

    bool isNull() const { return id.isEmpty(); }
    bool operator==(const ArgTemplate &other) const
    {
        return id == other.id && name == other.name && pattern == other.pattern;
    }
};

} // namespace ArgPresets::Internal
