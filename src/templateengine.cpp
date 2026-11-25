#include "templateengine.h"

#include <QRegularExpression>
#include <QStringBuilder>

namespace ArgPresets::Internal {

static const QRegularExpression &placeholderRx()
{
    static const QRegularExpression re(
        QStringLiteral(R"(\{(?:\?([^{}]+)|([A-Za-z_][A-Za-z0-9_]*)(?:=([^{}]*))?)\})"));
    return re;
}

bool TemplateEngine::isSecretName(const QString &name)
{
    const QString lower = name.toLower();
    return lower.contains(QStringLiteral("password"))
           || lower.contains(QStringLiteral("passwd"))
           || lower.contains(QStringLiteral("secret"))
           || lower.contains(QStringLiteral("token"));
}

bool TemplateEngine::looksLikeTemplate(const QString &pattern)
{
    return placeholderRx().match(pattern).hasMatch();
}

QList<Placeholder> TemplateEngine::parse(const QString &pattern)
{
    QList<Placeholder> result;
    QRegularExpressionMatchIterator it = placeholderRx().globalMatch(pattern);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        Placeholder placeholder;
        if (!match.captured(1).isEmpty()) {
            placeholder.kind = Placeholder::Kind::OptionalFlag;
            placeholder.name = match.captured(1);
        } else {
            placeholder.kind = Placeholder::Kind::Text;
            placeholder.name = match.captured(2);
            placeholder.defaultValue = match.captured(3);
            placeholder.isSecret = isSecretName(placeholder.name);
        }
        result.append(placeholder);
    }
    return result;
}

QString TemplateEngine::expand(const QString &pattern,
                               const QMap<QString, QString> &values,
                               const QSet<QString> &enabledFlags)
{
    QString result;
    int last = 0;
    QRegularExpressionMatchIterator it = placeholderRx().globalMatch(pattern);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        result += QStringView(pattern).mid(last, match.capturedStart() - last);
        if (!match.captured(1).isEmpty()) {
            const QString flag = match.captured(1);
            if (enabledFlags.contains(flag))
                result += flag;
        } else {
            const QString name = match.captured(2);
            if (values.contains(name))
                result += values.value(name);
            else
                result += match.captured(3);
        }
        last = match.capturedEnd();
    }
    result += QStringView(pattern).mid(last);
    return result;
}

} // namespace ArgPresets::Internal
