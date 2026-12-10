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

namespace {

enum class QuoteState { None, Double, Single };

// Windows: whitespace and '"' split or end the argument; & | < > ( ) are cmd
// operators and an unquoted ^ is cmd's escape character.
bool needsWindowsQuoting(const QString &value)
{
    for (const QChar ch : value) {
        if (ch.isSpace() || QStringView(u"\"&|<>()^").contains(ch))
            return true;
    }
    return false;
}

// Unix: whitespace, quotes, backslash and shell syntax (variables, globs,
// operators, ~ and # at word start) would be interpreted by the shell.
bool needsUnixQuoting(const QString &value)
{
    for (const QChar ch : value) {
        if (ch.isSpace() || QStringView(u"'\"\\$`;&|<>()*?[]{}~#!").contains(ch))
            return true;
    }
    return false;
}

QString unixSingleQuoted(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

// Inside "..." a POSIX shell still interprets \ " $ and `.
QString escapeForUnixDoubleQuotes(const QString &value)
{
    QString result;
    result.reserve(value.size());
    for (const QChar ch : value) {
        if (QStringView(u"\\\"$`").contains(ch))
            result += QLatin1Char('\\');
        result += ch;
    }
    return result;
}

// Windows: only '"' quotes; a quote preceded by an odd number of backslashes is literal.
QuoteState windowsStateAfter(QStringView text, QuoteState state)
{
    qsizetype backslashes = 0;
    for (const QChar ch : text) {
        if (ch == QLatin1Char('\\')) {
            ++backslashes;
            continue;
        }
        if (ch == QLatin1Char('"') && backslashes % 2 == 0)
            state = state == QuoteState::Double ? QuoteState::None : QuoteState::Double;
        backslashes = 0;
    }
    return state;
}

// POSIX shell: '...' is literal up to the next '; in "..." and unquoted text
// a backslash escapes the next character.
QuoteState unixStateAfter(QStringView text, QuoteState state)
{
    bool escaped = false;
    for (const QChar ch : text) {
        if (escaped) {
            escaped = false;
            continue;
        }
        switch (state) {
        case QuoteState::Single:
            if (ch == QLatin1Char('\''))
                state = QuoteState::None;
            break;
        case QuoteState::Double:
            if (ch == QLatin1Char('\\'))
                escaped = true;
            else if (ch == QLatin1Char('"'))
                state = QuoteState::None;
            break;
        case QuoteState::None:
            if (ch == QLatin1Char('\\'))
                escaped = true;
            else if (ch == QLatin1Char('\''))
                state = QuoteState::Single;
            else if (ch == QLatin1Char('"'))
                state = QuoteState::Double;
            break;
        }
    }
    return state;
}

} // namespace

// Body of a double-quoted argument: '"' becomes \" and the backslashes before it
// are doubled. Trailing backslashes are doubled only when a closing quote follows.
static QString escapeForDoubleQuotes(const QString &value, bool closingQuoteFollows)
{
    QString result;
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
    result += QString(closingQuoteFollows ? backslashes * 2 : backslashes, QLatin1Char('\\'));
    return result;
}

QString TemplateEngine::quoteArgument(const QString &value, Quoting quoting)
{
    switch (quoting) {
    case Quoting::None:
        return value;
    case Quoting::Windows:
        if (!needsWindowsQuoting(value))
            return value;
        return QLatin1Char('"') + escapeForDoubleQuotes(value, true) + QLatin1Char('"');
    case Quoting::Unix:
        return needsUnixQuoting(value) ? unixSingleQuoted(value) : value;
    }
    return value;
}

// A value placed where the pattern already opened quotes: escape it for those
// quotes instead of adding new ones.
static QString valueInsideQuotes(const QString &value,
                                 TemplateEngine::Quoting quoting,
                                 QuoteState state,
                                 bool closingQuoteFollows)
{
    if (quoting == TemplateEngine::Quoting::Windows)
        return escapeForDoubleQuotes(value, closingQuoteFollows);
    if (state == QuoteState::Single) {
        QString escaped = value;
        return escaped.replace(QLatin1Char('\''), QStringLiteral("'\\''"));
    }
    return escapeForUnixDoubleQuotes(value);
}

QString TemplateEngine::expand(const QString &pattern,
                               const QMap<QString, QString> &values,
                               const QSet<QString> &enabledFlags,
                               Quoting quoting)
{
    QString result;
    int last = 0;
    QuoteState state = QuoteState::None;
    QRegularExpressionMatchIterator it = placeholderRx().globalMatch(pattern);
    while (it.hasNext()) {
        const QRegularExpressionMatch match = it.next();
        const QStringView literal = QStringView(pattern).mid(last, match.capturedStart() - last);
        result += literal;
        if (quoting == Quoting::Windows)
            state = windowsStateAfter(literal, state);
        else if (quoting == Quoting::Unix)
            state = unixStateAfter(literal, state);
        if (!match.captured(1).isEmpty()) {
            const QString flag = match.captured(1);
            if (enabledFlags.contains(flag))
                result += flag;
        } else {
            const QString name = match.captured(2);
            const QString value = values.contains(name) ? values.value(name) : match.captured(3);
            if (state == QuoteState::None) {
                result += quoteArgument(value, quoting);
            } else {
                const bool closingQuoteFollows = match.capturedEnd() < pattern.size()
                                                 && pattern.at(match.capturedEnd()) == QLatin1Char('"');
                result += valueInsideQuotes(value, quoting, state, closingQuoteFollows);
            }
        }
        last = match.capturedEnd();
    }
    result += QStringView(pattern).mid(last);
    return result;
}

} // namespace ArgPresets::Internal
