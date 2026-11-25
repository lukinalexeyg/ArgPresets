#include "presetpersist.h"
#include "presetcontroller.h"
#include "templateengine.h"

#include <QTest>

using namespace ArgPresets::Internal;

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
    void uniquePresetNames();
    void uniqueTemplateNames();
    void importMergeUniqueNamesAndNewIds();
    void selectionIdFor();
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

    using ArgPresets::Internal::PresetController;

    // (custom)/None when nothing was selected and args are empty.
    QCOMPARE(PresetController::selectionIdFor(presets, {}, {}), QString());
    // Empty-args named preset must not steal unless it was already selected.
    QCOMPARE(PresetController::selectionIdFor(presets, {}, QString()), QString());
    QCOMPARE(PresetController::selectionIdFor(presets, QStringLiteral("a"), {}), QString());
    QCOMPARE(PresetController::selectionIdFor(presets, QStringLiteral("empty"), {}),
             QStringLiteral("empty"));

    // First match when coming from (custom).
    QCOMPARE(PresetController::selectionIdFor(presets, {}, QStringLiteral("--x")),
             QStringLiteral("a"));
    // Keep the previously selected id when duplicate args match an earlier preset.
    QCOMPARE(PresetController::selectionIdFor(presets, QStringLiteral("b"), QStringLiteral("--x")),
             QStringLiteral("b"));
    // Vanished named selection stays on (custom)/None even if args still match.
    QCOMPARE(PresetController::selectionIdFor(presets, QStringLiteral("gone"), QStringLiteral("--x")),
             QString());
    // Named still present but args no longer match: pick first remaining match.
    QCOMPARE(PresetController::selectionIdFor(presets, QStringLiteral("empty"), QStringLiteral("--x")),
             QStringLiteral("a"));
    QCOMPARE(PresetController::selectionIdFor(presets, QStringLiteral("a"), QStringLiteral("--other")),
             QString());
}

QTEST_APPLESS_MAIN(tst_ArgPresets)

#include "tst_argpresets.moc"
