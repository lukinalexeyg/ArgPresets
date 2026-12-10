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
    // How text values are protected when written into Command line arguments.
    // Qt Creator splits that line with the rules of the run device's OS.
    enum class Quoting {
        None,    // insert values unchanged
        Windows, // "..." with \" escapes (CommandLineToArgvW rules)
        Unix     // '...' with '\'' for embedded single quotes (POSIX shell rules)
    };

    static bool isSecretName(const QString &name);
    static bool looksLikeTemplate(const QString &pattern);
    static QList<Placeholder> parse(const QString &pattern);
    // Quotes a value only when it contains characters the target shell would
    // split on or interpret; plain values and empty values are returned unchanged.
    static QString quoteArgument(const QString &value, Quoting quoting);
    // Placeholders are expanded everywhere they occur. Text values (and defaults)
    // go through quoteArgument(); flags are inserted as-is. A placeholder already
    // inside quotes in the pattern ("{path}", and '{path}' for Unix) is only
    // escaped for that kind of quotes, so the pattern's own quotes are kept.
    static QString expand(const QString &pattern,
                          const QMap<QString, QString> &values,
                          const QSet<QString> &enabledFlags,
                          Quoting quoting = Quoting::None);
};

} // namespace ArgPresets::Internal
