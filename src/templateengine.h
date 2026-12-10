#pragma once

#include <QList>
#include <QMap>
#include <QSet>
#include <QString>

namespace ArgPresets::Internal {

struct Placeholder
{
    enum class Kind { Text, OptionalFlag };

    Kind kind = Kind::Text;
    QString name;
    QString defaultValue;
    bool isSecret = false;
};

class TemplateEngine
{
public:
    static bool isSecretName(const QString &name);
    static bool looksLikeTemplate(const QString &pattern);
    static QList<Placeholder> parse(const QString &pattern);
    // Wraps values containing whitespace or '"' in double quotes (\" and doubled
    // backslashes before a quote); other values are returned unchanged.
    static QString quoteArgument(const QString &value);
    // Placeholders are expanded everywhere they occur. With quoteValues, text
    // values (and defaults) go through quoteArgument(); flags are inserted as-is.
    static QString expand(const QString &pattern,
                          const QMap<QString, QString> &values,
                          const QSet<QString> &enabledFlags,
                          bool quoteValues = false);
};

} // namespace ArgPresets::Internal
