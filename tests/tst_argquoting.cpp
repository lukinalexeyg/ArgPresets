// Feeds TemplateEngine output to Qt Creator's own argument splitter
// (Utils::ProcessArgs::splitArgs) and checks that every placeholder value comes
// back as exactly the argument that was typed, for Windows and Unix rules.

#include "templateengine.h"

#include <utils/commandline.h>

#include <QtTest>

using namespace ArgPresets::Internal;
using namespace Utils;

Q_DECLARE_METATYPE(Utils::OsType)
Q_DECLARE_METATYPE(ArgPresets::Internal::TemplateEngine::Quoting)

class tst_ArgQuoting : public QObject
{
    Q_OBJECT

private slots:
    void roundTrip_data();
    void roundTrip();
    void plainValuesStayUnquoted();
};

static QStringList sampleValues()
{
    return {
        QStringLiteral("plain"),
        QString(),
        QStringLiteral("C:\\Program Files\\x"),
        QStringLiteral("/home/u/my dir"),
        QStringLiteral("C:\\My Dir\\"),
        QStringLiteral("a\\b"),
        QStringLiteral("say \"hi\""),
        QStringLiteral("a\\\"b"),
        QStringLiteral("it's"),
        QStringLiteral("it's me"),
        QStringLiteral("$HOME"),
        QStringLiteral("$(id)"),
        QStringLiteral("`id`"),
        QStringLiteral("a;b"),
        QStringLiteral("a&b"),
        QStringLiteral("p@ss|w0rd"),
        QStringLiteral("x^y"),
        QStringLiteral("f(1)"),
        QStringLiteral("a<b>c"),
        QStringLiteral("a*b"),
        QStringLiteral("?"),
        QStringLiteral("[x]"),
        QStringLiteral("{a}"),
        QStringLiteral("~/x"),
        QStringLiteral("#tag"),
        QStringLiteral("a!b"),
        QStringLiteral("--k=v w"),
        QStringLiteral("tab\there"),
        QStringLiteral("\\\\server\\share\\"),
        QStringLiteral("'quoted'"),
        QStringLiteral("\"dq\""),
        QString(u"\u00fc\u00f1\u00ed c\u00f6d\u00e9"),
    };
}

void tst_ArgQuoting::roundTrip_data()
{
    QTest::addColumn<OsType>("osType");
    QTest::addColumn<TemplateEngine::Quoting>("quoting");
    QTest::addColumn<QString>("pattern");
    QTest::addColumn<QString>("value");
    QTest::addColumn<QStringList>("expected");

    // Each pattern yields "--p" plus one argument (or one "--p=..." argument);
    // "[{v}]" checks a placeholder in the middle of a quoted string.
    const QStringList common{QStringLiteral("--p {v}"),
                             QStringLiteral("--p \"{v}\""),
                             QStringLiteral("--p=\"{v}\""),
                             QStringLiteral("--p \"[{v}]\"")};
    const QStringList unixOnly{QStringLiteral("--p '{v}'")};

    const QStringList values = sampleValues();
    for (const auto &[osType, quoting, osName] :
         {std::tuple{OsTypeWindows, TemplateEngine::Quoting::Windows, "windows"},
          std::tuple{OsTypeLinux, TemplateEngine::Quoting::Unix, "unix"}}) {
        QStringList patterns = common;
        if (osType != OsTypeWindows)
            patterns += unixOnly;
        for (const QString &pattern : std::as_const(patterns)) {
            for (qsizetype i = 0; i < values.size(); ++i) {
                const QString &value = values.at(i);
                // An empty unquoted value legitimately produces no argument.
                if (value.isEmpty() && pattern == QLatin1String("--p {v}"))
                    continue;
                const QString inner = pattern.contains(QLatin1Char('['))
                                          ? QLatin1Char('[') + value + QLatin1Char(']')
                                          : value;
                const QStringList expected = pattern.startsWith(QLatin1String("--p="))
                                                 ? QStringList{QStringLiteral("--p=") + inner}
                                                 : QStringList{QStringLiteral("--p"), inner};
                const QByteArray name = QByteArray(osName) + " | " + pattern.toUtf8()
                                        + " | #" + QByteArray::number(i) + ' ' + value.toUtf8();
                QTest::newRow(name.constData()) << osType << quoting << pattern << value << expected;
            }
        }
    }
}

void tst_ArgQuoting::roundTrip()
{
    QFETCH(OsType, osType);
    QFETCH(TemplateEngine::Quoting, quoting);
    QFETCH(QString, pattern);
    QFETCH(QString, value);
    QFETCH(QStringList, expected);

    const QString line = TemplateEngine::expand(pattern, {{QStringLiteral("v"), value}}, {}, quoting);
    ProcessArgs::SplitError err = ProcessArgs::SplitOk;
    const QStringList args = ProcessArgs::splitArgs(line, osType, true, &err);
    if (err != ProcessArgs::SplitOk || args != expected)
        qInfo().noquote() << "line:" << line;
    QCOMPARE(err, ProcessArgs::SplitOk);
    QCOMPARE(args, expected);
}

void tst_ArgQuoting::plainValuesStayUnquoted()
{
    // Values neither shell would touch are inserted as typed.
    for (const QString &value : {QStringLiteral("plain"), QStringLiteral("/usr/bin/x"),
                                 QStringLiteral("--k=v"), QStringLiteral("a,b.c@d")}) {
        QCOMPARE(TemplateEngine::quoteArgument(value, TemplateEngine::Quoting::Windows), value);
        QCOMPARE(TemplateEngine::quoteArgument(value, TemplateEngine::Quoting::Unix), value);
    }
}

QTEST_GUILESS_MAIN(tst_ArgQuoting)

#include "tst_argquoting.moc"
