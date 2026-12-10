#include "argpresetsconstants.h"
#include "presetlistmodel.h"
#include "presetpersist.h"
#include "presetsbackend.h"
#include "projectpresets.h"
#include "templateengine.h"
#include "templatestore.h"

#include <QJsonDocument>
#include <QMap>
#include <QSignalSpy>
#include <QTest>

using namespace ArgPresets::Internal;

namespace {

class FakeBackend final : public PresetsBackend
{
public:
    QVariant load() override { return payload; }

    void save(const QString &json, bool writeUserFile) override
    {
        ++saveCount;
        lastJson = json;
        lastWriteUserFile = writeUserFile;
        if (onSave)
            onSave();
    }

    QVariant payload;
    QString lastJson;
    bool lastWriteUserFile = false;
    int saveCount = 0;
    std::function<void()> onSave;
};

class FakeSettings final : public TemplateSettings
{
public:
    QVariant value(const QString &key) const override { return values.value(key); }
    void setValue(const QString &key, const QVariant &value) override
    {
        values.insert(key, value);
        ++setCount;
    }
    bool contains(const QString &key) const override { return values.contains(key); }
    void remove(const QString &key) override { values.remove(key); }
    QVariantList readArray(const QString &key) const override { return arrays.value(key); }

    QMap<QString, QVariant> values;
    QMap<QString, QVariantList> arrays;
    int setCount = 0;
};

const QString kJsonKey = QLatin1String(ArgPresets::Constants::SETTINGS_TEMPLATES_JSON);
const QString kLegacyKey = QLatin1String(ArgPresets::Constants::SETTINGS_TEMPLATES);
const QString kCorruptKey = QLatin1String(ArgPresets::Constants::SETTINGS_TEMPLATES_JSON_CORRUPT);

QStringList rowTexts(const PresetListModel &model)
{
    QStringList texts;
    for (int row = 0; row < model.rowCount(); ++row)
        texts << model.index(row, 0).data(Qt::DisplayRole).toString();
    return texts;
}

} // namespace

class tst_ArgPresets : public QObject
{
    Q_OBJECT

private slots:
    void secretNames_data();
    void secretNames();
    void looksLikeTemplate();
    void parseTextAndDefaults();
    void parseOptionalFlags();
    void parseSecrets();
    void parseEmpty();
    void expandValuesAndDefaults();
    void expandFlags();
    void expandMixed();
    void parseRepeated();
    void expandRepeated();
    void defaultWithEquals();
    void invalidNamesStayLiteral();
    void quoteArgument();
    void quoteArgumentUnix();
    void expandQuoted();
    void expandAlreadyQuoted();
    void expandAlreadyQuotedUnix();

    void jsonRoundTrip();
    void jsonRoundTripEmpty();
    void jsonExportOmitsIds();
    void jsonRoundTripTemplates();
    void loadCanonicalJsonObject();
    void loadPresetsJsonBackup();
    void loadSnippetsKey();
    void presetsJsonEmptyDoesNotFallThrough();
    void skipEmptyNames();
    void fillMissingIds();
    void duplicateIdsAndTrimmedNames();
    void uniquePresetNames();
    void uniqueTemplateNames();
    void importMergeUniqueNamesAndNewIds();
    void selectionIdFor();

    void projectPresetsLoadsLegacyAndCanonical();
    void projectPresetsAddUpdateRemove();
    void projectPresetsRejectsDuplicateNames();
    void projectPresetsUniqueName();
    void projectPresetsMergeImported();
    void projectPresetsSortedByName();
    void projectPresetsChangedAndSave();
    void projectPresetsNoReloadDuringOwnSave();
    void projectPresetsReload();

    void templateStoreLoadsJson();
    void templateStoreLegacyFallback();
    void templateStoreEmptyJsonDoesNotFallThrough();
    void templateStoreCorruptBackupOnce();
    void templateStoreCrud();

    void listModelComboRows();
    void listModelSelectorRows();
    void listModelRowForSelection();
    void listModelResetsOnChange();
    void listModelNullPresets();
};

void tst_ArgPresets::secretNames_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<bool>("secret");

    QTest::newRow("password") << QStringLiteral("password") << true;
    QTest::newRow("api_password") << QStringLiteral("api_password") << true;
    QTest::newRow("Password") << QStringLiteral("Password") << true;
    QTest::newRow("passwd") << QStringLiteral("passwd") << true;
    QTest::newRow("secret") << QStringLiteral("db_secret") << true;
    QTest::newRow("token") << QStringLiteral("api_token") << true;
    QTest::newRow("host") << QStringLiteral("host") << false;
    QTest::newRow("user") << QStringLiteral("user") << false;
    QTest::newRow("empty") << QString() << false;
}

void tst_ArgPresets::secretNames()
{
    QFETCH(QString, name);
    QFETCH(bool, secret);
    QCOMPARE(TemplateEngine::isSecretName(name), secret);
}

void tst_ArgPresets::looksLikeTemplate()
{
    QVERIFY(TemplateEngine::looksLikeTemplate(QStringLiteral("--host {host}")));
    QVERIFY(TemplateEngine::looksLikeTemplate(QStringLiteral("{?--test}")));
    QVERIFY(TemplateEngine::looksLikeTemplate(QStringLiteral("{name=default}")));
    QVERIFY(!TemplateEngine::looksLikeTemplate(QStringLiteral("--host api --test")));
    QVERIFY(!TemplateEngine::looksLikeTemplate(QString()));
}

void tst_ArgPresets::parseTextAndDefaults()
{
    const QList<Placeholder> placeholders
        = TemplateEngine::parse(QStringLiteral("--host {host} --user {user=admin}"));
    QCOMPARE(placeholders.size(), 2);
    QCOMPARE(placeholders.at(0).kind, Placeholder::Kind::Text);
    QCOMPARE(placeholders.at(0).name, QStringLiteral("host"));
    QCOMPARE(placeholders.at(0).defaultValue, QString());
    QVERIFY(!placeholders.at(0).isSecret);
    QCOMPARE(placeholders.at(1).kind, Placeholder::Kind::Text);
    QCOMPARE(placeholders.at(1).name, QStringLiteral("user"));
    QCOMPARE(placeholders.at(1).defaultValue, QStringLiteral("admin"));
}

void tst_ArgPresets::parseOptionalFlags()
{
    const QList<Placeholder> placeholders
        = TemplateEngine::parse(QStringLiteral("{?--test} {?--verbose}"));
    QCOMPARE(placeholders.size(), 2);
    QCOMPARE(placeholders.at(0).kind, Placeholder::Kind::OptionalFlag);
    QCOMPARE(placeholders.at(0).name, QStringLiteral("--test"));
    QCOMPARE(placeholders.at(1).name, QStringLiteral("--verbose"));
}

void tst_ArgPresets::parseSecrets()
{
    const QList<Placeholder> placeholders
        = TemplateEngine::parse(QStringLiteral("--api-password {password} --token {token}"));
    QCOMPARE(placeholders.size(), 2);
    QVERIFY(placeholders.at(0).isSecret);
    QVERIFY(placeholders.at(1).isSecret);
}

void tst_ArgPresets::parseEmpty()
{
    QVERIFY(TemplateEngine::parse(QStringLiteral("--plain args")).isEmpty());
}

void tst_ArgPresets::expandValuesAndDefaults()
{
    const QString pattern = QStringLiteral("--host {host} --user {user=admin}");
    QCOMPARE(TemplateEngine::expand(pattern, {{QStringLiteral("host"), QStringLiteral("api.example")}},
                                    {}),
             QStringLiteral("--host api.example --user admin"));
    QCOMPARE(TemplateEngine::expand(pattern,
                                    {{QStringLiteral("host"), QStringLiteral("api.example")},
                                     {QStringLiteral("user"), QStringLiteral("qa")}},
                                    {}),
             QStringLiteral("--host api.example --user qa"));
}

void tst_ArgPresets::expandFlags()
{
    const QString pattern = QStringLiteral("start {?--test} end");
    QCOMPARE(TemplateEngine::expand(pattern, {}, {QStringLiteral("--test")}),
             QStringLiteral("start --test end"));
    QCOMPARE(TemplateEngine::expand(pattern, {}, {}), QStringLiteral("start  end"));
}

void tst_ArgPresets::expandMixed()
{
    const QString pattern
        = QStringLiteral("--api-host {host} --api-password {password} {?--test}");
    const QString expanded = TemplateEngine::expand(
        pattern,
        {{QStringLiteral("host"), QStringLiteral("api")},
         {QStringLiteral("password"), QStringLiteral("s3cret")}},
        {QStringLiteral("--test")});
    QCOMPARE(expanded, QStringLiteral("--api-host api --api-password s3cret --test"));
}

void tst_ArgPresets::parseRepeated()
{
    QList<Placeholder> placeholders
        = TemplateEngine::parse(QStringLiteral("--a {host=h1} --b {host=h2} {?--x} {user} {?--x}"));
    QCOMPARE(placeholders.size(), 3);
    QCOMPARE(placeholders.at(0).name, QStringLiteral("host"));
    QCOMPARE(placeholders.at(0).defaultValue, QStringLiteral("h1"));
    QCOMPARE(placeholders.at(1).kind, Placeholder::Kind::OptionalFlag);
    QCOMPARE(placeholders.at(1).name, QStringLiteral("--x"));
    QCOMPARE(placeholders.at(2).name, QStringLiteral("user"));

    // A later default fills in when the first occurrence has none.
    placeholders = TemplateEngine::parse(QStringLiteral("{host} {host=h2}"));
    QCOMPARE(placeholders.size(), 1);
    QCOMPARE(placeholders.at(0).defaultValue, QStringLiteral("h2"));
}

void tst_ArgPresets::expandRepeated()
{
    const QString pattern = QStringLiteral("--a {host} --b {host} {?--x} mid {?--x} {u=d} {u=d}");
    QCOMPARE(TemplateEngine::expand(pattern, {{QStringLiteral("host"), QStringLiteral("h")}},
                                    {QStringLiteral("--x")}),
             QStringLiteral("--a h --b h --x mid --x d d"));
    QCOMPARE(TemplateEngine::expand(pattern, {{QStringLiteral("host"), QStringLiteral("h")}}, {}),
             QStringLiteral("--a h --b h  mid  d d"));
}

void tst_ArgPresets::defaultWithEquals()
{
    const QList<Placeholder> placeholders
        = TemplateEngine::parse(QStringLiteral("--url {url=http://x/?a=b&c=d}"));
    QCOMPARE(placeholders.size(), 1);
    QCOMPARE(placeholders.at(0).name, QStringLiteral("url"));
    QCOMPARE(placeholders.at(0).defaultValue, QStringLiteral("http://x/?a=b&c=d"));
    QCOMPARE(TemplateEngine::expand(QStringLiteral("--url {url=a=b}"), {}, {}),
             QStringLiteral("--url a=b"));
}

void tst_ArgPresets::invalidNamesStayLiteral()
{
    const QString pattern = QStringLiteral("{1abc} {a-b} {} {?}");
    QVERIFY(!TemplateEngine::looksLikeTemplate(pattern));
    QVERIFY(TemplateEngine::parse(pattern).isEmpty());
    QCOMPARE(TemplateEngine::expand(pattern, {}, {}), pattern);
    QCOMPARE(TemplateEngine::expand(QStringLiteral("{1abc} {ok}"),
                                    {{QStringLiteral("ok"), QStringLiteral("v")}}, {}),
             QStringLiteral("{1abc} v"));
}

void tst_ArgPresets::quoteArgument()
{
    const auto win = [](const QString &value) {
        return TemplateEngine::quoteArgument(value, TemplateEngine::Quoting::Windows);
    };
    QCOMPARE(win(QString()), QString());
    QCOMPARE(win(QStringLiteral("plain")), QStringLiteral("plain"));
    QCOMPARE(win(QStringLiteral(R"(C:\dir\)")), QStringLiteral(R"(C:\dir\)"));
    QCOMPARE(win(QStringLiteral("a b")), QStringLiteral(R"("a b")"));
    QCOMPARE(win(QStringLiteral(R"(C:\Program Files\x)")), QStringLiteral(R"("C:\Program Files\x")"));
    QCOMPARE(win(QStringLiteral("a\tb")), QStringLiteral("\"a\tb\""));
    QCOMPARE(win(QStringLiteral(R"(say "hi")")), QStringLiteral(R"("say \"hi\"")"));
    QCOMPARE(win(QStringLiteral(R"(x"y)")), QStringLiteral(R"("x\"y")"));
    // Trailing backslashes are doubled so they do not escape the closing quote.
    QCOMPARE(win(QStringLiteral(R"(C:\My Dir\)")), QStringLiteral(R"("C:\My Dir\\")"));
    // Backslashes preceding an embedded quote are doubled, plus one for the quote.
    QCOMPARE(win(QStringLiteral(R"(a\"b)")), QStringLiteral(R"("a\\\"b")"));
    // cmd operators and the ^ escape are quoted; Unix-only specials are not.
    QCOMPARE(win(QStringLiteral("a&b")), QStringLiteral(R"("a&b")"));
    QCOMPARE(win(QStringLiteral("p|w")), QStringLiteral(R"("p|w")"));
    QCOMPARE(win(QStringLiteral("x^y")), QStringLiteral(R"("x^y")"));
    QCOMPARE(win(QStringLiteral("f(1)")), QStringLiteral("\"f(1)\""));
    QCOMPARE(win(QStringLiteral("$HOME")), QStringLiteral("$HOME"));
    QCOMPARE(win(QStringLiteral("it's")), QStringLiteral("it's"));

    QCOMPARE(TemplateEngine::quoteArgument(QStringLiteral("a b"), TemplateEngine::Quoting::None),
             QStringLiteral("a b"));
}

void tst_ArgPresets::quoteArgumentUnix()
{
    const auto quoteUnix = [](const QString &value) {
        return TemplateEngine::quoteArgument(value, TemplateEngine::Quoting::Unix);
    };
    QCOMPARE(quoteUnix(QString()), QString());
    QCOMPARE(quoteUnix(QStringLiteral("plain")), QStringLiteral("plain"));
    QCOMPARE(quoteUnix(QStringLiteral("/usr/bin/x")), QStringLiteral("/usr/bin/x"));
    QCOMPARE(quoteUnix(QStringLiteral("--k=v")), QStringLiteral("--k=v"));
    QCOMPARE(quoteUnix(QStringLiteral("/home/user/my dir")), QStringLiteral("'/home/user/my dir'"));
    QCOMPARE(quoteUnix(QStringLiteral("a\\b")), QStringLiteral("'a\\b'"));
    QCOMPARE(quoteUnix(QStringLiteral("it's")), QStringLiteral("'it'\\''s'"));
    QCOMPARE(quoteUnix(QStringLiteral("say \"hi\"")), QStringLiteral("'say \"hi\"'"));
    QCOMPARE(quoteUnix(QStringLiteral("$HOME")), QStringLiteral("'$HOME'"));
    QCOMPARE(quoteUnix(QStringLiteral("a;b")), QStringLiteral("'a;b'"));
    QCOMPARE(quoteUnix(QStringLiteral("a*b")), QStringLiteral("'a*b'"));
    QCOMPARE(quoteUnix(QStringLiteral("~/x")), QStringLiteral("'~/x'"));
    QCOMPARE(quoteUnix(QStringLiteral("p@ss|w0rd")), QStringLiteral("'p@ss|w0rd'"));
    // Trailing backslash needs no special handling inside single quotes.
    QCOMPARE(quoteUnix(QStringLiteral("C:\\My Dir\\")), QStringLiteral("'C:\\My Dir\\'"));
}

void tst_ArgPresets::expandQuoted()
{
    const QString pattern = QStringLiteral("--p {path} --n {name=my app} --e {empty} {?--f}");
    const QMap<QString, QString> values{{QStringLiteral("path"), QStringLiteral(R"(C:\Program Files\x)")},
                                        {QStringLiteral("empty"), QString()}};
    QCOMPARE(TemplateEngine::expand(pattern, values, {QStringLiteral("--f")},
                                    TemplateEngine::Quoting::Windows),
             QStringLiteral(R"(--p "C:\Program Files\x" --n "my app" --e  --f)"));
    QCOMPARE(TemplateEngine::expand(pattern, values, {QStringLiteral("--f")},
                                    TemplateEngine::Quoting::Unix),
             QStringLiteral("--p 'C:\\Program Files\\x' --n 'my app' --e  --f"));
    QCOMPARE(TemplateEngine::expand(pattern, values, {QStringLiteral("--f")}),
             QStringLiteral(R"(--p C:\Program Files\x --n my app --e  --f)"));
}

void tst_ArgPresets::expandAlreadyQuoted()
{
    const QMap<QString, QString> values{{QStringLiteral("path"), QStringLiteral(R"(C:\Program Files\x)")},
                                        {QStringLiteral("dir"), QStringLiteral(R"(C:\My Dir\)")},
                                        {QStringLiteral("msg"), QStringLiteral(R"(say "hi")")},
                                        {QStringLiteral("a"), QStringLiteral("one two")},
                                        {QStringLiteral("b"), QStringLiteral("three")}};
    const auto expand = [&values](const QString &pattern) {
        return TemplateEngine::expand(pattern, values, {}, TemplateEngine::Quoting::Windows);
    };

    // The pattern's own quotes are kept and not doubled.
    QCOMPARE(expand(QStringLiteral(R"(--p "{path}")")),
             QStringLiteral(R"(--p "C:\Program Files\x")"));
    QCOMPARE(expand(QStringLiteral(R"(--p="{path}")")),
             QStringLiteral(R"(--p="C:\Program Files\x")"));
    // Inside quotes, embedded quotes are still escaped.
    QCOMPARE(expand(QStringLiteral(R"(--m "{msg}")")), QStringLiteral(R"(--m "say \"hi\"")"));
    // Trailing backslashes are doubled only right before the closing quote.
    QCOMPARE(expand(QStringLiteral(R"("{dir}")")), QStringLiteral(R"("C:\My Dir\\")"));
    QCOMPARE(expand(QStringLiteral(R"("{dir}sub")")), QStringLiteral(R"("C:\My Dir\sub")"));
    // Several placeholders in one quoted string.
    QCOMPARE(expand(QStringLiteral(R"("{a} {b}" {a})")),
             QStringLiteral(R"("one two three" "one two")"));
    // Quoting state resets after the closing quote; escaped quotes do not toggle it.
    QCOMPARE(expand(QStringLiteral(R"("x" {a})")), QStringLiteral(R"("x" "one two")"));
    QCOMPARE(expand(QStringLiteral(R"(\"{a})")), QStringLiteral(R"(\""one two")"));
}

void tst_ArgPresets::expandAlreadyQuotedUnix()
{
    const QMap<QString, QString> values{{QStringLiteral("path"), QStringLiteral("/home/u/my dir")},
                                        {QStringLiteral("msg"), QStringLiteral(R"(say "hi" $USER `id` \n)")},
                                        {QStringLiteral("q"), QStringLiteral("it's")},
                                        {QStringLiteral("a"), QStringLiteral("one two")}};
    const auto expand = [&values](const QString &pattern) {
        return TemplateEngine::expand(pattern, values, {}, TemplateEngine::Quoting::Unix);
    };

    QCOMPARE(expand(QStringLiteral(R"(--p "{path}")")), QStringLiteral(R"(--p "/home/u/my dir")"));
    QCOMPARE(expand(QStringLiteral("--p '{path}'")), QStringLiteral("--p '/home/u/my dir'"));
    // Inside "...": \ " $ and ` are escaped, nothing else.
    QCOMPARE(expand(QStringLiteral(R"(--m "{msg}")")),
             QStringLiteral(R"(--m "say \"hi\" \$USER \`id\` \\n")"));
    // Inside '...': only ' needs the '\'' sequence.
    QCOMPARE(expand(QStringLiteral("--q '{q}'")), QStringLiteral("--q 'it'\\''s'"));
    QCOMPARE(expand(QStringLiteral("--q \"{q}\"")), QStringLiteral("--q \"it's\""));
    // An apostrophe inside "..." does not open single quotes; \" does not close "...".
    QCOMPARE(expand(QStringLiteral("\"it's {a}\" {a}")),
             QStringLiteral("\"it's one two\" 'one two'"));
    QCOMPARE(expand(QStringLiteral("\"a\\\" {a}\"")), QStringLiteral("\"a\\\" one two\""));
    // An escaped quote outside quotes is literal.
    QCOMPARE(expand(QStringLiteral("\\'{a}")), QStringLiteral("\\''one two'"));
}

void tst_ArgPresets::jsonRoundTrip()
{
    const QList<Preset> original{
        {QStringLiteral("id-1"), QStringLiteral("prod"), QStringLiteral("--api-host api")},
        {QStringLiteral("id-2"), QStringLiteral("test"), QStringLiteral("--test")},
    };
    const QString json = presetsToJsonString(original);
    QVERIFY(json.startsWith(QLatin1Char('[')));
    QVERIFY(!json.contains(QLatin1Char('\n')));
    const QList<Preset> loaded = presetsFromNamedSettings(json);
    QCOMPARE(loaded, original);
    QCOMPARE(presetsToJsonString(loaded), json);

    const QList<Preset> fromBytes = presetsFromNamedSettings(json.toUtf8());
    QCOMPARE(fromBytes, original);
}

void tst_ArgPresets::jsonRoundTripEmpty()
{
    const QString json = presetsToJsonString({});
    QCOMPARE(json, QStringLiteral("[]"));
    QVERIFY(presetsFromNamedSettings(json).isEmpty());
    QVERIFY(presetsFromNamedSettings(QVariant()).isEmpty());
}

void tst_ArgPresets::jsonExportOmitsIds()
{
    const QList<Preset> original{
        {QStringLiteral("id-1"), QStringLiteral("prod"), QStringLiteral("--api-host api")},
        {QStringLiteral("id-2"), QStringLiteral("test"), QStringLiteral("--test")},
    };
    const QString json = presetsToJsonString(original, true, false);
    QVERIFY(json.contains(QStringLiteral("\"name\"")));
    QVERIFY(json.contains(QStringLiteral("\"arguments\"")));
    QVERIFY(!json.contains(QStringLiteral("\"id\"")));
    QVERIFY(json.contains(QLatin1Char('\n')));

    // Project persist still includes ids by default.
    const QString persisted = presetsToJsonString(original);
    QVERIFY(persisted.contains(QStringLiteral("\"id\"")));
    QCOMPARE(presetsFromNamedSettings(persisted), original);

    // Import-shaped file (no ids) still parses; missing ids are filled for the
    // in-memory Preset, then discarded by mergeImportedPresets in the UI path.
    const QList<Preset> loaded = presetsFromNamedSettings(json);
    QCOMPARE(loaded.size(), 2);
    QCOMPARE(loaded.at(0).name, QStringLiteral("prod"));
    QCOMPARE(loaded.at(0).arguments, QStringLiteral("--api-host api"));
    QVERIFY(!loaded.at(0).id.isEmpty());
    QVERIFY(loaded.at(0).id != QStringLiteral("id-1"));
}

void tst_ArgPresets::jsonRoundTripTemplates()
{
    const QList<ArgTemplate> original{
        {QStringLiteral("t-1"), QStringLiteral("api"),
         QStringLiteral("--host {host} {?--test}")},
    };
    const QString json = templatesToJsonString(original);
    QVERIFY(json.startsWith(QLatin1Char('[')));
    QCOMPARE(templatesFromJsonString(json), original);
    QCOMPARE(templatesToJsonString(templatesFromJsonString(json)), json);
}

void tst_ArgPresets::loadCanonicalJsonObject()
{
    const QString json
        = QStringLiteral(R"({"presets":[{"id":"a","name":"prod","arguments":"--x"}]})");
    const QList<Preset> loaded = presetsFromNamedSettings(json);
    QCOMPARE(loaded.size(), 1);
    QCOMPARE(loaded.at(0).id, QStringLiteral("a"));
    QCOMPARE(loaded.at(0).name, QStringLiteral("prod"));
    QCOMPARE(loaded.at(0).arguments, QStringLiteral("--x"));
}

void tst_ArgPresets::loadPresetsJsonBackup()
{
    QVariantMap map;
    map.insert(QStringLiteral("presetsJson"),
               QStringLiteral(R"([{"id":"b","name":"backup","arguments":"--from-json"}])"));
    map.insert(QStringLiteral("snippets"),
               QVariantList{QVariantMap{{QStringLiteral("id"), QStringLiteral("old")},
                                        {QStringLiteral("name"), QStringLiteral("legacy")},
                                        {QStringLiteral("arguments"), QStringLiteral("--old")}}});
    const QList<Preset> loaded = presetsFromNamedSettings(map);
    QCOMPARE(loaded.size(), 1);
    QCOMPARE(loaded.at(0).name, QStringLiteral("backup"));
    QCOMPARE(loaded.at(0).arguments, QStringLiteral("--from-json"));
}

void tst_ArgPresets::loadSnippetsKey()
{
    QVariantMap map;
    map.insert(QStringLiteral("snippets"),
               QVariantList{QVariantMap{{QStringLiteral("id"), QStringLiteral("s1")},
                                        {QStringLiteral("name"), QStringLiteral("legacy")},
                                        {QStringLiteral("arguments"), QStringLiteral("--old")}}});
    const QList<Preset> loaded = presetsFromNamedSettings(map);
    QCOMPARE(loaded.size(), 1);
    QCOMPARE(loaded.at(0).id, QStringLiteral("s1"));
    QCOMPARE(loaded.at(0).name, QStringLiteral("legacy"));
    QCOMPARE(loaded.at(0).arguments, QStringLiteral("--old"));
}

void tst_ArgPresets::presetsJsonEmptyDoesNotFallThrough()
{
    QVariantMap map;
    map.insert(QStringLiteral("presetsJson"), QStringLiteral("[]"));
    map.insert(QStringLiteral("snippets"),
               QVariantList{QVariantMap{{QStringLiteral("id"), QStringLiteral("s1")},
                                        {QStringLiteral("name"), QStringLiteral("legacy")},
                                        {QStringLiteral("arguments"), QStringLiteral("--old")}}});
    QVERIFY(presetsFromNamedSettings(map).isEmpty());
}

void tst_ArgPresets::skipEmptyNames()
{
    const QString json
        = QStringLiteral(R"([{"id":"a","name":"keep","arguments":"--a"},{"id":"b","name":"","arguments":"--skip"}])");
    const QList<Preset> loaded = presetsFromNamedSettings(json);
    QCOMPARE(loaded.size(), 1);
    QCOMPARE(loaded.at(0).id, QStringLiteral("a"));
}

void tst_ArgPresets::fillMissingIds()
{
    const QString json = QStringLiteral(R"([{"name":"anon","arguments":"--x"}])");
    const QList<Preset> loaded = presetsFromNamedSettings(json);
    QCOMPARE(loaded.size(), 1);
    QVERIFY(!loaded.at(0).id.isEmpty());
    QCOMPARE(loaded.at(0).name, QStringLiteral("anon"));
}

void tst_ArgPresets::duplicateIdsAndTrimmedNames()
{
    const QString json = QStringLiteral(
        R"([{"id":"a","name":"  prod  ","arguments":"--a"},)"
        R"({"id":"a","name":"qa","arguments":"--b"},)"
        R"({"id":"c","name":"   ","arguments":"--skip"}])");
    const QList<Preset> loaded = presetsFromNamedSettings(json);
    QCOMPARE(loaded.size(), 2);
    QCOMPARE(loaded.at(0).id, QStringLiteral("a"));
    QCOMPARE(loaded.at(0).name, QStringLiteral("prod"));
    QVERIFY(!loaded.at(1).id.isEmpty());
    QVERIFY(loaded.at(1).id != QStringLiteral("a"));
    QCOMPARE(loaded.at(1).name, QStringLiteral("qa"));

    const QVariantList templates{
        QVariantMap{{QStringLiteral("id"), QStringLiteral("t")},
                    {QStringLiteral("name"), QStringLiteral(" api ")},
                    {QStringLiteral("pattern"), QStringLiteral("{host}")}},
        QVariantMap{{QStringLiteral("id"), QStringLiteral("t")},
                    {QStringLiteral("name"), QStringLiteral("db")},
                    {QStringLiteral("pattern"), QStringLiteral("{db}")}},
    };
    const QList<ArgTemplate> loadedTemplates = templatesFromVariant(templates);
    QCOMPARE(loadedTemplates.size(), 2);
    QCOMPARE(loadedTemplates.at(0).name, QStringLiteral("api"));
    QCOMPARE(loadedTemplates.at(0).id, QStringLiteral("t"));
    QVERIFY(loadedTemplates.at(1).id != QStringLiteral("t"));
}

void tst_ArgPresets::uniquePresetNames()
{
    const QList<Preset> presets{
        {QStringLiteral("id-1"), QStringLiteral("Prod"), QStringLiteral("--a")},
        {QStringLiteral("id-2"), QStringLiteral("test"), QStringLiteral("--b")},
    };
    QVERIFY(isNameTaken(QStringLiteral("prod"), {}, presets));
    QVERIFY(isNameTaken(QStringLiteral(" Prod "), {}, presets));
    QVERIFY(isNameTaken(QStringLiteral("TEST"), {}, presets));
    QVERIFY(!isNameTaken(QStringLiteral("prod"), QStringLiteral("id-1"), presets));
    QVERIFY(!isNameTaken(QStringLiteral("other"), {}, presets));
    QVERIFY(!isNameTaken(QString(), {}, presets));
    QVERIFY(!isNameTaken(QStringLiteral("  "), {}, presets));

    QCOMPARE(uniqueItemName(QStringLiteral("other"), presets), QStringLiteral("other"));
    QCOMPARE(uniqueItemName(QStringLiteral("prod"), presets), QStringLiteral("prod (2)"));
    QCOMPARE(uniqueItemName(QStringLiteral("Prod"), presets), QStringLiteral("Prod (2)"));
    QCOMPARE(uniqueItemName(QString(), presets), QString());

    QList<Preset> withCopy = presets;
    withCopy.append({QStringLiteral("id-3"), QStringLiteral("prod (2)"), QStringLiteral("--c")});
    QCOMPARE(uniqueItemName(QStringLiteral("prod"), withCopy), QStringLiteral("prod (3)"));
}

void tst_ArgPresets::uniqueTemplateNames()
{
    const QList<ArgTemplate> templates{
        {QStringLiteral("t-1"), QStringLiteral("API"), QStringLiteral("{host}")},
    };
    QVERIFY(isNameTaken(QStringLiteral("api"), {}, templates));
    QVERIFY(!isNameTaken(QStringLiteral("api"), QStringLiteral("t-1"), templates));
    QVERIFY(!isNameTaken(QStringLiteral("other"), {}, templates));
}

void tst_ArgPresets::importMergeUniqueNamesAndNewIds()
{
    // PresetStore::mergeImportedPresets needs ProjectExplorer; this is the
    // unique-name + new-id merge it persists. Store merge itself stays untested.
    const QList<Preset> existing{
        {QStringLiteral("keep-id"), QStringLiteral("prod"), QStringLiteral("--old")},
    };
    const QList<Preset> incoming{
        {QStringLiteral("file-id-1"), QStringLiteral("prod"), QStringLiteral("--imported")},
        {QStringLiteral("file-id-2"), QStringLiteral("qa"), QStringLiteral("--qa")},
        {QStringLiteral("file-id-3"), QString(), QStringLiteral("--skip")},
        {QStringLiteral("file-id-4"), QStringLiteral("prod"), QStringLiteral("--second")},
    };

    const QList<Preset> added = presetsPreparedForImport(existing, incoming);
    QCOMPARE(added.size(), 3);
    QCOMPARE(added.at(0).name, QStringLiteral("prod (2)"));
    QCOMPARE(added.at(0).arguments, QStringLiteral("--imported"));
    QVERIFY(!added.at(0).id.isEmpty());
    QVERIFY(added.at(0).id != QStringLiteral("file-id-1"));
    QVERIFY(added.at(0).id != QStringLiteral("keep-id"));
    QCOMPARE(added.at(1).name, QStringLiteral("qa"));
    QCOMPARE(added.at(1).arguments, QStringLiteral("--qa"));
    QVERIFY(added.at(1).id != QStringLiteral("file-id-2"));
    QCOMPARE(added.at(2).name, QStringLiteral("prod (3)"));
    QCOMPARE(added.at(2).arguments, QStringLiteral("--second"));
    QVERIFY(added.at(0).id != added.at(1).id);
    QVERIFY(added.at(1).id != added.at(2).id);
}

void tst_ArgPresets::selectionIdFor()
{
    const QList<Preset> presets{
        {QStringLiteral("a"), QStringLiteral("alpha"), QStringLiteral("--x")},
        {QStringLiteral("b"), QStringLiteral("beta"), QStringLiteral("--x")},
        {QStringLiteral("empty"), QStringLiteral("blank"), QString()},
    };

    using ArgPresets::Internal::PresetListModel;

    // (custom)/None when nothing was selected and args are empty.
    QCOMPARE(PresetListModel::selectionIdFor(presets, {}, {}), QString());
    // Empty-args named preset must not steal unless it was already selected.
    QCOMPARE(PresetListModel::selectionIdFor(presets, {}, QString()), QString());
    QCOMPARE(PresetListModel::selectionIdFor(presets, QStringLiteral("a"), {}), QString());
    QCOMPARE(PresetListModel::selectionIdFor(presets, QStringLiteral("empty"), {}),
             QStringLiteral("empty"));

    // First match when coming from (custom).
    QCOMPARE(PresetListModel::selectionIdFor(presets, {}, QStringLiteral("--x")),
             QStringLiteral("a"));
    // Keep the previously selected id when duplicate args match an earlier preset.
    QCOMPARE(PresetListModel::selectionIdFor(presets, QStringLiteral("b"), QStringLiteral("--x")),
             QStringLiteral("b"));
    // Vanished named selection stays on (custom)/None even if args still match.
    QCOMPARE(PresetListModel::selectionIdFor(presets, QStringLiteral("gone"), QStringLiteral("--x")),
             QString());
    // Named still present but args no longer match: pick first remaining match.
    QCOMPARE(PresetListModel::selectionIdFor(presets, QStringLiteral("empty"), QStringLiteral("--x")),
             QStringLiteral("a"));
    QCOMPARE(PresetListModel::selectionIdFor(presets, QStringLiteral("a"), QStringLiteral("--other")),
             QString());
}

void tst_ArgPresets::projectPresetsLoadsLegacyAndCanonical()
{
    {
        FakeBackend backend;
        backend.payload = QStringLiteral(
            "[{\"id\":\"a\",\"name\":\"alpha\",\"arguments\":\"--x\"}]");
        ProjectPresets presets(&backend);
        QCOMPARE(presets.presets().size(), 1);
        QCOMPARE(presets.presetById(QStringLiteral("a")).name, QStringLiteral("alpha"));
        QCOMPARE(backend.saveCount, 0);
    }
    {
        FakeBackend backend;
        backend.payload = presetsToJsonString(
            {{QStringLiteral("b"), QStringLiteral("beta"), QStringLiteral("--y")}});
        ProjectPresets presets(&backend);
        QCOMPARE(presets.presets().size(), 1);
        QCOMPARE(presets.presets().at(0).arguments, QStringLiteral("--y"));
    }
    {
        FakeBackend backend;
        ProjectPresets presets(&backend);
        QVERIFY(presets.presets().isEmpty());
        QVERIFY(presets.presetById(QStringLiteral("none")).isNull());
    }
}

void tst_ArgPresets::projectPresetsAddUpdateRemove()
{
    FakeBackend backend;
    ProjectPresets presets(&backend);

    const QString id = presets.add(QStringLiteral("  prod  "), QStringLiteral("--a  --b"));
    QVERIFY(!id.isEmpty());
    QCOMPARE(presets.presetById(id).name, QStringLiteral("prod"));
    QCOMPARE(presets.presetById(id).arguments, QStringLiteral("--a  --b"));

    QVERIFY(presets.update(id, QStringLiteral("prod2"), QStringLiteral("--c")));
    QCOMPARE(presets.presetById(id).name, QStringLiteral("prod2"));
    QCOMPARE(presets.presetById(id).arguments, QStringLiteral("--c"));
    QVERIFY(!presets.update(QStringLiteral("missing"), QStringLiteral("x"), QString()));

    QVERIFY(!presets.remove(QStringLiteral("missing")));
    QVERIFY(presets.remove(id));
    QVERIFY(presets.presets().isEmpty());
    QVERIFY(presets.presetById(id).isNull());
}

void tst_ArgPresets::projectPresetsRejectsDuplicateNames()
{
    FakeBackend backend;
    ProjectPresets presets(&backend);

    const QString first = presets.add(QStringLiteral("Dev"), QStringLiteral("--d"));
    QVERIFY(!first.isEmpty());
    QVERIFY(presets.add(QStringLiteral("dev"), QStringLiteral("--x")).isEmpty());
    QVERIFY(presets.add(QStringLiteral("   "), QStringLiteral("--x")).isEmpty());
    QVERIFY(presets.add(QString(), QStringLiteral("--x")).isEmpty());
    QCOMPARE(presets.presets().size(), 1);

    const QString second = presets.add(QStringLiteral("QA"), QString());
    QVERIFY(!second.isEmpty());
    QVERIFY(!presets.update(second, QStringLiteral("dev"), QString()));
    QVERIFY(presets.update(second, QStringLiteral("QA"), QStringLiteral("--q")));
    QVERIFY(presets.isNameTaken(QStringLiteral("DEV")));
    QVERIFY(!presets.isNameTaken(QStringLiteral("DEV"), first));
}

void tst_ArgPresets::projectPresetsUniqueName()
{
    FakeBackend backend;
    ProjectPresets presets(&backend);

    QCOMPARE(presets.uniqueName(QStringLiteral("prod")), QStringLiteral("prod"));
    presets.add(QStringLiteral("prod"), QString());
    QCOMPARE(presets.uniqueName(QStringLiteral("prod")), QStringLiteral("prod (2)"));
    presets.add(QStringLiteral("prod (2)"), QString());
    QCOMPARE(presets.uniqueName(QStringLiteral("prod")), QStringLiteral("prod (3)"));
}

void tst_ArgPresets::projectPresetsMergeImported()
{
    FakeBackend backend;
    ProjectPresets presets(&backend);
    const QString existing = presets.add(QStringLiteral("prod"), QStringLiteral("--old"));
    backend.saveCount = 0;
    QSignalSpy spy(&presets, &ProjectPresets::changed);

    const QList<Preset> incoming{
        {QStringLiteral("file-1"), QStringLiteral("prod"), QStringLiteral("--imported")},
        {QStringLiteral("file-2"), QStringLiteral("qa"), QStringLiteral("--qa")},
        {QStringLiteral("file-3"), QString(), QStringLiteral("--skip")},
    };
    QCOMPARE(presets.mergeImported(incoming), 2);
    QCOMPARE(spy.size(), 1);
    QCOMPARE(backend.saveCount, 1);
    QVERIFY(backend.lastWriteUserFile);

    const QList<Preset> all = presets.presets();
    QCOMPARE(all.size(), 3);
    QCOMPARE(all.at(0).id, existing);
    QCOMPARE(all.at(1).name, QStringLiteral("prod (2)"));
    QCOMPARE(all.at(2).name, QStringLiteral("qa"));
    for (const Preset &preset : all) {
        QVERIFY(preset.id != QStringLiteral("file-1"));
        QVERIFY(preset.id != QStringLiteral("file-2"));
    }

    QCOMPARE(presets.mergeImported({}), 0);
    QCOMPARE(presets.mergeImported({{QStringLiteral("x"), QString(), QStringLiteral("--s")}}), 0);
    QCOMPARE(spy.size(), 1);
    QCOMPARE(backend.saveCount, 1);
}

void tst_ArgPresets::projectPresetsSortedByName()
{
    FakeBackend backend;
    ProjectPresets presets(&backend);
    presets.add(QStringLiteral("beta"), QString());
    presets.add(QStringLiteral("Alpha"), QString());
    presets.add(QStringLiteral("charlie"), QString());

    QStringList sorted;
    for (const Preset &preset : presets.sortedByName())
        sorted << preset.name;
    QCOMPARE(sorted, (QStringList{QStringLiteral("Alpha"),
                                  QStringLiteral("beta"),
                                  QStringLiteral("charlie")}));

    // Storage order is untouched.
    QCOMPARE(presets.presets().at(0).name, QStringLiteral("beta"));
}

void tst_ArgPresets::projectPresetsChangedAndSave()
{
    FakeBackend backend;
    ProjectPresets presets(&backend);
    QSignalSpy spy(&presets, &ProjectPresets::changed);

    const QString id = presets.add(QStringLiteral("a"), QStringLiteral("--a"));
    QCOMPARE(spy.size(), 1);
    QCOMPARE(backend.saveCount, 1);
    QVERIFY(backend.lastWriteUserFile);
    QCOMPARE(presetsFromNamedSettings(backend.lastJson).size(), 1);

    presets.update(id, QStringLiteral("a2"), QStringLiteral("--a2"));
    QCOMPARE(spy.size(), 2);
    QCOMPARE(backend.saveCount, 2);
    QVERIFY(backend.lastWriteUserFile);

    // Rejected mutations neither save nor emit.
    presets.add(QStringLiteral("a2"), QString());
    presets.update(id, QString(), QString());
    presets.remove(QStringLiteral("missing"));
    QCOMPARE(spy.size(), 2);
    QCOMPARE(backend.saveCount, 2);

    presets.remove(id);
    QCOMPARE(spy.size(), 3);
    QCOMPARE(backend.saveCount, 3);
    QVERIFY(backend.lastWriteUserFile);
    QVERIFY(presetsFromNamedSettings(backend.lastJson).isEmpty());

    // aboutToSaveSettings path: save without flushing the user file.
    presets.save(false);
    QCOMPARE(backend.saveCount, 4);
    QVERIFY(!backend.lastWriteUserFile);
    QCOMPARE(spy.size(), 3);
}

void tst_ArgPresets::projectPresetsNoReloadDuringOwnSave()
{
    FakeBackend backend;
    ProjectPresets presets(&backend);
    QSignalSpy spy(&presets, &ProjectPresets::changed);

    // Project::saveSettings emits settingsLoaded back to us while saving.
    int reloadsDuringSave = 0;
    backend.onSave = [&] {
        presets.reload();
        ++reloadsDuringSave;
    };
    backend.payload = QStringLiteral("[]");

    presets.add(QStringLiteral("keep"), QStringLiteral("--k"));
    QCOMPARE(reloadsDuringSave, 1);
    QCOMPARE(presets.presets().size(), 1);
    QCOMPARE(spy.size(), 1);
}

void tst_ArgPresets::projectPresetsReload()
{
    FakeBackend backend;
    ProjectPresets presets(&backend);
    presets.add(QStringLiteral("old"), QString());
    QSignalSpy spy(&presets, &ProjectPresets::changed);

    backend.payload = presetsToJsonString(
        {{QStringLiteral("n1"), QStringLiteral("new"), QStringLiteral("--n")}});
    backend.saveCount = 0;
    presets.reload();
    QCOMPARE(spy.size(), 1);
    QCOMPARE(backend.saveCount, 0);
    QCOMPARE(presets.presets().size(), 1);
    QCOMPARE(presets.presets().at(0).name, QStringLiteral("new"));
}

void tst_ArgPresets::templateStoreLoadsJson()
{
    FakeSettings settings;
    settings.values.insert(kJsonKey,
                           templatesToJsonString({{QStringLiteral("t1"),
                                                   QStringLiteral("host"),
                                                   QStringLiteral("--host {host}")}}));
    TemplateStore store(&settings);
    QCOMPARE(store.templates().size(), 1);
    QCOMPARE(store.templateById(QStringLiteral("t1")).pattern, QStringLiteral("--host {host}"));
    QVERIFY(store.templateById(QStringLiteral("none")).isNull());
    QCOMPARE(settings.setCount, 0);
}

void tst_ArgPresets::templateStoreLegacyFallback()
{
    {
        FakeSettings settings;
        settings.arrays.insert(kLegacyKey,
                               {QVariantMap{{QStringLiteral("id"), QStringLiteral("l1")},
                                            {QStringLiteral("name"), QStringLiteral("legacy")},
                                            {QStringLiteral("pattern"), QStringLiteral("--l {x}")}},
                                QVariantMap{{QStringLiteral("id"), QString()},
                                            {QStringLiteral("name"), QStringLiteral("noid")},
                                            {QStringLiteral("pattern"), QStringLiteral("--n")}},
                                QVariantMap{{QStringLiteral("id"), QStringLiteral("l3")},
                                            {QStringLiteral("name"), QString()},
                                            {QStringLiteral("pattern"), QStringLiteral("--skip")}}});
        TemplateStore store(&settings);
        QCOMPARE(store.templates().size(), 2);
        QCOMPARE(store.templates().at(0).name, QStringLiteral("legacy"));
        QVERIFY(!store.templates().at(1).id.isEmpty());

        // Saving migrates to TemplatesJson and drops the legacy key.
        settings.values.insert(kLegacyKey, QStringLiteral("old"));
        store.save();
        QVERIFY(settings.values.contains(kJsonKey));
        QVERIFY(!settings.values.contains(kLegacyKey));
        QVERIFY(!settings.values.contains(kCorruptKey));
    }
    {
        // Legacy value stored as a plain variant list instead of a QSettings array.
        FakeSettings settings;
        settings.values.insert(kLegacyKey,
                               QVariantList{QVariantMap{{QStringLiteral("id"), QStringLiteral("v1")},
                                                        {QStringLiteral("name"), QStringLiteral("var")},
                                                        {QStringLiteral("pattern"),
                                                         QStringLiteral("--v")}}});
        TemplateStore store(&settings);
        QCOMPARE(store.templates().size(), 1);
        QCOMPARE(store.templates().at(0).id, QStringLiteral("v1"));
    }
}

void tst_ArgPresets::templateStoreEmptyJsonDoesNotFallThrough()
{
    FakeSettings settings;
    settings.values.insert(kJsonKey, QStringLiteral("[]"));
    settings.arrays.insert(kLegacyKey,
                           {QVariantMap{{QStringLiteral("id"), QStringLiteral("l1")},
                                        {QStringLiteral("name"), QStringLiteral("legacy")},
                                        {QStringLiteral("pattern"), QStringLiteral("--l")}}});
    TemplateStore store(&settings);
    QVERIFY(store.templates().isEmpty());
}

void tst_ArgPresets::templateStoreCorruptBackupOnce()
{
    FakeSettings settings;
    const QString corrupt = QStringLiteral("{not json");
    settings.values.insert(kJsonKey, corrupt);
    TemplateStore store(&settings);
    QVERIFY(store.templates().isEmpty());
    // Nothing is written until the first save.
    QCOMPARE(settings.setCount, 0);
    QCOMPARE(settings.values.value(kJsonKey).toString(), corrupt);
    QVERIFY(!settings.values.contains(kCorruptKey));

    QVERIFY(!store.add(QStringLiteral("t"), QStringLiteral("--t")).isEmpty());
    QCOMPARE(settings.values.value(kCorruptKey).toString(), corrupt);
    QCOMPARE(templatesFromJsonString(settings.values.value(kJsonKey).toString()).size(), 1);

    // A later save does not touch the backup again.
    settings.values.insert(kCorruptKey, QStringLiteral("manual"));
    store.add(QStringLiteral("u"), QStringLiteral("--u"));
    QCOMPARE(settings.values.value(kCorruptKey).toString(), QStringLiteral("manual"));

    // An existing backup from an earlier session is never overwritten.
    FakeSettings second;
    second.values.insert(kJsonKey, QStringLiteral("garbage"));
    second.values.insert(kCorruptKey, QStringLiteral("first backup"));
    TemplateStore secondStore(&second);
    secondStore.add(QStringLiteral("t"), QStringLiteral("--t"));
    QCOMPARE(second.values.value(kCorruptKey).toString(), QStringLiteral("first backup"));

    // A valid non-array JSON counts as corrupt too.
    FakeSettings third;
    third.values.insert(kJsonKey, QStringLiteral("{\"a\":1}"));
    TemplateStore thirdStore(&third);
    thirdStore.save();
    QCOMPARE(third.values.value(kCorruptKey).toString(), QStringLiteral("{\"a\":1}"));
}

void tst_ArgPresets::templateStoreCrud()
{
    FakeSettings settings;
    TemplateStore store(&settings);
    QSignalSpy spy(&store, &TemplateStore::changed);

    const QString id = store.add(QStringLiteral(" host "), QStringLiteral("--host {h}"));
    QVERIFY(!id.isEmpty());
    QCOMPARE(spy.size(), 1);
    QCOMPARE(store.templateById(id).name, QStringLiteral("host"));
    QCOMPARE(templatesFromJsonString(settings.values.value(kJsonKey).toString()).size(), 1);

    QVERIFY(store.add(QStringLiteral("HOST"), QStringLiteral("--x")).isEmpty());
    QVERIFY(store.add(QStringLiteral("other"), QStringLiteral("  ")).isEmpty());
    QVERIFY(store.add(QString(), QStringLiteral("--x")).isEmpty());
    QCOMPARE(spy.size(), 1);

    QVERIFY(store.update(id, QStringLiteral("host2"), QStringLiteral("--h {h}")));
    QCOMPARE(spy.size(), 2);
    QCOMPARE(store.templateById(id).pattern, QStringLiteral("--h {h}"));
    QVERIFY(!store.update(id, QStringLiteral("host2"), QString()));
    QVERIFY(!store.update(QStringLiteral("missing"), QStringLiteral("x"), QStringLiteral("--x")));
    QCOMPARE(spy.size(), 2);

    const QString other = store.add(QStringLiteral("other"), QStringLiteral("--o"));
    QVERIFY(!store.update(other, QStringLiteral("HOST2"), QStringLiteral("--o")));
    QVERIFY(store.isNameTaken(QStringLiteral("host2")));
    QVERIFY(!store.isNameTaken(QStringLiteral("host2"), id));

    QVERIFY(!store.remove(QStringLiteral("missing")));
    QVERIFY(store.remove(id));
    QCOMPARE(store.templates().size(), 1);
    QCOMPARE(spy.size(), 4);
    QCOMPARE(templatesFromJsonString(settings.values.value(kJsonKey).toString()).size(), 1);

    // A fresh store over the same settings sees the saved templates.
    TemplateStore reloaded(&settings);
    QCOMPARE(reloaded.templates().size(), 1);
    QCOMPARE(reloaded.templates().at(0).name, QStringLiteral("other"));
}

void tst_ArgPresets::listModelComboRows()
{
    FakeBackend backend;
    ProjectPresets presets(&backend);
    PresetListModel model(PresetListModel::Mode::Combo);
    model.setPresets(&presets);

    QCOMPARE(rowTexts(model), QStringList{QStringLiteral("(custom)")});
    const QModelIndex custom = model.index(0, 0);
    QCOMPARE(custom.data(Qt::ToolTipRole).toString(), QStringLiteral("Leave arguments unchanged"));
    QCOMPARE(custom.data(PresetListModel::RowKindRole).toInt(),
             int(PresetListModel::RowKind::Custom));
    QVERIFY(custom.data(PresetListModel::PresetIdRole).toString().isEmpty());

    const QString beta = presets.add(QStringLiteral("beta"), QStringLiteral("--b"));
    const QString alpha = presets.add(QStringLiteral("Alpha"), QStringLiteral("--a"));
    QCOMPARE(rowTexts(model),
             (QStringList{QStringLiteral("(custom)"), QStringLiteral("Alpha"), QStringLiteral("beta")}));
    // (custom) is shown even with presets; there is no None row in combo mode.
    const QModelIndex first = model.index(1, 0);
    QCOMPARE(first.data(PresetListModel::PresetIdRole).toString(), alpha);
    QCOMPARE(first.data(PresetListModel::RowKindRole).toInt(),
             int(PresetListModel::RowKind::Preset));
    QCOMPARE(first.data(PresetListModel::ArgumentsRole).toString(), QStringLiteral("--a"));
    QCOMPARE(first.data(Qt::ToolTipRole).toString(), QStringLiteral("--a"));
    QCOMPARE(model.index(2, 0).data(PresetListModel::PresetIdRole).toString(), beta);
}

void tst_ArgPresets::listModelSelectorRows()
{
    FakeBackend backend;
    ProjectPresets presets(&backend);
    PresetListModel model(PresetListModel::Mode::Selector);
    model.setPresets(&presets);

    // No presets: None, then (custom).
    QCOMPARE(rowTexts(model), (QStringList{QStringLiteral("None"), QStringLiteral("(custom)")}));
    QCOMPARE(model.index(0, 0).data(Qt::ToolTipRole).toString(), QStringLiteral("No arguments"));
    QCOMPARE(model.index(0, 0).data(PresetListModel::RowKindRole).toInt(),
             int(PresetListModel::RowKind::None));
    QCOMPARE(model.index(1, 0).data(Qt::ToolTipRole).toString(),
             QStringLiteral("Leave arguments unchanged"));
    QCOMPARE(model.index(1, 0).data(PresetListModel::RowKindRole).toInt(),
             int(PresetListModel::RowKind::Custom));

    // With presets (custom) disappears.
    presets.add(QStringLiteral("zeta"), QStringLiteral("--z"));
    presets.add(QStringLiteral("alpha"), QStringLiteral("--a"));
    QCOMPARE(rowTexts(model),
             (QStringList{QStringLiteral("None"), QStringLiteral("alpha"), QStringLiteral("zeta")}));
    QCOMPARE(model.index(2, 0).data(Qt::ToolTipRole).toString(), QStringLiteral("--z"));
    QCOMPARE(model.index(1, 0).data(PresetListModel::RowKindRole).toInt(),
             int(PresetListModel::RowKind::Preset));
}

void tst_ArgPresets::listModelRowForSelection()
{
    FakeBackend backend;
    ProjectPresets presets(&backend);
    const QString a = presets.add(QStringLiteral("alpha"), QStringLiteral("--x"));
    const QString b = presets.add(QStringLiteral("beta"), QStringLiteral("--x"));
    const QString empty = presets.add(QStringLiteral("blank"), QString());

    PresetListModel combo(PresetListModel::Mode::Combo);
    combo.setPresets(&presets);
    PresetListModel selector(PresetListModel::Mode::Selector);
    selector.setPresets(&presets);

    // Rows: [0] custom/None, [1] alpha, [2] beta, [3] blank.
    for (const PresetListModel *model : {&combo, &selector}) {
        QCOMPARE(model->rowForId(a), 1);
        QCOMPARE(model->rowForId(b), 2);
        QCOMPARE(model->rowForId(empty), 3);
        QCOMPARE(model->rowForId(QString()), -1);
        QCOMPARE(model->rowForId(QStringLiteral("gone")), -1);

        // First match from (custom).
        QCOMPARE(model->rowForSelection({}, QStringLiteral("--x")), 1);
        // Previous still matches: keep it over an earlier duplicate.
        QCOMPARE(model->rowForSelection(b, QStringLiteral("--x")), 2);
        // Vanished previous: back to the first row.
        QCOMPARE(model->rowForSelection(QStringLiteral("gone"), QStringLiteral("--x")), 0);
        // Empty arguments do not pick a named preset...
        QCOMPARE(model->rowForSelection({}, QString()), 0);
        QCOMPARE(model->rowForSelection(a, QString()), 0);
        // ...unless that preset was already selected.
        QCOMPARE(model->rowForSelection(empty, QString()), 3);
        // No match at all.
        QCOMPARE(model->rowForSelection({}, QStringLiteral("--none")), 0);
        QCOMPARE(model->rowForSelection(a, QStringLiteral("--none")), 0);
    }
}

void tst_ArgPresets::listModelResetsOnChange()
{
    FakeBackend backend;
    ProjectPresets presets(&backend);
    FakeBackend otherBackend;
    ProjectPresets other(&otherBackend);

    PresetListModel model(PresetListModel::Mode::Combo);
    model.setPresets(&presets);
    QSignalSpy resets(&model, &QAbstractItemModel::modelReset);

    presets.add(QStringLiteral("one"), QString());
    QCOMPARE(resets.size(), 1);
    QCOMPARE(model.rowCount(), 2);

    // Other projects do not reset this model.
    other.add(QStringLiteral("elsewhere"), QString());
    QCOMPARE(resets.size(), 1);
    QCOMPARE(model.rowCount(), 2);

    // Rebinding resets once and detaches from the old object.
    model.setPresets(&other);
    QCOMPARE(resets.size(), 2);
    QCOMPARE(rowTexts(model), (QStringList{QStringLiteral("(custom)"), QStringLiteral("elsewhere")}));
    presets.add(QStringLiteral("two"), QString());
    QCOMPARE(resets.size(), 2);

    // Same pointer again is a no-op.
    model.setPresets(&other);
    QCOMPARE(resets.size(), 2);

    // Reload from the backend resets too.
    otherBackend.payload = QStringLiteral("[]");
    other.reload();
    QCOMPARE(resets.size(), 3);
    QCOMPARE(model.rowCount(), 1);
}

void tst_ArgPresets::listModelNullPresets()
{
    PresetListModel combo(PresetListModel::Mode::Combo);
    QCOMPARE(rowTexts(combo), QStringList{QStringLiteral("(custom)")});
    QCOMPARE(combo.rowForSelection({}, QStringLiteral("--x")), 0);

    PresetListModel selector(PresetListModel::Mode::Selector);
    QCOMPARE(rowTexts(selector), (QStringList{QStringLiteral("None"), QStringLiteral("(custom)")}));
    QCOMPARE(selector.rowForSelection(QStringLiteral("a"), QStringLiteral("--x")), 0);

    // The presets object may die before the model.
    auto *backend = new FakeBackend;
    auto *presets = new ProjectPresets(backend);
    presets->add(QStringLiteral("gone"), QString());
    selector.setPresets(presets);
    QCOMPARE(selector.rowCount(), 2);
    delete presets;
    delete backend;
    QCOMPARE(selector.presets(), nullptr);
    selector.setPresets(nullptr);
    QCOMPARE(rowTexts(selector), (QStringList{QStringLiteral("None"), QStringLiteral("(custom)")}));
}

QTEST_GUILESS_MAIN(tst_ArgPresets)

#include "tst_argpresets.moc"
