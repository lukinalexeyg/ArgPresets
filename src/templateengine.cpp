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
        // Each name is listed once; the first occurrence wins. A text placeholder
        // without a default takes the default of a later occurrence.
        bool duplicate = false;
        for (Placeholder &existing : result) {
            if (existing.kind != placeholder.kind || existing.name != placeholder.name)
                continue;
            duplicate = true;
            if (existing.defaultValue.isEmpty())
                existing.defaultValue = placeholder.defaultValue;
            break;
        }
        if (!duplicate)
            result.append(placeholder);
    }
    return result;
}

QString TemplateEngine::quoteArgument(const QString &value)
{
    bool needsQuoting = false;
    for (const QChar ch : value) {
        if (ch.isSpace() || ch == QLatin1Char('"')) {
            needsQuoting = true;
            break;
        }
    }
    if (!needsQuoting)
        return value;

    QString result = QStringLiteral("\"");
    qsizetype backslashes = 0;
    for (const QChar ch : value) {
        if (ch == QLatin1Char('\\')) {
            ++backslashes;
            continue;
        }
        if (ch == QLatin1Char('"')) {
            result += QString(backslashes * 2 + 1, QLatin1Char('\\'));
            result += ch;
        } else {
            result += QString(backslashes, QLatin1Char('\\'));
            result += ch;
        }
        backslashes = 0;
    }
    result += QString(backslashes * 2, QLatin1Char('\\'));
    result += QLatin1Char('"');
    return result;
}

QString TemplateEngine::expand(const QString &pattern,
                               const QMap<QString, QString> &values,
                               const QSet<QString> &enabledFlags,
                               bool quoteValues)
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
            const QString value = values.contains(name) ? values.value(name) : match.captured(3);
            result += quoteValues ? quoteArgument(value) : value;
        }
        last = match.capturedEnd();
    }
    result += QStringView(pattern).mid(last);
    return result;
}

} // namespace ArgPresets::Internal
