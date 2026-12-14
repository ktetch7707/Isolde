#include "app/AppArtwork.h"
#include "app/AppCatalog.h"
#include "app/AppRegistry.h"
#include "app/FdroidProvider.h"
#include "home/ComponentSchema.h"
#include "home/HomeLayout.h"
#include "input/InputManager.h"
#include "sessions/SessionManager.h"
#include "settings/AmbientSettings.h"
#include "settings/AudioSettings.h"
#include "settings/DisplaySettings.h"
#include "settings/ProfileManager.h"
#include "settings/RemoteSettings.h"
#include "settings/SetupState.h"
#include "sources/SourceManager.h"
#include "theme/ArtPackCatalog.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>
#include <QSet>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>
#include <algorithm>

class CountingStoreProvider final : public StoreProvider
{
  public:
    QString identity = "fdroid";
    int searches = 0;
    int pages = 0;
    int cancellations = 0;
    mutable int artifacts = 0;
    QString lastQuery;
    QStringList requestedUpdates;
    int updateChecks = 0;
    QVariantList updates;
    QString
    providerId() const override
    {
        return identity;
    }
    QString
    providerName() const override
    {
        return "Test repository";
    }
    bool
    isOnline() const override
    {
        return true;
    }
    QVariantList
    search(const QString& query) override
    {
        lastQuery = query;
        ++searches;
        return {QVariantMap{{"id", "test-app"},
                            {"storeId", "test-app"},
                            {"type", "android"},
                            {"storeType", "android"},
                            {"name", "Test app"}}};
    }
    void
    requestPage(int direction) override
    {
        pages += direction;
    }
    void
    cancel() override
    {
        ++cancellations;
    }
    bool
    hasNextPage() const override
    {
        return true;
    }
    void
    publishLate()
    {
        emit resultsChanged();
    }
    void
    requestUpdates(const QStringList& packages) override
    {
        requestedUpdates = packages;
        ++updateChecks;
    }
    QVariantList
    updateResults() const override
    {
        return updates;
    }
    void
    publishUpdates()
    {
        emit updatesChanged();
    }
    QUrl
    artifactUrl(const QString&) const override
    {
        ++artifacts;
        return QUrl("https://example.invalid/app.apk");
    }
    QByteArray
    artifactHash(const QString&) const override
    {
        return {};
    }
    QString
    provenanceText(const QString&) const override
    {
        return "test";
    }
};

class IsoldeTests final : public QObject
{
    Q_OBJECT

  private slots:
    // Fresh Home can only pin apps already present in the packaged registry.
    void defaultHomeAppTilesResolveOnFreshInstall()
    {
        AppRegistry registry;
        QVERIFY(registry.load(QFINDTESTDATA("../config/apps.json")));
        QFile layout(QFINDTESTDATA("../config/default-home-layout.json"));
        QVERIFY(layout.open(QIODevice::ReadOnly));
        const auto components = QJsonDocument::fromJson(layout.readAll()).object().value("components").toArray();
        QVERIFY(!components.isEmpty());
        for (const auto& value : components)
        {
            const auto component = value.toObject();
            QVERIFY(component.value("id") != "add-media");
            for (const auto& action : component.value("actions").toArray())
                QVERIFY(action.toObject().value("type") != "settings" || action.toObject().value("section").toInt() != 9);
            QVERIFY(component.value("categoryId") != "inputs");
            if (component.value("kind").toString() != "app")
                continue;
            const auto id = component.value("appId").toString();
            QVERIFY2(registry.find(id), qPrintable(id));
        }
    }

    void
    allAppsProjectionContainsOnlyRegisteredLaunchables()
    {
        QCoreApplication::setApplicationVersion("0.0.1.2");
        QTemporaryDir temp;
        AppRegistry registry;
        QVERIFY(registry.load(QFINDTESTDATA("../config/apps.json")));
        AppCatalog catalog(&registry);
        QVERIFY2(catalog.load(QFINDTESTDATA("../config/catalog.json"),
                              temp.filePath("catalog-state.json"),
                              temp.filePath("installed")),
                 qPrintable(catalog.errorString()));
        const auto galleryPresentation = catalog.galleryPresentation();
        QCOMPARE(galleryPresentation.value("sort").toString(), QString("name"));
        QVERIFY(galleryPresentation.value("filterEnabled").toBool());
        QVERIFY(galleryPresentation.value("favoritesEnabled").toBool());
        auto gallery = catalog.galleryEntries();
        QSet<QString> ids;
        for (const auto& value : gallery)
        {
            const auto app = value.toMap();
            const auto id = app.value("id").toString();
            QVERIFY(!id.isEmpty());
            QVERIFY(!ids.contains(id));
            ids.insert(id);
            QVERIFY(app.value("installed").toBool());
            QVERIFY(app.value("registered").toBool());
            QVERIFY((QStringList{"web", "desktop", "android"}.contains(app.value("type").toString())));
        }
        QVERIFY(ids.contains("youtube"));
        QVERIFY(!ids.contains("settings"));
        QVERIFY(!ids.contains("app-store"));
        QVERIFY(!ids.contains("movies"));
        for (const auto& value : catalog.allEntries())
        {
            const auto entry = value.toMap();
            if (!entry.value("installed").toBool())
                QVERIFY(!ids.contains(entry.value("id").toString()));
        }
        QVERIFY(registry.removeApp("youtube"));
        gallery = catalog.galleryEntries();
        QVERIFY(std::none_of(gallery.cbegin(),
                             gallery.cend(),
                             [](const QVariant& value)
                             {
                                 return value.toMap().value("id").toString() == "youtube";
                             }));
    }

    void
    fdroidBrowsingStaysOfflineUntilOptInAndDropsLateResults()
    {
        FdroidProvider live;
        QVERIFY(live.results().isEmpty());
        QVERIFY(live.status().isEmpty());
        QVERIFY(!live.hasNextPage());
        QVERIFY(live.artifactUrl("unknown").isEmpty());
        AppRegistry registry;
        AppCatalog catalog(&registry);
        CountingStoreProvider provider;
        catalog.setStoreProvider(&provider);
        catalog.searchStore("newpipe");
        catalog.changeStorePage(1);
        QCOMPARE(provider.searches, 0);
        QCOMPARE(provider.pages, 0);
        QVERIFY(!catalog.hasNextStorePage());
        catalog.setOnlineStoreSearch(true);
        QCOMPARE(provider.searches, 1);
        QCOMPARE(provider.lastQuery, QString("newpipe"));
        QVERIFY(catalog.hasNextStorePage());
        catalog.changeStorePage(1);
        QCOMPARE(provider.pages, 1);
        QCOMPARE(catalog.allEntries().size(), 1);
        catalog.setOnlineStoreSearch(false);
        QCOMPARE(provider.cancellations, 1);
        provider.publishLate();
        catalog.changeStorePage(1);
        QVERIFY(catalog.providerResults().isEmpty());
        QVERIFY(catalog.allEntries().isEmpty());
        QCOMPARE(provider.pages, 1);
        QVERIFY(!catalog.hasNextStorePage());
    }

    void
    storeProviderMayDisappearWhenErrorClears()
    {
        AppRegistry registry;
        AppCatalog catalog(&registry);
        auto* provider = new CountingStoreProvider;
        catalog.setStoreProvider(provider);
        catalog.searchStore(QString(129, 'x'));
        const auto connection = connect(&catalog, &AppCatalog::errorStringChanged, &catalog, [&] {
            if (catalog.errorString().isEmpty())
            {
                delete provider;
                provider = nullptr;
            }
        });
        catalog.setOnlineStoreSearch(true);
        QVERIFY(!provider);
        QVERIFY(!catalog.storeProvider());
        disconnect(connection);
    }

    void
    downloadedAndroidManifestPersistsAndRejectsTampering()
    {
        QCoreApplication::setApplicationVersion("0.0.1.2");
        QTemporaryDir temp;
        AppRegistry registry;
        AppCatalog catalog(&registry);
        const auto state = temp.filePath("state.json"), packages = temp.filePath("packages");
        QVERIFY(catalog.load(QFINDTESTDATA("../config/catalog.json"), state, packages));
        const QString package = "com.goodtoolapps.zeus";
        const auto id =
            "fdroid-" + QString::fromLatin1(
                            QCryptographicHash::hash(package.toUtf8(), QCryptographicHash::Sha256).toHex().left(24));
        QJsonObject manifest{{"schemaVersion", 1},
                             {"kind", "fdroid"},
                             {"id", id},
                             {"packageName", package},
                             {"name", "Demo"},
                             {"version", "1234567890"},
                             {"sha256", QString(64, 'a')},
                             {"provenance", "Verified test repository"}};
        AppCatalog::Entry entry;
        QVERIFY(catalog.customEntry(manifest, &entry));
        QCOMPARE(entry.core.app.launchConfiguration.value("storeVersion").toString(), QString("1234567890"));
        for (const auto& key : QStringList{"id", "packageName", "version", "sha256"})
        {
            auto invalid = manifest;
            invalid[key] = "../unsafe";
            QVERIFY(!catalog.customEntry(invalid, &entry));
        }
        const auto directory = packages + "/" + id + "/1234567890";
        QVERIFY(QDir().mkpath(directory));
        QFile file(directory + "/manifest.json");
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write(QJsonDocument(manifest).toJson());
        file.close();
        QFile activation(state);
        QVERIFY(activation.open(QIODevice::WriteOnly));
        activation.write(QJsonDocument(QJsonObject{{"installed", QJsonArray{id}},
                                                   {"customPackages", QJsonObject{{id, "1234567890"}}}})
                             .toJson());
        activation.close();
        AppRegistry restoredRegistry;
        AppCatalog restored(&restoredRegistry);
        QVERIFY2(restored.load(QFINDTESTDATA("../config/catalog.json"), state, packages),
                 qPrintable(restored.errorString()));
        QVERIFY(restored.isInstalled(id));
        QVERIFY(restoredRegistry.find(id));
        QCOMPARE(restoredRegistry.find(id)->type, QString("android"));
        QCOMPARE(restored.browserApps().size(), 1);
        QVERIFY(restored.defaultBrowser().isEmpty());
        QVERIFY(!restored.setDefaultBrowser("not-installed"));
        QVERIFY(restored.setDefaultBrowser(id));
        // Subscription changes are profile-local, atomic, and suppress late offers.
        CountingStoreProvider provider;
        restored.setStoreProvider(&provider);
        QVERIFY(!restored.checkForUpdates());
        QCOMPARE(provider.updateChecks, 0);
        QVERIFY(restored.setUpdatesEnabled(id, false));
        AppRegistry preferencesRegistry;
        AppCatalog preferences(&preferencesRegistry);
        QVERIFY(preferences.load(QFINDTESTDATA("../config/catalog.json"), state, packages));
        QCOMPARE(preferences.defaultBrowser(), id);
        QVERIFY(preferences.m_updatesDisabled.contains(id));
        QFile before(state);
        QVERIFY(before.open(QIODevice::ReadOnly));
        const auto original = before.readAll();
        before.close();
        const auto blocked = temp.filePath("state-is-a-directory");
        QVERIFY(QDir().mkpath(blocked));
        preferences.m_statePath = blocked;
        QVERIFY(!preferences.setDefaultBrowser({}));
        QCOMPARE(preferences.defaultBrowser(), id);
        QVERIFY(!preferences.setUpdatesEnabled(id, true));
        QVERIFY(preferences.m_updatesDisabled.contains(id));
        QVERIFY(before.open(QIODevice::ReadOnly));
        QCOMPARE(before.readAll(), original);
        before.close();
        preferences.m_statePath = state;
        QVERIFY(restored.setUpdatesEnabled(id, true));
        restored.setOnlineStoreSearch(true);
        QVERIFY(restored.checkForUpdates());
        QCOMPARE(provider.requestedUpdates, QStringList{package});
        provider.updates = {QVariantMap{{"packageName", package},
                                        {"versionCode", "1234567891"},
                                        {"version", "new"},
                                        {"compatible", true},
                                        {"metadataVerified", true}}};
        provider.publishUpdates();
        QVERIFY(restored.m_availableUpdates.contains(id));
        QVERIFY(restored.setUpdatesEnabled(id, false));
        provider.publishUpdates();
        QVERIFY(!restored.m_availableUpdates.contains(id));
        QVERIFY(!restored.checkForUpdates());
        QCOMPARE(provider.updateChecks, 1);
        // Failed update activation preserves the exact prior version and registry identity.
        auto newer = manifest;
        newer["version"] = "1234567891";
        AppCatalog::Entry update;
        QVERIFY(restored.customEntry(newer, &update));
        restored.m_statePath = blocked;
        QSignalSpy registryChanges(&restoredRegistry, &AppRegistry::appsChanged);
        QVERIFY(!restored.commitUpdate(update));
        QCOMPARE(restored.findEntry(id)->core.version, QString("1234567890"));
        QCOMPARE(restoredRegistry.find(id)->launchConfiguration.value("storeVersion").toString(),
                 QString("1234567890"));
        QCOMPARE(restoredRegistry.apps().size(), 1);
        QVERIFY(registryChanges.size() >= 2);
    }
    void
    customWebAppsPersistAndRejectUnsafeInput()
    {
        QCoreApplication::setApplicationVersion("0.0.1.2");
        QTemporaryDir temp;
        const auto state = temp.filePath("state.json"), packages = temp.filePath("packages");
        AppRegistry registry;
        AppCatalog catalog(&registry);
        QVERIFY(catalog.load(QFINDTESTDATA("../config/catalog.json"), state, packages));
        for (const auto& url : QStringList{
                 "javascript:alert(1)", "file:///etc/passwd", "http://example.org", "https://user:secret@example.org"})
            QVERIFY(catalog.addWebApp("Example", url, "embedded").isEmpty());
        QVERIFY(catalog.addWebApp("Example", "https://example.org", "shell").isEmpty());
        const auto id = catalog.addWebApp("Example", "https://example.org/", "embedded");
        QVERIFY(!id.isEmpty());
        QVERIFY(catalog.isInstalled(id));
        QCOMPARE(catalog.addWebApp("Example", "https://example.org/", "embedded"), id);
        QCOMPARE(registry.find(id)->type, QString("web"));
        AppRegistry restoredRegistry;
        AppCatalog restored(&restoredRegistry);
        QVERIFY2(restored.load(QFINDTESTDATA("../config/catalog.json"), state, packages),
                 qPrintable(restored.errorString()));
        QVERIFY(restored.isInstalled(id));
        QCOMPARE(restoredRegistry.find(id)->launchConfiguration.value("url").toString(),
                 QString("https://example.org/"));
        QVERIFY(restored.uninstall(id));
        AppRegistry removedRegistry;
        AppCatalog removed(&removedRegistry);
        QVERIFY(removed.load(QFINDTESTDATA("../config/catalog.json"), state, packages));
        QVERIFY(!removed.isInstalled(id));
        const auto chrome = catalog.addWebApp("Remote site", "https://example.net/", "chromium");
        QVERIFY(!chrome.isEmpty());
        QCOMPARE(registry.find(chrome)->type, QString("desktop"));
        QCOMPARE(registry.find(chrome)->launchConfiguration.value("desktopId").toString(), QString("google-chrome"));
        const auto blocked = temp.filePath("not-a-state-file");
        QDir().mkpath(blocked);
        AppRegistry failedRegistry;
        AppCatalog failed(&failedRegistry);
        QVERIFY(failed.load(QFINDTESTDATA("../config/catalog.json"), blocked, temp.filePath("failed-packages")));
        QVERIFY(failed.addWebApp("Failure", "https://example.edu/", "embedded").isEmpty());
        QVERIFY(failedRegistry.apps().isEmpty());
    }
    void
    storeActivationFailureRemovesOnlyNewPackages()
    {
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        const auto blocked = temp.filePath("activation");
        QVERIFY(QDir().mkpath(blocked));
        const auto packages = temp.filePath("packages"), manifest = packages + "/plex/1.0.0/manifest.json";
        AppRegistry registry;
        AppCatalog catalog(&registry);
        QVERIFY(catalog.load(QFINDTESTDATA("../config/catalog.json"), blocked, packages));
        QVERIFY(!catalog.install("plex"));
        QVERIFY(!catalog.isInstalled("plex"));
        QVERIFY(!registry.find("plex"));
        QVERIFY(!QFile::exists(manifest));
        QVERIFY(QFileInfo(blocked).isDir());
        // An already staged package belongs to the previous state/retry; never
        // delete it merely because a new activation write was refused.
        QVERIFY(QDir().mkpath(QFileInfo(manifest).absolutePath()));
        QVERIFY(QFile::copy(QFINDTESTDATA("../config/packages/plex/manifest.json"), manifest));
        QFile previous(manifest);
        QVERIFY(previous.open(QIODevice::ReadOnly));
        const auto bytes = previous.readAll();
        previous.close();
        QVERIFY(!catalog.install("plex"));
        QVERIFY(!registry.find("plex"));
        QVERIFY(previous.open(QIODevice::ReadOnly));
        QCOMPARE(previous.readAll(), bytes);
        previous.close();
        QVERIFY(QDir(blocked).removeRecursively());
        QVERIFY2(catalog.install("plex"), qPrintable(catalog.errorString()));
        QVERIFY(catalog.isInstalled("plex"));
        QVERIFY(registry.find("plex"));
        QVERIFY(previous.open(QIODevice::ReadOnly));
        QCOMPARE(previous.readAll(), bytes);
    }
    void
    androidPresentationIsTypedAtomicAndProfileLocal()
    {
        QCoreApplication::setApplicationVersion("0.0.1.2");
        QTemporaryDir temp;
        QVERIFY(temp.isValid());
        AppRegistry aRegistry, bRegistry;
        AppCatalog a(&aRegistry), b(&bRegistry);
        const auto source = QFINDTESTDATA("../config/catalog.json"), aState = temp.filePath("a/state.json");
        QVERIFY(a.load(source, aState, temp.filePath("a/packages")));
        QVERIFY(b.load(source, temp.filePath("b/state.json"), temp.filePath("b/packages")));
        QCOMPARE(a.androidContainment(), QString("fullscreen"));
        QVERIFY(a.setAndroidContainment("windowed"));
        QCOMPARE(b.androidContainment(), QString("fullscreen"));
        QFile file(aState);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto before = file.readAll();
        file.close();
        QVERIFY(!a.setAndroidContainment("shell-command"));
        QCOMPARE(a.androidContainment(), QString("windowed"));
        QVERIFY(a.load(source, aState, temp.filePath("a/packages")));
        QCOMPARE(a.androidContainment(), QString("windowed"));
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), before);
        file.close();
        const auto blocked = temp.filePath("blocked");
        QVERIFY(QDir().mkpath(blocked));
        AppRegistry failedRegistry;
        AppCatalog failed(&failedRegistry);
        QVERIFY(failed.load(source, blocked, temp.filePath("failed-packages")));
        QVERIFY(!failed.setAndroidContainment("windowed"));
        QCOMPARE(failed.androidContainment(), QString("fullscreen"));
        QVERIFY(QFileInfo(blocked).isDir());
    }
    void
    onlineStoreRefusesUnknownSourcesAndRequiresOptInAndHash()
    {
        AppRegistry registry;
        AppCatalog catalog(&registry);
        CountingStoreProvider provider;
        provider.identity = "unknown";
        catalog.setStoreProvider(&provider);
        QVERIFY(!catalog.storeProvider());
        QVERIFY(catalog.errorString().contains("Unknown"));
        provider.identity = "fdroid";
        catalog.setStoreProvider(&provider);
        catalog.searchStore("test");
        QCOMPARE(provider.searches, 0);
        catalog.browseOnlineStore(QString(129, 'x'));
        QCOMPARE(provider.searches, 0);
        QVERIFY(!catalog.onlineStoreSearch());
        QVERIFY(!catalog.downloadAndInstall("test-app"));
        QCOMPARE(provider.artifacts, 0);
        catalog.browseOnlineStore("  newpipe  ");
        QCOMPARE(provider.searches, 1);
        QCOMPARE(provider.lastQuery, QString("newpipe"));
        QCOMPARE(catalog.providerResults().size(), 1);
        QVERIFY(!catalog.downloadAndInstall("test-app"));
        QVERIFY(catalog.errorString().contains("SHA-256"));
        QVERIFY(!catalog.isInstalled("test-app"));
        QVERIFY(registry.find("test-app") == nullptr);
        catalog.setOnlineStoreSearch(false);
        catalog.searchStore("again");
        QCOMPARE(provider.searches, 1);
        QVERIFY(catalog.providerResults().isEmpty());
    }
    void
    storeChangesOnlyTheActiveProfile()
    {
        QCoreApplication::setApplicationVersion("0.0.1.2");
        QTemporaryDir directory;
        const auto previous = qApp->property("isoldeProfile");
        const auto oldConfig = qgetenv("XDG_CONFIG_HOME"), oldData = qgetenv("XDG_DATA_HOME");
        const auto restore = qScopeGuard(
            [&]
            {
                qApp->setProperty("isoldeProfile", previous);
                if (oldConfig.isNull())
                    qunsetenv("XDG_CONFIG_HOME");
                else
                    qputenv("XDG_CONFIG_HOME", oldConfig);
                if (oldData.isNull())
                    qunsetenv("XDG_DATA_HOME");
                else
                    qputenv("XDG_DATA_HOME", oldData);
            });
        qputenv("XDG_CONFIG_HOME", directory.filePath("config").toUtf8());
        qputenv("XDG_DATA_HOME", directory.filePath("data").toUtf8());
        const auto config = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation),
                   data = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QVERIFY(config.startsWith(directory.path() + "/"));
        QVERIFY(data.startsWith(directory.path() + "/"));
        QDir().mkpath(config);
        QDir().mkpath(data + "/packages/plex/1.0.0");
        QFile global(config + "/installed-apps.json");
        QVERIFY(global.open(QIODevice::WriteOnly));
        global.write(R"({"installed":["plex"]})");
        global.close();
        QVERIFY(QFile::copy(QFINDTESTDATA("../config/packages/plex/manifest.json"),
                            data + "/packages/plex/1.0.0/manifest.json"));
        qApp->setProperty("isoldeProfile", "3b86fe9a-8904-4dc2-bdb5-cfd8bb139c53");
        AppRegistry one;
        AppCatalog first(&one);
        QVERIFY(first.load(QFINDTESTDATA("../config/catalog.json")));
        QVERIFY(first.isInstalled("plex"));
        QVERIFY(first.uninstall("plex"));
        const auto website = first.addWebApp("Private website", "https://example.org/private", "embedded");
        QVERIFY(!website.isEmpty());
        qApp->setProperty("isoldeProfile", "2ec32a48-e38d-4986-af69-a04cc4dd09e7");
        AppRegistry two;
        AppCatalog second(&two);
        QVERIFY(second.load(QFINDTESTDATA("../config/catalog.json")));
        QVERIFY(second.isInstalled("plex"));
        QVERIFY(!second.isInstalled(website));
        QVERIFY(two.find(website) == nullptr);
        qApp->setProperty("isoldeProfile", "3b86fe9a-8904-4dc2-bdb5-cfd8bb139c53");
        AppRegistry again;
        AppCatalog reloaded(&again);
        QVERIFY(reloaded.load(QFINDTESTDATA("../config/catalog.json")));
        QVERIFY(!reloaded.isInstalled("plex"));
        QVERIFY(reloaded.isInstalled(website));
        QVERIFY(global.open(QIODevice::ReadOnly));
        QCOMPARE(global.readAll(), QByteArray(R"({"installed":["plex"]})"));
        QVERIFY(QFile::exists(data + "/packages/plex/1.0.0/manifest.json"));
        global.close();
        qApp->setProperty("isoldeProfile", "default");
        AppRegistry householdRegistry;
        AppCatalog household(&householdRegistry);
        QVERIFY(household.load(QFINDTESTDATA("../config/catalog.json")));
        QVERIFY(household.uninstall("plex"));
        QVERIFY(global.open(QIODevice::ReadOnly));
        QCOMPARE(global.readAll(), QByteArray(R"({"installed":["plex"]})"));
        QVERIFY(second.isInstalled("plex"));
    }
    void
    androidDefinitionsRejectExecutableRecipes()
    {
        AppRegistry registry;
        const QByteArray valid =
            R"([{"id":"smarttube","name":"SmartTube","type":"android","runtimeApp":"smarttube","presentationMode":"desktop-bridge","section":"Apps"}])";
        QVERIFY(registry.loadFromData(valid));
        QCOMPARE(registry.find("smarttube")->type, QString("android"));
        auto bad = *registry.find("smarttube");
        bad.id = "bad";
        bad.launchConfiguration["runtimeApp"] = "../account";
        QVERIFY(!registry.addApp(bad));
        bad.launchConfiguration["runtimeApp"] = "smarttube";
        bad.launchConfiguration["executable"] = "/bin/sh";
        QVERIFY(!registry.addApp(bad));
        QVERIFY(!registry.loadFromData(
            QByteArray(valid).replace("smarttube\",\"presentationMode", "../bad\",\"presentationMode")));
        QVERIFY(registry.find("smarttube"));
        QCoreApplication::setApplicationVersion("0.0.1.2");
        QTemporaryDir directory;
        AppCatalog catalog(&registry);
        QVERIFY2(catalog.load(QFINDTESTDATA("../config/catalog.json"),
                              directory.filePath("state.json"),
                              directory.filePath("packages")),
                 qPrintable(catalog.errorString()));
        // Use a clean registry: publication must come from the normal catalog.
        QVERIFY(registry.removeApp("smarttube"));
        bool found = false;
        for (const auto& entry : catalog.entries())
            if (entry.toMap().value("id") == "smarttube")
            {
                QCOMPARE(entry.toMap().value("type").toString(), QString("android"));
                found = true;
            }
        QVERIFY(found); // Actual Android installation is verified in the VM Store journey.
    }
    void
    appArtworkRemovesOnlyConnectedBackground()
    {
        QImage logo(20, 20, QImage::Format_ARGB32);
        logo.fill(Qt::white);
        for (int y = 4; y < 16; ++y)
            for (int x = 4; x < 16; ++x)
                logo.setPixelColor(x, y, Qt::red);
        logo.setPixelColor(10, 10, Qt::white);
        const auto result = AppArtwork::cutout(logo);
        QCOMPARE(result.pixelColor(0, 0).alpha(), 0);
        QCOMPARE(result.pixelColor(4, 4), QColor(Qt::red));
        QCOMPARE(result.pixelColor(10, 10), QColor(Qt::white));
        QCOMPARE(logo.pixelColor(0, 0), QColor(Qt::white));
        logo.setPixelColor(0, 0, Qt::transparent);
        QCOMPARE(AppArtwork::cutout(logo), logo);
        logo.fill(Qt::blue);
        QCOMPARE(AppArtwork::cutout(logo), logo);
        logo.fill(Qt::white);
        logo.setPixelColor(19, 0, Qt::black);
        QCOMPARE(AppArtwork::cutout(logo), logo);
    }
    void
    packagedCutoutRetainsVectorResolutionAndTransparency()
    {
        for (const auto& mode : QStringList{"cutout", "original", "tile", "monochrome"})
            QVERIFY(ComponentSchema::validPresentation({{"logoMode", mode}, {"iconColor", "#35a56f"}}));
        QVERIFY(!ComponentSchema::validPresentation({{"logoMode", "execute"}}));
        const QDir folder = QFileInfo(QFINDTESTDATA("../config/app-icons/netflix.svg")).dir();
        int checked = 0;
        for (const auto& name : folder.entryList({"*.svg"}, QDir::Files))
        {
            QFile file(folder.filePath(name));
            QVERIFY(file.open(QIODevice::ReadOnly));
            const auto original = file.readAll();
            QFile derived(folder.filePath("foreground/" + name));
            QVERIFY(derived.open(QIODevice::ReadOnly));
            const auto foreground = derived.readAll();
            QBuffer buffer;
            buffer.setData(foreground);
            QVERIFY(buffer.open(QIODevice::ReadOnly));
            QImageReader reader(&buffer, "svg");
            reader.setScaledSize(QSize(512, 512));
            const auto image = reader.read();
            QVERIFY2(!image.isNull(), qPrintable(name));
            QCOMPARE(image.size(), QSize(512, 512));
            QCOMPARE(image.pixelColor(256, 32).alpha(), 0);
            int ink = 0;
            for (int y = 0; y < 512; ++y)
                for (int x = 0; x < 512; ++x)
                    if (image.pixelColor(x, y).alpha() > 128)
                        ++ink;
            QVERIFY2(ink > 100, qPrintable(name));
            ++checked;
        }
        QVERIFY(checked >= 19);
    }
    void
    iconCleanupPreservesDetailsAndRemovesMatteNoise()
    {
        QImage image(64, 64, QImage::Format_ARGB32);
        for (int y = 0; y < 64; ++y)
            for (int x = 0; x < 64; ++x)
            {
                const int v = 240 + (x * 3 + y * 7) % 16;
                image.setPixelColor(x, y, QColor(v, v, v));
            }
        for (int y = 16; y < 48; ++y)
            for (int x = 16; x < 48; ++x)
                image.setPixelColor(x, y, Qt::red);
        image.setPixelColor(32, 32, Qt::white);
        image.setPixelColor(16, 30, QColor(255, 180, 180));
        const auto original = image;
        const auto cleaned = AppArtwork::cleanBackground(image);
        QVERIFY2(cleaned.accepted, qPrintable(cleaned.reason));
        QCOMPARE(cleaned.image.pixelColor(0, 0).alpha(), 0);
        QCOMPARE(cleaned.image.pixelColor(32, 32), QColor(Qt::white));
        QCOMPARE(cleaned.image.pixelColor(20, 20), QColor(Qt::red));
        QVERIFY(cleaned.image.pixelColor(16, 30).alpha() < 255);
        QVERIFY(cleaned.image.pixelColor(16, 30).green() < 20);
        QCOMPARE(image, original);
        image.fill(Qt::transparent);
        for (int y = 20; y < 40; ++y)
            for (int x = 20; x < 40; ++x)
                image.setPixelColor(x, y, Qt::white);
        QVERIFY(!AppArtwork::cleanBackground(image).accepted);
        QCOMPARE(AppArtwork::cleanBackground(image).image, image);
        image.fill(Qt::blue);
        QVERIFY(!AppArtwork::cleanBackground(image).accepted);
        QVERIFY(!AppArtwork::cleanBackground(QImage(513, 32, QImage::Format_ARGB32)).accepted);
    }
    void
    inkMasksKeepIntentionalNegativeSpace()
    {
        QImage image(32, 32, QImage::Format_ARGB32);
        image.fill(Qt::transparent);
        for (int y = 4; y < 28; ++y)
            for (int x = 4; x < 28; ++x)
                image.setPixelColor(x, y, Qt::red);
        image.setPixelColor(16, 16, Qt::white);
        const auto mask = AppArtwork::inkMask(image, QColor(Qt::red), {QColor(Qt::white)});
        QCOMPARE(mask.pixelColor(16, 16).alpha(), 0);
        QCOMPARE(mask.pixelColor(8, 8).alpha(), 255);
        QCOMPARE(mask.pixelColor(0, 0).alpha(), 0);
        for (const auto& mode : QStringList{"signature", "tiles", "rail"})
            QVERIFY(ComponentSchema::validPresentation(
                {{"appIconStyle", mode}, {"iconGlow", 8}, {"iconGlowOpacity", .65}, {"iconFocus", "glow"}}));
        QVERIFY(!ComponentSchema::validPresentation({{"iconGlow", 33}}));
        QVERIFY(!ComponentSchema::validPresentation({{"iconGlowOpacity", 1.1}}));
        QVERIFY(!ComponentSchema::validPresentation({{"iconFocus", "unknown"}}));
        QVERIFY(!ComponentSchema::validPresentation({{"iconPadding", "12"}}));
    }
    void
    setupProgressPersistsAndHandlesFailure();
    void
    profilesPersistAndIsolatePersonalSettings();
    void
    registryLoadsConfig();
    void
    registryCompatibilityIdsPreserveLayoutsWithoutDuplicateApps();
    void
    inputManagerMapsRemoteAndMediaKeys();
    void
    registryAcceptsLivingRoomPresentationModes();
    void
    registryAndHomeExposeNetworkRequirements();
    void
    homeLayoutSupportsTypedActionTiles();
    void
    sessionManagerLaunchesActionWithChosenHandler();
    void
    sourceManagerProjectsContextualTilesAndPromotionState();
    void
    sourcePolicyTransactionsAreIsolatedAndBounded();
    void
    artPackCatalogLoadsAndHomeAppliesArtwork();
    void
    presentationModeTravelsThroughRegistryCatalogAndSession();
    void
    webKioskSessionExposesSafeLaunchUrl();
    void
    registryRejectsUnsafeWebUrl();
    void
    registryRejectsDuplicateIds();
    void
    sessionLifecycleRestoresFocus();
    void
    synchronousDesktopFailureReturnsOnce();
    void
    secondLaunchIsRejected();
    void
    launchGuardRunsBeforeHandoff();
    void
    customizationSessionIsSupported();
    void
    catalogPersistsInstallLifecycle();
    void
    catalogTracksSetupAndFailureState();
    void
    catalogRejectsInvalidManifest();
    void
    catalogRejectsUnsafeDesktopManifest();
    void
    catalogAcceptsKodiMediaPackage();
    void
    homeLayoutPersistsAndRecovers();
    void
    displaySettingsPersistAndClamp();
    void
    audioSettingsPersistAndClamp();
    void
    remoteSettingsPersistAndCycle();
    void
    ambientSettingsPersistAndClamp();
};

// Check first-run completion, repeat setup, and session-only recovery against real files.
void
IsoldeTests::setupProgressPersistsAndHandlesFailure()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("device/setup.json");
    SetupState state(path);
    QVERIFY(!state.complete());
    QCOMPARE(state.step(), 0);
    QVERIFY(state.guideOpen());
    QVERIFY(state.finish());
    SetupState resumed(path);
    QVERIFY(resumed.complete());
    QVERIFY(!resumed.guideOpen());
    QFile receipt(path);
    QVERIFY(receipt.open(QIODevice::ReadOnly));
    const auto completed = receipt.readAll();
    receipt.close();
    resumed.openGuide();
    QVERIFY(resumed.guideOpen());
    QVERIFY(resumed.complete());
    QVERIFY(resumed.finish());
    QVERIFY(!resumed.guideOpen());
    QVERIFY(receipt.open(QIODevice::ReadOnly));
    QCOMPARE(receipt.readAll(), completed);
    receipt.close();
    QFile malformed(path);
    QVERIFY(malformed.open(QIODevice::WriteOnly | QIODevice::Truncate));
    malformed.write("{\"version\":1,\"step\":99,\"complete\":true}");
    malformed.close();
    SetupState invalid(path);
    QVERIFY(!invalid.complete());
    QVERIFY(!invalid.error().isEmpty());
    QVERIFY(malformed.open(QIODevice::WriteOnly | QIODevice::Truncate));
    const QByteArray legacy = "{\"version\":1,\"step\":6,\"complete\":true}";
    QCOMPARE(malformed.write(legacy), legacy.size());
    malformed.close();
    SetupState legacyCompleted(path);
    QVERIFY(legacyCompleted.complete());
    QCOMPARE(legacyCompleted.step(), 7);
    QVERIFY(malformed.open(QIODevice::ReadOnly));
    QCOMPARE(malformed.readAll(), legacy); // Compatibility load must not rewrite.
    malformed.close();
    const QString blockedPath = path + "/not-a-directory.json";
    SetupState blocked(blockedPath);
    QVERIFY(!blocked.finish());
    QCOMPARE(blocked.step(), 0);
    QVERIFY(!blocked.error().isEmpty());
    QVERIFY(blocked.guideOpen());
    blocked.continueForSession();
    QVERIFY(blocked.complete());
    QVERIFY(!blocked.guideOpen());
    QVERIFY(SetupState(blockedPath).guideOpen());
}

static const QByteArray config = R"([
  {"id":"youtube","name":"YouTube","type":"mock","section":"Apps","accent":"#ff0000"},
  {"id":"movies","name":"Movies","type":"mock","section":"Library","accent":"#5B8DEF","handledActions":["open-folder","open-file","open-disc"]},
  {"id":"switch","name":"Switch","type":"mock","section":"Games","accent":"#00ff00"}
])";

void
IsoldeTests::registryLoadsConfig()
{
    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    QCOMPARE(registry.apps().size(), 3);
    QCOMPARE(registry.find("switch")->name, QString("Switch"));
}
void
IsoldeTests::registryCompatibilityIdsPreserveLayoutsWithoutDuplicateApps()
{
    AppRegistry registry;
    const auto valid = QByteArray(R"([{"id":"reader","name":"Reader","type":"mock","legacyIds":["old-reader"]}])");
    QVERIFY(registry.loadFromData(valid));
    QCOMPARE(registry.apps().size(), 1);
    QCOMPARE(registry.find("old-reader"), registry.find("reader"));
    QTemporaryDir dir;
    const auto defaults = dir.filePath("default.json"), saved = dir.filePath("home.json");
    const QByteArray layout = R"({"schemaVersion":2,"components":[{"id":"saved-tile","kind":"app","appId":"old-reader","schemaVersion":1,"componentType":"launcher","source":{"schemaVersion":1}}]})";
    QFile file(defaults);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(layout);
    file.close();
    HomeLayout home(&registry);
    QVERIFY(home.load(defaults, saved));
    QVERIFY(!QFile::exists(saved));
    QCOMPARE(home.items().first().toMap()["name"].toString(), QString("Reader"));
    QVERIFY(!registry.loadFromData(
        R"([{"id":"reader","name":"Reader","type":"mock","legacyIds":["other"]},{"id":"other","name":"Other","type":"mock"}])"));
    QCOMPARE(registry.find("old-reader"), registry.find("reader"));
    QCOMPARE(registry.apps().size(), 1);
    AppDefinition conflict;
    conflict.id = "other";
    conflict.name = "Other";
    conflict.type = "mock";
    conflict.launchConfiguration = {{"legacyIds", QVariantList{"old-reader"}}};
    QVERIFY(!registry.addApp(conflict));
    conflict.launchConfiguration = {{"legacyIds", QVariantList{"../unsafe"}}};
    QVERIFY(!registry.addApp(conflict));
    QVERIFY(registry.removeApp("reader"));
    QVERIFY(!registry.find("old-reader"));
    QVERIFY(!QFile::exists(saved));
}

void
IsoldeTests::inputManagerMapsRemoteAndMediaKeys()
{
    InputManager input;
    QCOMPARE(input.commandForKey(Qt::Key_Up), InputManager::NavigateUp);
    QCOMPARE(input.commandForKey(Qt::Key_Return), InputManager::Confirm);
    QCOMPARE(input.commandForKey(Qt::Key_Back), InputManager::Back);
    QCOMPARE(input.commandForKey(Qt::Key_Home), InputManager::Home);
    QCOMPARE(input.commandForKey(Qt::Key_VolumeUp), InputManager::VolumeUp);
    QCOMPARE(input.commandForKey(Qt::Key_VolumeDown), InputManager::VolumeDown);
    QCOMPARE(input.commandForKey(Qt::Key_VolumeMute), InputManager::Mute);
    QCOMPARE(input.commandForKey(Qt::Key_PowerOff), InputManager::Power);
    QCOMPARE(input.commandForKey(Qt::Key_MediaTogglePlayPause), InputManager::PlayPause);
    QCOMPARE(input.commandForKey(Qt::Key_Menu), InputManager::Menu);
    QCOMPARE(input.commandForKey(Qt::Key_Search), InputManager::Search);
    QCOMPARE(input.labelForCommand(InputManager::VolumeUp), QString("Volume +"));
    QCOMPARE(input.labelForCommand(InputManager::Power), QString("Power"));
}

void
IsoldeTests::registryAcceptsLivingRoomPresentationModes()
{
    AppRegistry registry;
    const QByteArray data =
        "["
        "{\"id\":\"steam\",\"name\":\"Steam\",\"type\":\"mock\",\"presentationMode\":\"game-hub\",\"section\":"
        "\"Games\",\"accent\":\"#4F83A8\"},"
        "{\"id\":\"game-disc\",\"name\":\"Game "
        "Disc\",\"type\":\"mock\",\"presentationMode\":\"disc-game\",\"section\":\"Games\",\"accent\":\"#8B5CF6\"},"
        "{\"id\":\"movie-disc\",\"name\":\"Movie "
        "Disc\",\"type\":\"mock\",\"presentationMode\":\"disc-media\",\"section\":\"Library\",\"accent\":\"#06B6D4\"},"
        "{\"id\":\"desktop\",\"name\":\"Desktop "
        "Mode\",\"type\":\"mock\",\"presentationMode\":\"utility-desktop\",\"section\":\"System\",\"accent\":\"#"
        "64748B\"}"
        "]";
    QVERIFY(registry.loadFromData(data));
    QCOMPARE(registry.apps().size(), 4);
    QCOMPARE(registry.find("steam")->presentationMode, QString("game-hub"));
    QCOMPARE(registry.find("game-disc")->presentationMode, QString("disc-game"));
    QCOMPARE(registry.find("movie-disc")->presentationMode, QString("disc-media"));
    QCOMPARE(registry.find("desktop")->presentationMode, QString("utility-desktop"));
}

void
IsoldeTests::registryAndHomeExposeNetworkRequirements()
{
    AppRegistry registry;
    const QByteArray data =
        "["
        "{\"id\":\"netflix\",\"name\":\"Netflix\",\"type\":\"web\",\"presentationMode\":\"web-kiosk\","
        "\"networkRequirement\":\"internet\",\"url\":\"https://www.netflix.com\",\"allowedOrigins\":[\"https://"
        "www.netflix.com\"],\"section\":\"Apps\",\"accent\":\"#E50914\"},"
        "{\"id\":\"nas\",\"name\":\"NAS "
        "Media\",\"type\":\"mock\",\"presentationMode\":\"media\",\"networkRequirement\":\"local-network\",\"section\":"
        "\"Library\",\"accent\":\"#06B6D4\"},"
        "{\"id\":\"kodi\",\"name\":\"Kodi\",\"type\":\"mock\",\"presentationMode\":\"media\",\"networkRequirement\":"
        "\"none\",\"section\":\"Library\",\"accent\":\"#1685D9\"}"
        "]";
    QVERIFY(registry.loadFromData(data));
    QCOMPARE(registry.find("netflix")->networkRequirement, QString("internet"));
    QCOMPARE(registry.find("nas")->networkRequirement, QString("local-network"));
    QCOMPARE(registry.find("kodi")->networkRequirement, QString("none"));

    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QFile defaults(directory.filePath("default.json"));
    QVERIFY(defaults.open(QIODevice::WriteOnly));
    defaults.write(
        R"({"schemaVersion":2,"theme":{"brandVisible":false,"backgroundStart":"#111111","backgroundEnd":"#222222"},"components":[{"kind":"app","id":"netflix","appId":"netflix","schemaVersion":1,"componentType":"launcher","source":{"schemaVersion":1}},{"kind":"app","id":"nas","appId":"nas","schemaVersion":1,"componentType":"launcher","source":{"schemaVersion":1}},{"kind":"app","id":"kodi","appId":"kodi","schemaVersion":1,"componentType":"launcher","source":{"schemaVersion":1}}]})");
    defaults.close();
    HomeLayout layout(&registry);
    QVERIFY(layout.load(directory.filePath("default.json"), directory.filePath("user.json")));
    QCOMPARE(layout.items().at(0).toMap().value("networkRequirement").toString(), QString("internet"));
    QCOMPARE(layout.items().at(1).toMap().value("networkRequirement").toString(), QString("local-network"));
    QCOMPARE(layout.items().at(2).toMap().value("networkRequirement").toString(), QString("none"));
}

void
IsoldeTests::homeLayoutSupportsTypedActionTiles()
{
    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QFile defaults(directory.filePath("default.json"));
    QVERIFY(defaults.open(QIODevice::WriteOnly));
    defaults.write(
        R"({"schemaVersion":2,"theme":{"brandVisible":false,"backgroundStart":"#111111","backgroundEnd":"#222222"},"categories":[{"id":"media","name":"Media"}],"components":[]})");
    defaults.close();
    HomeLayout layout(&registry);
    QVERIFY(layout.load(directory.filePath("default.json"), directory.filePath("user.json")));
    QVERIFY(layout.addActionTile("Movies Drive", "open-folder", "/media/movies", "media", "system"));
    QVERIFY(layout.addActionTile("Blu-ray Disc", "open-disc", "/dev/sr0", "media", "movies"));
    QCOMPARE(layout.items().size(), 2);
    const auto folderTile = layout.items().at(0).toMap();
    QCOMPARE(folderTile.value("name").toString(), QString("Movies Drive"));
    QCOMPARE(folderTile.value("actionType").toString(), QString("open-folder"));
    QCOMPARE(folderTile.value("action").toMap().value("target").toString(), QString("/media/movies"));
    QCOMPARE(folderTile.value("action").toMap().value("openWith").toString(), QString("system"));
    QCOMPARE(folderTile.value("networkRequirement").toString(), QString("none"));
    QVERIFY(layout.setTileOption(folderTile.value("id").toString(), "showTitle", false));
    QVERIFY(layout.setTileOption(folderTile.value("id").toString(), "logoFill", true));
    const auto discTile = layout.items().at(1).toMap();
    QCOMPARE(discTile.value("actionType").toString(), QString("open-disc"));
    QCOMPARE(discTile.value("action").toMap().value("openWith").toString(), QString("movies"));
    QVERIFY(!layout.addActionTile("Unsafe", "launch-app", "youtube", "media"));
    QVERIFY(!layout.addActionTile("Missing Target", "open-folder", "", "media"));
    QVERIFY(!layout.addActionTile("Unknown Handler", "open-folder", "/media/movies", "media", "missing-app"));
    QVERIFY(!layout.addActionTile("Wrong Handler", "open-disc", "/dev/sr0", "media", "youtube"));
}

void
IsoldeTests::sessionManagerLaunchesActionWithChosenHandler()
{
    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    SessionManager manager(&registry);
    QSignalSpy rejected(&manager, &SessionManager::sessionRejected);
    QVERIFY(!manager.launchAction(
        QVariantMap{{"type", "open-folder"}, {"target", "/media/movies"}, {"openWith", "system"}}));
    QCOMPARE(rejected.count(), 1);
    QVERIFY(!manager.hasActiveSession());
    QVERIFY(!manager.launchAction(QVariantMap{{"type", "open-disc"}, {"target", "/dev/sr0"}, {"openWith", "youtube"}}));
    QCOMPARE(rejected.count(), 2);
    QVERIFY(manager.launchAction(
        QVariantMap{{"type", "open-folder"}, {"target", "/media/movies"}, {"openWith", "movies"}}));
    QVERIFY(manager.hasActiveSession());
    QCOMPARE(manager.currentAppId(), QString("movies"));
    QCOMPARE(manager.previousFocusId(), QString("movies"));
    manager.exitCurrent();
}

void
IsoldeTests::sourceManagerProjectsContextualTilesAndPromotionState()
{
    QCoreApplication::setOrganizationName(QStringLiteral("IsoldeTests"));
    QCoreApplication::setApplicationName(QStringLiteral("SourceManagerTest"));
    QSettings().clear();

    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QVERIFY(QDir().mkpath(directory.filePath("USB Movies")));
    QVERIFY(QDir().mkpath(directory.filePath("Movie Disc/VIDEO_TS")));
    QVERIFY(QDir().mkpath(directory.filePath("PS5 Game")));

    QTemporaryDir stateDirectory;
    SourceManager sources(&registry, nullptr, stateDirectory.filePath("first.json"));
    sources.setProbeRootsForTests({directory.path()});
    QCOMPARE(sources.items().size(), 3);
    const auto originalSources = sources.items();
    QSignalSpy sourceChanges(&sources, &SourceManager::sourcesChanged);
    sources.setProbeRootsForTests({directory.path(), directory.path()});
    QCOMPARE(sources.items(), originalSources); // Repeated roots must not duplicate identities.
    sources.refresh();
    QCOMPARE(sourceChanges.count(), 0); // Unchanged scans must not rebuild Home/focus.
    const auto alias = directory.filePath("alias");
    if (QFile::link(directory.filePath("USB Movies"), alias))
    {
        sources.refresh();
        QCOMPARE(sources.items(), originalSources); // Do not follow links outside probe roots.
        QVERIFY(QFile::remove(alias));
    }
    const auto tile = sources.items().first().toMap();
    QCOMPARE(tile.value("kind").toString(), QString("action"));
    QCOMPARE(tile.value("contextual").toBool(), true);
    QCOMPARE(tile.value("section").toString(), QString("Detected Sources"));
    QCOMPARE(tile.value("actionType").toString(), QString("open-folder"));
    QCOMPARE(tile.value("action").toMap().value("openWith").toString(), QString("movies"));
    QCOMPARE(sources.sections().size(), 0); // Discovery never injects a layout section.
    bool sawMovieDisc = false;
    bool sawGameDisc = false;
    for (const auto& sourceValue : sources.items())
    {
        const auto source = sourceValue.toMap();
        sawMovieDisc = sawMovieDisc || source.value("sourceType").toString() == QString("movie-disc");
        sawGameDisc = sawGameDisc || source.value("sourceType").toString() == QString("game-disc");
    }
    QVERIFY(sawMovieDisc);
    QVERIFY(sawGameDisc);

    QVERIFY(sources.markPermanent(tile.value("id").toString()));
    QCOMPARE(sources.items().size(), 2);
    QVERIFY(sources.forgetSourceDecision(tile.value("id").toString()));
    QCOMPARE(sources.items().size(), 3);

    QSettings().clear();
    SourceManager hiddenSources(&registry, nullptr, stateDirectory.filePath("hidden.json"));
    hiddenSources.setProbeRootsForTests({directory.path()});
    QCOMPARE(hiddenSources.items().size(), 3);
    QVERIFY(hiddenSources.hideSource(hiddenSources.items().first().toMap().value("id").toString()));
    QCOMPARE(hiddenSources.items().size(), 2);
    hiddenSources.setAutomaticSourcesEnabled(false);
    QCOMPARE(hiddenSources.visibleSourceCount(), 0);

    QSettings().clear();
    AppRegistry registryWithoutHandlers;
    QVERIFY(registryWithoutHandlers.loadFromData(
        R"([{"id":"youtube","name":"YouTube","type":"mock","section":"Apps","accent":"#ff0000"}])"));
    SourceManager noHandlerSources(&registryWithoutHandlers, nullptr, stateDirectory.filePath("no-handler.json"));
    noHandlerSources.setProbeRootsForTests({directory.path()});
    QCOMPARE(noHandlerSources.items().size(), 0);
    QCOMPARE(noHandlerSources.sources().size(), 3); // Discovery facts do not require a launch handler.
    QVERIFY(registryWithoutHandlers.loadFromData(config));
    QCOMPARE(noHandlerSources.items().size(), 3); // Handler installation refreshes immediately.
    QVERIFY(registryWithoutHandlers.removeApp("movies"));
    QCOMPARE(noHandlerSources.items().size(), 0); // Removed handlers cannot remain launch targets.
}

void
IsoldeTests::sourcePolicyTransactionsAreIsolatedAndBounded()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const auto probes = dir.filePath("probes");
    QVERIFY(QDir().mkpath(probes + "/Film/VIDEO_TS"));
    const auto defaults = dir.filePath("defaults.json"), saved = dir.filePath("home.json");
    QFile definition(defaults);
    QVERIFY(definition.open(QIODevice::WriteOnly));
    definition.write(R"({"schemaVersion":2,"components":[]})");
    definition.close();
    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    HomeLayout home(&registry);
    QVERIFY(home.load(defaults, saved));
    SourceManager source(&registry, nullptr, dir.filePath("one/decisions.json"));
    source.setProbeRootsForTests({probes});
    source.setLayout(&home);
    QVERIFY(!QFile::exists(saved));
    QVERIFY(!QFile::exists(dir.filePath("one/decisions.json")));
    QCOMPARE(source.policy().value("mode").toString(), QString("compact"));
    QVERIFY(source.setPolicy({{"duration", 0}, {"pages", QVariantList{"home"}}}));
    QCOMPARE(source.projected("", "status", true).size(), 1);
    QCOMPARE(source.projected("other-page", "status", true).size(), 0);
    QCOMPARE(source.projected("", "status", true, {{"playback", true}}).size(), 0);
    QCOMPARE(source.projected("", "status", true, {{"editing", true}}).size(), 0);
    QVERIFY(source.setPolicy({{"slots", QVariantList{"status"}}}));
    QCOMPARE(source.projected("", "missing", true).size(), 0);
    const auto before = home.committedDocument();
    const auto rules = source.policy();
    for (const auto& invalid : QVariantList{QVariantMap{{"duration", true}},
                                            QVariantMap{{"duration", 1}},
                                            QVariantMap{{"duration", 8.5}},
                                            QVariantMap{{"schemaVersion", 2}},
                                            QVariantMap{{"events", QVariantList{"unknown"}}},
                                            QVariantMap{{"slots", QVariantList{"../bad"}}},
                                            QVariantMap{{"pages", QVariantList{"home", "home"}}},
                                            QVariantMap{{"script", "exec"}}})
    {
        QVERIFY(!source.setPolicy(invalid.toMap()));
        QCOMPARE(source.policy(), rules);
        QCOMPARE(home.committedDocument(), before);
    }
    const auto id = source.items().first().toMap().value("id").toString();
    QVERIFY(source.dismissSource(id));
    QCOMPARE(source.projected("", "status", true).size(), 0);
    source.refresh();
    QCOMPARE(source.projected("", "status", true).size(), 0);
    source.setProbeRootsForTests({});
    source.setProbeRootsForTests({probes});
    QCOMPARE(source.projected("", "status", true).size(), 1);
    QVERIFY(source.setPolicy({{"reconnect", false}}));
    source.setProbeRootsForTests({});
    source.setProbeRootsForTests({probes});
    QCOMPARE(source.projected("", "status", true).size(), 0);
    QVERIFY(source.hideSource(id));
    QCOMPARE(source.hiddenSources().size(), 1);
    QCOMPARE(source.items().size(), 0);
    SourceManager restored(&registry, nullptr, dir.filePath("one/decisions.json"));
    restored.setProbeRootsForTests({probes});
    QCOMPARE(restored.hiddenSources().size(), 1);
    QCOMPARE(restored.items().size(), 0);
    SourceManager other(&registry, nullptr, dir.filePath("two/decisions.json"));
    other.setProbeRootsForTests({probes});
    QCOMPARE(other.items().size(), 1);
    QVERIFY(other.hiddenSources().isEmpty());
    QVERIFY(restored.forgetSourceDecision(id));
    QCOMPARE(restored.items().size(), 1);
    QVERIFY(!restored.chooseHandler(id, "unknown"));
    QVERIFY(restored.chooseHandler(id, "movies"));
    restored.setLayout(&home);
    QVERIFY(restored.promoteSource(id));
    const auto afterKeep = home.committedDocument();
    QVERIFY(restored.promoteSource(id));
    QCOMPARE(home.committedDocument(), afterKeep);
    QVERIFY(QFileInfo(probes + "/Film/VIDEO_TS").isDir()); // Decisions never mutate source media.
    QFile blocker(dir.filePath("blocker"));
    QVERIFY(blocker.open(QIODevice::WriteOnly));
    blocker.write("unchanged");
    blocker.close();
    SourceManager failing(&registry, nullptr, dir.filePath("blocker/decisions.json"));
    failing.setProbeRootsForTests({probes});
    QVERIFY(!failing.hideSource(id));
    QCOMPARE(failing.items().size(), 1);
    QVERIFY(failing.hiddenSources().isEmpty());
    QVERIFY(!failing.errorString().isEmpty());
    QFile corrupt(dir.filePath("corrupt.json"));
    QVERIFY(corrupt.open(QIODevice::WriteOnly));
    const QByteArray bad = "{\"schemaVersion\":99}";
    corrupt.write(bad);
    corrupt.close();
    SourceManager invalid(&registry, nullptr, corrupt.fileName());
    invalid.setProbeRootsForTests({probes});
    QVERIFY(!invalid.hideSource(id));
    QVERIFY(corrupt.open(QIODevice::ReadOnly));
    QCOMPARE(corrupt.readAll(), bad);
    corrupt.close();
    HomeLayout reload(&registry);
    QVERIFY(reload.load(defaults, saved));
    SourceManager reloaded(&registry, nullptr, dir.filePath("one/decisions.json"));
    reloaded.setProbeRootsForTests({probes});
    reloaded.setLayout(&reload);
    QCOMPARE(reloaded.policy(), source.policy());
}

void
IsoldeTests::artPackCatalogLoadsAndHomeAppliesArtwork()
{
    ArtPackCatalog catalog;
    QVERIFY(catalog.loadFromData(
        R"({"schemaVersion":1,"packs":[{"id":"starter","name":"Starter","description":"Test","themes":[{"id":"midnight","name":"Midnight","description":"Dark","backgroundStart":"#111A32","backgroundEnd":"#080C18","focusColor":"#F8FAFC","typographyScale":1.05,"tileRoundness":0.22,"tileOpacity":0.88,"suggestedArtwork":{"switch":{"symbol":"NX","accent":"#E60012"},"ps5-input":{"symbol":"PS","accent":"#315DAA"}}}],"artwork":[{"id":"steam","name":"Steam","category":"Games","symbol":"S","accent":"#4F83A8"},{"id":"ps5","name":"PlayStation","category":"Games","symbol":"PS","accent":"#315DAA"}]}]})"));
    QCOMPARE(catalog.packs().size(), 1);
    QCOMPARE(catalog.themes().size(), 1);
    QCOMPARE(catalog.artwork().size(), 2);
    QCOMPARE(catalog.themes().first().toMap().value("tileRoundness").toDouble(), 0.22);
    QCOMPARE(catalog.themes().first().toMap().value("tileOpacity").toDouble(), 0.88);
    QCOMPARE(catalog.artwork().at(1).toMap().value("symbol").toString(), QString("PS"));
    QVERIFY(!catalog.loadFromData(
        R"({"schemaVersion":1,"packs":[{"id":"starter","name":"Starter","artwork":[{"id":"bad","name":"Bad","symbol":"","accent":"not-a-color"}]}]})"));

    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QFile defaults(directory.filePath("default.json"));
    QVERIFY(defaults.open(QIODevice::WriteOnly));
    defaults.write(
        R"({"schemaVersion":2,"theme":{"brandVisible":false,"backgroundStart":"#111111","backgroundEnd":"#222222"},"components":[{"kind":"app","id":"switch","appId":"switch","size":"standard","schemaVersion":1,"componentType":"launcher","source":{"schemaVersion":1}},{"kind":"action","id":"ps5-input","name":"PS5","size":"standard","action":{"type":"open-folder","target":"/media/ps5","openWith":"movies"},"schemaVersion":1,"componentType":"launcher","source":{"schemaVersion":1,"provider":"handler","kind":"open-folder","id":"movies"}}]})");
    defaults.close();

    HomeLayout layout(&registry);
    QVERIFY(layout.load(directory.filePath("default.json"), directory.filePath("user.json")));
    QVERIFY(layout.setTileAppearance("switch", "N", "#00FF00"));
    QVERIFY(layout.setTileAppearance("ps5-input", "G", "#111111"));
    QVERIFY(layout.applyTheme(catalog.themes().first().toMap(), false));
    QCOMPARE(layout.items().at(0).toMap().value("symbol").toString(), QString("N"));
    QCOMPARE(layout.items().at(0).toMap().value("accent").toString(), QString("#00ff00"));
    QCOMPARE(layout.items().at(0).toMap().value("opacity").toDouble(), 0.88);
    QVERIFY(layout.applyTheme(catalog.themes().first().toMap(), true));
    QCOMPARE(layout.items().at(0).toMap().value("symbol").toString(), QString("NX"));
    QCOMPARE(layout.items().at(0).toMap().value("accent").toString(), QString("#e60012"));
    QCOMPARE(layout.items().at(1).toMap().value("symbol").toString(), QString("PS"));

    HomeLayout restored(&registry);
    QVERIFY(restored.load(directory.filePath("default.json"), directory.filePath("user.json")));
    QCOMPARE(restored.items().at(0).toMap().value("symbol").toString(), QString("NX"));
    QCOMPARE(restored.items().at(1).toMap().value("accent").toString(), QString("#315daa"));
    QCOMPARE(restored.backgroundStart(), QString("#111a32"));
    QCOMPARE(restored.backgroundEnd(), QString("#080c18"));
    QCOMPARE(restored.tileRoundness(), 0.22);
    QCOMPARE(restored.appearance()["focusColor"].toString(), QString("#f8fafc"));
    QCOMPARE(restored.appearance()["typographyScale"].toDouble(), 1.05);
    const auto originalItems = restored.items();
    QVERIFY(restored.setAppearance({{"focusColor", "#12ABCD"},
                                    {"typographyScale", 1.2},
                                    {"motionEnabled", false},
                                    {"homeColumns", 5},
                                    {"spacing", 30},
                                    {"backgroundStart", "#19191e"}}));
    QCOMPARE(restored.items(), originalItems); // appearance never alters launchers or artwork
    const auto personal = restored.appearance();
    QVERIFY(!restored.setAppearance({{"focusColor", "invalid"}}));
    QVERIFY(!restored.setAppearance({{"focusColor", "#00112233"}}));
    QVERIFY(!restored.setAppearance({{"homeColumns", 3.5}}));
    QVERIFY(!restored.setAppearance({{"typographyScale", 99}}));
    QVERIFY(!restored.setAppearance({{"motionEnabled", "false"}}));
    QVERIFY(!restored.setAppearance({{"unknownColor", "#123456"}}));
    QCOMPARE(restored.appearance(), personal);
    HomeLayout reloaded(&registry);
    QVERIFY(reloaded.load(defaults.fileName(), directory.filePath("user.json")));
    QCOMPARE(reloaded.appearance(), personal);
    HomeLayout otherProfile(&registry);
    QVERIFY(otherProfile.load(defaults.fileName(), directory.filePath("other-user.json")));
    QVERIFY(otherProfile.appearance() != personal);
    // A failed atomic save must leave the running appearance untouched.
    QDir().mkdir(directory.filePath("blocked.json"));
    HomeLayout blocked(&registry);
    QVERIFY(blocked.load(defaults.fileName(), directory.filePath("blocked.json")));
    const auto beforeFailure = blocked.appearance();
    QVERIFY(!blocked.setAppearance({{"focusColor", "#123456"}}));
    QCOMPARE(blocked.appearance(), beforeFailure);
}

void
IsoldeTests::presentationModeTravelsThroughRegistryCatalogAndSession()
{
    QCoreApplication::setApplicationVersion(QStringLiteral("0.0.1.2"));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QVERIFY(QDir().mkpath(directory.filePath("packages/spotify")));
    QFile catalogFile(directory.filePath("catalog.json"));
    QVERIFY(catalogFile.open(QIODevice::WriteOnly));
    catalogFile.write(R"({"schemaVersion":1,"packages":["packages/spotify/manifest.json"]})");
    catalogFile.close();
    QFile manifestFile(directory.filePath("packages/spotify/manifest.json"));
    QVERIFY(manifestFile.open(QIODevice::WriteOnly));
    manifestFile.write(
        R"({"schemaVersion":1,"packageId":"spotify","version":"1.0.0","minIsoldeVersion":"0.0.1.2","name":"Spotify","description":"Desktop bridge test","category":"Music","publisher":"Test","capabilities":["desktop.external"],"app":{"id":"spotify","type":"desktop","presentationMode":"desktop-bridge","section":"Music","accent":"#1db954","symbol":"S","desktopId":"isolde-spotify","windowClass":"spotify.Spotify","containment":"fullscreen"}})");
    manifestFile.close();

    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    AppCatalog catalog(&registry);
    QVERIFY(catalog.load(
        directory.filePath("catalog.json"), directory.filePath("state.json"), directory.filePath("installed")));
    QCOMPARE(catalog.entries().first().toMap().value("presentationMode").toString(), QString("desktop-bridge"));
    QVERIFY(catalog.install("spotify"));
    QCOMPARE(registry.find("spotify")->presentationMode, QString("desktop-bridge"));
    QCOMPARE(registry.find("spotify")->launchConfiguration.value("windowClass").toString(), QString("spotify.Spotify"));
    QCOMPARE(registry.find("spotify")->launchConfiguration.value("containment").toString(), QString("fullscreen"));

    AppRegistry sessionRegistry;
    QVERIFY(sessionRegistry.loadFromData(
        R"([{"id":"bridge","name":"Bridge","type":"mock","presentationMode":"desktop-bridge"}])"));
    SessionManager manager(&sessionRegistry);
    QVERIFY(manager.launch("bridge"));
    QCOMPARE(manager.currentAppType(), QString("mock"));
    QCOMPARE(manager.currentPresentationMode(), QString("desktop-bridge"));
}

void
IsoldeTests::webKioskSessionExposesSafeLaunchUrl()
{
    AppRegistry registry;
    const QByteArray webConfig =
        R"([{"id":"youtube","name":"YouTube","type":"web","presentationMode":"web-kiosk","url":"https://www.youtube.com/tv","allowedOrigins":["https://www.youtube.com","https://accounts.google.com"],"accent":"#ff0000"}])";
    QVERIFY(registry.loadFromData(webConfig));
    SessionManager manager(&registry);
    QVERIFY(manager.launch("youtube"));
    QCOMPARE(manager.currentAppType(), QString("web"));
    QCOMPARE(manager.currentPresentationMode(), QString("web-kiosk"));
    QCOMPARE(manager.currentLaunchUrl(), QString("https://www.youtube.com/tv"));
    QCOMPARE(manager.currentAllowedOrigins().size(), 2);
    QCOMPARE(manager.currentAllowedOrigins().first(), QString("https://www.youtube.com"));
}

void
IsoldeTests::registryRejectsUnsafeWebUrl()
{
    AppRegistry registry;
    const QByteArray webConfig =
        R"([{"id":"bad","name":"Bad","type":"web","presentationMode":"web-kiosk","url":"file:///etc/passwd","accent":"#ff0000"}])";
    QVERIFY(!registry.loadFromData(webConfig));
    QVERIFY(!registry.errorString().isEmpty());
}

void
IsoldeTests::registryRejectsDuplicateIds()
{
    AppRegistry registry;
    QVERIFY(!registry.loadFromData(R"([{"id":"x","name":"X","type":"mock"},{"id":"x","name":"Y","type":"mock"}])"));
    QVERIFY(!registry.errorString().isEmpty());
}

void
IsoldeTests::sessionLifecycleRestoresFocus()
{
    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    SessionManager manager(&registry);
    QSignalSpy returned(&manager, &SessionManager::returnedHome);
    QSignalSpy rejected(&manager, &SessionManager::sessionRejected);
    QSignalSpy failed(&manager, &SessionManager::sessionFailed);
    QVERIFY(manager.launch("switch"));
    QVERIFY(manager.hasActiveSession());
    QCOMPARE(manager.currentAppId(), QString("switch"));
    manager.exitCurrent();
    QVERIFY(!manager.hasActiveSession());
    QCOMPARE(manager.previousFocusId(), QString("switch"));
    QCOMPARE(returned.count(), 1);
    QCOMPARE(returned.takeFirst().at(0).toString(), QString("switch"));
    QCOMPARE(rejected.count(), 0);
    QCOMPARE(failed.count(), 0);
}

void
IsoldeTests::synchronousDesktopFailureReturnsOnce()
{
    AppRegistry registry;
    AppDefinition app;
    app.id = "unavailable-desktop";
    app.name = "Unavailable desktop";
    app.type = "desktop";
    app.section = "Apps";
    app.accent = QColor("#556677");
    app.launchConfiguration = {{"desktopId", "isolde-nonexistent-fixture-8392"}};
    QVERIFY(registry.addApp(app));
    SessionManager manager(&registry);
    QSignalSpy rejected(&manager, &SessionManager::sessionRejected);
    QSignalSpy failed(&manager, &SessionManager::sessionFailed);
    QSignalSpy returned(&manager, &SessionManager::returnedHome);
    QVERIFY(!manager.launch(app.id));
    QVERIFY(!manager.hasActiveSession());
    QCOMPARE(rejected.count(), 1);
    QCOMPARE(failed.count(), 1);
    QCOMPARE(returned.count(), 1);
    QCOMPARE(returned.first().first().toString(), app.id);
}

void
IsoldeTests::secondLaunchIsRejected()
{
    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    SessionManager manager(&registry);
    QVERIFY(manager.launch("switch"));
    QVERIFY(!manager.launch("youtube"));
    QCOMPARE(manager.currentAppId(), QString("switch"));
}
void
IsoldeTests::launchGuardRunsBeforeHandoff()
{
    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    SessionManager manager(&registry);
    QSignalSpy launching(&manager, &SessionManager::launching);
    QSignalSpy failed(&manager, &SessionManager::sessionFailed);
    QSignalSpy deferred(&manager, &SessionManager::launchDeferred);
    QSignalSpy rejected(&manager, &SessionManager::sessionRejected);
    manager.setLaunchGuard(
        [](const QString&)
        {
            return QString("Wait for clean shutdown");
        });
    QVERIFY(!manager.launch("switch"));
    QVERIFY(!manager.hasActiveSession());
    QCOMPARE(launching.count(), 0);
    QCOMPARE(failed.count(), 0);
    QCOMPARE(deferred.count(), 1);
    QCOMPARE(rejected.count(), 1);
    manager.setLaunchGuard({});
    QVERIFY(manager.launch("switch"));
    QCOMPARE(launching.count(), 1);
}

void
IsoldeTests::customizationSessionIsSupported()
{
    AppRegistry registry;
    QVERIFY(registry.loadFromData(R"([{"id":"settings","name":"Settings","type":"settings"}])"));
    SessionManager manager(&registry);
    QVERIFY(manager.launch("settings"));
    QCOMPARE(manager.currentAppType(), QString("settings"));
}

void
IsoldeTests::catalogPersistsInstallLifecycle()
{
    QCoreApplication::setApplicationVersion(QStringLiteral("0.0.1.2"));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto packageDirectory = directory.filePath("packages/weather");
    QVERIFY(QDir().mkpath(packageDirectory));
    const auto catalogPath = directory.filePath("catalog.json");
    const auto statePath = directory.filePath("installed.json");
    const auto installRoot = directory.filePath("installed-packages");
    QFile catalogFile(catalogPath);
    QVERIFY(catalogFile.open(QIODevice::WriteOnly));
    catalogFile.write(R"({"schemaVersion":1,"packages":["packages/weather/manifest.json"]})");
    catalogFile.close();
    QFile manifestFile(QDir(packageDirectory).filePath("manifest.json"));
    QVERIFY(manifestFile.open(QIODevice::WriteOnly));
    manifestFile.write(
        R"({"schemaVersion":1,"packageId":"weather","version":"1.0.0","minIsoldeVersion":"0.0.1.2","name":"Weather","description":"Weather display","category":"Info","publisher":"Test","capabilities":[],"app":{"id":"weather","type":"mock","section":"Apps","accent":"#123456","symbol":"W"}})");
    manifestFile.close();

    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    AppCatalog catalog(&registry);
    QVERIFY(catalog.load(catalogPath, statePath, installRoot));
    QVERIFY(catalog.install("weather"));
    QVERIFY(catalog.isInstalled("weather"));
    QVERIFY(registry.find("weather"));
    QVERIFY(QFile::exists(QDir(installRoot).filePath("weather/1.0.0/manifest.json")));

    AppRegistry restoredRegistry;
    QVERIFY(restoredRegistry.loadFromData(config));
    AppCatalog restored(&restoredRegistry);
    QVERIFY(restored.load(catalogPath, statePath, installRoot));
    QVERIFY(restored.isInstalled("weather"));
    QVERIFY(restoredRegistry.find("weather"));
    QVERIFY(restored.uninstall("weather"));
    QVERIFY(!restoredRegistry.find("weather"));
    const auto projected = restored.galleryEntries();
    QVERIFY(std::none_of(projected.cbegin(),
                         projected.cend(),
                         [](const QVariant& entry)
                         {
                             return entry.toMap().value("id").toString() == "weather";
                         }));
    QVERIFY(!QDir(installRoot).exists("weather"));
}

void
IsoldeTests::catalogTracksSetupAndFailureState()
{
    QCoreApplication::setApplicationVersion(QStringLiteral("0.0.1.2"));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QVERIFY(QDir().mkpath(directory.filePath("packages/kodi")));
    QFile catalogFile(directory.filePath("catalog.json"));
    QVERIFY(catalogFile.open(QIODevice::WriteOnly));
    catalogFile.write(R"({"schemaVersion":1,"packages":["packages/kodi/manifest.json"]})");
    catalogFile.close();
    QFile manifestFile(directory.filePath("packages/kodi/manifest.json"));
    QVERIFY(manifestFile.open(QIODevice::WriteOnly));
    manifestFile.write(
        R"({"schemaVersion":1,"packageId":"kodi","version":"21.3","minIsoldeVersion":"0.0.1.2","name":"Kodi","description":"Media center","category":"Photo & Video","publisher":"Kodi Foundation","provenance":"Ubuntu package","setup":{"required":true,"prompt":"Choose a media source before everyday use."},"capabilities":["desktop.external","video.output"],"app":{"id":"kodi","type":"desktop","presentationMode":"media","handledActions":["open-folder"],"actionHandlers":{"open-folder":{"appendTarget":true}},"section":"Library","accent":"#1685D9","symbol":"K","desktopId":"isolde-kodi","windowClass":"Kodi.Kodi","containment":"fullscreen"}})");
    manifestFile.close();

    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    AppCatalog catalog(&registry);
    const auto statePath = directory.filePath("state.json");
    const auto installRoot = directory.filePath("installed");
    QVERIFY(catalog.load(directory.filePath("catalog.json"), statePath, installRoot));
    QCOMPARE(catalog.entries().first().toMap().value("state").toString(), QString("available"));
    QCOMPARE(catalog.entries().first().toMap().value("setupRequired").toBool(), true);
    QVERIFY(catalog.entries().first().toMap().value("setupPrompt").toString().contains(QStringLiteral("media source")));
    QVERIFY(catalog.galleryEntries().isEmpty());
    QVERIFY(catalog.install("kodi"));
    QCOMPARE(catalog.packageState("kodi"), QString("needs-setup"));
    QCOMPARE(catalog.entries().first().toMap().value("state").toString(), QString("needs-setup"));
    QCOMPARE(catalog.galleryEntries().first().toMap().value("state").toString(), QString("needs-setup"));
    QVERIFY(catalog.completeSetup("kodi"));
    QCOMPARE(catalog.packageState("kodi"), QString("ready"));
    QCOMPARE(catalog.galleryEntries().first().toMap().value("state").toString(), QString("ready"));
    QVERIFY(catalog.markFailed("kodi", "Desktop entry was not found."));
    QCOMPARE(catalog.packageState("kodi"), QString("failed"));
    QVERIFY(
        catalog.entries().first().toMap().value("failureReason").toString().contains(QStringLiteral("Desktop entry")));
    QCOMPARE(catalog.galleryEntries().first().toMap().value("failureReason").toString(),
             QString("Desktop entry was not found."));

    AppRegistry restoredRegistry;
    QVERIFY(restoredRegistry.loadFromData(config));
    AppCatalog restored(&restoredRegistry);
    QVERIFY(restored.load(directory.filePath("catalog.json"), statePath, installRoot));
    QCOMPARE(restored.packageState("kodi"), QString("failed"));
    QVERIFY(restored.completeSetup("kodi"));
    QCOMPARE(restored.packageState("kodi"), QString("ready"));
    QCOMPARE(restored.galleryEntries().first().toMap().value("state").toString(), QString("ready"));
    QVERIFY(restored.uninstall("kodi"));
    QVERIFY(restored.galleryEntries().isEmpty());
}

void
IsoldeTests::catalogRejectsInvalidManifest()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QVERIFY(QDir().mkpath(directory.filePath("packages/bad")));
    QFile catalog(directory.filePath("catalog.json"));
    QVERIFY(catalog.open(QIODevice::WriteOnly));
    catalog.write(R"({"schemaVersion":1,"packages":["packages/bad/manifest.json"]})");
    catalog.close();
    QFile manifest(directory.filePath("packages/bad/manifest.json"));
    QVERIFY(manifest.open(QIODevice::WriteOnly));
    manifest.write(R"({"schemaVersion":1,"packageId":"../unsafe","version":"broken"})");
    manifest.close();
    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    AppCatalog appCatalog(&registry);
    QVERIFY(!appCatalog.load(
        directory.filePath("catalog.json"), directory.filePath("state.json"), directory.filePath("installed")));
    QVERIFY(!appCatalog.errorString().isEmpty());
}

void
IsoldeTests::catalogRejectsUnsafeDesktopManifest()
{
    QCoreApplication::setApplicationVersion(QStringLiteral("0.0.1.2"));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QVERIFY(QDir().mkpath(directory.filePath("packages/spotify")));
    QFile catalog(directory.filePath("catalog.json"));
    QVERIFY(catalog.open(QIODevice::WriteOnly));
    catalog.write(R"({"schemaVersion":1,"packages":["packages/spotify/manifest.json"]})");
    catalog.close();
    QFile manifest(directory.filePath("packages/spotify/manifest.json"));
    QVERIFY(manifest.open(QIODevice::WriteOnly));
    manifest.write(
        R"({"schemaVersion":1,"packageId":"spotify","version":"1.0.0","minIsoldeVersion":"0.0.1.2","name":"Spotify","description":"Desktop launch test","category":"Music","publisher":"Test","capabilities":["desktop.external"],"app":{"id":"spotify","type":"desktop","section":"Music","accent":"#1db954","symbol":"S","desktopId":"../../bin/sh","mprisBusName":"org.mpris.MediaPlayer2.spotify"}})");
    manifest.close();
    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    AppCatalog appCatalog(&registry);
    QVERIFY(!appCatalog.load(
        directory.filePath("catalog.json"), directory.filePath("state.json"), directory.filePath("installed")));
    QVERIFY(!appCatalog.errorString().isEmpty());
}

void
IsoldeTests::catalogAcceptsKodiMediaPackage()
{
    QCoreApplication::setApplicationVersion(QStringLiteral("0.0.1.2"));
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    QVERIFY(QDir().mkpath(directory.filePath("packages/kodi")));
    QFile catalog(directory.filePath("catalog.json"));
    QVERIFY(catalog.open(QIODevice::WriteOnly));
    catalog.write(R"({"schemaVersion":1,"packages":["packages/kodi/manifest.json"]})");
    catalog.close();
    QFile manifest(directory.filePath("packages/kodi/manifest.json"));
    QVERIFY(manifest.open(QIODevice::WriteOnly));
    manifest.write(
        R"({"schemaVersion":1,"packageId":"kodi","version":"21.3","minIsoldeVersion":"0.0.1.2","name":"Kodi","description":"Media center","category":"Photo & Video","publisher":"Kodi Foundation","capabilities":["desktop.external","video.output"],"app":{"id":"kodi","type":"desktop","presentationMode":"media","handledActions":["open-folder","open-file","open-disc"],"actionHandlers":{"open-folder":{"appendTarget":true},"open-file":{"appendTarget":true},"open-disc":{"appendTarget":true}},"section":"Library","accent":"#1685D9","symbol":"K","desktopId":"isolde-kodi","windowClass":"Kodi.Kodi","containment":"fullscreen"}})");
    manifest.close();
    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    AppCatalog appCatalog(&registry);
    QVERIFY(appCatalog.load(
        directory.filePath("catalog.json"), directory.filePath("state.json"), directory.filePath("installed")));
    QCOMPARE(appCatalog.entries().first().toMap().value("presentationMode").toString(), QString("media"));
    QVERIFY(appCatalog.install("kodi"));
    QVERIFY(registry.find("kodi"));
    QCOMPARE(registry.find("kodi")->launchConfiguration.value("desktopId").toString(), QString("isolde-kodi"));
    QCOMPARE(registry.find("kodi")->launchConfiguration.value("windowClass").toString(), QString("Kodi.Kodi"));
    QVERIFY(registry.find("kodi")->handledActions.contains(QStringLiteral("open-disc")));
    const auto handlers = registry.find("kodi")->launchConfiguration.value("actionHandlers").toMap();
    QVERIFY(handlers.value("open-disc").toMap().value("appendTarget").toBool());
}

void
IsoldeTests::homeLayoutPersistsAndRecovers()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto defaultPath = directory.filePath("default.json");
    const auto userPath = directory.filePath("user.json");
    QFile defaults(defaultPath);
    QVERIFY(defaults.open(QIODevice::WriteOnly));
    defaults.write(
        R"({"schemaVersion":2,"theme":{"brandVisible":false,"backgroundStart":"#111111","backgroundEnd":"#222222"},"components":[{"kind":"widget","id":"clock","widgetType":"clock","size":"standard","schemaVersion":1,"componentType":"clock","source":{"schemaVersion":1,"provider":"shell","kind":"clock"}},{"kind":"app","id":"youtube","appId":"youtube","size":"standard","schemaVersion":1,"componentType":"launcher","source":{"schemaVersion":1}}]})");
    defaults.close();
    AppRegistry registry;
    QVERIFY(registry.loadFromData(config));
    HomeLayout layout(&registry);
    QVERIFY(layout.load(defaultPath, userPath));
    QCOMPARE(layout.items().size(), 2);
    QVERIFY(!layout.brandVisible());
    const auto categoryId = layout.addCategory("Streaming Apps");
    QVERIFY(!categoryId.isEmpty());
    QVERIFY(layout.assignItemCategory("youtube", categoryId));
    QVERIFY(layout.renameCategory(categoryId, "Entertainment"));
    const auto secondCategoryId = layout.addCategory("Inputs");
    QVERIFY(layout.moveCategory(secondCategoryId, -1));
    QVERIFY(layout.moveItem("youtube", -1));
    QVERIFY(layout.setBrandVisible(true));
    QVERIFY(layout.setItemSize("youtube", "wide"));
    QVERIFY(layout.setItemOpacity("youtube", 0.42));
    QVERIFY(layout.setTileOption("youtube", "showTitle", false));
    QVERIFY(layout.setTileOption("youtube", "showType", false));
    QVERIFY(layout.setTileOption("youtube", "showLogo", true));
    QVERIFY(layout.setTileOption("youtube", "logoFill", true));
    const auto pngPath = directory.filePath("custom.png");
    QImage png(2, 2, QImage::Format_ARGB32);
    png.fill(Qt::transparent);
    png.setPixelColor(0, 0, QColor("#ff0000"));
    QVERIFY(png.save(pngPath, "PNG"));
    QVERIFY(layout.setTileLogo("youtube", pngPath));
    QVERIFY(layout.setBackground("#123456", "#010203"));
    QVERIFY(layout.setTileRoundness(0.75));
    QVERIFY(layout.addWidget("clock"));

    HomeLayout restored(&registry);
    QVERIFY(restored.load(defaultPath, userPath));
    QVERIFY(restored.brandVisible());
    QCOMPARE(restored.items().first().toMap().value("id").toString(), QString("youtube"));
    QCOMPARE(restored.items().first().toMap().value("size").toString(), QString("wide"));
    QCOMPARE(restored.items().first().toMap().value("opacity").toDouble(), 0.42);
    QCOMPARE(restored.items().first().toMap().value("showTitle").toBool(), false);
    QCOMPARE(restored.items().first().toMap().value("showType").toBool(), false);
    QCOMPARE(restored.items().first().toMap().value("logoFill").toBool(), true);
    QVERIFY(!restored.items().first().toMap().value("logoSource").toString().isEmpty());
    const QImage preservedLogo(QUrl(restored.items().first().toMap().value("logoSource").toString()).toLocalFile());
    QVERIFY(!preservedLogo.isNull());
    QCOMPARE(preservedLogo.pixelColor(1, 1).alpha(), 0);
    QVERIFY(restored.clearTileLogo("youtube"));
    QCOMPARE(restored.backgroundStart(), QString("#123456"));
    QCOMPARE(restored.tileRoundness(), 0.75);
    QCOMPARE(restored.items().size(), 3);
    QCOMPARE(restored.categories().size(), 2);
    QCOMPARE(restored.categories().first().toMap().value("name").toString(), QString("Inputs"));
    QCOMPARE(restored.sections().first().toMap().value("name").toString(), QString("Entertainment"));
    QVERIFY(restored.removeCategory(categoryId));
    QVERIFY(restored.removeCategory(secondCategoryId));
    QVERIFY(restored.categories().isEmpty());
    QCOMPARE(restored.items().first().toMap().value("categoryId").toString(), QString());
    QVERIFY(restored.removeItem("clock2"));

    QFile corrupt(userPath);
    QVERIFY(corrupt.open(QIODevice::WriteOnly | QIODevice::Truncate));
    corrupt.write("not-json");
    corrupt.close();
    HomeLayout recovered(&registry);
    QVERIFY(recovered.load(defaultPath, userPath));
    QVERIFY(!recovered.brandVisible());
    QCOMPARE(recovered.items().first().toMap().value("id").toString(), QString("clock"));
    QVERIFY(!recovered.errorString().isEmpty());
}

void
IsoldeTests::displaySettingsPersistAndClamp()
{
    QCoreApplication::setOrganizationName(QStringLiteral("IsoldeTests"));
    QCoreApplication::setApplicationName(QStringLiteral("DisplaySettingsTest"));
    QSettings().clear();

    DisplaySettings settings;
    QCOMPARE(settings.safeArea(), 4);
    QCOMPARE(settings.uiScale(), 100);
    QVERIFY(!settings.reduceMotion());

    settings.adjustSafeArea(20);
    settings.adjustUiScale(-40);
    settings.toggleReduceMotion();
    QCOMPARE(settings.safeArea(), 12);
    QCOMPARE(settings.uiScale(), 85);
    QVERIFY(settings.reduceMotion());

    DisplaySettings restored;
    QCOMPARE(restored.safeArea(), 12);
    QCOMPARE(restored.uiScale(), 85);
    QVERIFY(restored.reduceMotion());

    restored.reset();
    QCOMPARE(restored.safeArea(), 4);
    QCOMPARE(restored.uiScale(), 100);
    QVERIFY(!restored.reduceMotion());
}

void
IsoldeTests::audioSettingsPersistAndClamp()
{
    QCoreApplication::setOrganizationName(QStringLiteral("IsoldeTests"));
    QCoreApplication::setApplicationName(QStringLiteral("AudioSettingsTest"));
    QSettings(QSettings::defaultFormat(), QSettings::UserScope, "Isolde", QCoreApplication::applicationName()).clear();

    AudioSettings settings;
    settings.setMixerEnabledForTests(false);
    QCOMPARE(settings.volume(), 50);
    QVERIFY(!settings.muted());
    QCOMPARE(settings.startupPolicy(), QString("remember"));
    QCOMPARE(settings.startupVolume(), 35);
    QCOMPARE(settings.volumeStep(), 5);
    QVERIFY(!settings.nightMode());
    QCOMPARE(settings.lipSyncMs(), 0);
    QCOMPARE(settings.volumeMode(), QString("isolde"));
    QCOMPARE(settings.tvReferenceVolume(), 50);
    QVERIFY(!settings.backendStatus().isEmpty());

    settings.adjustVolume(200);
    QCOMPARE(settings.volume(), 100);
    settings.toggleMute();
    QVERIFY(settings.muted());
    settings.adjustVolume(-90);
    QCOMPARE(settings.volume(), 10);
    QVERIFY(!settings.muted());
    settings.nextStartupPolicy();
    QCOMPARE(settings.startupPolicy(), QString("fixed"));
    settings.adjustStartupVolume(100);
    QCOMPARE(settings.startupVolume(), 100);
    settings.adjustVolumeStep(30);
    QCOMPARE(settings.volumeStep(), 20);
    settings.toggleNightMode();
    QVERIFY(settings.nightMode());
    settings.adjustLipSync(-1000);
    QCOMPARE(settings.lipSyncMs(), -250);
    settings.nextVolumeMode();
    QCOMPARE(settings.volumeMode(), QString("isolde"));
    settings.adjustTvReferenceVolume(100);
    QCOMPARE(settings.tvReferenceVolume(), 100);

    AudioSettings restored;
    restored.setMixerEnabledForTests(false);
    QCOMPARE(restored.volume(), 10);
    QCOMPARE(restored.startupPolicy(), QString("fixed"));
    QCOMPARE(restored.startupVolume(), 100);
    QCOMPARE(restored.volumeStep(), 20);
    QVERIFY(restored.nightMode());
    QCOMPARE(restored.lipSyncMs(), -250);
    QCOMPARE(restored.volumeMode(), QString("isolde"));
    QCOMPARE(restored.tvReferenceVolume(), 100);

    restored.reset();
    QCOMPARE(restored.volume(), 50);
    QVERIFY(!restored.muted());
    QCOMPARE(restored.startupPolicy(), QString("remember"));
    QCOMPARE(restored.startupVolume(), 35);
    QCOMPARE(restored.volumeStep(), 5);
    QVERIFY(!restored.nightMode());
    QCOMPARE(restored.lipSyncMs(), 0);
    QCOMPARE(restored.volumeMode(), QString("isolde"));
    QCOMPARE(restored.tvReferenceVolume(), 50);
}

void
IsoldeTests::remoteSettingsPersistAndCycle()
{
    QCoreApplication::setOrganizationName(QStringLiteral("IsoldeTests"));
    QCoreApplication::setApplicationName(QStringLiteral("RemoteSettingsTest"));
    QSettings().clear();

    RemoteSettings settings;
    QCOMPARE(settings.profile(), QString("simple"));
    QVERIFY(!settings.setupMode());
    QCOMPARE(settings.lastInput(), QString("No button tested yet"));
    QCOMPARE(settings.requiredButtons().size(), 10);
    QVERIFY(settings.setupStatus().contains(QStringLiteral("Ready")));
    QCOMPARE(settings.powerAction(), QString("ambient"));
    QVERIFY(!settings.cecStatus().isEmpty());

    settings.setCecEnabledForTests(false);
    settings.toggleSetupMode();
    QVERIFY(settings.setupMode());
    QVERIFY(settings.setupStatus().contains(QStringLiteral("Listening")));
    settings.nextProfile();
    QCOMPARE(settings.profile(), QString("media"));
    settings.nextProfile();
    QCOMPARE(settings.profile(), QString("gamepad"));
    settings.recordTestInput("Volume +");
    QCOMPARE(settings.lastInput(), QString("Volume +"));
    settings.nextPowerAction();
    QCOMPARE(settings.powerAction(), QString("tv-standby"));
    QVERIFY(!settings.sendTvPowerCommand());
    QVERIFY(settings.cecStatus().contains(QStringLiteral("tests")));
    settings.nextPowerAction();
    QCOMPARE(settings.powerAction(), QString("tv-on"));

    RemoteSettings restored;
    restored.setCecEnabledForTests(false);
    QVERIFY(restored.setupMode());
    QCOMPARE(restored.profile(), QString("gamepad"));
    QCOMPARE(restored.lastInput(), QString("Volume +"));
    QCOMPARE(restored.powerAction(), QString("tv-on"));

    restored.reset();
    QCOMPARE(restored.profile(), QString("simple"));
    QVERIFY(!restored.setupMode());
    QCOMPARE(restored.lastInput(), QString("No button tested yet"));
    QCOMPARE(restored.powerAction(), QString("ambient"));
}

void
IsoldeTests::ambientSettingsPersistAndClamp()
{
    QCoreApplication::setOrganizationName(QStringLiteral("IsoldeTests"));
    QCoreApplication::setApplicationName(QStringLiteral("AmbientSettingsTest"));
    QSettings().clear();

    AmbientSettings settings;
    QVERIFY(settings.enabled());
    QCOMPARE(settings.timeoutMinutes(), 5);
    QCOMPARE(settings.mode(), QString("slideshow"));
    QCOMPARE(settings.slideshowSeconds(), 15);
    QVERIFY(settings.showClock());
    QVERIFY(!settings.photoDirectory().isEmpty());

    settings.adjustTimeout(200);
    settings.adjustSlideshowSeconds(-100);
    settings.nextMode();
    settings.nextImageFit();
    settings.toggleShuffle();
    QVERIFY(settings.importSamplePhotos());
    QVERIFY(settings.photoCount() >= 3);
    settings.toggleClock();
    settings.toggleDate();
    QCOMPARE(settings.timeoutMinutes(), 120);
    QCOMPARE(settings.slideshowSeconds(), 5);
    QCOMPARE(settings.mode(), QString("gradient"));
    QCOMPARE(settings.imageFit(), QString("fit"));
    QVERIFY(settings.shuffle());
    QVERIFY(!settings.showClock());
    QVERIFY(!settings.showDate());

    QVERIFY(settings.setPageIds({QStringLiteral("page.first"), QStringLiteral("page-second")}));
    QVERIFY(!settings.setPageIds({QStringLiteral("../outside")}));
    QCOMPARE(settings.pageIds(), QStringList({QStringLiteral("page.first"), QStringLiteral("page-second")}));
    QVERIFY(!settings.setPageIds({QStringLiteral("page.first"), QStringLiteral("page.first")}));

    AmbientSettings restored;
    QCOMPARE(restored.timeoutMinutes(), 120);
    QCOMPARE(restored.slideshowSeconds(), 5);
    QCOMPARE(restored.mode(), QString("gradient"));
    QCOMPARE(restored.pageIds(), settings.pageIds());
    QCOMPARE(restored.imageFit(), QString("fit"));
    QVERIFY(restored.shuffle());
    QVERIFY(!restored.showClock());

    restored.reset();
    QVERIFY(restored.pageIds().isEmpty());
    AmbientSettings resetPages;
    QVERIFY(resetPages.pageIds().isEmpty());
    QCOMPARE(restored.timeoutMinutes(), 5);
    QCOMPARE(restored.slideshowSeconds(), 15);
    QCOMPARE(restored.mode(), QString("slideshow"));
    QCOMPARE(restored.imageFit(), QString("fill"));
    QVERIFY(!restored.shuffle());
    QVERIFY(restored.showClock());

    // Switching skins and editing an inactive screensaver must keep each rotation independent.
    QVERIFY(restored.setPageIds({QStringLiteral("default-page")}));
    auto* editor = qobject_cast<AmbientSettings*>(restored.openSkinEditor("user-cinema"));
    QVERIFY(editor);
    QVERIFY(editor->pageIds().isEmpty());
    QVERIFY(editor->setPageIds({QStringLiteral("cinema-page")}));
    editor->toggleClock();
    QCOMPARE(restored.pageIds(), QStringList{QStringLiteral("default-page")});
    QVERIFY(restored.showClock());
    restored.copySkinSettings("user-cinema", "user-copy");
    restored.closeSkinEditor();
    restored.selectSkin("user-copy");
    QCOMPARE(restored.pageIds(), QStringList{QStringLiteral("cinema-page")});
    QVERIFY(!restored.showClock());
    restored.selectSkin("builtin-default");
    QVERIFY(restored.showClock());
}

void
IsoldeTests::profilesPersistAndIsolatePersonalSettings()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const auto previous = qApp->property("isoldeProfile");
    ProfileManager profiles(directory.path());
    QCOMPARE(profiles.activeName(), QString("Household"));
    const auto householdPath = profiles.layoutPath();
    QVERIFY(!profiles.createProfile("  "));
    QVERIFY(profiles.createProfile("Alex"));
    QVERIFY(!profiles.createProfile("alex"));
    const auto alex = profiles.profiles().last().toMap().value("id").toString();
    QSignalSpy switched(&profiles, &ProfileManager::switchRequested);
    QVERIFY(!profiles.selectProfile("../escape"));
    QVERIFY(profiles.selectProfile(alex));
    QCOMPARE(switched.count(), 1);
    QVERIFY(profiles.layoutPath() != householdPath);
    AppRegistry registry;
    const auto configPath = directory.filePath("apps.json");
    QFile file(configPath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(config);
    file.close();
    QVERIFY(registry.load(configPath));
    HomeLayout alexLayout(&registry);
    QVERIFY(alexLayout.load({}, profiles.layoutPath()));
    QVERIFY(alexLayout.setBackground("#112233", "#445566"));
    AmbientSettings alexAmbient;
    alexAmbient.adjustTimeout(12);
    const auto alexTimeout = alexAmbient.timeoutMinutes();
    QVERIFY(profiles.renameProfile("Alex TV"));
    QVERIFY(profiles.selectProfile("default"));
    HomeLayout household(&registry);
    QVERIFY(household.load({}, householdPath));
    QVERIFY(household.backgroundStart() != "#112233");
    AmbientSettings householdAmbient;
    const auto householdTimeout = householdAmbient.timeoutMinutes();
    // An outgoing object must keep writing to its original profile.
    alexAmbient.adjustTimeout(1);
    AmbientSettings householdAgain;
    QCOMPARE(householdAgain.timeoutMinutes(), householdTimeout);
    QVERIFY(profiles.selectProfile(alex));
    ProfileManager restored(directory.path());
    QCOMPARE(restored.activeName(), QString("Alex TV"));
    HomeLayout restoredLayout(&registry);
    QVERIFY(restoredLayout.load({}, restored.layoutPath()));
    QCOMPARE(restoredLayout.backgroundStart(), QString("#112233"));
    AmbientSettings restoredAmbient;
    QCOMPARE(restoredAmbient.timeoutMinutes(), alexTimeout + 1);
    QSettings settings;
    settings.remove(ProfileManager::ambientGroup());
    qApp->setProperty("isoldeProfile", previous);
}

QTEST_GUILESS_MAIN(IsoldeTests)
#include "tst_isolde.moc"
