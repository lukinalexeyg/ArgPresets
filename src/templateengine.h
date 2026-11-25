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
    static QString expand(const QString &pattern,
                          const QMap<QString, QString> &values,
                          const QSet<QString> &enabledFlags);
};

} // namespace ArgPresets::Internal
