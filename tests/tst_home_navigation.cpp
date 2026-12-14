#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJSValue>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalServer>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>
#include <algorithm>
#include <cmath>
#include <functional>
#include "home/ActionDispatcher.h"
#include "home/ComponentSchema.h"
#include "home/HomeLayout.h"
#include "home/PageData.h"
#include "home/PageModel.h"
#include "home/StudioSession.h"
#include "input/InputManager.h"
#include "media/KodiArtwork.h"
#include "media/KodiImporter.h"
#include "media/KodiMedia.h"
#include "media/KodiService.h"
#include "sessions/SessionManager.h"
#include "settings/SearchSettings.h"

class HomeNavigationTests : public QObject
{
    Q_OBJECT
  private slots:
    void
    retainsExactOriginAndRecoversWithoutHomeButton();
    void
    customizeOpensStudioAndPreservesDirtyExit();
    void
    studioRemoteDraftApplyAndCancel();
    void
    studioRemotePointerAndInspectorParity();
    void
    studioRemotePointerAndInspectorParity_data();
    void
    studioPreservesLegacyGridMetadataWithoutConversion();
    void
    studioSectionGeometryMatchesRuntime();
    void
    studioPageMenuCreatesAndDesignatesHome();
    void
    studioNamedPageViewportMatchesRuntime();
    void
    studioRemoteGesturesCollisionsAndAnchors();
    void
    studioRemoteSectionTransferAndCancel();
    void
    studioLegacyRemoteOrdering();
    void
    studioScrollingAddMoveAndCancel();
    void
    repairsSourceWithRemoteAndCanCancel();
    void
    televisionLibraryRemoteFlow();
    void
    universalLocalSearchRemoteFlow();
    void
    allAppsGalleryUsesLocalFilterAndRestoresOrigin();
    void
    allAppsListNavigationUsesSingleRowStep();
    void
    allAppsGridColumnsMatchRemoteNavigationStep();
    void
    searchHeaderSwitchRemoteFocusAndStableResults();
    void
    searchPreferenceProfileIsolationAndWriteFailure();
    void
    appSuppliedIconsUseManagedArtwork();
    void
    pageScopedSourcesAppearInSearch();
    void
    kodiSettingsFollowUserTheme();
    void
    appearancePreviewCancelAndApply();
    void
    composedReferenceNavigationAndGeometry();
    void placedMenuReachesAdjacentControls();
    void
    pastelReferenceNavigationAndGeometry();
    void
    skinsAndDesignAreReachableFromSettings();
    void skinPickerPreviewsWithoutApplying();
    void
    pageComposerAndIndependentKodiWidgets();
    void
    gridEditorMoveResizeDuplicateRemove();
    void
    studioNestedGroupCanvasAndRemoteScope();
    void
    studioCatalogAndContextualInspector();
};

void
HomeNavigationTests::allAppsGalleryUsesLocalFilterAndRestoresOrigin()
{
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(APP_GALLERY_QML)));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    const QVariantList apps{QVariantMap{{"id", "alpha"},
                                        {"name", "Alpha"},
                                        {"section", "Apps"},
                                        {"type", "web"},
                                        {"state", "ready"},
                                        {"symbol", "A"}},
                            QVariantMap{{"id", "beta"},
                                        {"name", "Beta"},
                                        {"section", "Tools"},
                                        {"type", "desktop"},
                                        {"state", "needs-setup"},
                                        {"symbol", "B"}}};
    std::unique_ptr<QObject> gallery(
        component.createWithInitialProperties({{"entries", apps}, {"width", 1280}, {"height", 720}}));
    QVERIFY2(gallery, qPrintable(component.errorString()));
    QSignalSpy launch(gallery.get(), SIGNAL(launchRequested(QString)));
    QSignalSpy closed(gallery.get(), SIGNAL(closeRequested(QString)));
    QSignalSpy search(gallery.get(), SIGNAL(searchRequested()));
    QSignalSpy favorite(gallery.get(), SIGNAL(favoriteChanged(QString, bool)));
    QSignalSpy folderChanged(gallery.get(), SIGNAL(folderEdited(QVariant)));
    gallery->setProperty("galleryPresentation",
                         QVariantMap{{"favoritesEnabled", true}, {"favoriteIds", QVariantList{}}, {"sort", "name"}});
    QVERIFY(QMetaObject::invokeMethod(gallery.get(), "showForOrigin", Q_ARG(QVariant, QString("home-card"))));
    QVERIFY(gallery->property("open").toBool());
    QCOMPARE(gallery->property("selectedId").toString(), QString("alpha"));
    QVERIFY(!gallery->property("keyboardOpen").toBool());
    auto command = [&](int value)
    {
        return QMetaObject::invokeMethod(gallery.get(), "handleCommand", Q_ARG(QVariant, value));
    };
    QVERIFY(command(InputManager::NavigateLeft));
    QCOMPARE(gallery->property("focusArea").toString(), QString("grid"));
    QCOMPARE(gallery->property("selectedId").toString(), QString("alpha"));
    QVERIFY(command(InputManager::NavigateRight));
    QCOMPARE(gallery->property("selectedId").toString(), QString("beta"));
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(launch.size(), 1);
    QCOMPARE(launch.last().at(0).toString(), QString("beta"));
    gallery->setProperty("filterText", QString("alpha"));
    QCoreApplication::processEvents();
    QCOMPARE(gallery->property("selectedId").toString(), QString("alpha"));
    QCOMPARE(gallery->property("visibleEntries").toList().size(), 1);
    gallery->setProperty("favoritesOnly", false);
    gallery->setProperty("filterText", QString());
    QCoreApplication::processEvents();
    QVERIFY(command(InputManager::Menu));
    QCOMPARE(favorite.size(), 0);
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(favorite.size(), 1);
    QCOMPARE(favorite.last().at(0).toString(), QString("alpha"));
    QCOMPARE(favorite.last().at(1).toBool(), true);
    gallery->setProperty(
        "galleryPresentation",
        QVariantMap{{"favoritesEnabled", true}, {"favoriteIds", QVariantList{"alpha"}}, {"sort", "name"}});
    QVERIFY(command(InputManager::Menu));
    QVERIFY(command(InputManager::NavigateDown));
    QVERIFY(command(InputManager::NavigateDown));
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(folderChanged.size(), 1);
    QCOMPARE(folderChanged.last().at(0).toMap().value("orderIds").toList(), QVariantList({"beta", "alpha"}));
    QVERIFY(command(InputManager::Menu));
    QVERIFY(QMetaObject::invokeMethod(gallery.get(), "chooseMenu", Q_ARG(QVariant, 7)));
    QVERIFY(gallery->property("favoritesOnly").toBool());
    QCOMPARE(gallery->property("visibleEntries").toList().size(), 1);
    QVERIFY(command(InputManager::Menu));
    QVERIFY(QMetaObject::invokeMethod(gallery.get(), "chooseMenu", Q_ARG(QVariant, 5)));
    QCOMPARE(gallery->property("menuMode").toString(), QString("manage"));
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(folderChanged.size(), 2);
    QCOMPARE(folderChanged.last().at(0).toMap().value("hiddenIds").toList(), QVariantList({"alpha"}));
    QVERIFY(command(InputManager::Back));
    QVERIFY(command(InputManager::Back));
    QVERIFY(command(InputManager::Search));
    QCOMPARE(search.size(), 1);
    QVERIFY(!gallery->property("keyboardOpen").toBool());
    QVERIFY(command(InputManager::Back));
    QCOMPARE(closed.size(), 1);
    QCOMPARE(closed.last().at(0).toString(), QString("home-card"));
}
void
HomeNavigationTests::allAppsListNavigationUsesSingleRowStep()
{
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(APP_GALLERY_QML)));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    const QVariantList apps{QVariantMap{{"id", "alpha"}, {"name", "Alpha"}, {"type", "web"}},
                            QVariantMap{{"id", "beta"}, {"name", "Beta"}, {"type", "desktop"}},
                            QVariantMap{{"id", "gamma"}, {"name", "Gamma"}, {"type", "web"}},
                            QVariantMap{{"id", "delta"}, {"name", "Delta"}, {"type", "android"}}};
    std::unique_ptr<QObject> gallery(component.createWithInitialProperties(
        {{"entries", apps},
         {"galleryPresentation", QVariantMap{{"layout", "list"}, {"columns", 5}, {"filterEnabled", true}}},
         {"width", 1280},
         {"height", 720}}));
    QVERIFY2(gallery, qPrintable(component.errorString()));
    QVERIFY(QMetaObject::invokeMethod(gallery.get(), "showForOrigin", Q_ARG(QVariant, QString("page-apps"))));
    auto command = [&](int value)
    {
        return QMetaObject::invokeMethod(gallery.get(), "handleCommand", Q_ARG(QVariant, value));
    };
    QCOMPARE(gallery->property("selectedId").toString(), QString("alpha"));
    QVERIFY(command(InputManager::NavigateDown));
    QCOMPARE(gallery->property("selectedId").toString(), QString("beta"));
    QVERIFY(command(InputManager::NavigateDown));
    QCOMPARE(gallery->property("selectedId").toString(), QString("delta"));
    QVERIFY(command(InputManager::NavigateUp));
    QCOMPARE(gallery->property("selectedId").toString(), QString("beta"));
    QVERIFY(command(InputManager::NavigateUp));
    QCOMPARE(gallery->property("selectedId").toString(), QString("alpha"));
    QVERIFY(command(InputManager::NavigateUp));
    QCOMPARE(gallery->property("focusArea").toString(), QString("search"));
    QSignalSpy searchRequested(gallery.get(), SIGNAL(searchRequested()));
    QVERIFY(searchRequested.isValid());
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(searchRequested.count(), 1);
    QVERIFY(command(InputManager::NavigateDown));
    QCOMPARE(gallery->property("focusArea").toString(), QString("grid"));
    QCOMPARE(gallery->property("selectedId").toString(), QString("alpha"));
    auto* rows = gallery->findChild<QObject*>("allAppsGrid");
    QVERIFY(rows);
    const auto standardHeight = rows->property("cellHeight").toReal();
    gallery->setProperty("galleryPresentation", QVariantMap{{"layout", "list"}, {"density", "compact"}});
    QTRY_VERIFY(rows->property("cellHeight").toReal() < standardHeight);
    gallery->setProperty("galleryPresentation", QVariantMap{{"layout", "list"}, {"density", "spacious"}});
    QTRY_VERIFY(rows->property("cellHeight").toReal() > standardHeight);
    gallery->setProperty("entries", QVariantList{});
    QVERIFY(command(InputManager::NavigateUp));
    QCOMPARE(gallery->property("focusArea").toString(), QString("search"));
}
void
HomeNavigationTests::allAppsGridColumnsMatchRemoteNavigationStep()
{
    QTemporaryDir artwork;
    QImage logo(256, 256, QImage::Format_RGB32);
    logo.fill(QColor("#ee3355"));
    const auto logoPath = artwork.filePath("app.png");
    QVERIFY(logo.save(logoPath));
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(APP_GALLERY_QML)));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    QVariantList apps;
    for (int i = 0; i < 10; ++i)
    {
        const auto id = QString("app-%1").arg(i);
        apps.append(QVariantMap{{"id", id},
                                {"name", QString("App %1").arg(i)},
                                {"type", "web"},
                                {"state", "ready"},
                                {"logoSource", QUrl::fromLocalFile(logoPath)}});
    }
    QQuickWindow window;
    window.resize(1280, 720);
    std::unique_ptr<QObject> gallery(component.createWithInitialProperties(
        {{"entries", apps},
         {"galleryPresentation", QVariantMap{{"layout", "grid"}, {"columns", 5}, {"filterEnabled", true}}},
         {"width", 1280},
         {"height", 720}}));
    QVERIFY2(gallery, qPrintable(component.errorString()));
    qobject_cast<QQuickItem*>(gallery.get())->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QMetaObject::invokeMethod(gallery.get(), "showForOrigin", Q_ARG(QVariant, QString("page-apps"))));
    auto* grid = gallery->findChild<QObject*>("allAppsGrid");
    QVERIFY(grid);
    QTRY_VERIFY(grid->property("width").toReal() > 0);
    QTRY_VERIFY(grid->property("cellWidth").toReal() > 0);
    const double gridWidth = grid->property("width").toReal();
    const double cellWidth = grid->property("cellWidth").toReal();
    QCOMPARE(static_cast<int>(std::floor(gridWidth / cellWidth + 0.00001)), 5);
    auto command = [&](int value)
    {
        return QMetaObject::invokeMethod(gallery.get(), "handleCommand", Q_ARG(QVariant, value));
    };
    QCOMPARE(gallery->property("selectedId").toString(), QString("app-0"));
    QVERIFY(command(InputManager::NavigateDown));
    QCOMPARE(gallery->property("selectedId").toString(), QString("app-5"));
    QVERIFY(command(InputManager::NavigateUp));
    QCOMPARE(gallery->property("selectedId").toString(), QString("app-0"));
    QVERIFY(command(InputManager::NavigateUp));
    QCOMPARE(gallery->property("focusArea").toString(), QString("search"));
    QVERIFY(command(InputManager::NavigateDown));
    QCOMPARE(gallery->property("focusArea").toString(), QString("grid"));
    QCOMPARE(gallery->property("selectedId").toString(), QString("app-0"));
    auto* surface = qobject_cast<QQuickItem*>(gallery.get());
    std::function<QQuickItem*(QQuickItem*, const std::function<bool(QQuickItem*)>&)> find;
    find = [&](QQuickItem* item, const std::function<bool(QQuickItem*)>& predicate) -> QQuickItem*
    {
        if (predicate(item))
            return item;
        for (auto* child : item->childItems())
            if (auto* found = find(child, predicate))
                return found;
        return nullptr;
    };
    const auto named = [](const QString& name)
    {
        return [name](QQuickItem* item)
        {
            return item->objectName() == name;
        };
    };
    QTRY_VERIFY(find(surface, named("allAppsTile")));
    auto* tile = find(surface, named("allAppsTile"));
    auto* image = find(tile,
                       [&](QQuickItem* item)
                       {
                           return item->property("source").toUrl() == QUrl::fromLocalFile(logoPath);
                       });
    auto* label = find(tile,
                       [](QQuickItem* item)
                       {
                           return item->property("text").toString() == "App 0";
                       });
    QVERIFY(image);
    QVERIFY(label);
    QTRY_VERIFY(image->isVisible());
    const QRectF imageBounds(image->mapToItem(tile, QPointF()), image->size());
    const QRectF labelBounds(label->mapToItem(tile, QPointF()), label->size());
    QVERIFY2(imageBounds.bottom() <= labelBounds.top(), "App artwork overlaps its name");
    QVERIFY(imageBounds.left() >= 0 && imageBounds.right() <= tile->width());
    const auto originalAppearance = gallery->property("appearance");
    gallery->setProperty("appearance",
                         QVariantMap{{"surfaceColor", "#103b38"},
                                     {"textColor", "#f5e9cd"},
                                     {"selectedColor", "#f5e9cd"},
                                     {"selectedTextColor", "#121212"}});
    QTRY_COMPARE(label->property("color").value<QColor>(), QColor("#121212"));
    gallery->setProperty("appearance", originalAppearance);
    const auto artifacts = qEnvironmentVariable("ISOLDE_TEST_ARTIFACTS");
    if (!artifacts.isEmpty())
        QVERIFY(window.grabWindow().save(artifacts + "/studio-test-app-gallery-grid.png"));
    gallery->setProperty("galleryPresentation",
                         QVariantMap{{"layout", "grid"}, {"columns", 5}, {"showArtwork", false}});
    QTRY_VERIFY(!tile->property("showLogo").toBool());
    QVERIFY(!image->isVisible());
    gallery->setProperty("galleryPresentation",
                         QVariantMap{{"layout", "list"}, {"showArtwork", true}, {"showLabels", true}});
    QTRY_VERIFY(find(surface, named("allAppsListCard")));
    auto* list = find(surface, named("allAppsListCard"));
    auto* listArt = find(list, named("cardArtwork"));
    QVERIFY(listArt);
    QVERIFY(!listArt->isVisible());
    auto* listIcon = find(list, named("launcherArtwork"));
    QVERIFY(listIcon);
    QTRY_VERIFY(listIcon->isVisible());
    QCOMPARE(listIcon->property("source").toUrl(), QUrl::fromLocalFile(logoPath));
    auto* listLabel = find(list,
                           [](QQuickItem* item)
                           {
                               return item->isVisible() && item->property("text").toString() == "App 0";
                           });
    QVERIFY(listLabel);
    QVERIFY(listIcon->mapToItem(list, QPointF(listIcon->width(), 0)).x() <= listLabel->mapToItem(list, QPointF()).x());
    gallery->setProperty("galleryPresentation",
                         QVariantMap{{"layout", "list"}, {"showArtwork", false}, {"showLabels", true}});
    QTRY_VERIFY(!listIcon->isVisible());
    gallery->setProperty("galleryPresentation",
                         QVariantMap{{"layout", "list"}, {"showArtwork", true}, {"showLabels", false}});
    QTRY_VERIFY(listIcon->isVisible());
    QTRY_VERIFY(!listLabel->isVisible());
    gallery->setProperty("galleryPresentation",
                         QVariantMap{{"layout", "list"}, {"showArtwork", true}, {"showLabels", true}});
    QTest::qWait(100);
    auto* gridItem = qobject_cast<QQuickItem*>(grid);
    QVERIFY(gridItem);
    auto* title = find(surface, named("appFolderTitle"));
    QVERIFY(title);
    QCOMPARE(title->property("text").toString(), QString("More"));
    const auto titleBottom = title->mapToItem(surface, QPointF(0, title->height())).y();
    const auto gridTop = gridItem->mapToItem(surface, QPointF()).y();
    QVERIFY(gridTop >= titleBottom && gridTop - titleBottom <= 32);
    QVERIFY(list->mapToItem(surface, QPointF()).y() >= gridItem->mapToItem(surface, QPointF()).y() - 4);
    if (!artifacts.isEmpty())
        QVERIFY(window.grabWindow().save(artifacts + "/studio-test-app-gallery-list.png"));
}
void
HomeNavigationTests::customizeOpensStudioAndPreservesDirtyExit()
{
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout home(&registry);
    InputManager input;
    const auto user = dir.filePath("home.json");
    QVERIFY(home.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), user));
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(CUSTOMIZE_QML)));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(1280, 720);
    std::unique_ptr<QObject> root(component.createWithInitialProperties(
        {{"layoutModel", QVariant::fromValue(&home)}, {"width", 1280}, {"height", 720}}));
    QVERIFY(root);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    auto* studio = root->findChild<QObject*>("pageStudio");
    QVERIFY(studio);
    QTRY_VERIFY(studio->property("open").toBool());
    QCOMPARE(studio->property("mode").toString(), QString("canvas"));
    QVERIFY(studio->property("toolbarFocus").toBool());
    QVERIFY(!root->findChild<QObject*>("designEditor"));
    auto command = [&](int key)
    {
        QVERIFY(QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, key)));
        QCoreApplication::processEvents();
    };
    command(InputManager::Confirm);
    command(InputManager::NavigateDown);
    command(InputManager::Confirm);
    QCOMPARE(studio->property("mode").toString(), QString("pageStarters"));
    command(InputManager::Confirm); // Select Blank page.
    auto* session = qobject_cast<StudioSession*>(studio->property("session").value<QObject*>());
    QVERIFY(session);
    QVERIFY(session->isDirty());
    QVERIFY(!QFile::exists(user));
    command(InputManager::Back);
    command(InputManager::Back);
    QCOMPARE(studio->property("mode").toString(), QString("dirty"));
    command(InputManager::Confirm); // Keep editing, not a legacy editor underneath.
    QVERIFY(studio->property("open").toBool());
    QVERIFY(session->isDirty());
    root->setProperty("visible", false);
    QCoreApplication::processEvents();
    QVERIFY(!session->active());
    QVERIFY(!QFile::exists(user));
    root->setProperty("visible", true);
    QTRY_VERIFY2(studio->property("open").toBool(),
                 qPrintable(QString("visible=%1 ready=%2 editing=%3 skins=%4 session=%5")
                                .arg(root->property("visible").toBool())
                                .arg(root->property("ready").toBool())
                                .arg(root->property("editing").toBool())
                                .arg(root->findChild<QObject*>("skinLibrary")->property("open").toBool())
                                .arg(studio->property("session").value<QObject*>() != nullptr)));
    QCOMPARE(studio->property("pageId").toString(), QString());
}

void
HomeNavigationTests::pageComposerAndIndependentKodiWidgets()
{
    QTemporaryDir dir;
    QLocalServer server;
    QVERIFY(server.listen(dir.filePath("rpc.sock")));
    int reads = 0, plays = 0, rejectedReads = 0, rejectedArtwork = 0;
    QJsonObject played;
    QImage image(20, 30, QImage::Format_RGB32);
    image.fill(QColor("#886677"));
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    connect(
        &server,
        &QLocalServer::newConnection,
        &server,
        [&]
        {
            while (server.hasPendingConnections())
            {
                auto* socket = server.nextPendingConnection();
                connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
                connect(
                    socket,
                    &QLocalSocket::readyRead,
                    socket,
                    [&, socket]
                    {
                        const auto bytes = socket->property("input").toByteArray() + socket->readAll();
                        socket->setProperty("input", bytes);
                        if (!bytes.endsWith('\n'))
                            return;
                        const auto request = QJsonDocument::fromJson(bytes).object();
                        const auto method = request["method"].toString();
                        QJsonObject result;
                        if (method == "JSONRPC.Version")
                            result = {{"version", QJsonObject{{"major", 13}}}};
                        else if (method == "Isolde.GetArtwork")
                        {
                            if (rejectedArtwork > 0)
                            {
                                --rejectedArtwork;
                                socket->write(QJsonDocument(QJsonObject{{"jsonrpc", "2.0"},
                                                                        {"id", request["id"]},
                                                                        {"error",
                                                                         QJsonObject{{"code", -32000},
                                                                                     {"message", "Kodi starting"}}}})
                                                  .toJson(QJsonDocument::Compact) +
                                              '\n');
                                socket->disconnectFromServer();
                                return;
                            }
                            result = {{"mime", "image/png"}, {"data", QString::fromLatin1(png.toBase64())}};
                        }
                        else if (method == "Isolde.PlayMovie" || method == "Isolde.PlayEpisode")
                        {
                            ++plays;
                            played = request["params"].toObject();
                            result = {{"state", "playing"}, {"home", false}};
                        }
                        else if (method.startsWith("Isolde.Playback"))
                            result = {{"state", method == "Isolde.PlaybackControl" ? "ended" : "playing"},
                                      {"home", false}};
                        else
                        {
                            ++reads;
                            if (rejectedReads > 0)
                            {
                                --rejectedReads;
                                socket->write(QJsonDocument(QJsonObject{{"jsonrpc", "2.0"},
                                                                        {"id", request["id"]},
                                                                        {"error",
                                                                         QJsonObject{{"code", -32000},
                                                                                     {"message", "Kodi starting"}}}})
                                                  .toJson(QJsonDocument::Compact) +
                                              '\n');
                                socket->disconnectFromServer();
                                return;
                            }
                            const auto key = method == "VideoLibrary.GetTVShows"    ? "tvshows"
                                             : method == "VideoLibrary.GetEpisodes" ? "episodes"
                                                                                    : "movies";
                            QJsonArray items;
                            const int end = qMin(8, request["params"].toObject()["limits"].toObject()["end"].toInt(8));
                            const bool newest =
                                request["params"].toObject()["sort"].toObject()["method"] == "lastplayed";
                            for (int offset = 0; offset < end; ++offset)
                            {
                                const int i = newest ? 8 - offset : offset + 1;
                                items.append(QJsonObject{
                                    {key == QString("movies")     ? "movieid"
                                     : key == QString("episodes") ? "episodeid"
                                                                  : "tvshowid",
                                     i},
                                    {"title", QString("Kodi title %1").arg(i)},
                                    {"year", 2020 + i},
                                    {"lastplayed", QString("2026-10-%1 12:00:00").arg(i, 2, 10, QChar('0'))},
                                    {"resume", QJsonObject{{"position", i * 10}, {"total", 120}}}});
                            }
                            result = {{key, items}, {"limits", QJsonObject{{"start", 0}, {"end", end}, {"total", 8}}}};
                        }
                        socket->write(
                            QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", request["id"]}, {"result", result}})
                                .toJson(QJsonDocument::Compact) +
                            '\n');
                        socket->disconnectFromServer();
                    });
            }
        });
    AppRegistry registry;
    HomeLayout home(&registry);
    QVERIFY(home.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), dir.filePath("home.json")));
    KodiMedia player("page-ui", nullptr, dir.path());
    PageData data("page-ui", &player, nullptr, dir.path());
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    engine.rootContext()->setContextProperty("isoldeVersion", "0.0.1.2");
    QQmlComponent settings(
        &engine,
        QUrl::fromLocalFile(QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir().filePath("LegacyCustomizeHomeView.qml")));
    QVERIFY2(settings.isReady(), qPrintable(settings.errorString()));
    std::unique_ptr<QObject> controls(settings.createWithInitialProperties({{"items", home.items()},
                                                                            {"availableApps", QVariantList{}},
                                                                            {"artwork", QVariantList{}},
                                                                            {"themes", QVariantList{}},
                                                                            {"width", 1280},
                                                                            {"height", 800}}));
    QVERIFY(controls);
    auto control = [&](int value)
    {
        return QMetaObject::invokeMethod(controls.get(), "handleCommand", Q_ARG(QVariant, value));
    };
    controls->setProperty("actionIndex", 25);
    QVERIFY(control(InputManager::Confirm));
    auto* manager = controls->findChild<QObject*>("pageManager");
    QVERIFY(manager);
    manager->setProperty("operation", 3);
    QVERIFY(control(InputManager::Confirm));
    auto* keyboard = manager->findChild<QObject*>("pageNameKeyboard");
    QVERIFY(keyboard);
    QVERIFY(QMetaObject::invokeMethod(keyboard, "accepted", Q_ARG(QString, QString("My cinema"))));
    QCOMPARE(home.pages().size(), 1);
    const auto pageId = home.pages()[0].toMap()["id"].toString();
    auto* page = qobject_cast<PageModel*>(home.pageModel(pageId));
    QVERIFY(page);
    manager->setProperty("operation", 1);
    QVERIFY(control(InputManager::Confirm));
    QTRY_VERIFY(manager->property("editModel").value<QObject*>());
    QVERIFY(control(InputManager::Back));
    QVERIFY(control(InputManager::Back));
    const auto second = page->addLibraryWidget("Keep watching", "movies");
    QVERIFY(!second.isEmpty());
    QVERIFY(page->setSectionPresentation(second,
                                         {{"variant", "library"},
                                          {"height", 300},
                                          {"libraryView", "continue"},
                                          {"libraryLayout", "row"},
                                          {"libraryColumns", 3}}));
    QQmlComponent component(&engine,
                            QUrl::fromLocalFile(QFileInfo(QStringLiteral(HOME_QML)).dir().filePath("PageSurface.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(component.createWithInitialProperties({{"layoutModel", QVariant::fromValue(&home)},
                                                                         {"provider", QVariant::fromValue(&data)},
                                                                         {"availableApps", QVariantList{}},
                                                                         {"artwork", QVariantList{}},
                                                                         {"themes", QVariantList{}},
                                                                         {"width", 1280},
                                                                         {"height", 800}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(1280, 800);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QMetaObject::invokeMethod(root.get(),
                                      "showPage",
                                      Q_ARG(QVariant, pageId),
                                      Q_ARG(QVariant, QString("original-card")),
                                      Q_ARG(QVariant, false)));
    QTRY_COMPARE(reads, 2);
    auto* one = qobject_cast<KodiMedia*>(
        data.client(pageId + ".library", page->categories()[0].toMap()["presentation"].toMap()));
    auto* two = qobject_cast<KodiMedia*>(
        data.client(pageId + "." + second, page->categories()[1].toMap()["presentation"].toMap()));
    QVERIFY(one);
    QVERIFY(two);
    QVERIFY(one != two);
    QTRY_VERIFY(one->connected());
    QTRY_VERIFY(two->connected());
    one->selectIndex(3);
    QCOMPARE(two->selectedIndex(), 0);
    auto style = page->categories()[0].toMap()["presentation"].toMap();
    style["panelOpacity"] = 0.7;
    style["libraryCardStyle"] = "orb";
    QVERIFY(page->setSectionPresentation("library", style));
    QTest::qWait(100);
    QCOMPARE(reads, 2);
    QCOMPARE(one->selectedIndex(), 3);
    auto command = [&](int value)
    {
        return QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value));
    };
    QVERIFY(command(InputManager::NavigateRight));
    QCOMPARE(one->selectedIndex(), 4);
    QVERIFY(command(InputManager::NavigateLeft));
    QCOMPARE(one->selectedIndex(), 3);
    QVERIFY(command(InputManager::Confirm));
    QTRY_COMPARE(plays, 1);
    QCOMPARE(played["movieid"].toInt(), 4);
    QCOMPARE(played["resume"].toBool(), true);
    QVERIFY(QMetaObject::invokeMethod(
        root.get(), "restoreOrigin", Q_ARG(QVariant, QString("tab-original-home")), Q_ARG(QVariant, false)));
    auto* content = root->findChild<QObject*>("pageContent");
    QVERIFY(content);
    QVERIFY(!content->property("recoveryFocused").toBool());
    player.playbackControl("stop");
    QTRY_VERIFY(!player.playbackActive());
    QVERIFY(command(InputManager::Back)); // Leave widget without leaving page.
    QVERIFY(root->property("open").toBool());
    const auto another = home.createPage("Another", "blank");
    QVERIFY(!another.isEmpty());
    QVERIFY(QMetaObject::invokeMethod(
        root.get(), "showPage", Q_ARG(QVariant, another), Q_ARG(QVariant, QString("link")), Q_ARG(QVariant, false)));
    QVERIFY(command(InputManager::Back));
    QCOMPARE(root->property("activeId").toString(), pageId);
    QSignalSpy closed(root.get(), SIGNAL(closed(QString)));
    QVERIFY(command(InputManager::Home));
    QVERIFY(!root->property("open").toBool());
    QCOMPARE(closed.last()[0].toString(), QString("original-card"));
    root.reset();
    QTest::qWait(150);
    const auto readsBeforeWidget = reads;
    QQmlComponent widget(
        &engine, QUrl::fromLocalFile(QFileInfo(QStringLiteral(HOME_QML)).dir().filePath("PageLibraryWidget.qml")));
    QVERIFY2(widget.isReady(), qPrintable(widget.errorString()));
    // A fresh shelf can request setup, but previews and activity history cannot.
    std::unique_ptr<QObject> emptyShelf(widget.createWithInitialProperties(
        {{"provider", QVariant::fromValue(static_cast<QObject*>(nullptr))}, {"widgetKey", "empty-movies"},
         {"style", QVariantMap{{"libraryKind", "movies"}}}, {"width", 800}, {"height", 300}}));
    QVERIFY(emptyShelf);
    QSignalSpy setupRequest(emptyShelf.get(), SIGNAL(addMediaRequested()));
    QVERIFY(emptyShelf->property("needsMediaSetup").toBool());
    QVERIFY(QMetaObject::invokeMethod(emptyShelf.get(), "handleCommand", Q_ARG(QVariant, int(InputManager::Confirm))));
    QCOMPARE(setupRequest.count(), 1);
    emptyShelf->setProperty("readOnly", true);
    QVERIFY(!emptyShelf->property("needsMediaSetup").toBool());
    emptyShelf->setProperty("readOnly", false);
    emptyShelf->setProperty("style", QVariantMap{{"libraryKind", "history"}});
    QVERIFY(!emptyShelf->property("needsMediaSetup").toBool());
    std::unique_ptr<QObject> frozen(
        widget.createWithInitialProperties({{"provider", QVariant::fromValue(&data)},
                                            {"widgetKey", "frozen-widget"},
                                            {"style", QVariantMap{{"libraryKind", "movies"}, {"libraryView", "all"}}},
                                            {"readOnly", true},
                                            {"width", 800},
                                            {"height", 300}}));
    QVERIFY(frozen);
    QTRY_COMPARE(reads, readsBeforeWidget + 1);
    QTest::qWait(100);
    frozen->setProperty("readOnly", false);
    QVERIFY(!frozen->property("needsMediaSetup").toBool());
    frozen->setProperty("readOnly", true);
    const auto beforeReads = reads, beforePlays = plays;
    frozen->setProperty("frozen", true);
    frozen->setProperty("style",
                        QVariantMap{{"libraryKind", "movies"}, {"libraryView", "recent"}, {"surfaceColor", "#123456"}});
    QTest::qWait(100);
    QCOMPARE(reads, beforeReads);
    QVERIFY(QMetaObject::invokeMethod(frozen.get(), "handleCommand", Q_ARG(QVariant, InputManager::Confirm)));
    QCOMPARE(plays, beforePlays);
    frozen->setProperty("frozen", false);
    QTRY_COMPARE(reads, beforeReads + 1);
    data.invalidate("Profile closed");
    QVERIFY(!data.client("late", {}));
    QVERIFY(!data.artwork("movie", 1));
    data.refresh(one);
    QTest::qWait(100);
    QCOMPARE(reads, beforeReads + 1);
    KodiMedia startingPlayer("starting-profile", nullptr, dir.path());
    PageData startingData("starting-profile", &startingPlayer, nullptr, dir.path());
    rejectedReads = 1;
    auto* early =
        qobject_cast<KodiMedia*>(startingData.client("early", {{"libraryKind", "movies"}, {"libraryView", "watched"}}));
    QVERIFY(early);
    QTRY_VERIFY(!early->busy());
    QVERIFY(!early->connected());
    rejectedArtwork = 1;
    auto* earlyArt = qobject_cast<KodiArtwork*>(startingData.artwork("episode", 1));
    QVERIFY(earlyArt);
    QTRY_COMPARE(earlyArt->status(), QString("Artwork unavailable"));
    QVERIFY(earlyArt->source().isEmpty());
    startingPlayer.refresh();
    QTRY_VERIFY(startingPlayer.connected());
    QTRY_VERIFY(early->connected());
    QCOMPARE(early->movies().size(), 8);
    QTRY_VERIFY(earlyArt->source().startsWith("data:image/png;base64,"));
    QCOMPARE(startingData.artwork("episode", 1), earlyArt);
    const QVariantMap historyStyle{{"libraryKind", "history"},
                                   {"libraryView", "watched"},
                                   {"libraryLimit", 16},
                                   {"libraryColumns", 5},
                                   {"libraryChrome", false},
                                   {"libraryLayout", "row"}};
    QVERIFY(!startingData.client("invalid-history", {{"libraryKind", "history"}, {"libraryView", "recent"}}));
    std::unique_ptr<QObject> history(
        widget.createWithInitialProperties({{"provider", QVariant::fromValue(&startingData)},
                                            {"widgetKey", "history-widget"},
                                            {"style", historyStyle},
                                            {"width", 800},
                                            {"height", 300}}));
    QVERIFY(history);
    auto* historyClient = qobject_cast<KodiMedia*>(startingData.client("history-widget", historyStyle));
    QVERIFY(historyClient);
    QTRY_VERIFY(historyClient->connected());
    QCOMPARE(historyClient->items().size(), 16);
    const auto historyActions = history->property("actions");
    QCOMPARE((historyActions.metaType().id() == qMetaTypeId<QJSValue>() ? historyActions.value<QJSValue>().toVariant()
                                                                        : historyActions)
                 .toStringList(),
             QStringList{"Refresh"});
    historyClient->selectIndex(12);
    auto reduced = historyStyle;
    reduced["libraryLimit"] = 2;
    history->setProperty("style", reduced);
    QTRY_VERIFY(historyClient->connected());
    QTRY_COMPARE(historyClient->selectedIndex(), 1);
    QCOMPARE(historyClient->items().size(), 2);
    const int countReads = reads;
    auto appearanceOnly = reduced;
    appearanceOnly["libraryColumns"] = 1;
    appearanceOnly["radius"] = 22;
    history->setProperty("style", appearanceOnly);
    QTest::qWait(50);
    QCOMPARE(reads, countReads);
    QCOMPARE(historyClient->items().size(), 2);
    auto* otherHistory = qobject_cast<KodiMedia*>(startingData.client("independent-history", historyStyle));
    QVERIFY(otherHistory);
    QVERIFY(otherHistory != historyClient);
    QTRY_VERIFY(otherHistory->connected());
    QCOMPARE(otherHistory->selectedIndex(), 0);
    AppDefinition historyApp;
    historyApp.id = "history-fixture";
    historyApp.name = "History fixture";
    historyApp.type = "web";
    QVERIFY(registry.addApp(historyApp));
    SessionManager historySessions(&registry);
    KodiService historyService("starting-profile");
    ActionDispatcher historyActionsDispatcher(&registry, &historySessions, &startingPlayer, &historyService);
    QSignalSpy historyFocus(&historyActionsDispatcher, &ActionDispatcher::restoreFocusRequested);
    startingData.setApplications(&registry, &historySessions, &historyActionsDispatcher);
    QVERIFY(historySessions.launch(historyApp.id));
    historySessions.goHome(); // Not selected: nothing is observed.
    auto appStyle = historyStyle;
    appStyle["historyApps"] = QVariantList{historyApp.id};
    auto* appHistory = qobject_cast<KodiMedia*>(startingData.client("app-history", appStyle));
    QVERIFY(appHistory);
    QTRY_VERIFY(appHistory->connected());
    const auto disabledHistory = appHistory->items();
    QVERIFY(std::none_of(disabledHistory.cbegin(),
                         disabledHistory.cend(),
                         [](const QVariant& item)
                         {
                             return item.toMap()["mediaType"] == "app";
                         }));
    QVERIFY(historySessions.launch(historyApp.id));
    QTRY_VERIFY(!appHistory->busy());
    historySessions.goHome();
    QTRY_VERIFY(!appHistory->busy());
    QCOMPARE(appHistory->items()[0].toMap()["appId"].toString(), historyApp.id);
    QTRY_COMPARE(historyClient->items().size(), 2);
    QTRY_COMPARE(otherHistory->items().size(), 16);
    startingData.activate(appHistory, 0, true, "history-origin");
    QCOMPARE(historySessions.currentAppId(), historyApp.id);
    historySessions.goHome();
    QTRY_VERIFY(!appHistory->busy());
    QCOMPARE(historyFocus.last()[0].toString(), QString("history-origin"));
    startingData.activate(appHistory, 0, true, "../unsafe-origin");
    QVERIFY(!historySessions.hasActiveSession());
    QVERIFY(registry.removeApp(historyApp.id));
    QTRY_VERIFY(!appHistory->busy());
    const auto withoutApp = appHistory->items();
    QVERIFY(std::none_of(withoutApp.cbegin(),
                         withoutApp.cend(),
                         [](const QVariant& item)
                         {
                             return item.toMap()["mediaType"] == "app";
                         }));
    QVERIFY(registry.addApp(historyApp));
    QTRY_VERIFY(!appHistory->busy());
    QCOMPARE(appHistory->items()[0].toMap()["appId"].toString(), historyApp.id);
    // A backend that fails after entering Running must roll back its opening reference.
    const auto priorOpening = appHistory->items()[0].toMap()["viewedAt"];
    QTest::qWait(1100); // Make rollback observable even with Kodi-compatible second-resolution dates.
    QVERIFY(historySessions.launch(historyApp.id));
    historySessions.sessionFailed(historyApp.id, "Fixture backend failed after start");
    historySessions.goHome();
    QTRY_VERIFY(!appHistory->busy());
    QCOMPARE(appHistory->items()[0].toMap()["viewedAt"], priorOpening);
    startingData.unavailable("Bridge offline");
    QVERIFY(historyClient->items().isEmpty());
    historyClient->refresh();
    QTRY_VERIFY(historyClient->connected());
    QCOMPARE(historyClient->items().size(), 2);
    startingData.invalidate("Profile closed");
    QVERIFY(!startingData.client("history-widget", historyStyle));
    QVERIFY(historyClient->items().isEmpty());
    const int closedReads = reads;
    historyClient->refresh();
    historyClient->openHistory(10);
    QTest::qWait(50);
    QCOMPARE(reads, closedReads);
    QVERIFY(historySessions.launch(historyApp.id));
    historySessions.goHome();
    QTest::qWait(50);
    QCOMPARE(reads, closedReads);
    QVERIFY(appHistory->items().isEmpty());
    QVERIFY(!data.client("still-closed", {})); // Bridge readiness cannot revive a torn-down profile.
    QVERIFY(home.addWidget("text"));
    QCOMPARE(home.items().last().toMap()["presentation"].toMap()["subtitle"].toString(), QString("Your message"));
    QQmlComponent legacy(&engine, QUrl::fromLocalFile(QStringLiteral(HOME_QML)));
    std::unique_ptr<QObject> legacyHome(legacy.createWithInitialProperties({{"items", home.items()},
                                                                            {"sections", home.sections()},
                                                                            {"brandVisible", false},
                                                                            {"backgroundStart", QColor("#101014")},
                                                                            {"backgroundEnd", QColor("#101014")},
                                                                            {"tileRoundness", 0.18},
                                                                            {"internetAvailable", true},
                                                                            {"localNetworkAvailable", true},
                                                                            {"hasContextualSources", false},
                                                                            {"width", 1280},
                                                                            {"height", 800}}));
    QVERIFY2(legacyHome, qPrintable(legacy.errorString()));
    qobject_cast<QQuickItem*>(legacyHome.get())->setParentItem(window.contentItem());
    // Repeater delegates belong to the visual tree, not necessarily QObject's ownership tree.
    std::function<QQuickItem*(QQuickItem*)> findText = [&](QQuickItem* item) -> QQuickItem*
    {
        if (item->objectName() == "legacyTextWidget-text")
            return item;
        for (auto* child : item->childItems())
            if (auto* found = findText(child))
                return found;
        return nullptr;
    };
    QTRY_VERIFY(findText(qobject_cast<QQuickItem*>(legacyHome.get())));
    QCOMPARE(findText(qobject_cast<QQuickItem*>(legacyHome.get()))->property("kind").toString(), QString("text"));
    QVERIFY(!home.addLibraryWidget("Home movies", "movies").isEmpty());
    QVERIFY(home.composition()["enabled"].toBool());
}
void
HomeNavigationTests::skinsAndDesignAreReachableFromSettings()
{
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout home(&registry);
    QVERIFY(home.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), dir.filePath("home.json")));
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    QQmlComponent component(
        &engine,
        QUrl::fromLocalFile(QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir().filePath("LegacyCustomizeHomeView.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(component.createWithInitialProperties({{"items", home.items()},
                                                                         {"availableApps", QVariantList{}},
                                                                         {"artwork", QVariantList{}},
                                                                         {"themes", QVariantList{}},
                                                                         {"width", 1280},
                                                                         {"height", 800}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(1280, 800);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    auto command = [&](int value)
    {
        return QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value));
    };
    auto* skins = root->findChild<QObject*>("skinLibrary");
    QVERIFY(skins);
    auto* editor = root->findChild<QObject*>("homeDesignEditor");
    QVERIFY(editor);
    root->setProperty("actionIndex", 23);
    QVERIFY(command(InputManager::Confirm));
    QVERIFY(root->property("editing").toBool());
    QVERIFY(command(InputManager::NavigateDown));
    QVERIFY(command(InputManager::NavigateDown)); // Pastel sky
    QVERIFY(command(InputManager::Confirm));
    QVERIFY(skins->property("confirming").toBool());
    HomeLayout packaged(&registry);
    QVERIFY(packaged.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), dir.filePath("packaged.json")));
    QCOMPARE(home.composition(), packaged.composition()); // Confirmation does not mutate Home.
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(home.composition()["headerMode"].toString(), QString("identity"));
    QVERIFY(command(InputManager::NavigateRight));
    QVERIFY(command(InputManager::Confirm));
    auto* keyboard = skins->findChild<QObject*>("skinNameKeyboard");
    QVERIFY(keyboard);
    const auto skinCount = home.skins().size();
    QVERIFY(QMetaObject::invokeMethod(keyboard, "accepted", Q_ARG(QString, QString("My clouds"))));
    QCOMPARE(home.skins().size(), skinCount + 1);
    const auto id = home.skins().last().toMap()["id"].toString();
    QVERIFY(command(InputManager::Back));
    QVERIFY(!root->property("editing").toBool());
    root->setProperty("actionIndex", 24);
    QVERIFY(command(InputManager::Confirm));
    auto listValue = [](const QVariant& v)
    {
        return v.metaType() == QMetaType::fromType<QJSValue>() ? v.value<QJSValue>().toVariant().toList() : v.toList();
    };
    auto select = [&](const QString& key)
    {
        const auto fields = listValue(editor->property("fields"));
        for (int i = 0; i < fields.size(); ++i)
            if (fields[i].toMap()["key"] == key)
            {
                editor->setProperty("selected", i + 2);
                return true;
            }
        return false;
    };
    QVERIFY(select("gap"));
    QVERIFY(command(InputManager::NavigateRight));
    QCOMPARE(home.composition()["gap"].toInt(), 10);
    editor->setProperty("scope", 1);
    editor->setProperty("target", 1); // favorites
    QVERIFY(select("blur"));
    QVERIFY(command(InputManager::NavigateLeft));
    QCOMPARE(home.categories()[1].toMap()["presentation"].toMap()["blur"].toDouble(), 0.65);
    editor->setProperty("scope", 2);
    editor->setProperty("target", 0);
    QVERIFY(select("diameter"));
    QVERIFY(command(InputManager::NavigateRight));
    QCOMPARE(home.components()[0].toMap()["presentation"].toMap()["diameter"].toDouble(), 112.0);
    editor->setProperty("target", 10);
    QVERIFY(select("diameter"));
    QVERIFY(command(InputManager::NavigateRight));
    QCOMPARE(home.components()[10].toMap()["presentation"].toMap()["diameter"].toDouble(),
             72.0); // Inherits Favorites' 70, not the generic 110.
    // Save a changed design, switch away, and recover it using only the library's remote route.
    const auto customized = home.saveSkin("Changed clouds");
    QVERIFY(!customized.isEmpty());
    QVERIFY(command(InputManager::Back));
    QVERIFY(home.applySkin("builtin-default"));
    root->setProperty("actionIndex", 23);
    QVERIFY(command(InputManager::Confirm));
    const auto entries = home.skins();
    for (int i = 0; i < entries.size(); ++i)
        if (entries[i].toMap()["id"] == customized)
            skins->setProperty("selected", i);
    QVERIFY(command(InputManager::Confirm));
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(home.composition()["gap"].toInt(), 10);
    QVERIFY(command(InputManager::Back));
    QVERIFY(home.applySkin(id));
    QCOMPARE(home.composition()["gap"].toInt(), 9);
    QVERIFY2(home.applySkin("builtin-lounge"), qPrintable(home.errorString()));
    // The legacy editor retains coverage of both standing reference documents.
    for (const auto& fixture :
         {QStringLiteral(REFERENCE_DIR), QStringLiteral(REFERENCE_DIR) + "/../home-pastel-reference"})
    {
        QVERIFY(home.load(fixture + "/recreation-config.json", dir.filePath(QFileInfo(fixture).fileName() + ".json")));
        for (int scope : {1, 2})
        {
            editor->setProperty("scope", scope);
            QSet<QString> keys;
            for (const auto& field : listValue(editor->property("fields")))
                keys.insert(field.toMap()["key"].toString().section('.', 0, 0));
            const auto entries = scope == 1 ? home.categories() : home.components();
            for (const auto& entry : entries)
            {
                const auto style = entry.toMap()["presentation"].toMap();
                // Placed v2 fixture controls belong to Page Studio. The legacy
                // inspector cannot edit grid/group/library composition data.
                if (home.composition().contains("grid"))
                {
                    QVERIFY(
                        ComponentSchema::validPresentation(style, true, entry.toMap()["componentType"] == "container"));
                    continue;
                }
                for (auto it = style.cbegin(); it != style.cend(); ++it)
                    QVERIFY2(keys.contains(it.key()), qPrintable(it.key()));
            }
        }
    }
}
void
HomeNavigationTests::retainsExactOriginAndRecoversWithoutHomeButton()
{
    QQmlEngine engine;
    InputManager input;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("isoldeVersion", "0.0.1.2");
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(HOME_QML)));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    auto tile = [](const QString& id) -> QVariantMap
    {
        return {{"id", id},
                {"kind", "action"},
                {"name", id},
                {"symbol", "A"},
                {"accent", "#556677"},
                {"section", "Test"},
                {"size", "standard"},
                {"action", QVariantMap{{"type", "launch-app"}, {"appId", "shared-handler"}}}};
    };
    QVariantList items{tile("tile-a"), tile("tile-b"), tile("tile-c")};
    const auto sections = [](const QVariantList& values) -> QVariantList
    {
        return {QVariantMap{{"id", "test"}, {"name", "Test"}, {"items", values}}};
    };
    std::unique_ptr<QObject> root(component.createWithInitialProperties({{"items", items},
                                                                         {"sections", sections(items)},
                                                                         {"brandVisible", false},
                                                                         {"backgroundStart", QColor("#111111")},
                                                                         {"backgroundEnd", QColor("#222222")},
                                                                         {"tileRoundness", 0.18},
                                                                         {"internetAvailable", true},
                                                                         {"localNetworkAvailable", true},
                                                                         {"hasContextualSources", false},
                                                                         {"width", 1280},
                                                                         {"height", 720}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(1280, 720);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    QSignalSpy activated(root.get(), SIGNAL(actionActivated(QVariant, QString)));
    QSignalSpy settings(root.get(), SIGNAL(settingsRequested(int)));
    QVERIFY(activated.isValid());
    QVERIFY(settings.isValid());
    auto command = [&](int value)
    {
        return QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value));
    };
    auto restore = [&](const QString& id)
    {
        return QMetaObject::invokeMethod(root.get(), "restoreFocus", Q_ARG(QVariant, id));
    };
    root->setProperty("focusedIndex", 1);
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(activated.last()[1].toString(), QString("tile-b")); // same handler, different tile
    items.move(1, 0);
    root->setProperty("sections", sections(items));
    root->setProperty("items", items);
    QCOMPARE(root->property("focusedItemId").toString(), QString("tile-b"));
    QCOMPARE(root->property("focusedIndex").toInt(), 0);
    root->setProperty("focusedIndex", 2);
    QVERIFY(restore("tile-b"));
    QCOMPARE(root->property("focusedIndex").toInt(), 0);
    items.removeFirst();
    root->setProperty("sections", sections(items));
    root->setProperty("items", items);
    QVERIFY(restore("tile-b")); // deleted origin falls back to surviving item
    QCOMPARE(root->property("focusedItemId").toString(), QString("tile-a"));
    QVERIFY(command(InputManager::NavigateUp));
    QVERIFY(root->property("recoveryFocused").toBool());
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(settings.last()[0].toInt(), -1);
    QVERIFY(command(InputManager::NavigateDown));
    QVERIFY(!root->property("recoveryFocused").toBool());
    auto missing = items[0].toMap();
    missing["unavailableReason"] = "App missing · repair source";
    items[0] = missing;
    root->setProperty("items", items);
    root->setProperty("sections", sections(items));
    const auto launches = activated.size();
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(settings.last()[0].toInt(), 1);
    QCOMPARE(activated.size(), launches);
    root->setProperty("items", QVariantList{});
    root->setProperty("sections", QVariantList{});
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(settings.last()[0].toInt(), -1);
    QVERIFY(command(InputManager::NavigateRight));
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(settings.last()[0].toInt(), 1);
    root->setProperty("items", items);
    root->setProperty("sections", sections(items));
    QVERIFY(command(InputManager::NavigateDown));
    QVERIFY(!root->property("recoveryFocused").toBool());
    // A wide tile must never exceed the two-column renderer on a narrow display.
    root->setProperty("width", 800);
    QTest::qWait(50);
    auto* content = root->findChild<QQuickItem*>("homeContent");
    QVERIFY(content);
    for (const bool brand : {false, true})
        for (const bool sources : {false, true})
        {
            root->setProperty("brandVisible", brand);
            root->setProperty("hasContextualSources", false);
            QVERIFY(QMetaObject::invokeMethod(content->parentItem(), "forceLayout"));
            const auto withoutNotice = content->y();
            root->setProperty("hasContextualSources", sources);
            QVERIFY(QMetaObject::invokeMethod(content->parentItem(), "forceLayout"));
            QCOMPARE(content->y(), withoutNotice); // Discovery never inserts a legacy banner above the measured page.
            QVERIFY(content->height() > 0);
            QVERIFY(content->y() + content->height() <= content->parentItem()->height() + 1);
        }
    root->setProperty("width", 1280);
    root->setProperty("composition",
                      QVariantMap{{"enabled", true},
                                  {"headerMode", "identity"},
                                  {"headerControls", QVariantList{"sources", "settings", "edit"}}});
    root->setProperty("sections",
                      QVariantList{QVariantMap{{"id", "library"},
                                               {"name", "Library"},
                                               {"presentation", QVariantMap{{"variant", "library"}}}}});
    root->setProperty("items", QVariantList{});
    root->setProperty("recoveryFocused", false);
    QVERIFY(command(InputManager::NavigateUp));
    QVERIFY(root->property("recoveryFocused").toBool());
    QCOMPARE(root->property("recoveryIndex").toInt(), 1);
    QVERIFY(QMetaObject::invokeMethod(root.get(), "repairFocus"));
    QVERIFY(root->property("recoveryFocused").toBool());
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(settings.last()[0].toInt(), -1);
    root->setProperty("showEditHeaderControl", false);
    auto* composed = root->findChild<QObject*>("composedHome");
    QVERIFY(composed);
    const auto headerValue = composed->property("headerControls");
    const auto controls = headerValue.metaType() == QMetaType::fromType<QJSValue>()
                              ? headerValue.value<QJSValue>().toVariant().toList()
                              : headerValue.toList();
    QVERIFY(!controls.contains("edit"));
    QVERIFY(controls.contains("settings"));
    std::function<QQuickItem*(QQuickItem*)> settingsControl;
    settingsControl = [&](QQuickItem* item) -> QQuickItem*
    {
        if (item->objectName() == "pageHeader-settings")
            return item;
        for (auto* child : item->childItems())
            if (auto* found = settingsControl(child))
                return found;
        return nullptr;
    };
    auto* settingsButton = settingsControl(qobject_cast<QQuickItem*>(root.get()));
    QVERIFY(settingsButton);
    QTRY_VERIFY(settingsButton->isVisible() && QQmlProperty(settingsButton, "border.width").read().toReal() > 0);
    const auto artifacts = qEnvironmentVariable("ISOLDE_TEST_ARTIFACTS");
    if (!artifacts.isEmpty())
        QVERIFY(window.grabWindow().save(artifacts + "/studio-test-home-settings-focus.png"));

    // The header must return focus to Apps after moving right into Search.
    root->setProperty("composition",
                      QVariantMap{{"enabled", true},
                                  {"headerControls", QVariantList{"search", "settings"}},
                                  {"navigation", QVariantList{QVariantMap{{"id", "home"}, {"name", "Home"}},
                                                              QVariantMap{{"id", "apps"}, {"name", "Apps"}}}}});
    root->setProperty("recoveryFocused", false);
    composed->setProperty("navigationFocused", true);
    composed->setProperty("focusedTab", 0);
    QVERIFY(command(InputManager::NavigateRight));
    QCOMPARE(composed->property("focusedTab").toInt(), 1);
    QVERIFY(command(InputManager::NavigateRight));
    QVERIFY(root->property("recoveryFocused").toBool());
    QCOMPARE(root->property("recoveryIndex").toInt(), 0);
    QVERIFY(command(InputManager::NavigateRight));
    QCOMPARE(root->property("recoveryIndex").toInt(), 1);
    QVERIFY(command(InputManager::NavigateLeft));
    QVERIFY(root->property("recoveryFocused").toBool());
    QCOMPARE(root->property("recoveryIndex").toInt(), 0);
    QVERIFY(command(InputManager::NavigateLeft));
    QVERIFY(!root->property("recoveryFocused").toBool());
    QVERIFY(composed->property("navigationFocused").toBool());
    QCOMPARE(composed->property("focusedTab").toInt(), 1);
    QVariant savedNavigation;
    QVERIFY(QMetaObject::invokeMethod(root.get(), "navigationState", Q_RETURN_ARG(QVariant, savedNavigation),
                                      Q_ARG(QVariant, QString{})));
    QVERIFY(QMetaObject::invokeMethod(root.get(), "resetNavigationState", Q_ARG(QVariant, savedNavigation)));
    QVERIFY(composed->property("navigationFocused").toBool());
    QCOMPARE(composed->property("focusedTab").toInt(), 1);
}
void
HomeNavigationTests::repairsSourceWithRemoteAndCanCancel()
{
    QTemporaryDir dir;
    QFile defaults(dir.filePath("default.json"));
    QVERIFY(defaults.open(QIODevice::WriteOnly));
    defaults.write(
        R"({"schemaVersion":2,"theme":{"backgroundStart":"#111111","backgroundEnd":"#222222"},"components":[{"id":"personal","kind":"app","appId":"missing","size":"wide","opacity":0.4,"schemaVersion":1,"componentType":"launcher","source":{"schemaVersion":1}}]})");
    defaults.close();
    AppRegistry registry;
    QVERIFY(registry.loadFromData(
        R"([{"id":"replacement","name":"Replacement","type":"mock","section":"Apps","accent":"#556677"}])"));
    HomeLayout home(&registry);
    QVERIFY(home.load(defaults.fileName(), dir.filePath("user.json")));
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    QQmlComponent component(
        &engine,
        QUrl::fromLocalFile(QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir().filePath("LegacyCustomizeHomeView.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(component.createWithInitialProperties({{"items", home.items()},
                                                                         {"availableApps", registry.apps()},
                                                                         {"artwork", QVariantList{}},
                                                                         {"themes", QVariantList{}},
                                                                         {"width", 1280},
                                                                         {"height", 720}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    root->setProperty("actionIndex", 20);
    auto command = [&](int value)
    {
        return QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value));
    };
    QVERIFY(command(InputManager::Confirm));
    QVERIFY(root->property("sourceRepairEditing").toBool());
    QVERIFY(root->property("editing").toBool());
    QVERIFY(command(InputManager::Back));
    QVERIFY(!root->property("sourceRepairEditing").toBool());
    QCOMPARE(home.items()[0].toMap()["appId"].toString(), QString("missing"));
    QVERIFY(command(InputManager::Confirm));
    QVERIFY(command(InputManager::Confirm));
    QVERIFY(!root->property("sourceRepairEditing").toBool());
    QCOMPARE(home.items()[0].toMap()["appId"].toString(), QString("replacement"));
    QCOMPARE(home.items()[0].toMap()["id"].toString(), QString("personal"));
    QCOMPARE(home.items()[0].toMap()["size"].toString(), QString("wide"));
    QCOMPARE(home.items()[0].toMap()["opacity"].toDouble(), 0.4);
}
// Exercise the Settings picker path so selecting a skin renders the draft without changing Home.
void HomeNavigationTests::skinPickerPreviewsWithoutApplying()
{
    QTemporaryDir directory;
    AppRegistry registry;
    HomeLayout home(&registry);
    const auto userLayout = directory.filePath("home.json");
    QVERIFY(home.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), userLayout));
    const auto original = home.committedDocument();
    const bool hadUserFile = QFile::exists(userLayout);
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    QQmlComponent component(&engine, QUrl::fromLocalFile(
        QFileInfo(QStringLiteral(HOME_QML)).dir().filePath("SkinPicker.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> picker(component.createWithInitialProperties(
        {{"layoutModel", QVariant::fromValue(&home)}, {"width", 1280}, {"height", 720}}));
    QVERIFY2(picker, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(1280, 720);
    qobject_cast<QQuickItem*>(picker.get())->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QMetaObject::invokeMethod(picker.get(), "begin", Q_ARG(QVariant, QVariant())));
    const auto skins = home.skins();
    // Cover a populated Pastel preview and Arctic's typed packaged preset.
    for (const auto& id : {QString("builtin-pastel"), QString("builtin-arctic")})
    {
        const auto match = std::find_if(skins.cbegin(), skins.cend(),
                                       [&](const QVariant& skin) { return skin.toMap()["id"] == id; });
        QVERIFY(match != skins.cend());
        picker->setProperty("selected", int(std::distance(skins.cbegin(), match)));
        QVERIFY(QMetaObject::invokeMethod(picker.get(), "handleCommand", Q_ARG(QVariant, int(InputManager::Confirm))));
        const auto previewValue = picker->property("previewModel");
        auto* preview = qobject_cast<HomeLayout*>(previewValue.metaType() == QMetaType::fromType<QJSValue>()
            ? previewValue.value<QJSValue>().toQObject() : previewValue.value<QObject*>());
        QVERIFY2(preview, qPrintable(id + ": " + home.errorString()));
        QVERIFY(preview != &home);
        QVERIFY(!preview->components().isEmpty());
        auto* frame = picker->findChild<QQuickItem*>("skinPreviewFrame");
        QVERIFY(frame);
        QTRY_VERIFY(frame->isVisible() && frame->width() > 0);
        const auto artifacts = qEnvironmentVariable("ISOLDE_TEST_ARTIFACTS");
        if (!artifacts.isEmpty())
            QVERIFY(window.grabWindow().save(artifacts + "/studio-test-skin-preview-" + id + ".png"));
        QCOMPARE(home.committedDocument(), original);
        QCOMPARE(QFile::exists(userLayout), hadUserFile);
        QVERIFY(QMetaObject::invokeMethod(picker.get(), "handleCommand", Q_ARG(QVariant, int(InputManager::Back))));
        QVERIFY(!frame->isVisible());
        QVERIFY(!picker->property("detailsVisible").toBool());
    }
}

void
HomeNavigationTests::universalLocalSearchRemoteFlow()
{
    QTemporaryDir directory;
    QLocalServer server;
    QVERIFY(server.listen(directory.filePath("rpc.sock")));
    connect(&server,
            &QLocalServer::newConnection,
            &server,
            [&server]
            {
                while (server.hasPendingConnections())
                {
                    auto* socket = server.nextPendingConnection();
                    connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
                    connect(socket,
                            &QLocalSocket::readyRead,
                            socket,
                            [socket]
                            {
                                const auto bytes = socket->property("input").toByteArray() + socket->readAll();
                                socket->setProperty("input", bytes);
                                if (!bytes.endsWith('\n'))
                                    return;
                                const auto request = QJsonDocument::fromJson(bytes).object();
                                const auto method = request.value("method").toString();
                                QJsonObject result;
                                if (method == "JSONRPC.Version")
                                    result = {{"version", QJsonObject{{"major", 13}}}};
                                else
                                {
                                    const auto params = request.value("params").toObject();
                                    QCOMPARE(params.value("filter").toObject().value("field").toString(),
                                             QString("title"));
                                    QCOMPARE(params.value("filter").toObject().value("operator").toString(),
                                             QString("contains"));
                                    const auto key = method == "VideoLibrary.GetTVShows"    ? QString("tvshows")
                                                     : method == "VideoLibrary.GetEpisodes" ? QString("episodes")
                                                                                            : QString("movies");
                                    const auto idKey = method == "VideoLibrary.GetTVShows"    ? QString("tvshowid")
                                                       : method == "VideoLibrary.GetEpisodes" ? QString("episodeid")
                                                                                              : QString("movieid");
                                    QJsonObject item{{idKey, method == "VideoLibrary.GetTVShows" ? 2 : 5},
                                                     {"title", "Pilot " + key}};
                                    if (method == "VideoLibrary.GetEpisodes")
                                    {
                                        item.insert("showtitle", "Pilot Show");
                                        item.insert("season", 1);
                                        item.insert("episode", 2);
                                    }
                                    result = {{key, QJsonArray{item}},
                                              {"limits", QJsonObject{{"start", 0}, {"end", 1}, {"total", 1}}}};
                                }
                                socket->write(QJsonDocument(QJsonObject{{"jsonrpc", "2.0"},
                                                                        {"id", request.value("id")},
                                                                        {"result", result}})
                                                  .toJson(QJsonDocument::Compact) +
                                              '\n');
                                socket->disconnectFromServer();
                            });
                }
            });

    KodiMedia movieSearch("search-ui", nullptr, directory.path());
    KodiMedia showSearch("search-ui", nullptr, directory.path());
    KodiMedia episodeSearch("search-ui", nullptr, directory.path());
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(COMMAND_CENTER_QML)));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(
        component.createWithInitialProperties({{"apps", QVariantList{}},
                                               {"packages", QVariantList{}},
                                               {"movieSearchClient", QVariant::fromValue(&movieSearch)},
                                               {"showSearchClient", QVariant::fromValue(&showSearch)},
                                               {"episodeSearchClient", QVariant::fromValue(&episodeSearch)},
                                               {"mediaCollections", QVariantList{}},
                                               {"width", 1280},
                                               {"height", 720},
                                               {"open", true}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    QSignalSpy mediaRequested(root.get(), SIGNAL(mediaRequested(QString, int, QString, QString, int, int)));
    root->setProperty("query", "Pilot");
    QTRY_VERIFY(movieSearch.connected());
    QTRY_VERIFY(showSearch.connected());
    QTRY_VERIFY(episodeSearch.connected());
    const auto results = root->property("results").toList();
    bool sawMovie = false, sawShow = false, sawEpisode = false;
    int showResult = -1;
    for (qsizetype index = 0; index < results.size(); ++index)
    {
        const auto result = results[index].toMap();
        if (result.value("kind") != "media")
            continue;
        const auto type = result.value("mediaType").toString();
        sawMovie |= type == "movie";
        sawShow |= type == "show";
        sawEpisode |= type == "episode";
        if (type == "show")
            showResult = static_cast<int>(index);
    }
    QVERIFY(sawMovie);
    QVERIFY(sawShow);
    QVERIFY(sawEpisode);
    QVERIFY(showResult >= 0);
    root->setProperty("selectedIndex", showResult);
    QVERIFY(QMetaObject::invokeMethod(root.get(), "activateSelected"));
    QCOMPARE(mediaRequested.size(), 1);
    QCOMPARE(mediaRequested[0][0].toString(), QString("show"));
    QCOMPARE(mediaRequested[0][1].toInt(), 2);
    QCOMPARE(mediaRequested[0][2].toString(), QString("Pilot"));
    int episodeResult = -1;
    const auto currentResults = root->property("results").toList();
    for (int index = 0; index < currentResults.size(); ++index)
        if (currentResults[index].toMap().value("mediaType") == "episode")
            episodeResult = index;
    QVERIFY(episodeResult >= 0);
    root->setProperty("selectedIndex", episodeResult);
    root->setProperty("focusArea", "results");
    QVERIFY(QMetaObject::invokeMethod(root.get(), "activateSelected"));
    root->setProperty("open", false);
    root->setProperty("open", true);
    QCOMPARE(root->property("selectedIndex").toInt(), episodeResult);
    QCOMPARE(root->property("focusArea").toString(), QString("results"));
    QCOMPARE(root->property("query").toString(), QString("Pilot"));
    QQuickWindow searchWindow;
    searchWindow.resize(1280, 720);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(searchWindow.contentItem());
    searchWindow.show();
    QVariantList manyApps;
    for (int index = 0; index < 60; ++index)
        manyApps.append(QVariantMap{
            {"id", QString("app-%1").arg(index)}, {"name", QString("App %1").arg(index)}, {"type", "desktop"}});
    root->setProperty("apps", manyApps);
    root->setProperty("query", QString());
    root->setProperty("selectedIndex", 59);
    QTRY_VERIFY(root->property("results").toList().size() >= 60);
    auto* scroller = root->findChild<QQuickItem*>("searchResultScroller");
    QVERIFY(scroller);
    std::function<QQuickItem*(QQuickItem*, const QString&)> findResultItem = [&](QQuickItem* parent,
                                                                                 const QString& name) -> QQuickItem*
    {
        if (parent->objectName() == name)
            return parent;
        for (auto* child : parent->childItems())
            if (auto* found = findResultItem(child, name))
                return found;
        return nullptr;
    };
    QQuickItem* selectedRow = nullptr;
    QTRY_VERIFY((selectedRow = findResultItem(qobject_cast<QQuickItem*>(root.get()), "searchResultRow-59")));
    QTRY_VERIFY(selectedRow->y() > 4000);
    QTRY_VERIFY(selectedRow->mapToItem(scroller, QPointF()).y() >= -1);
    QTRY_VERIFY(selectedRow->mapToItem(scroller, QPointF(0, selectedRow->height())).y() <= scroller->height() + 1);
}
void
HomeNavigationTests::appSuppliedIconsUseManagedArtwork()
{
    QTemporaryDir dir;
    const auto previousData = qgetenv("XDG_DATA_HOME"), previousCache = qgetenv("XDG_CACHE_HOME");
    const auto restore = qScopeGuard(
        [&]
        {
            qputenv("XDG_DATA_HOME", previousData);
            qputenv("XDG_CACHE_HOME", previousCache);
        });
    qputenv("XDG_DATA_HOME", dir.filePath("data").toUtf8());
    qputenv("XDG_CACHE_HOME", dir.filePath("cache").toUtf8());
    QVERIFY(QDir().mkpath(dir.filePath("data/applications")));
    QVERIFY(QDir().mkpath(dir.filePath("data/icons/hicolor/128x128/apps")));
    QImage image(128, 128, QImage::Format_ARGB32);
    image.fill(QColor("#35a477"));
    const auto source = dir.filePath("data/icons/hicolor/128x128/apps/provided-icon.png");
    QVERIFY(image.save(source));
    QFile desktop(dir.filePath("data/applications/provided-app.desktop"));
    QVERIFY(desktop.open(QIODevice::WriteOnly));
    desktop.write(
        "[Desktop Entry]\nType=Application\nName=Provided "
        "app\nIcon=provided-icon\nExec=/nonexistent/never-run-for-artwork\n");
    desktop.close();
    AppDefinition app;
    app.id = "provided-app";
    app.name = "Provided app";
    app.type = "desktop";
    app.symbol = "P";
    app.launchConfiguration = {{"desktopId", "provided-app"}};
    AppRegistry registry;
    QVERIFY(registry.addApp(app));
    const auto supplied = registry.apps().first().toMap()["logoSource"].toString();
    QVERIFY(!supplied.isEmpty());
    const auto managed = QUrl(supplied).toLocalFile();
    QVERIFY(managed.startsWith(dir.filePath("cache/")));
    QVERIFY(managed != source);
    QVERIFY(QRegularExpression("^[0-9a-f]{64}\\.png$").match(QFileInfo(managed).fileName()).hasMatch());
    QImage cached(managed);
    QVERIFY(!cached.isNull());
    QVERIFY(cached.width() <= 256);
    QVERIFY(cached.height() <= 256);
    QCOMPARE(cached.pixelColor(cached.width() / 2, cached.height() / 2), QColor("#35a477"));
    AppRegistry again;
    QVERIFY(again.addApp(app));
    QCOMPARE(again.apps().first().toMap()["logoSource"].toString(), supplied);
    QFile wrapper(dir.filePath("data/applications/provided-wrapper.desktop"));
    QVERIFY(wrapper.open(QIODevice::WriteOnly));
    wrapper.write("[Desktop Entry]\nName=Isolde launch wrapper\nIcon=application-x-executable\n");
    wrapper.close();
    auto wrapped = app;
    wrapped.launchConfiguration["desktopId"] = "provided-wrapper";
    AppRegistry wrappedRegistry;
    QVERIFY(wrappedRegistry.addApp(wrapped));
    QCOMPARE(wrappedRegistry.apps().first().toMap()["logoSource"].toString(), supplied);
    HomeLayout home(&registry);
    QVERIFY(home.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), dir.filePath("layout.json")));
    home.addAppTile(app.id);
    bool bound = false;
    for (const auto& entry : home.items())
    {
        const auto item = entry.toMap();
        if (item["appId"] == app.id)
        {
            QCOMPARE(item["logoSource"].toString(), supplied);
            bound = true;
        }
    }
    QVERIFY(bound);
    auto invalid = app;
    invalid.id = "unsafe-icon";
    invalid.launchConfiguration["icon"] = "../outside";
    QVERIFY(!registry.addApp(invalid));
    desktop.open(QIODevice::WriteOnly | QIODevice::Truncate);
    desktop.write("[Desktop Entry]\nIcon=https://example.invalid/icon.png\n");
    desktop.close();
    auto remote = app;
    remote.id = "remote-icon";
    QVERIFY(registry.addApp(remote));
    QVERIFY(registry.apps().last().toMap()["logoSource"].toString().isEmpty());
    for (const auto& id : QStringList{"steam",
                                      "spotify",
                                      "kodi",
                                      "freetube",
                                      "netflix",
                                      "cbc-gem",
                                      "crunchyroll",
                                      "paramount-plus",
                                      "youtube-tv",
                                      "prime-video",
                                      "disney-plus",
                                      "peacock",
                                      "movies",
                                      "shows",
                                      "settings",
                                      "app-store",
                                      "desktop-mode",
                                      "switch",
                                      "switch2"})
    {
        AppDefinition bundled;
        bundled.id = id;
        bundled.name = id;
        bundled.type = "mock";
        bundled.symbol = "?";
        AppRegistry bundledRegistry;
        QVERIFY(bundledRegistry.addApp(bundled));
        const auto logo = bundledRegistry.apps().first().toMap()["logoSource"].toString();
        QVERIFY2(!logo.isEmpty(), qPrintable(id));
        const QImage artwork(QUrl(logo).toLocalFile());
        QVERIFY2(!artwork.isNull(), qPrintable(id));
        QCOMPARE(artwork.size(), QSize(512, 512));
        int inkPixels = 0;
        const auto backing = artwork.pixelColor(256, 32);
        for (int y = 128; y < 384; ++y)
            for (int x = 128; x < 384; ++x)
                if (artwork.pixelColor(x, y) != backing)
                    ++inkPixels;
        QVERIFY2(inkPixels > 100, qPrintable(id + " must render its symbol, not only a blank backing"));
        const auto iconArtifacts = qEnvironmentVariable("ISOLDE_TEST_ARTIFACTS");
        if (!iconArtifacts.isEmpty())
            QVERIFY(artwork.save(iconArtifacts + "/studio-test-app-icon-" + id + ".png"));
        const auto item = bundledRegistry.apps().first().toMap();
        for (const auto& role : QStringList{"cutoutLogoSource", "inkLogoSource"})
        {
            const QImage derived(QUrl(item[role].toString()).toLocalFile());
            QVERIFY2(!derived.isNull(), qPrintable(id + " " + role));
            QCOMPARE(derived.size(), QSize(512, 512));
            QCOMPARE(derived.pixelColor(256, 32).alpha(), 0);
            if (!iconArtifacts.isEmpty())
                QVERIFY(derived.save(iconArtifacts + "/studio-test-app-" + role + "-" + id + ".png"));
        }
    }
    QQmlEngine engine;
    QQmlComponent card(&engine,
                       QUrl::fromLocalFile(QFileInfo(QStringLiteral(HOME_QML)).dir().filePath("HomeCard.qml")));
    QVERIFY2(card.isReady(), qPrintable(card.errorString()));
    QVariantMap tile{{"name", "Vendor app"},
                     {"logoSource", supplied},
                     {"action", QVariantMap{{"type", "launch-app"}, {"appId", app.id}}},
                     {"presentation", QVariantMap{{"icon", "gamepad"}}}};
    std::unique_ptr<QObject> tileObject(
        card.createWithInitialProperties({{"item", tile}, {"width", 300}, {"height", 120}}));
    QVERIFY2(tileObject, qPrintable(card.errorString()));
    auto* background = tileObject->findChild<QObject*>("cardArtwork");
    auto* badge = tileObject->findChild<QObject*>("launcherArtwork");
    QVERIFY(background);
    QVERIFY(badge);
    QVERIFY(background->property("source").toUrl().isEmpty());
    QVERIFY(!badge->property("visible").toBool());
    tile["presentation"] = QVariantMap{};
    tileObject->setProperty("item", tile);
    QTRY_VERIFY(badge->property("visible").toBool());
    QVERIFY(badge->property("width").toReal() < 120);
    QVERIFY(background->property("source").toUrl().isEmpty());
    tile["customLogo"] = "artwork/owned.png";
    tileObject->setProperty("item", tile);
    QTRY_COMPARE(background->property("source").toUrl(), QUrl(supplied));
    QVERIFY(!badge->property("visible").toBool());
}
void
HomeNavigationTests::searchPreferenceProfileIsolationAndWriteFailure()
{
    QTemporaryDir dir;
    const auto path = dir.filePath("preferences.ini");
    const QString one = "11111111-1111-4111-8111-111111111111", two = "22222222-2222-4222-8222-222222222222";
    SearchSettings a(nullptr, path, one), b(nullptr, path, two), household(nullptr, path, "default");
    QVERIFY(!a.webEnabled());
    QVERIFY(!b.webEnabled());
    QVERIFY(!household.webEnabled());
    a.toggleWebEnabled();
    QVERIFY(a.webEnabled());
    QVERIFY(a.errorString().isEmpty());
    a.setDiscoveryRegion("ca");
    QCOMPARE(a.discoveryRegion(), QString("CA"));
    QVERIFY(a.errorString().isEmpty());
    a.setDiscoveryRegion("USA");
    QCOMPARE(a.discoveryRegion(), QString("CA"));
    QVERIFY(!a.errorString().isEmpty());
    SearchSettings restored(nullptr, path, one);
    QVERIFY(restored.webEnabled());
    QVERIFY(!b.webEnabled());
    QCOMPARE(restored.discoveryRegion(), QString("CA"));
    b.toggleWebEnabled();
    a.toggleWebEnabled();
    QVERIFY(b.webEnabled());
    QVERIFY(!a.webEnabled());
    SearchSettings restoredA(nullptr, path, one), restoredB(nullptr, path, two);
    QVERIFY(!restoredA.webEnabled());
    QVERIFY(restoredB.webEnabled());
    QVERIFY(!household.webEnabled());
    QCOMPARE(restoredA.discoveryRegion(), QString("CA"));
    QCOMPARE(restoredB.discoveryRegion(), QString("US"));
    QFile blocked(dir.filePath("blocked"));
    QVERIFY(blocked.open(QIODevice::WriteOnly));
    blocked.write("retain");
    blocked.close();
    SearchSettings failed(nullptr, dir.filePath("blocked/preferences.ini"), one);
    failed.toggleWebEnabled();
    QVERIFY(!failed.webEnabled());
    QVERIFY(!failed.errorString().isEmpty());
    QVERIFY(blocked.open(QIODevice::ReadOnly));
    QCOMPARE(blocked.readAll(), QByteArray("retain"));
    SearchSettings invalid(nullptr, path, "../other");
    invalid.toggleWebEnabled();
    QVERIFY(!invalid.webEnabled());
    QVERIFY(!invalid.errorString().isEmpty());
    const auto organization = QCoreApplication::organizationName();
    const auto settingsRoot = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation);
    QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, dir.path());
    QCoreApplication::setOrganizationName({});
    const auto restore = qScopeGuard(
        [&]
        {
            QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, settingsRoot);
            QCoreApplication::setOrganizationName(organization);
        });
    const auto productionPath = QSettings().fileName();
    QVERIFY(productionPath.startsWith(dir.path() + "/"));
    SearchSettings production(nullptr, {}, "default");
    production.toggleWebEnabled();
    QVERIFY(production.webEnabled());
    QVERIFY(production.errorString().isEmpty());
    production.setDiscoveryRegion("CA");
    QCOMPARE(production.discoveryRegion(), QString("CA"));
    QVERIFY(production.errorString().isEmpty());
    SearchSettings cold(nullptr, {}, "default");
    QVERIFY(cold.webEnabled());
    QCOMPARE(cold.discoveryRegion(), QString("CA"));
    QSettings saved(productionPath, QSettings::IniFormat);
    QVERIFY(saved.value("search/webEnabled").toBool());
}
void
HomeNavigationTests::searchHeaderSwitchRemoteFocusAndStableResults()
{
    QTemporaryDir dir;
    SearchSettings preferences(nullptr, dir.filePath("search.ini"), "default");
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(COMMAND_CENTER_QML)));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    const QVariantList apps{QVariantMap{{"id", "local"},
                                        {"name", "Local app"},
                                        {"section", "Apps"},
                                        {"presentationMode", "native-tv"},
                                        {"networkRequirement", "none"},
                                        {"accent", "#556677"}}};
    std::unique_ptr<QObject> root(
        component.createWithInitialProperties({{"apps", apps},
                                               {"packages", QVariantList{}},
                                               {"searchSettings", QVariant::fromValue(&preferences)},
                                               {"width", 1280},
                                               {"height", 720},
                                               {"open", true}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(1280, 720);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    auto command = [&](int value)
    {
        QVERIFY(QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value)));
    };
    auto* toggle = root->findChild<QObject*>("searchWebToggle");
    QVERIFY(toggle);
    auto list = [](const QVariant& v)
    {
        return (v.metaType().id() == qMetaTypeId<QJSValue>() ? v.value<QJSValue>().toVariant() : v).toList();
    };
    const auto original = list(root->property("results"));
    QVERIFY(!original.isEmpty());
    for (const auto& entry : original)
        QVERIFY(entry.toMap()["kind"] != "searchToggle");
    QCOMPARE(root->property("focusArea").toString(), QString("query"));
    command(InputManager::NavigateRight);
    QCOMPARE(root->property("focusArea").toString(), QString("linguist"));
    command(InputManager::NavigateRight);
    QCOMPARE(root->property("focusArea").toString(), QString("region"));
    command(InputManager::Confirm);
    QVERIFY(root->property("regionKeyboardOpen").toBool());
    command(InputManager::Back);
    QVERIFY(!root->property("regionKeyboardOpen").toBool());
    command(InputManager::NavigateRight);
    QCOMPARE(root->property("focusArea").toString(), QString("web"));
    QVERIFY(!preferences.webEnabled());
    command(InputManager::Confirm);
    QVERIFY(preferences.webEnabled());
    QTRY_VERIFY(toggle->property("checked").toBool());
    QCOMPARE(list(root->property("results")), original);
    QCOMPARE(root->property("selectedIndex").toInt(), 0);
    command(InputManager::NavigateDown);
    QCOMPARE(root->property("focusArea").toString(), QString("results"));
    command(InputManager::NavigateUp);
    QCOMPARE(root->property("focusArea").toString(), QString("web"));
    root->setProperty("apps",
                      QVariantList{apps[0],
                                   QVariantMap{{"id", "late"},
                                               {"name", "Late app"},
                                               {"section", "Apps"},
                                               {"presentationMode", "native-tv"},
                                               {"networkRequirement", "none"},
                                               {"accent", "#556677"}}});
    QCOMPARE(root->property("focusArea").toString(), QString("web"));
    QCOMPARE(root->property("selectedIndex").toInt(), 0);
    for (int step = 0; step < 3; ++step)
        command(InputManager::NavigateLeft);
    QCOMPARE(root->property("focusArea").toString(), QString("query"));
    command(InputManager::Confirm);
    QVERIFY(root->property("keyboardOpen").toBool());
    command(InputManager::Back);
    QVERIFY(!root->property("keyboardOpen").toBool());
    QVERIFY(root->property("open").toBool());
    root->setProperty("query", "zzzz-no-matches");
    QTRY_COMPARE(list(root->property("results")).size(), 0);
    command(InputManager::NavigateRight);
    command(InputManager::NavigateRight);
    command(InputManager::NavigateRight);
    command(InputManager::NavigateDown);
    command(InputManager::NavigateUp);
    QCOMPARE(root->property("focusArea").toString(), QString("web"));
    command(InputManager::Confirm);
    QVERIFY(!preferences.webEnabled());
    QCOMPARE(root->property("query").toString(), QString("zzzz-no-matches"));
    auto* toggleItem = qobject_cast<QQuickItem*>(toggle);
    QVERIFY(toggleItem);
    QSignalSpy preferenceChanges(&preferences, &SearchSettings::changed);
    QTest::mouseClick(&window,
                      Qt::LeftButton,
                      Qt::NoModifier,
                      toggleItem->mapToScene(QPointF(toggleItem->width() / 2, toggleItem->height() / 2)).toPoint());
    QTRY_VERIFY(preferences.webEnabled());
    QCOMPARE(preferenceChanges.count(), 1);
    command(InputManager::Confirm);
    QVERIFY(!preferences.webEnabled());
    QCOMPARE(preferenceChanges.count(), 2);
    for (const auto& theme : QVariantList{QVariantMap{{"textColor", "#f5f1f3"},
                                                      {"mutedColor", "#aaa5af"},
                                                      {"surfaceColor", "#28262f"},
                                                      {"focusColor", "#c994a5"},
                                                      {"selectedColor", "#574052"}},
                                          QVariantMap{{"textColor", "#514b67"},
                                                      {"mutedColor", "#625b73"},
                                                      {"surfaceColor", "#f5e7f4"},
                                                      {"focusColor", "#9b4568"},
                                                      {"selectedColor", "#edd7ef"}}})
    {
        root->setProperty("appearance", theme);
        QTest::qWait(50);
        const auto artifact = qEnvironmentVariable("ISOLDE_TEST_ARTIFACTS");
        if (!artifact.isEmpty())
            QVERIFY(window.grabWindow().save(artifact + "/studio-test-search-header-" +
                                             (theme.toMap()["textColor"] == "#514b67" ? "pastel" : "dark") + ".png"));
    }
    command(InputManager::Confirm);
    QVERIFY(preferences.webEnabled());
    auto* status = root->findChild<QObject*>("searchWebStatus");
    QVERIFY(status);
    QVERIFY(status->property("text").toString().contains("No web provider configured"));
    QFile blocked(dir.filePath("blocked"));
    QVERIFY(blocked.open(QIODevice::WriteOnly));
    blocked.close();
    SearchSettings failed(nullptr, dir.filePath("blocked/preferences.ini"), "default");
    root->setProperty("searchSettings", QVariant::fromValue(&failed));
    command(InputManager::Confirm);
    QVERIFY(!failed.webEnabled());
    QVERIFY(!toggle->property("checked").toBool());
    QVERIFY(status->property("text").toString().contains("Could not save"));
    QCOMPARE(root->property("focusArea").toString(), QString("web"));
    QCOMPARE(root->property("query").toString(), QString("zzzz-no-matches"));
    QSignalSpy closed(root.get(), SIGNAL(closeRequested()));
    command(InputManager::Back);
    QCOMPARE(closed.count(), 1);
}
void
HomeNavigationTests::pageScopedSourcesAppearInSearch()
{
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(COMMAND_CENTER_QML)));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    const QVariantList pageSources{QVariantMap{
        {"id", "library-1"}, {"name", "Keep watching"}, {"kind", "movies"}, {"view", "continue"}, {"value", ""}}};
    std::unique_ptr<QObject> root(component.createWithInitialProperties({{"apps", QVariantList{}},
                                                                         {"packages", QVariantList{}},
                                                                         {"pageId", "page-abc"},
                                                                         {"pageSources", pageSources},
                                                                         {"width", 1280},
                                                                         {"height", 720},
                                                                         {"open", true}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    QSignalSpy pageSourceRequested(root.get(),
                                   SIGNAL(pageSourceRequested(QString, QString, QString, QString, QString)));
    root->setProperty("query", "keep");
    const auto results = root->property("results").toList();
    int pageIndex = -1;
    for (qsizetype index = 0; index < results.size(); ++index)
    {
        const auto result = results[index].toMap();
        if (result.value("kind") == "pageSource" && result.value("pageSourceId").toString() == "library-1")
            pageIndex = static_cast<int>(index);
    }
    QVERIFY(pageIndex >= 0);
    root->setProperty("selectedIndex", pageIndex);
    QVERIFY(QMetaObject::invokeMethod(root.get(), "activateSelected"));
    QCOMPARE(pageSourceRequested.size(), 1);
    QCOMPARE(pageSourceRequested[0][0].toString(), QString("page-abc"));
    QCOMPARE(pageSourceRequested[0][1].toString(), QString("library-1"));
    QCOMPARE(pageSourceRequested[0][2].toString(), QString("movies"));
    QCOMPARE(pageSourceRequested[0][3].toString(), QString("continue"));
}
void
HomeNavigationTests::kodiSettingsFollowUserTheme()
{
    QTemporaryDir directory;
    InputManager input;
    AppRegistry registry;
    SessionManager sessions(&registry);
    KodiService service("theme-settings-test");
    service.setEnabled(false);
    KodiMedia media("theme-settings-test", nullptr, directory.path());
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("kodiService", &service);
    engine.rootContext()->setContextProperty("kodiMedia", &media);
    engine.rootContext()->setContextProperty("sessionManager", &sessions);
    SearchSettings searchPreferences;
    KodiImporter importer("theme-test");
    engine.rootContext()->setContextProperty("searchPreferences", &searchPreferences);
    engine.rootContext()->setContextProperty("kodiImporter", &importer);
    engine.rootContext()->setContextProperty("profileManager",
                                             QVariantMap{{"activeName", "Theme test"}, {"editingAllowed", true}});
    const QVariantMap appearance{{"focusColor", "#E65D8F"},
                                 {"surfaceColor", "#334455"},
                                 {"selectedColor", "#123456"},
                                 {"textColor", "#E0E0E0"},
                                 {"mutedColor", "#AAAAAA"},
                                 {"backgroundEnd", "#010203"},
                                 {"tileRoundness", 0.8}};
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(KODI_SETTINGS_QML)));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(
        component.createWithInitialProperties({{"appearance", appearance}, {"width", 1280}, {"height", 720}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(1280, 720);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    std::function<QQuickItem*(QQuickItem*, const QString&)> findItem = [&](QQuickItem* parent,
                                                                           const QString& name) -> QQuickItem*
    {
        if (!parent)
            return nullptr;
        if (parent->objectName() == name)
            return parent;
        for (auto* child : parent->childItems())
            if (auto* found = findItem(child, name))
                return found;
        return nullptr;
    };
    auto* actionRow = findItem(qobject_cast<QQuickItem*>(root.get()), "mediaLibraryActionRow");
    QTRY_VERIFY(actionRow);
    QCOMPARE(actionRow->property("color").value<QColor>(), QColor("#123456"));

    root->setProperty("editingFolders", true);
    auto* folderPage = findItem(qobject_cast<QQuickItem*>(root.get()), "mediaFolderAccessPage");
    QTRY_VERIFY(folderPage);
    auto* folderRow = findItem(folderPage, "mediaFolderActionRow");
    QTRY_VERIFY(folderRow);
    QCOMPARE(folderRow->property("color").value<QColor>(), QColor("#123456"));
    QCOMPARE(root->property("appearance").toMap().value("backgroundEnd").toString(), QString("#010203"));
    root->setProperty("selectedIndex", 6);
    folderPage->setProperty("pendingRemoval", "/media/keep-this-folder");
    // QML arrays are compared by content; QVariant(QJSValue) identity is not the model contract.
    const auto folderRows = folderPage->property("rows").value<QJSValue>().toVariant();
    const auto status = media.status();
    const QVariantMap pastel = ComponentSchema::surfacePalette({{"surfaceColor", "#ffffff"},
                                                                {"selectedColor", "#e9d8e3"},
                                                                {"textColor", "#241d2b"},
                                                                {"mutedColor", "#514b67"},
                                                                {"focusColor", "#6d3b69"},
                                                                {"highContrast", true},
                                                                {"motionEnabled", false}});
    QVERIFY(root->setProperty("appearance", pastel));
    QTRY_COMPARE(folderRow->property("color").value<QColor>(), QColor("#e9d8e3"));
    QCOMPARE(root->property("selectedIndex").toInt(), 6);
    QVERIFY(root->property("editingFolders").toBool());
    QCOMPARE(folderPage->property("pendingRemoval").toString(), QString("/media/keep-this-folder"));
    QCOMPARE(folderPage->property("rows").value<QJSValue>().toVariant(), folderRows);
    QCOMPARE(media.status(), status);
    auto* importPage = findItem(qobject_cast<QQuickItem*>(root.get()), "kodiImportPage");
    QVERIFY(importPage);
    QCOMPARE(importPage->property("appearance").toMap(), pastel);
    // Selected borders need a token derived against selectedColor, not surfaceColor.
    const auto custom = ComponentSchema::surfacePalette({{"surfaceColor", "#000000"},
                                                         {"selectedColor", "#ffffff"},
                                                         {"elevatedColor", "#ffffff"},
                                                         {"inputColor", "#ffffff"},
                                                         {"textColor", "#ffffff"},
                                                         {"focusColor", "#ffffff"},
                                                         {"highContrast", true}});
    QVERIFY(root->setProperty("appearance", custom));
    QTRY_COMPARE(QQmlProperty::read(folderRow, "border.color").value<QColor>(),
                 QColor(custom["selectedFocusColor"].toString()));
    auto* importRow = findItem(importPage, "kodiImportActionRow");
    QVERIFY(importRow);
    QTRY_COMPARE(QQmlProperty::read(importRow, "border.color").value<QColor>(),
                 QColor(custom["selectedFocusColor"].toString()));
    QCOMPARE(folderPage->property("pendingRemoval").toString(), QString("/media/keep-this-folder"));
    QCOMPARE(media.status(), status);
    const auto artifacts = qEnvironmentVariable("ISOLDE_TEST_ARTIFACTS");
    if (!artifacts.isEmpty())
        QVERIFY(window.grabWindow().save(artifacts + "/studio-test-shell-media-settings-custom.png"));
    // A saved grant should lead directly to adding a source without another settings search.
    QVERIFY(QMetaObject::invokeMethod(folderPage, "folderAllowed", Q_ARG(QString, QString("/media/music"))));
    QVERIFY(!root->property("editingFolders").toBool());
    QVERIFY(root->property("showingSources").toBool());
    auto* sources = findItem(qobject_cast<QQuickItem*>(root.get()), "kodiSourceSetupPage");
    QVERIFY(sources);
    const auto actions = sources->property("rows").value<QJSValue>().toVariant().toList();
    const int add = sources->property("selectedIndex").toInt();
    QVERIFY(actions.value(add).toMap()["add"].toBool());
    for (const QString category : {QString("video"), QString("music")})
    {
        sources->setProperty("draft", QVariantMap{{"category", category}, {"content", category == "music" ? "music" : "movies"}});
        sources->setProperty("mode", "preview");
        sources->setProperty("pending", "apply");
        QVERIFY(QMetaObject::invokeMethod(&media, "sourceApplied"));
        const int scan = sources->property("selectedIndex").toInt();
        QCOMPARE(actions.value(scan).toMap()["scan"].toString(), category);
        QCOMPARE(scan, add + (category == "music" ? 2 : 1));
    }
    sources->setProperty(
        "draft",
        QVariantMap{{"name", "Movies"}, {"path", "/media/movies/"}, {"category", "video"}, {"content", "movies"}});
    sources->setProperty("previewOriginIndex", 8);
    sources->setProperty("mode", "preview");
    sources->setProperty("selectedIndex", 0);
    auto* sourceScroll = findItem(qobject_cast<QQuickItem*>(sources), "kodiSourceScroll");
    QVERIFY(sourceScroll);
    QTRY_COMPARE(sourceScroll->property("contentY").toReal(), 0.0);
    const auto reviewRows = sources->property("rows").value<QJSValue>().toVariant().toList();
    QCOMPARE(reviewRows.size(), 10);
    QVERIFY(reviewRows.first().toMap()["review"].toBool());
    QVERIFY(reviewRows.last().toMap()["apply"].toBool());
    auto longSource = sources->property("draft").toMap();
    longSource["path"] = "/media/" + QString(4000, 'W');
    sources->setProperty("draft", longSource);
    QVERIFY(QMetaObject::invokeMethod(
        sources, "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::NavigateDown)))));
    QTest::qWait(20);
    QCOMPARE(sources->property("selectedIndex").toInt(), 1);
    int reviewSteps = 0;
    while (sources->property("selectedIndex").toInt() == 1 && reviewSteps < 40)
    {
        QVERIFY(QMetaObject::invokeMethod(
            sources, "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::NavigateDown)))));
        QTest::qWait(2);
        ++reviewSteps;
    }
    QVERIFY(reviewSteps > 1);
    QVERIFY(reviewSteps < 40);
    QCOMPARE(sources->property("selectedIndex").toInt(), 2);
    for (int i = 0; i < 4; ++i)
    {
        QVERIFY(QMetaObject::invokeMethod(
            sources, "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::NavigateUp)))));
        QTest::qWait(2);
    }
    QCOMPARE(sources->property("selectedIndex").toInt(), 0);
    QTRY_COMPARE(sourceScroll->property("contentY").toReal(), 0.0);
    QVERIFY(QMetaObject::invokeMethod(sources, "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::Back)))));
    QCOMPARE(sources->property("mode").toString(), QString("edit"));
    QCOMPARE(sources->property("selectedIndex").toInt(), 8);
    sources->setProperty("newSource", true);
    for (const auto& row : sources->property("rows").value<QJSValue>().toVariant().toList())
        QVERIFY(!row.toMap()["remove"].toBool());
    sources->setProperty("message", "Previous source failure");
    QVERIFY(QMetaObject::invokeMethod(sources, "refresh"));
    QCOMPARE(sources->property("message").toString(), QString());
    sources->setProperty(
        "draft",
        QVariantMap{{"name", "Music"}, {"path", "/media/music/"}, {"category", "music"}, {"content", "music"}});
    sources->setProperty("selectedIndex", 2);
    QVERIFY(QMetaObject::invokeMethod(sources, "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::Confirm)))));
    QVERIFY(!sources->property("message").toString().contains("No installed provider"));
    root->setProperty("showingSources", false);
    QQmlComponent popupComponent(
        &engine,
        QUrl::fromLocalFile(QFileInfo(QStringLiteral(KODI_SETTINGS_QML)).dir().filePath("PlaybackOptionsWindow.qml")));
    QVERIFY2(popupComponent.isReady(), qPrintable(popupComponent.errorString()));
    std::unique_ptr<QObject> popup(popupComponent.createWithInitialProperties(
        {{"kodiClient", QVariant::fromValue(&media)}, {"appearance", custom}}));
    QVERIFY2(popup, qPrintable(popupComponent.errorString()));
    const auto controls = popup->property("rows").value<QJSValue>().toVariant().toList();
    int audioIndex = -1;
    for (int i = 0; i < controls.size(); ++i)
        if (controls[i].toMap()["page"] == "audio")
            audioIndex = i;
    QVERIFY(audioIndex >= 0);
    // Every available playback control must occupy a distinct visual and remote slot.
    QVariant orderedRows;
    QVERIFY(QMetaObject::invokeMethod(popup.get(), "orderedTransportRows", Q_RETURN_ARG(QVariant, orderedRows)));
    const auto orderedControls = (orderedRows.metaType() == QMetaType::fromType<QJSValue>()
                                      ? orderedRows.value<QJSValue>().toVariant() : orderedRows).toList();
    QCOMPARE(orderedControls.size(), controls.size());
    for (qsizetype i = 1; i < orderedControls.size(); ++i)
        QVERIFY(orderedControls[i - 1].toMap()["slot"].toInt() < orderedControls[i].toMap()["slot"].toInt());
    popup->setProperty("selectedIndex", audioIndex);
    popup->setProperty("visible", true);
    QVERIFY(
        QMetaObject::invokeMethod(popup.get(), "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::Confirm)))));
    QCOMPARE(popup->property("mode").toString(), QString("audio"));
    QVERIFY(
        QMetaObject::invokeMethod(popup.get(), "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::Back)))));
    QCOMPARE(popup->property("mode").toString(), QString("controls"));
    QCOMPARE(popup->property("selectedIndex").toInt(), audioIndex);
    QVERIFY(
        QMetaObject::invokeMethod(popup.get(), "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::Confirm)))));
    QVERIFY(
        QMetaObject::invokeMethod(popup.get(), "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::Menu)))));
    QVERIFY(!popup->property("visible").toBool());
    QQmlComponent busyClientComponent(&engine);
    busyClientComponent.setData(R"(import QtQuick
        QtObject {
            property bool busy: true
            property bool playbackActive: true
            property bool playbackCanPrevious: false
            property bool playbackCanNext: false
            property string playbackMediaType: "movie"
            property string playbackStatus: "playing"
            property string playbackOptionsStatus: ""
            property var playbackOptions: ({})
            property var playbackTimeline: ({title:"Fixture", state:"paused", position:25, duration:100})
            property bool playbackCanSeek: true
            property int committedPosition: -1
            property int audioOffset: 250
            signal changed()
            // Record the commit separately from the simulated Kodi sample.
            function seekPlayback(position) { committedPosition = position }
            function refreshPlaybackOptions() {}
            function requestVideoPresentation() {}
        })",
                                QUrl());
    std::unique_ptr<QObject> busyClient(busyClientComponent.create());
    QVERIFY2(busyClient, qPrintable(busyClientComponent.errorString()));
    std::unique_ptr<QObject> busyPopup(popupComponent.createWithInitialProperties(
        {{"kodiClient", QVariant::fromValue(busyClient.get())}, {"appearance", custom}}));
    QVERIFY(busyPopup);
    busyPopup->setProperty("visible", true);
    busyPopup->setProperty("selectedIndex", audioIndex);
    QVERIFY(QMetaObject::invokeMethod(
        busyPopup.get(), "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::Confirm)))));
    QVERIFY(busyPopup->property("pendingConfirm").toBool());
    QCOMPARE(busyPopup->property("mode").toString(), QString("controls"));
    busyClient->setProperty("busy", false);
    QVERIFY(QMetaObject::invokeMethod(busyClient.get(), "changed"));
    QTRY_COMPARE(busyPopup->property("mode").toString(), QString("audio"));
    QVERIFY(!busyPopup->property("pendingConfirm").toBool());
    QVERIFY(QMetaObject::invokeMethod(
        busyPopup.get(), "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::Back)))));
    busyClient->setProperty("busy", true);
    QVERIFY(QMetaObject::invokeMethod(
        busyPopup.get(), "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::Confirm)))));
    QVERIFY(busyPopup->property("pendingConfirm").toBool());
    QVERIFY(QMetaObject::invokeMethod(
        busyPopup.get(), "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::NavigateDown)))));
    busyClient->setProperty("busy", false);
    QVERIFY(QMetaObject::invokeMethod(busyClient.get(), "changed"));
    QCoreApplication::processEvents();
    QCOMPARE(busyPopup->property("mode").toString(), QString("controls"));
    QVERIFY(!busyPopup->property("pendingConfirm").toBool());
    // Preview and cancel without moving playback, then confirm exactly one target.
    QVERIFY(QMetaObject::invokeMethod(
        busyPopup.get(), "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::NavigateRight)))));
    QCOMPARE(busyPopup->property("seekTarget").toInt(), 35);
    QCOMPARE(busyClient->property("committedPosition").toInt(), -1);
    QVERIFY(QMetaObject::invokeMethod(
        busyPopup.get(), "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::Back)))));
    QCOMPARE(busyPopup->property("seekTarget").toInt(), -1);
    QVERIFY(QMetaObject::invokeMethod(
        busyPopup.get(), "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::NavigateLeft)))));
    QCOMPARE(busyPopup->property("seekTarget").toInt(), 15);
    QVERIFY(QMetaObject::invokeMethod(
        busyPopup.get(), "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::Confirm)))));
    QCOMPARE(busyClient->property("committedPosition").toInt(), 15);
    // Opening information leaves the timeline intact and returns focus to its symbol.
    const int infoIndex = audioIndex - 1;
    busyPopup->setProperty("selectedIndex", infoIndex);
    QVERIFY(QMetaObject::invokeMethod(
        busyPopup.get(), "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::Confirm)))));
    QCOMPARE(busyPopup->property("mode").toString(), QString("info"));
    QCOMPARE(busyPopup->property("position").toInt(), 25);
    QVERIFY(QMetaObject::invokeMethod(
        busyPopup.get(), "handleCommand", Q_ARG(QVariant, QVariant(int(InputManager::Back)))));
    QCOMPARE(busyPopup->property("mode").toString(), QString("controls"));
    QCOMPARE(busyPopup->property("selectedIndex").toInt(), infoIndex);
    QVERIFY(busyPopup->setProperty("mode", "audiooffset"));
    for (const auto& offset : QList<QPair<int, QString>>{{250, "+250"}, {-250, "-250"}, {0, "0"}})
    {
        QVERIFY(busyClient->setProperty("audioOffset", offset.first));
        const auto rows = busyPopup->property("rows").value<QJSValue>().toVariant().toList();
        QCOMPARE(rows.last().toMap().value("label").toString(), QString("Audio offset: %1 ms").arg(offset.second));
    }
    // Kodi can insert Previous when shuffling changes the current native slot.
    busyPopup->setProperty("mode", "controls");
    busyClient->setProperty("playbackMediaType", "song");
    busyClient->setProperty("playbackCanNext", true);
    busyClient->setProperty("playbackOptions", QVariantMap{{"shuffled", false}, {"repeat", "off"}});
    const auto queueRows = busyPopup->property("rows").value<QJSValue>().toVariant().toList();
    const auto shuffle = std::find_if(queueRows.cbegin(), queueRows.cend(), [](const QVariant& row) {
        return row.toMap().value("kind") == "shuffle";
    });
    QVERIFY(shuffle != queueRows.cend());
    busyPopup->setProperty("selectedIndex", int(shuffle - queueRows.cbegin()));
    busyClient->setProperty("playbackCanPrevious", true);
    busyClient->setProperty("playbackOptions", QVariantMap{{"shuffled", true}, {"repeat", "off"}});
    const auto shuffledRows = busyPopup->property("rows").value<QJSValue>().toVariant().toList();
    const auto selected = shuffledRows.value(busyPopup->property("selectedIndex").toInt()).toMap();
    QCOMPARE(selected.value("kind").toString(), QString("shuffle"));
    QCOMPARE(selected.value("value").toBool(), false);
    busyPopup->setProperty("visible", false);
}
void
HomeNavigationTests::appearancePreviewCancelAndApply()
{
    QTemporaryDir dir;
    QFile defaults(dir.filePath("default.json"));
    QVERIFY(defaults.open(QIODevice::WriteOnly));
    defaults.write(R"({"schemaVersion":2,"theme":{"backgroundStart":"#19191e","backgroundEnd":"#101014"},"components":[]})");
    defaults.close();
    AppRegistry registry;
    HomeLayout home(&registry);
    QVERIFY(home.load(defaults.fileName(), dir.filePath("personal.json")));
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    QQmlComponent component(
        &engine,
        QUrl::fromLocalFile(QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir().filePath("LegacyCustomizeHomeView.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(component.createWithInitialProperties({{"items", QVariantList{}},
                                                                         {"availableApps", QVariantList{}},
                                                                         {"artwork", QVariantList{}},
                                                                         {"themes", QVariantList{}},
                                                                         {"width", 1280},
                                                                         {"height", 720}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    root->setProperty("actionIndex", 21);
    auto command = [&](int value)
    {
        return QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value));
    };
    auto* editor = root->findChild<QObject*>("appearanceEditor");
    QVERIFY(editor);
    auto mapValue = [](const QVariant& value)
    {
        return value.metaType() == QMetaType::fromType<QJSValue>() ? value.value<QJSValue>().toVariant().toMap()
                                                                   : value.toMap();
    };
    const auto original = home.appearance();
    QVERIFY(command(InputManager::Confirm));
    QVERIFY(root->property("editing").toBool());
    editor->setProperty("selectedIndex", 7);
    QVERIFY(command(InputManager::NavigateRight));
    QCOMPARE(mapValue(editor->property("draft"))["typographyScale"].toDouble(), 1.05);
    QCOMPARE(home.appearance(), original);
    QVERIFY(!QFile::exists(dir.filePath("personal.json")));
    QVERIFY(command(InputManager::Back));
    QVERIFY(!root->property("editing").toBool());
    QCOMPARE(home.appearance(), original);
    QVERIFY(command(InputManager::Confirm));
    // Enter an arbitrary accent through the same keyboard acceptance path as remote input.
    QVERIFY(command(InputManager::Confirm));
    QVERIFY(editor->property("typing").toBool());
    auto* keyboard = editor->findChild<QObject*>("appearanceKeyboard");
    QVERIFY(keyboard);
    QVERIFY(QMetaObject::invokeMethod(keyboard, "accepted", Q_ARG(QString, QString("#58A6BC"))));
    QVERIFY(!editor->property("typing").toBool());
    auto* preview = editor->findChild<QObject*>("appearancePreviewTile");
    QVERIFY(preview);
    QCOMPARE(mapValue(preview->property("appearance"))["focusColor"].toString(), QString("#58A6BC"));
    editor->setProperty("selectedIndex", 11);
    QVERIFY(command(InputManager::Confirm));
    editor->setProperty("selectedIndex", 12);
    QVERIFY(command(InputManager::Confirm));
    QVERIFY(!root->property("editing").toBool());
    QCOMPARE(home.appearance()["focusColor"].toString(), QString("#58a6bc"));
    QCOMPARE(home.appearance()["motionEnabled"].toBool(), false);
}
void
HomeNavigationTests::composedReferenceNavigationAndGeometry()
{
    QTemporaryDir dir;
    AppRegistry registry;
    QVERIFY(registry.loadFromData(
        R"([{"id":"movies","name":"Movies","type":"mock","section":"Library","accent":"#556677"},{"id":"shows","name":"Shows","type":"mock","section":"Library","accent":"#556677"}])"));
    HomeLayout home(&registry);
    QVERIFY2(home.load(QStringLiteral(REFERENCE_DIR) + "/recreation-config.json", dir.filePath("personal.json")),
             qPrintable(home.errorString()));
    QVERIFY(QDir().mkpath(dir.filePath("artwork")));
    QVERIFY(QFile::copy(QStringLiteral(REFERENCE_DIR) + "/reference.jpg", dir.filePath("artwork/reference.jpg")));
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("isoldeVersion", "0.0.1.2");
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(HOME_QML)));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(
        component.createWithInitialProperties({{"items", home.components()},
                                               {"sections", home.sections()},
                                               {"composition", home.composition()},
                                               {"appearance", home.appearance()},
                                               {"brandVisible", false},
                                               {"backgroundStart", QColor(home.backgroundStart())},
                                               {"backgroundEnd", QColor(home.backgroundEnd())},
                                               {"tileRoundness", 0.18},
                                               {"internetAvailable", true},
                                               {"localNetworkAvailable", true},
                                               {"hasContextualSources", false},
                                               {"width", 1280},
                                               {"height", 800}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(1280, 800);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    QTest::qWait(80);
    auto* composed = root->findChild<QObject*>("composedHome");
    QVERIFY(composed);
    auto* content = root->findChild<QQuickItem*>("composedContent");
    QVERIFY(content);
    QVERIFY(content->property("contentHeight").toReal() <= content->height() + 2);
    QSignalSpy activated(root.get(), SIGNAL(actionActivated(QVariant, QString)));
    QVERIFY(activated.isValid());
    auto command = [&](int value)
    {
        return QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value));
    };
    QVERIFY(command(InputManager::NavigateRight));
    QCOMPARE(root->property("focusedItemId").toString(), QString("once"));
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(activated.last()[1].toString(), QString("once"));
    QVERIFY(command(InputManager::NavigateRight));
    QCOMPARE(root->property("focusedItemId").toString(), QString("glee"));
    QVERIFY(command(InputManager::NavigateDown));
    QCOMPARE(root->property("focusedItemId").toString(),
             QString("hdmi4")); // nearest visual center includes the dashboard gutter
    QVERIFY(command(InputManager::NavigateDown));
    QCOMPARE(root->property("focusedItemId").toString(), QString("guide"));
    QVERIFY(QMetaObject::invokeMethod(root.get(), "restoreFocus", Q_ARG(QVariant, QString("once"))));
    QCOMPARE(root->property("focusedItemId").toString(), QString("once"));
    QVERIFY(command(InputManager::NavigateUp));
    QVERIFY(composed->property("navigationFocused").toBool());
    for (int i = 0; i < 4; i++)
        QVERIFY(command(InputManager::NavigateRight));
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(composed->property("activeTabId").toString(), QString("games"));
    QVERIFY(command(InputManager::NavigateDown));
    QCOMPARE(root->property("focusedItemId").toString(), QString("switch"));
    QVERIFY(QMetaObject::invokeMethod(root.get(), "restoreFocus", Q_ARG(QVariant, QString("once"))));
    QCOMPARE(composed->property("activeTabId").toString(), QString("home"));
    QVERIFY(command(InputManager::NavigateUp));
    QVERIFY(command(InputManager::NavigateUp));
    QVERIFY(root->property("recoveryFocused").toBool());
}
void
HomeNavigationTests::pastelReferenceNavigationAndGeometry()
{
    const auto fixture = QStringLiteral(REFERENCE_DIR) + "/../home-pastel-reference";
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout home(&registry);
    QVERIFY(home.load(fixture + "/recreation-config.json", dir.filePath("personal.json")));
    QVERIFY(QDir().mkpath(dir.filePath("artwork")));
    QVERIFY(QFile::copy(fixture + "/reference.jpg", dir.filePath("artwork/reference.jpg")));
    QVERIFY(QFile::copy(fixture + "/wallpaper.png", dir.filePath("artwork/wallpaper.png")));
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("isoldeVersion", "0.0.1.2");
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(HOME_QML)));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(
        component.createWithInitialProperties({{"items", home.components()},
                                               {"sections", home.sections()},
                                               {"composition", home.composition()},
                                               {"grid", home.grid()},
                                               {"placements", home.placements()},
                                               {"appearance", home.appearance()},
                                               {"wallpaperSource", home.wallpaperSource()},
                                               {"brandVisible", false},
                                               {"backgroundStart", QColor(home.backgroundStart())},
                                               {"backgroundEnd", QColor(home.backgroundEnd())},
                                               {"tileRoundness", 0.18},
                                               {"internetAvailable", true},
                                               {"localNetworkAvailable", true},
                                               {"hasContextualSources", false},
                                               {"width", 1280},
                                               {"height", 800}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(1280, 800);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    QTRY_VERIFY(root->property("hasWallpaper").toBool());
    QTRY_VERIFY(root->property("editorGeometryReady").toBool());
    auto* content = root->findChild<QQuickItem*>("composedContent");
    QVERIFY(content);
    QVERIFY(content->property("contentHeight").toReal() <= content->height() + 2);
    auto* composed = root->findChild<QObject*>("composedHome");
    QVERIFY(composed);
    QSignalSpy search(root.get(), SIGNAL(searchRequested())), settings(root.get(), SIGNAL(settingsRequested(int)));
    QSignalSpy activated(root.get(), SIGNAL(actionActivated(QVariant, QString)));
    auto command = [&](int value)
    {
        return QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value));
    };
    QCOMPARE(root->property("focusedItemId").toString(), QString("hdmi1"));
    QVERIFY(command(InputManager::NavigateDown));
    QCOMPARE(root->property("focusedItemId").toString(), QString("guide"));
    QVERIFY(command(InputManager::NavigateDown));
    QCOMPARE(root->property("focusedItemId").toString(), QString("favorite-apps"));
    QVERIFY(command(InputManager::NavigateDown));
    QCOMPARE(composed->property("sectionActionId").toString(), QString("section-recent"));
    std::function<QQuickItem*(QQuickItem*)> findApps = [&](QQuickItem* item) -> QQuickItem*
    {
        if (item->objectName() == "placed-favorite-apps")
            return item;
        for (auto* child : item->childItems())
            if (auto* found = findApps(child))
                return found;
        return nullptr;
    };
    auto* appsNode = findApps(qobject_cast<QQuickItem*>(root.get()));
    QVERIFY(appsNode);
    QVERIFY(!appsNode->property("selected").toBool()); // Only the heading action is highlighted.
    QCOMPARE(home.components().last().toMap()["family"].toString(), QString("recently-viewed"));
    QCOMPARE(home.components().last().toMap()["source"].toMap()["kind"].toString(), QString("recently-viewed"));
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(activated.size(), 1);
    QCOMPARE(activated.last()[0].toMap()["pageId"].toString(), QString("viewing-history"));
    QCOMPARE(activated.last()[1].toString(), QString("section-recent"));
    composed->setProperty("activeWidget", "favorite-apps"); // A pointer route can leave a collection engaged.
    QVERIFY(QMetaObject::invokeMethod(root.get(), "restoreFocus", Q_ARG(QVariant, QString("section-recent"))));
    QCOMPARE(composed->property("sectionActionId").toString(), QString("section-recent"));
    QCOMPARE(composed->property("activeWidget").toString(), QString());
    QVERIFY(!appsNode->property("selected").toBool());
    QVERIFY(command(InputManager::NavigateDown));
    QCOMPARE(root->property("focusedItemId").toString(), QString("recently-watched"));
    QVERIFY(command(InputManager::NavigateUp));
    QCOMPARE(composed->property("sectionActionId").toString(), QString("section-recent"));
    QVERIFY(command(InputManager::NavigateUp));
    QCOMPARE(root->property("focusedItemId").toString(), QString("favorite-apps"));
    QVERIFY(QMetaObject::invokeMethod(root.get(), "restoreFocus", Q_ARG(QVariant, QString("hdmi1"))));
    QVERIFY(command(InputManager::NavigateUp));
    // Pastel hides the tab strip. One Up must reach the visible Settings control.
    QVERIFY(!composed->property("navigationFocused").toBool());
    QVERIFY(root->property("recoveryFocused").toBool());
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(settings.last()[0].toInt(), -1);
    QVERIFY(command(InputManager::NavigateLeft));
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(search.size(), 1);
    QVERIFY(command(InputManager::NavigateRight));
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(settings.last()[0].toInt(), -1);
    auto missing = home.composition();
    missing["wallpaper"] = "artwork/missing.png";
    QVERIFY(home.setComposition(missing));
    root->setProperty("wallpaperSource", home.wallpaperSource());
    QTRY_VERIFY(!root->property("hasWallpaper").toBool()); // fallback keeps the light palette readable
}
// A vertical menu spans several grid rows, so its adjacent controls need not share its origin row.
void HomeNavigationTests::placedMenuReachesAdjacentControls()
{
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(HOME_QML)));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    const QVariantMap grid{{"mode", "screen"}, {"columns", 8}, {"rows", 6}};
    QVariantList items, placements;
    // Keep the renderer's item and placement inputs in sync as the layout model would.
    const auto add = [&](const QString& id, const QString& type, const QString& family,
                         const QVariantMap& placement, const QVariantList& actions)
    {
        items.append(QVariantMap{{"id", id}, {"name", id}, {"componentType", type}, {"family", family},
                                 {"placement", placement}, {"actions", actions}});
        placements.append(QVariantMap{{"id", id}, {"placement", placement}});
    };
    add("pages", "container", "page-menu", {{"x", 0}, {"y", 0}, {"width", 2}, {"height", 5}}, {});
    add("search", "button", "", {{"x", 2}, {"y", 4}, {"width", 2}, {"height", 1}},
        {QVariantMap{{"type", "open-search"}}});
    add("settings", "button", "", {{"x", 2}, {"y", 5}, {"width", 2}, {"height", 1}},
        {QVariantMap{{"type", "settings"}, {"section", -1}}});
    const QVariantList pages{QVariantMap{{"name", "Home"}, {"id", ""}},
                             QVariantMap{{"name", "Movies"}, {"id", "movies"}},
                             QVariantMap{{"name", "Apps"}, {"id", "apps"}}};
    std::unique_ptr<QObject> root(component.createWithInitialProperties({
        {"items", items}, {"sections", QVariantList{}}, {"grid", grid}, {"placements", placements}, {"menuPages", pages},
        {"brandVisible", false}, {"backgroundStart", QColor("#101010")}, {"backgroundEnd", QColor("#101010")},
        {"tileRoundness", 0.18}, {"internetAvailable", true}, {"localNetworkAvailable", true},
        {"hasContextualSources", false},
        {"composition", QVariantMap{{"enabled", true}, {"grid", grid}}}, {"width", 1280}, {"height", 720}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    auto* composed = root->findChild<QObject*>("composedHome");
    QVERIFY(composed);
    QTRY_VERIFY(composed->property("widgets").value<QJSValue>().property("pages").isObject());
    const auto menu = composed->property("widgets").value<QJSValue>().property("pages").toQObject();
    QSignalSpy activated(root.get(), SIGNAL(actionActivated(QVariant,QString)));
    // Send the same commands as the remote and check the component that receives Confirm.
    const auto command = [&](int value)
    {
        return QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value));
    };
    QVERIFY(command(InputManager::NavigateDown));
    QVERIFY(command(InputManager::NavigateDown));
    QCOMPARE(menu->property("selected").toInt(), 2);
    QVERIFY(command(InputManager::NavigateRight));
    QCOMPARE(root->property("focusedItemId").toString(), QString("search"));
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(activated.size(), 1);
    QCOMPARE(activated.last()[1].toString(), QString("search"));
    QVERIFY(command(InputManager::NavigateDown));
    QCOMPARE(root->property("focusedItemId").toString(), QString("settings"));
    QVERIFY(command(InputManager::NavigateUp));
    QCOMPARE(root->property("focusedItemId").toString(), QString("search"));
    QVERIFY(command(InputManager::NavigateLeft));
    QCOMPARE(root->property("focusedItemId").toString(), QString("pages"));
    QCOMPARE(menu->property("selected").toInt(), 2);

    // Repeated Up must stop at the top in both grid modes when Settings is below the content.
    for (const auto& mode : {QStringLiteral("screen"), QStringLiteral("sections")})
    {
        auto navigationGrid = grid;
        navigationGrid["mode"] = mode;
        root->setProperty("grid", navigationGrid);
        root->setProperty("sections",
                          QVariantList{QVariantMap{{"id", "controls"}, {"items", items.mid(1)}}});
        root->setProperty("composition",
                          QVariantMap{{"enabled", true}, {"grid", navigationGrid},
                                      {"header", QVariantMap{{"position", "bottom"}}},
                                      {"headerControls", QVariantList{"settings"}}});
        composed->setProperty("activeWidget", QString{});
        root->setProperty("focusedIndex", 2);
        QVERIFY(command(InputManager::NavigateUp));
        QCOMPARE(root->property("focusedItemId").toString(), QString("search"));
        for (int repeat = 0; repeat < 5; ++repeat)
        {
            QVERIFY(command(InputManager::NavigateUp));
            QCOMPARE(root->property("focusedItemId").toString(), QString("search"));
            QVERIFY(!root->property("recoveryFocused").toBool());
            QVERIFY(!composed->property("navigationFocused").toBool());
        }
        QVERIFY(command(InputManager::NavigateDown));
        QCOMPARE(root->property("focusedItemId").toString(), QString("settings"));
        QVERIFY(command(InputManager::NavigateDown));
        QVERIFY(root->property("recoveryFocused").toBool());
        QVERIFY(command(InputManager::NavigateUp));
        QVERIFY(!root->property("recoveryFocused").toBool());

        auto wrappingPage = root->property("composition").toMap();
        wrappingPage["navigationWrap"] = true;
        root->setProperty("composition", wrappingPage);
        root->setProperty("focusedIndex", 1);
        QVERIFY(command(InputManager::NavigateUp));
        QCOMPARE(root->property("focusedItemId").toString(), QString("settings"));
        QVERIFY(!root->property("recoveryFocused").toBool());
        QVERIFY(command(InputManager::NavigateDown));
        QCOMPARE(root->property("focusedItemId").toString(), QString("search"));
    }
}

void
HomeNavigationTests::televisionLibraryRemoteFlow()
{
    QTemporaryDir dir;
    QLocalServer server;
    QVERIFY(server.listen(dir.filePath("rpc.sock")));
    int requests = 0;
    connect(
        &server,
        &QLocalServer::newConnection,
        &server,
        [&]
        {
            while (server.hasPendingConnections())
            {
                auto* socket = server.nextPendingConnection();
                connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
                connect(
                    socket,
                    &QLocalSocket::readyRead,
                    socket,
                    [&, socket]
                    {
                        const auto bytes = socket->property("input").toByteArray() + socket->readAll();
                        socket->setProperty("input", bytes);
                        if (!bytes.endsWith('\n'))
                            return;
                        const auto request = QJsonDocument::fromJson(bytes).object();
                        const auto method = request["method"].toString();
                        ++requests;
                        if (server.property("rejectThemeRead").toBool() && method.startsWith("VideoLibrary.Get"))
                        {
                            server.setProperty("rejectThemeRead", false);
                            socket->write(
                                QJsonDocument(QJsonObject{{"jsonrpc", "2.0"},
                                                          {"id", request["id"]},
                                                          {"error",
                                                           QJsonObject{{"code", -32000},
                                                                       {"message", "Controlled theme outage"}}}})
                                    .toJson(QJsonDocument::Compact) +
                                '\n');
                            socket->disconnectFromServer();
                            return;
                        }
                        QJsonObject result;
                        if (method == "JSONRPC.Version")
                            result = {{"version", QJsonObject{{"major", 13}}}};
                        else if (method == "Isolde.CreatePlaylist")
                        {
                            const auto params = request["params"].toObject();
                            server.setProperty("savedPlaylist", params.toVariantMap());
                            result = {{"saved", true},
                                      {"name", params["name"]},
                                      {"kind", params["kind"]},
                                      {"playlistName", "Isolde-ui-fixture.xsp"}};
                        }
                        else if (method == "AudioLibrary.GetAlbums")
                            result = {{"albums",
                                       QJsonArray{QJsonObject{{"albumid", 31},
                                                              {"title", "Fixture album"},
                                                              {"artist", QJsonArray{"Fixture artist"}}}}},
                                      {"limits", QJsonObject{{"start", 0}, {"end", 1}, {"total", 1}}}};
                        else if (method == "AudioLibrary.GetSongs")
                            result = {{"songs",
                                       QJsonArray{QJsonObject{{"songid", 32},
                                                              {"title", "Fixture song"},
                                                              {"album", "Fixture album"},
                                                              {"artist", QJsonArray{"Fixture artist"}}}}},
                                      {"limits", QJsonObject{{"start", 0}, {"end", 1}, {"total", 1}}}};
                        else if (method == "Isolde.GetArtwork")
                        {
                            server.setProperty("lastLibraryArtwork", request["params"].toObject().toVariantMap());
                            result = {{"mime", ""}, {"data", ""}};
                        }
                        else if (method.startsWith("Isolde.Play"))
                        {
                            const auto state = method == "Isolde.PlaybackControl" ? "ended" : "playing";
                            result = {{"state", state}, {"home", false}};
                            if (method == "Isolde.PlayEpisode" || method == "Isolde.PlaybackStatus")
                            {
                                result.insert("title", "Fixture episode");
                                result.insert("position", 12);
                                result.insert("duration", 120);
                                result.insert("canSeek", true);
                            }
                            if (method == "Isolde.PlayEpisode")
                                server.setProperty("episode", request["params"].toObject().toVariantMap());
                        }
                        else
                        {
                            const auto key = method == "VideoLibrary.GetTVShows"   ? "tvshows"
                                             : method == "VideoLibrary.GetSeasons" ? "seasons"
                                                                                   : "episodes";
                            QJsonObject item{{"title", "Synthetic library fixture"},
                                             {"plot", "Kodi-backed television navigation"}};
                            QJsonArray rows;
                            if (method == "VideoLibrary.GetTVShows")
                                item["tvshowid"] = 7;
                            else if (method == "VideoLibrary.GetSeasons")
                            {
                                item["seasonid"] = 8;
                                item["season"] = 0;
                                item["episode"] = 1;
                                item["watchedepisodes"] = 1;
                                rows.append(item);
                                item["seasonid"] = 18;
                                item["season"] = 1;
                                item["episode"] = 3;
                            }
                            else
                            {
                                item["episodeid"] = 9;
                                item["season"] = request["params"].toObject().value("season").toInt();
                                item["episode"] = 1;
                                item["firstaired"] = "2024-06-04";
                                const bool unwatchedQuery = request["params"].toObject().value("unwatchedOnly").toBool();
                                item["playcount"] = unwatchedQuery ? 0 : 1;
                                if (unwatchedQuery)
                                    item["episodeid"] = 19;
                            }
                            rows.append(item);
                            if (method == "VideoLibrary.GetSeasons" && server.property("reorderSeasons").toBool())
                                rows = QJsonArray{rows.at(1), rows.at(0)};
                            const int count = static_cast<int>(rows.size());
                            result = {{key, rows},
                                      {"limits", QJsonObject{{"start", 0}, {"end", count}, {"total", count}}}};
                        }
                        socket->write(
                            QJsonDocument(QJsonObject{{"jsonrpc", "2.0"}, {"id", request["id"]}, {"result", result}})
                                .toJson(QJsonDocument::Compact) +
                            '\n');
                        socket->disconnectFromServer();
                    });
            }
        });
    AppRegistry registry;
    QVERIFY(registry.loadFromData(
        R"([{"id":"settings","name":"Settings","type":"settings","section":"System","accent":"#556677"}])"));
    SessionManager sessions(&registry);
    KodiMedia media("library-ui-test", nullptr, dir.path());
    KodiService service("library-ui-test");
    service.setEnabled(false);
    KodiArtwork art("library-ui-test", nullptr, dir.path());
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("kodiMedia", &media);
    engine.rootContext()->setContextProperty("kodiService", &service);
    engine.rootContext()->setContextProperty("kodiArtwork", &art);
    engine.rootContext()->setContextProperty("sessionManager", &sessions);
    engine.rootContext()->setContextProperty("profileManager", QVariantMap{{"activeName", "Test profile"}});
    QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(LIBRARY_QML)));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(
        component.createWithInitialProperties({{"width", 1280}, {"height", 720}, {"open", true}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(1280, 720);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    auto command = [&](int value)
    {
        return QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value));
    };
    QVariant missingEpisodeSubtitle;
    const QVariant unnumberedEpisode = QVariantMap{{"mediaType", "episode"}, {"showtitle", "Known show"}};
    QVERIFY(QMetaObject::invokeMethod(
        root.get(), "subtitle", Q_RETURN_ARG(QVariant, missingEpisodeSubtitle), Q_ARG(QVariant, unnumberedEpisode)));
    QCOMPARE(missingEpisodeSubtitle.toString(), QString("Known show · Watch status unavailable"));
    // A missing Kodi aggregate must never imply that the viewer has watched zero episodes.
    QVariant seasonSubtitle;
    const QVariant seasonMissingCount = QVariantMap{{"mediaType", "season"}, {"episode", 3}};
    const QVariant seasonKnownZero = QVariantMap{{"mediaType", "season"}, {"episode", 3}, {"watchedepisodes", 0}};
    QVERIFY(QMetaObject::invokeMethod(root.get(), "subtitle", Q_RETURN_ARG(QVariant, seasonSubtitle),
                                      Q_ARG(QVariant, seasonMissingCount)));
    QCOMPARE(seasonSubtitle.toString(), QString("3 episodes"));
    QVERIFY(QMetaObject::invokeMethod(root.get(), "subtitle", Q_RETURN_ARG(QVariant, seasonSubtitle),
                                      Q_ARG(QVariant, seasonKnownZero)));
    QCOMPARE(seasonSubtitle.toString(), QString("3 episodes · 0 watched"));
    auto* hierarchy = root->findChild<QQuickItem*>("libraryHierarchyDialog");
    auto* items = root->findChild<QQuickItem*>("libraryItems");
    auto* artworkPreview = root->findChild<QQuickItem*>("libraryArtworkPreview");
    QVERIFY(hierarchy);
    QVERIFY(items);
    QVERIFY(artworkPreview);
    QVERIFY(!hierarchy->isVisible());
    // Enlarged controls must wrap without crowding the status and navigation text off-screen.
    auto* toolbarGrid = root->findChild<QQuickItem*>("libraryToolbar");
    auto* status = root->findChild<QQuickItem*>("libraryStatusLine");
    QVERIFY(toolbarGrid && status);
    const auto originalAppearance = root->property("appearance");
    const auto originalWidth = root->property("width");
    root->setProperty("width", 900);
    root->setProperty("appearance", QVariantMap{{"typographyScale", 1.3}, {"motionEnabled", false}});
    QTRY_VERIFY(toolbarGrid->height() > toolbarGrid->property("buttonHeight").toReal());
    QTRY_VERIFY(status->y() >= toolbarGrid->y() + toolbarGrid->height());
    QTRY_VERIFY(status->y() + status->height() <= status->parentItem()->height());
    root->setProperty("appearance", originalAppearance);
    root->setProperty("width", originalWidth);
    media.openLibrary("shows");
    QTRY_VERIFY(media.connected());
    QVERIFY(command(InputManager::Confirm));
    QTRY_VERIFY(!media.busy());
    QCOMPARE(media.mediaKind(), QString("seasons"));
    QCOMPARE(root->property("hierarchyLevel").toString(), QString("seasons"));
    QVERIFY(hierarchy->isVisible());
    QVERIFY(hierarchy->isAncestorOf(items));
    QVERIFY(hierarchy->width() < 1280);
    const QVariantMap hierarchyAppearance{{"seasonPresentation", "fullscreen"}, {"episodeLayout", "grid"},
                                          {"episodeHeader", false}, {"episodeMetadata", false}};
    QVERIFY(root->setProperty("appearance", hierarchyAppearance));
    QTRY_COMPARE(hierarchy->width(), 1280.0);
    QVERIFY(artworkPreview->isVisible());
    QVERIFY(command(InputManager::NavigateDown));
    QCOMPARE(media.selectedIndex(), 1);
    // Opening the first unfinished season uses Kodi counts and requires a separate confirmation.
    QVERIFY(command(InputManager::Menu));
    QVERIFY(command(InputManager::NavigateDown));
    QVERIFY(command(InputManager::Confirm));
    QTRY_COMPARE(media.nextUnwatchedId(), 18);
    QCOMPARE(media.mediaKind(), QString("seasons"));
    QVERIFY(command(InputManager::Confirm));
    QTRY_VERIFY(!media.busy());
    QCOMPARE(media.mediaKind(), QString("episodes"));
    QCOMPARE(root->property("hierarchyLevel").toString(), QString("episodes"));
    QVERIFY(hierarchy->isVisible());
    QVERIFY(hierarchy->isAncestorOf(items));
    QTRY_VERIFY(hierarchy->width() < 1280);
    QVERIFY(!artworkPreview->isVisible());
    QCOMPARE(root->property("hierarchyColumns").toInt(), 2);
    QVERIFY(!root->property("hierarchyShowsHeader").toBool());
    QVERIFY(!root->property("hierarchyShowsMetadata").toBool());
    auto* outline = root->findChild<QQuickItem*>("episodeWatchedPosterOutline");
    QVERIFY(outline);
    QVERIFY(!outline->isVisible());
    // Exercise the visible delegate and poster for each watch style without a Kodi reload.
    QTRY_VERIFY(items->property("currentItem").value<QObject*>() != nullptr);
    QTRY_COMPARE(art.status(), QString("No local artwork cached in Kodi"));
    const int appearanceRequests = requests;
    const QVariant watchedEpisode(media.items().at(media.selectedIndex()));
    const QColor watchedColor("#42c776");
    struct WatchedAppearance
    {
        QString style;
        bool badge;
        bool outline;
        bool text;
    };
    const QList<WatchedAppearance> watchedStyles{
        {"text", false, false, true},
        {"checkmark", true, false, false},
        {"outline", false, true, false},
        {"checkmark-outline", true, true, false},
        {"hidden", false, false, false},
    };
    for (const auto& style : watchedStyles)
    {
        QVERIFY(root->setProperty("appearance", QVariantMap{{"episodeWatchedStyle", style.style},
                                                            {"episodeWatchedOutlineColor", watchedColor.name()}}));
        QTRY_COMPARE(outline->isVisible(), style.outline);
        auto* delegate = items->property("currentItem").value<QObject*>();
        QVERIFY(delegate);
        QCOMPARE(delegate->property("watchedBadge").toBool(), style.badge);
        if (style.outline)
            QCOMPARE(QQmlProperty::read(outline, "border.color").value<QColor>(), watchedColor);
        QVariant subtitle;
        QVERIFY(QMetaObject::invokeMethod(root.get(), "subtitle", Q_RETURN_ARG(QVariant, subtitle),
                                          Q_ARG(QVariant, watchedEpisode)));
        QCOMPARE(subtitle.toString().contains(QStringLiteral("Watched")), style.text);
        QCOMPARE(requests, appearanceRequests);
        QCOMPARE(media.selectedIndex(), 0);
    }
    QVERIFY(root->setProperty("appearance", QVariantMap{}));
    QVERIFY(command(InputManager::Menu));
    QVERIFY(!root->property("details").isNull());
    // Appearance changes must repaint existing production browse/detail children
    // without rebuilding the client, navigating, or refreshing the Kodi query.
    const auto detailsBefore = root->property("details");
    const auto itemsBefore = media.items();
    const auto requestCount = requests;
    int paletteIndex = 0;
    for (const auto& raw :
         QList<QVariantMap>{{{"surfaceColor", "#202126"}, {"backgroundEnd", "#101014"}, {"elevatedColor", "#28262f"}},
                            {{"surfaceColor", "#f5edf3"},
                             {"backgroundEnd", "#e9d8e3"},
                             {"elevatedColor", "#ffffff"},
                             {"textColor", "#241d2b"},
                             {"focusColor", "#6d3b69"}},
                            {{"surfaceColor", "#000000"},
                             {"selectedColor", "#ffffff"},
                             {"elevatedColor", "#ffffff"},
                             {"backgroundEnd", "#ffffff"},
                             {"textColor", "#ffffff"},
                             {"mutedColor", "#ffffff"},
                             {"focusColor", "#ffffff"},
                             {"highContrast", true},
                             {"motionEnabled", false}}})
    {
        const auto tokens = ComponentSchema::surfacePalette(raw);
        QVERIFY(root->setProperty("appearance", tokens));
        QTest::qWait(50);
        auto* panel = root->findChild<QObject*>("libraryDetailsPanel");
        auto* subtitle = root->findChild<QObject*>("libraryDetailsSubtitle");
        auto* playback = root->findChild<QObject*>("libraryDetailsPlayback");
        QVERIFY(panel);
        QVERIFY(subtitle);
        QVERIFY(playback);
        QCOMPARE(panel->property("color").value<QColor>(), QColor(tokens["elevatedColor"].toString()));
        QCOMPARE(hierarchy->property("color").value<QColor>(), QColor(tokens["elevatedColor"].toString()));
        QCOMPARE(subtitle->property("color").value<QColor>(), QColor(tokens["elevatedFocusColor"].toString()));
        QVERIFY(subtitle->property("text").toString().contains("2024-06-04"));
        QCOMPARE(playback->property("color").value<QColor>(), QColor(tokens["elevatedFocusColor"].toString()));
        QCOMPARE(root->property("details"), detailsBefore);
        QCOMPARE(media.items(), itemsBefore);
        QCOMPARE(media.selectedIndex(), 0);
        QCOMPARE(requests, requestCount);
        const auto artifacts = qEnvironmentVariable("ISOLDE_TEST_ARTIFACTS");
        if (!artifacts.isEmpty())
            QVERIFY(window.grabWindow().save(artifacts +
                                             QString("/studio-test-shell-kodi-details-%1.png").arg(paletteIndex)));
        ++paletteIndex;
    }
    const auto beforeDetailsSlots = root->property("appearance");
    QVERIFY(root->setProperty("appearance", ComponentSchema::surfacePalette(
        {{"detailsArtwork", true}, {"detailsMetadata", false}, {"detailsPlot", false}, {"detailsArtFit", "cover"}})));
    auto* detailsArtwork = root->findChild<QQuickItem*>("libraryDetailsArtwork");
    auto* detailsPlot = root->findChild<QQuickItem*>("libraryDetailsPlot");
    auto* detailsSubtitle = root->findChild<QQuickItem*>("libraryDetailsSubtitle");
    QVERIFY(detailsArtwork && detailsPlot && detailsSubtitle);
    QTRY_VERIFY(detailsArtwork->isVisible());
    QVERIFY(!detailsPlot->isVisible());
    QVERIFY(!detailsSubtitle->isVisible());
    QCOMPARE(root->property("details"), detailsBefore);
    QCOMPARE(requests, requestCount);
    QVERIFY(root->setProperty("appearance", ComponentSchema::surfacePalette(
        {{"detailsArtwork", true}, {"detailsArtRole", "landscape"}})));
    QTRY_COMPARE(server.property("lastLibraryArtwork").toMap().value("role").toString(), QString("landscape"));
    QCOMPARE(server.property("lastLibraryArtwork").toMap().value("kind").toString(), QString("episode"));
    QCOMPARE(root->property("details"), detailsBefore);
    QVERIFY(root->setProperty("appearance", beforeDetailsSlots));
    QTRY_VERIFY(!server.property("lastLibraryArtwork").toMap().contains("role"));

    QVERIFY(command(InputManager::Back)); // Close details before an explicit failed refresh.
    server.setProperty("rejectThemeRead", true);
    media.refresh();
    QTRY_VERIFY(!media.busy());
    QVERIFY(!media.connected());
    auto* statusLine = root->findChild<QObject*>("libraryStatusLine");
    QVERIFY(statusLine);
    auto* emptyStatus = root->findChild<QQuickItem*>("libraryEmptyStatus");
    QVERIFY(emptyStatus);
    QTRY_VERIFY(emptyStatus->isVisible());
    QCOMPARE(emptyStatus->property("statusKind").toString(), QString("error"));
    const auto outageRequests = requests;
    for (const auto& background : QStringList{"#101014", "#f5edf3", "#ffffff"})
    {
        const auto tokens = ComponentSchema::surfacePalette({{"surfaceColor", "#000000"},
                                                             {"backgroundEnd", background},
                                                             {"textColor", "#ffffff"},
                                                             {"errorColor", "#ffffff"},
                                                             {"highContrast", true}});
        root->setProperty("appearance", tokens);
        QTest::qWait(20);
        QCOMPARE(statusLine->property("color").value<QColor>(), QColor(tokens["backgroundErrorColor"].toString()));
        QCOMPARE(requests, outageRequests);
        QCOMPARE(media.selectedIndex(), 0);
    }
    media.refresh();
    QTRY_VERIFY(!media.busy());
    QVERIFY(media.connected());
    QVERIFY(command(InputManager::Menu));
    QVERIFY(command(InputManager::NavigateRight));
    QTRY_VERIFY(!media.busy());
    QCOMPARE(server.property("episode").toMap()["episodeid"].toInt(), 9);
    QCOMPARE(server.property("episode").toMap()["resume"].toBool(), false);
    // Exercise Information in the production overlay using the live Kodi client fixture.
    QQmlComponent optionsComponent(&engine, QUrl::fromLocalFile(QStringLiteral(PLAYBACK_OPTIONS_QML)));
    QVERIFY2(optionsComponent.isReady(), qPrintable(optionsComponent.errorString()));
    std::unique_ptr<QObject> overlay(optionsComponent.createWithInitialProperties({
        {"kodiClient", QVariant::fromValue(&media)}, {"mode", "info"},
    }));
    QVERIFY2(overlay, qPrintable(optionsComponent.errorString()));
    auto* clock = overlay->findChild<QQuickItem*>("playbackInformationClock");
    QVERIFY(clock);
    QVERIFY(clock->property("text").toString().contains("0:12 elapsed"));
    const QColor theatreMuted("#e5c7a0");
    QVERIFY(overlay->setProperty("appearance", QVariantMap{{"mutedColor", theatreMuted.name()}}));
    QCOMPARE(clock->property("color").value<QColor>(), theatreMuted);
    QVERIFY(QMetaObject::invokeMethod(overlay.get(), "handleCommand", Q_ARG(QVariant, InputManager::NavigateRight)));
    QCOMPARE(overlay->property("position").toInt(), 22);
    QVERIFY(clock->property("text").toString().contains("0:22 elapsed"));
    QVERIFY(QMetaObject::invokeMethod(overlay.get(), "handleCommand", Q_ARG(QVariant, InputManager::Back)));
    QCOMPARE(overlay->property("mode").toString(), QString("info"));
    QCOMPARE(overlay->property("position").toInt(), 12);
    media.playbackControl("stop");
    QTRY_VERIFY(!media.playbackActive());
    QVERIFY(root->property("open").toBool());
    QCOMPARE(media.selectedIndex(), 0);
    // Find only proposes a playable match. A second Confirm starts the Kodi episode.
    QTRY_VERIFY(!media.busy());
    QVERIFY(command(InputManager::NavigateDown));
    QVERIFY(root->property("nextUnwatchedFocused").toBool());
    QVERIFY(command(InputManager::Confirm));
    QTRY_COMPARE(media.nextUnwatchedId(), 19);
    QVERIFY(!media.playbackActive());
    QVERIFY(command(InputManager::Confirm));
    QTRY_COMPARE(server.property("episode").toMap().value("episodeid").toInt(), 19);
    QVERIFY(media.playbackActive());
    media.playbackControl("stop");
    QTRY_VERIFY(!media.playbackActive());
    QVERIFY(!root->property("canFindNextEpisode").toBool());
    server.setProperty("reorderSeasons", true);
    QVERIFY(command(InputManager::Back));
    QTRY_VERIFY(!media.busy());
    QCOMPARE(media.mediaKind(), QString("seasons"));
    QVERIFY(hierarchy->isVisible());
    QCOMPARE(media.selectedIndex(), 0);
    QCOMPARE(media.items().at(media.selectedIndex()).toMap().value("seasonid").toInt(), 18);
    QVERIFY(command(InputManager::Back));
    QTRY_VERIFY(!media.busy());
    QCOMPARE(media.mediaKind(), QString("shows"));
    QVERIFY(!hierarchy->isVisible());
    QVERIFY(!hierarchy->isAncestorOf(items));
    QCOMPARE(media.selectedIndex(), 0);
    media.selectIndex(-1);
    root->setProperty("toolbarIndex", 6);
    QVERIFY(command(InputManager::Confirm));
    auto* playlistKeyboard = root->findChild<QObject*>("libraryPlaylistKeyboard");
    QVERIFY(playlistKeyboard);
    QVERIFY(playlistKeyboard->property("visible").toBool());
    QVERIFY(command(InputManager::Back));
    QVERIFY(!server.property("savedPlaylist").isValid());
    QVERIFY(command(InputManager::Confirm));
    const auto beforeSave = media.items();
    QVERIFY(QMetaObject::invokeMethod(playlistKeyboard, "accepted", Q_ARG(QString, QString("Shows I like"))));
    QTRY_VERIFY(!media.busy());
    QCOMPARE(server.property("savedPlaylist").toMap()["name"].toString(), QString("Shows I like"));
    QCOMPARE(media.items(), beforeSave);
    QVERIFY(media.playlistStatus().contains("saved"));
    auto* playlistControls = root->findChild<QObject*>("libraryBrowseControls");
    QVERIFY(playlistControls);
    const auto originalPlaylistProvider = playlistControls->property("provider");
    QCOMPARE(playlistControls->property("mode").toString(), QString("playlistSaveState"));
    // Model a new provider snapshot arriving while the viewer reviews a Kodi queue.
    const auto replacePlaylistCatalog = [&](const char* rows)
    {
        const auto fixture = engine.evaluate(QStringLiteral(
            "({playlistCatalog: function() { return {items: %1}; }})").arg(QString::fromLatin1(rows)));
        QVERIFY(!fixture.isError());
        QVERIFY(playlistControls->setProperty("provider", QVariant::fromValue(fixture)));
    };
    replacePlaylistCatalog("[{title:'Original', playlistName:'original.m3u8'},"
                           "{title:'Other', playlistName:'other.m3u8'}]");
    playlistControls->setProperty("mode", "playlists");
    // Delete must identify the selected Kodi file's shelves, including on another saved page.
    const auto playlistShelfLayout = engine.evaluate(QStringLiteral(
        "({rootPageName:'Home',components:[{type:'library',name:'Home queue',"
        "presentation:{libraryView:'playlist',libraryValue:'original.m3u8'}}],"
        "pages:[{name:'Cinema',layout:{components:[{type:'library',name:'Evening queue',"
        "presentation:{libraryView:'playlist',libraryValue:'original.m3u8'}},{type:'library',"
        "name:'Unrelated shelf',presentation:{libraryView:'playlist',libraryValue:'other.m3u8'}}]}}]})"));
    QVERIFY(!playlistShelfLayout.isError());
    QVERIFY(playlistControls->setProperty("playlistShelfLayout", QVariant::fromValue(playlistShelfLayout)));
    playlistControls->setProperty("selectedIndex", 4);
    QVERIFY(command(InputManager::Confirm));
    playlistControls->setProperty("selectedIndex", 3);
    QVERIFY(command(InputManager::Confirm));
    auto* playlistHeading = playlistControls->findChild<QObject*>("libraryBrowseHeading");
    auto* playlistStatus = playlistControls->findChild<QObject*>("libraryBrowseStatus");
    QVERIFY(playlistHeading && playlistStatus);
    QCOMPARE(playlistHeading->property("text").toString(), QString("Delete Original?"));
    const auto deleteNotice = playlistStatus->property("text").toString();
    QVERIFY(deleteNotice.contains("Home queue"));
    QVERIFY(deleteNotice.contains("Evening queue"));
    QVERIFY(!deleteNotice.contains("Unrelated shelf"));
    QVERIFY(!deleteNotice.contains(media.playlistStatus()));
    QVERIFY(command(InputManager::Back));
    playlistControls->setProperty("selectedIndex", 4);
    QVERIFY(command(InputManager::Confirm));
    playlistControls->setProperty("selectedIndex", 4);
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(playlistControls->property("playlistManageMode").toString(), QString("restoreQueue"));
    replacePlaylistCatalog("[{title:'Other', playlistName:'other.m3u8'},"
                           "{title:'Original', playlistName:'original.m3u8'}]");
    const auto reviewedPlaylist = playlistControls->property("playlistItem").value<QJSValue>().toVariant().toMap();
    QCOMPARE(reviewedPlaylist.value("playlistName").toString(), QString("original.m3u8"));
    QVERIFY(command(InputManager::Back));
    QCOMPARE(playlistControls->property("playlistManageMode").toString(), QString("manage"));
    QCOMPARE(playlistControls->property("selectedIndex").toInt(), 4);
    QVERIFY(command(InputManager::Confirm));
    replacePlaylistCatalog("[{title:'Other', playlistName:'other.m3u8'}]");
    QVERIFY(!playlistControls->property("playlistItem").value<QJSValue>().isObject());
    QVERIFY(command(InputManager::NavigateDown));
    QVERIFY(command(InputManager::NavigateDown));
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(playlistControls->property("selectedIndex").toInt(), 0);
    QVERIFY(!media.busy());
    QVERIFY(command(InputManager::Back));
    QVERIFY(playlistControls->setProperty("provider", originalPlaylistProvider));
    playlistControls->setProperty("mode", "playlistSaveState");
    // Confirm the picker uses names actually present in the Kodi result and omits malformed fields.
    const QVariant facetRows = QVariantList{
        QVariantMap{{"cast", QVariantList{QVariantMap{{"name", "Zoe"}}, QVariantMap{{"name", "Ada"}}}}},
        QVariantMap{{"cast", QVariantList{QVariantMap{{"name", "Ada"}}, QVariantMap{{"name", " "}}}}},
        QVariantMap{{"cast", "not an array"}}};
    QVariant actorChoices;
    QVERIFY(QMetaObject::invokeMethod(playlistControls, "facetValuesOnPage", Q_RETURN_ARG(QVariant, actorChoices),
                                      Q_ARG(QVariant, QStringLiteral("actor")), Q_ARG(QVariant, facetRows)));
    const auto actorValues = actorChoices.metaType() == QMetaType::fromType<QJSValue>()
                                 ? actorChoices.value<QJSValue>().toVariant().toList() : actorChoices.toList();
    QCOMPARE(actorValues, (QVariantList{QStringLiteral("Ada"), QStringLiteral("Zoe")}));
    QCOMPARE(playlistControls->property("mode").toString(), QString("playlistSaveState"));
    QVERIFY(command(InputManager::Back));
    QCOMPARE(playlistControls->property("mode").toString(), QString());
    const QVariantList memberRows{QVariantMap{{"title", "One"}, {"index", 0}},
                                  QVariantMap{{"title", "Two"}, {"index", 1}},
                                  QVariantMap{{"title", "Three"}, {"index", 2}}};
    playlistControls->setProperty("mode", "playlists");
    playlistControls->setProperty("playlistManageMode", "reorderMembers");
    playlistControls->setProperty("memberDraft", memberRows);
    playlistControls->setProperty("selectedIndex", 2);
    QVERIFY(command(InputManager::Confirm));
    QVERIFY(command(InputManager::NavigateDown));
    QVERIFY(command(InputManager::NavigateDown));
    QVERIFY(command(InputManager::Confirm));
    const auto remoteDraft = playlistControls->property("memberDraft").value<QJSValue>().toVariant().toList();
    QCOMPARE(remoteDraft.last().toMap().value("title").toString(), QString("One"));
    playlistControls->setProperty("memberDraft", memberRows);
    // Send real Qt pointer events so an overlay intercepting the rows fails the test.
    const auto findChoice = [](auto&& self, QQuickItem* parent, const QString& name) -> QQuickItem*
    {
        if (parent->objectName() == name)
            return parent;
        for (auto* child : parent->childItems())
            if (auto* match = self(self, child, name))
                return match;
        return nullptr;
    };
    const auto clickChoice = [&](int index)
    {
        QQuickItem* row = nullptr;
        auto* controlsItem = qobject_cast<QQuickItem*>(playlistControls);
        QVERIFY(controlsItem);
        const auto name = QString("libraryBrowseChoice-%1").arg(index);
        QTRY_VERIFY((row = findChoice(findChoice, controlsItem, name)));
        QVERIFY(row->isVisible());
        const auto point = row->mapToScene(QPointF(row->width() / 2, row->height() / 2));
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, point.toPoint());
    };
    clickChoice(2);
    QCOMPARE(playlistControls->property("movingMember").toInt(), 0);
    clickChoice(4);
    QCOMPARE(playlistControls->property("memberDraft").value<QJSValue>().toVariant().toList(), remoteDraft);
    playlistControls->setProperty("playlistManageMode", QString());
    playlistControls->setProperty("mode", QString());
    root->setProperty("toolbarIndex", 0);
    QVERIFY(command(InputManager::NavigateUp));
    QCOMPARE(media.selectedIndex(), -1);
    QVERIFY(command(InputManager::NavigateRight));
    QVERIFY(command(InputManager::NavigateRight));
    QVERIFY(command(InputManager::Confirm));
    QTRY_VERIFY(!media.busy());
    QCOMPARE(media.viewKind(), QString("recent"));
    QCOMPARE(media.mediaKind(), QString("episodes"));
    QVERIFY(command(InputManager::Back));
    QTRY_VERIFY(!media.busy());
    QCOMPARE(media.mediaKind(), QString("shows"));
    QVERIFY(command(InputManager::Back));
    QVERIFY(!root->property("open").toBool());
    QSignalSpy searchReturn(root.get(), SIGNAL(searchReturnRequested()));
    root->setProperty("open", true);
    media.openLibrary("movies");
    QTRY_VERIFY(!media.busy());
    media.selectIndex(-1);
    QVERIFY(root->setProperty("toolbarIndex", 0));
    const auto toolbar = root->property("toolbar").value<QJSValue>().toVariant().toList();
    const auto music = std::find_if(toolbar.cbegin(), toolbar.cend(), [](const QVariant& row)
    {
        return row.toMap().value("kind") == "albums";
    });
    QVERIFY(music != toolbar.cend());
    for (auto row = toolbar.cbegin(); row != music; ++row)
        QVERIFY(command(InputManager::NavigateRight));
    QVERIFY(command(InputManager::Confirm));
    QTRY_VERIFY(!media.busy());
    QCOMPARE(media.mediaKind(), QString("albums"));
    QVERIFY(!root->property("toolbar").value<QJSValue>().toVariant().toList().isEmpty());
    QVERIFY(command(InputManager::NavigateDown));
    QVERIFY(command(InputManager::Confirm));
    QTRY_VERIFY(!media.busy());
    QCOMPARE(media.mediaKind(), QString("songs"));
    QVariant songSubtitle;
    QVERIFY(QMetaObject::invokeMethod(
        root.get(), "subtitle", Q_RETURN_ARG(QVariant, songSubtitle), Q_ARG(QVariant, media.items().first())));
    QVERIFY(songSubtitle.toString().contains("Fixture artist"));
    QVERIFY(!songSubtitle.toString().contains("Unwatched"));
    const auto musicToolbar = root->property("toolbar").value<QJSValue>().toVariant().toList();
    const auto playlists = std::find_if(musicToolbar.cbegin(), musicToolbar.cend(), [](const QVariant& row)
    {
        return row.toMap().value("action") == "playlists";
    });
    QVERIFY(playlists != musicToolbar.cend());
    QVERIFY(QMetaObject::invokeMethod(root.get(), "toolbarAction",
                                      Q_ARG(QVariant, int(playlists - musicToolbar.cbegin()))));
    QCOMPARE(playlistControls->property("mode").toString(), QString("playlists"));
    QVERIFY(playlistControls->property("audioQueue").toBool());
    const auto musicPlaylistRows = playlistControls->property("rows").value<QJSValue>().toVariant().toList();
    QVERIFY(musicPlaylistRows.at(3).toString().contains("Kodi audio queue"));
    QVERIFY(command(InputManager::Back));
    QCOMPARE(playlistControls->property("mode").toString(), QString());
    QVERIFY(command(InputManager::Back));
    QTRY_VERIFY(!media.busy());
    QCOMPARE(media.mediaKind(), QString("albums"));
    QVERIFY(command(InputManager::Back));
    root->setProperty("open", true);
    root->setProperty("returnToSearchAfterPlayback", true);
    QVERIFY(QMetaObject::invokeMethod(&media, "playbackReturned", Q_ARG(bool, false)));
    QCOMPARE(searchReturn.count(), 1);
    QVERIFY(!root->property("open").toBool());
    QVERIFY(!root->property("returnToSearchAfterPlayback").toBool());
    root->setProperty("open", true);
    root->setProperty("returnToSearchAfterPlayback", true);
    QVERIFY(QMetaObject::invokeMethod(&media, "playbackReturned", Q_ARG(bool, true)));
    QCOMPARE(searchReturn.count(), 1);
    QVERIFY(!root->property("open").toBool());
}
void
HomeNavigationTests::gridEditorMoveResizeDuplicateRemove()
{
    QTemporaryDir dir;
    QFile defaults(dir.filePath("default.json"));
    QVERIFY(defaults.open(QIODevice::WriteOnly));
    defaults.write(
        R"({"schemaVersion":2,"theme":{"backgroundStart":"#111111","backgroundEnd":"#222222"},"composition":{"schemaVersion":1,"enabled":true,"grid":{"columns":8,"rows":5}},"components":[{"id":"alpha","kind":"app","appId":"app-a","name":"Alpha","placement":{"x":0,"y":0,"width":2,"height":1},"schemaVersion":1,"componentType":"launcher","source":{"schemaVersion":1}},{"id":"beta","kind":"app","appId":"app-b","name":"Beta","placement":{"x":2,"y":0,"width":2,"height":1},"schemaVersion":1,"componentType":"launcher","source":{"schemaVersion":1}},{"id":"gamma","kind":"app","appId":"app-c","name":"Gamma","placement":{"x":4,"y":0,"width":2,"height":1},"schemaVersion":1,"componentType":"launcher","source":{"schemaVersion":1}}]})");
    defaults.close();
    AppRegistry registry;
    QVERIFY(registry.loadFromData(
        R"([{"id":"app-a","name":"App A","type":"mock","section":"Apps","accent":"#556677"},{"id":"app-b","name":"App B","type":"mock","section":"Apps","accent":"#556677"},{"id":"app-c","name":"App C","type":"mock","section":"Apps","accent":"#556677"}] )"));
    HomeLayout home(&registry);
    QVERIFY2(home.load(defaults.fileName(), dir.filePath("user.json")), qPrintable(home.errorString()));
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    QQmlComponent component(
        &engine,
        QUrl::fromLocalFile(QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir().filePath("LegacyCustomizeHomeView.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(component.createWithInitialProperties({{"items", home.items()},
                                                                         {"availableApps", QVariantList{}},
                                                                         {"artwork", QVariantList{}},
                                                                         {"themes", QVariantList{}},
                                                                         {"width", 1280},
                                                                         {"height", 720}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    connect(&home,
            &HomeLayout::layoutChanged,
            root.get(),
            [&]
            {
                root->setProperty("items", home.items());
            });
    auto command = [&](int value)
    {
        return QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value));
    };
    auto items = [&]()
    {
        return root->property("items").toList();
    };

    // Select "Alpha" (index 0), then choose "Change size" (actionIndex 2)
    root->setProperty("selectedIndex", 0);
    root->setProperty("actionIndex", 2);
    QVERIFY(command(InputManager::Confirm));
    QVERIFY(root->property("spanEditing").toBool());
    QCOMPARE(root->property("spanTargetId").toString(), QString("alpha"));

    // Increase width from 2 to 3 through one remote step.
    QVERIFY(command(InputManager::NavigateRight));
    QCOMPARE(root->property("spanWidth").toInt(), 3);

    // Apply span (confirm) - should collide with "beta" at x=2
    QVERIFY(command(InputManager::Confirm));
    QVERIFY(root->property("gridCollisionEditing").toBool());
    QCOMPARE(root->property("collisionTargets").toList().size(), 1);

    // Choose "Shift other" (collisionChoice 0), confirm
    root->setProperty("collisionChoice", 0);
    QVERIFY(command(InputManager::Confirm));
    QVERIFY(!root->property("gridCollisionEditing").toBool());
    QVERIFY(!root->property("spanEditing").toBool());

    // Alpha should now span x=0..3, beta should have been shifted
    auto alpha = items()[0].toMap();
    QCOMPARE(alpha["id"].toString(), QString("alpha"));
    auto alphaPlace = alpha["placement"].toMap();
    QCOMPARE(alphaPlace["width"].toInt(), 3);

    // Select "Beta" (index 1), choose "Duplicate" (actionIndex 3)
    root->setProperty("selectedIndex", 1);
    root->setProperty("actionIndex", 30);
    QVERIFY(command(InputManager::Confirm));
    QVERIFY(root->property("editing").toBool() == false); // duplicate completes immediately
    auto duplicated = items().last().toMap();
    QVERIFY(duplicated["id"].toString().startsWith("beta-copy"));

    // Select "Gamma" (index 2), choose "Remove item" (actionIndex 4)
    root->setProperty("selectedIndex", 2);
    root->setProperty("actionIndex", 3);
    QVERIFY(command(InputManager::Confirm));
    QCOMPARE(items().size(), 3); // alpha, beta, beta-copy (gamma removed)
    bool gammaFound = false;
    for (const auto& v : items())
        if (v.toMap()["id"].toString() == "gamma")
            gammaFound = true;
    QVERIFY(!gammaFound);
}
void
HomeNavigationTests::studioPageMenuCreatesAndDesignatesHome()
{
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout home(&registry);
    InputManager input;
    const auto user = dir.filePath("home.json");
    QVERIFY(home.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), user));
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    QQmlComponent component(
        &engine, QUrl::fromLocalFile(QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir().filePath("PageStudioView.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(component.createWithInitialProperties(
        {{"layoutModel", QVariant::fromValue(&home)}, {"width", 1280}, {"height", 720}}));
    QVERIFY(root);
    QVERIFY(QMetaObject::invokeMethod(root.get(), "show", Q_ARG(QVariant, QString()), Q_ARG(QVariant, QString())));
    auto command = [&](int key)
    {
        QVERIFY(QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, key)));
        QCoreApplication::processEvents();
    };
    command(InputManager::Confirm);
    command(InputManager::NavigateDown);
    command(InputManager::Confirm);
    QCOMPARE(root->property("mode").toString(), QString("pageStarters"));
    command(InputManager::Confirm); // Select Blank page.
    const auto id = root->property("pageId").toString();
    QVERIFY(!id.isEmpty());
    QCOMPARE(root->property("mode").toString(), QString("canvas"));
    QVERIFY(!root->property("toolbarFocus").toBool());
    auto manage = [&]()
    {
        QVERIFY(QMetaObject::invokeMethod(root.get(), "activateMenu", Q_ARG(QVariant, 0)));
        for (int i = 0; i < 100; ++i)
            command(InputManager::NavigateDown);
        command(InputManager::Confirm);
    };
    command(InputManager::Back);
    manage();
    QCOMPARE(root->property("mode").toString(), QString("pageContext"));
    for (int i = 0; i < 4; ++i)
        command(InputManager::NavigateDown);
    command(InputManager::Confirm);
    QCOMPARE(root->property("mode").toString(), QString("setHome"));
    command(InputManager::Confirm);
    auto* session = qobject_cast<StudioSession*>(root->property("session").value<QObject*>());
    QVERIFY(session);
    QCOMPARE(QJsonDocument::fromJson(session->draft()).object()["homePageId"].toString(), id);
    QVERIFY(!QFile::exists(user));
    QCOMPARE(home.homePageId(), QString());
    manage();
    QCOMPARE(root->property("mode").toString(), QString("pageContext"));
    for (int i = 0; i < 7; ++i)
        command(InputManager::NavigateDown);
    const auto before = session->draft();
    command(InputManager::Confirm);
    QCOMPARE(session->draft(), before);
    QVERIFY(root->property("message").toString().contains("another page"));
    QVERIFY(QMetaObject::invokeMethod(root.get(), "activateMenu", Q_ARG(QVariant, 0)));
    command(InputManager::Confirm);
    QCOMPARE(root->property("pageId").toString(), QString());
    manage();
    command(InputManager::NavigateDown);
    command(InputManager::NavigateDown);
    command(InputManager::Confirm);
    auto* keyboard = root->findChild<QObject*>("studioKeyboard");
    QVERIFY(keyboard);
    QVERIFY(QMetaObject::invokeMethod(keyboard, "accepted", Q_ARG(QString, QString("Landing"))));
    QCoreApplication::processEvents();
    QCOMPARE(qobject_cast<HomeLayout*>(session->model())->rootPageName(), QString("Landing"));
    command(InputManager::NavigateDown);
    command(InputManager::Confirm); // Duplicate page.
    QCOMPARE(root->property("mode").toString(), QString("pageContext"));
    QVERIFY(root->property("pageId").toString() != id);
    QVERIFY(!root->property("pageId").toString().isEmpty());
    QVERIFY(QMetaObject::invokeMethod(root.get(), "activateMenu", Q_ARG(QVariant, 0)));
    command(InputManager::Confirm);
    manage(); // Manage the root page.
    for (int i = 0; i < 7; ++i)
        command(InputManager::NavigateDown);
    command(InputManager::Confirm);
    QCOMPARE(root->property("mode").toString(), QString("deletePage"));
    command(InputManager::NavigateDown);
    command(InputManager::Confirm);
    QCOMPARE(root->property("mode").toString(), QString("confirmDeletePage"));
    command(InputManager::Confirm);
    QVERIFY(!qobject_cast<HomeLayout*>(session->model())->rootPageVisible());
    QCOMPARE(root->property("pageId").toString(), id);
    QVERIFY(!QFile::exists(user));
    QVERIFY(session->undo());
    QVERIFY(qobject_cast<HomeLayout*>(session->model())->rootPageVisible());
}
void
HomeNavigationTests::studioNamedPageViewportMatchesRuntime()
{
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout home(&registry);
    InputManager input;
    QVERIFY(home.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), dir.filePath("home.json")));
    const auto id = home.createPage("Library", "blank");
    QVERIFY(!id.isEmpty());
    auto* page = qobject_cast<PageModel*>(home.pageModel(id));
    QVERIFY(page);
    QCOMPARE(page->composition().value("pageNavigation").toString(), QString("none"));
    QVERIFY(page->addButton());
    QVERIFY(page->addButton());
    const auto appOrigin = page->items()[0].toMap()["id"].toString(),
               otherOrigin = page->items()[1].toMap()["id"].toString();
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    const auto qmlDir = QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir();
    QQmlComponent runtime(&engine, QUrl::fromLocalFile(qmlDir.filePath("PageSurface.qml")));
    QQmlComponent editor(&engine, QUrl::fromLocalFile(qmlDir.filePath("PageStudioView.qml")));
    QVERIFY2(runtime.isReady(), qPrintable(runtime.errorString()));
    QVERIFY2(editor.isReady(), qPrintable(editor.errorString()));
    for (const auto& navigation : QStringList{"left", "top", "none"})
    {
        auto composition = page->composition();
        composition["pageNavigation"] = navigation;
        composition["sidebarWidth"] = 260;
        composition["navigationWrap"] = QStringLiteral("true");
        QVERIFY(!page->setComposition(composition));
        composition["navigationWrap"] = true;
        QVERIFY(page->setComposition(composition));
        QCOMPARE(page->composition().value("navigationWrap").toBool(), true);
        std::unique_ptr<QObject> live(
            runtime.createWithInitialProperties({{"layoutModel", QVariant::fromValue(&home)},
                                                 {"provider", QVariant::fromValue(static_cast<QObject*>(nullptr))},
                                                 {"availableApps", QVariantList{}},
                                                 {"artwork", QVariantList{}},
                                                 {"themes", QVariantList{}}}));
        std::unique_ptr<QObject> draft(
            editor.createWithInitialProperties({{"layoutModel", QVariant::fromValue(&home)}}));
        QVERIFY(live);
        QVERIFY(draft);
        QVERIFY(QMetaObject::invokeMethod(
            live.get(), "showPage", Q_ARG(QVariant, id), Q_ARG(QVariant, QString()), Q_ARG(QVariant, false)));
        QVERIFY(QMetaObject::invokeMethod(draft.get(), "show", Q_ARG(QVariant, id), Q_ARG(QVariant, QString())));
        auto *content = live->findChild<QQuickItem*>("pageContent"),
             *preview = draft->findChild<QQuickItem*>("studioPreview");
        QVERIFY(content);
        QVERIFY(preview);
        for (const auto size : {QSize(1280, 720), QSize(1920, 1080), QSize(3840, 2160)})
        {
            for (auto* view : {live.get(), draft.get()})
            {
                view->setProperty("width", size.width());
                view->setProperty("height", size.height());
            }
            QCoreApplication::processEvents();
            QCOMPARE(content->x(), 0.0);
            QCOMPARE(content->y(), 0.0);
            QCOMPARE(content->width(), double(size.width()));
            QCOMPARE(content->height(), double(size.height()));
            QCOMPARE(preview->x(), content->x());
            QCOMPARE(preview->y(), content->y());
            QCOMPARE(preview->width(), content->width());
            QCOMPARE(preview->height(), content->height());
            auto* menu = content->findChild<QQuickItem*>("legacyPageNavigation");
            auto* compositionView = content->findChild<QQuickItem*>("composedHome");
            QVERIFY(menu);
            QVERIFY(compositionView);
            QCOMPARE(menu->property("navigation").toString(), navigation);
            const auto unit = menu->property("unit").toDouble();
            QVERIFY(unit > 0);
            QCOMPARE(compositionView->x(), navigation == "left" ? 260.0 * unit : 0.0);
            QCOMPARE(compositionView->y(), navigation == "top" ? 70.0 * unit : 0.0);
            auto* draftComposition = preview->findChild<QQuickItem*>("composedHome");
            QVERIFY(draftComposition);
            QCOMPARE(draftComposition->x(), compositionView->x());
            QCOMPARE(draftComposition->y(), compositionView->y());
        }
        if (navigation != "none")
        {
            content->setProperty("recoveryFocused", true);
            if (navigation == "left")
            {
                content->setProperty("recoveryIndex", 1);
                QVERIFY(QMetaObject::invokeMethod(content, "handleCommand", Q_ARG(QVariant, input.navigateLeft())));
                QCOMPARE(content->property("recoveryIndex").toInt(), 0);
                QVERIFY(!content->property("legacyMenuFocused").toBool());
            }
            QVERIFY(QMetaObject::invokeMethod(
                content,
                "handleCommand",
                Q_ARG(QVariant, navigation == "left" ? input.navigateLeft() : input.navigateUp())));
            QVERIFY(content->property("legacyMenuFocused").toBool());
            QVariant state;
            QVERIFY(QMetaObject::invokeMethod(content,
                                              "navigationState",
                                              Q_RETURN_ARG(QVariant, state),
                                              Q_ARG(QVariant, QString("legacy-page-menu"))));
            QVERIFY(QMetaObject::invokeMethod(content, "handleCommand", Q_ARG(QVariant, input.back())));
            QVERIFY(!content->property("legacyMenuFocused").toBool());
            QVERIFY(QMetaObject::invokeMethod(content, "resetNavigationState", Q_ARG(QVariant, state)));
            QVERIFY(content->property("legacyMenuFocused").toBool());
        }
        // The Store can leave gallery engagement active while its own page is
        // shown. Its saved origin must still restore on a named page.
        const QVariant galleryState = QVariantMap{{"galleryOpen", true}};
        QVERIFY(QMetaObject::invokeMethod(
            content, "rememberAppFocus", Q_ARG(QVariant, appOrigin), Q_ARG(QVariant, galleryState)));
        QVERIFY(QMetaObject::invokeMethod(content, "engageMediaWidget", Q_ARG(QVariant, appOrigin)));
        QVERIFY(content->property("widgetActive").toBool());
        content->setProperty("focusedIndex", 1);
        content->setProperty("focusedItemId", otherOrigin);
        QVERIFY(
            QMetaObject::invokeMethod(live.get(), "restoreOrigin", Q_ARG(QVariant, appOrigin), Q_ARG(QVariant, false)));
        QCOMPARE(content->property("focusedItemId").toString(), appOrigin);
        QVERIFY(QMetaObject::invokeMethod(
            live.get(), "restoreOrigin", Q_ARG(QVariant, otherOrigin), Q_ARG(QVariant, false)));
        QCOMPARE(content->property("focusedItemId").toString(), appOrigin);
        qobject_cast<StudioSession*>(draft->property("session").value<QObject*>())->invalidate();
    }
}
void
HomeNavigationTests::studioRemoteGesturesCollisionsAndAnchors()
{
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout home(&registry);
    InputManager input;
    const auto defaults = QFINDTESTDATA("../config/studio-test-baseline-home.json"), user = dir.filePath("home.json");
    QVERIFY(home.load(defaults, user));
    auto document = QJsonDocument::fromJson(home.committedDocument()).object();
    document["categories"] = QJsonArray{};
    document["composition"] = QJsonObject{{"schemaVersion", 1},
                                          {"enabled", true},
                                          {"grid", QJsonObject{{"columns", 4}, {"rows", 3}, {"mode", "screen"}}}};
    document["components"] =
        QJsonArray{QJsonObject{{"id", "clock"},
                               {"kind", "widget"},
                               {"widgetType", "clock"},
                               {"componentType", "clock"},
                               {"placement", QJsonObject{{"x", 0}, {"y", 0}, {"width", 1}, {"height", 1}}}},
                   QJsonObject{{"id", "text"},
                               {"kind", "widget"},
                               {"widgetType", "text"},
                               {"componentType", "text"},
                               {"placement", QJsonObject{{"x", 1}, {"y", 0}, {"width", 1}, {"height", 1}}}}};
    auto entries = document["components"].toArray();
    for (int i = 0; i < entries.size(); ++i)
        entries[i] =
            QJsonObject::fromVariantMap(ComponentSchema::component(entries[i].toObject().toVariantMap(), true));
    document["components"] = entries;
    const auto disk = QJsonDocument(document).toJson();
    QFile saved(user);
    QVERIFY(saved.open(QIODevice::WriteOnly));
    QCOMPARE(saved.write(disk), disk.size());
    saved.close();
    QVERIFY(home.load(defaults, user));
    QVERIFY2(home.errorString().isEmpty(), qPrintable(home.errorString()));
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    QQmlComponent component(
        &engine, QUrl::fromLocalFile(QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir().filePath("PageStudioView.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(component.createWithInitialProperties(
        {{"layoutModel", QVariant::fromValue(&home)}, {"width", 1280}, {"height", 720}}));
    QVERIFY(root);
    QQuickWindow window;
    window.resize(1280, 720);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    QVERIFY(
        QMetaObject::invokeMethod(root.get(), "show", Q_ARG(QVariant, QString()), Q_ARG(QVariant, QString("clock"))));
    QTest::qWait(50);
    auto key = [&](int value)
    {
        const bool ok = QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value));
        QCoreApplication::processEvents();
        return ok;
    };
    auto map = [](const QVariant& value)
    {
        return (value.metaType().id() == qMetaTypeId<QJSValue>() ? value.value<QJSValue>().toVariant() : value).toMap();
    };
    auto* session = qobject_cast<StudioSession*>(root->property("session").value<QObject*>());
    QVERIFY(session);
    const auto start = session->draft();
    auto* preview = root->findChild<QQuickItem*>("studioPreview");
    QVERIFY(preview);
    QSignalSpy actions(preview, SIGNAL(actionActivated(QVariant, QString)));
    QVERIFY(actions.isValid());
    std::function<QQuickItem*(QQuickItem*, const QString&)> findNode = [&](QQuickItem* item,
                                                                           const QString& name) -> QQuickItem*
    {
        if (item->objectName() == name)
            return item;
        for (auto* child : item->childItems())
            if (auto* found = findNode(child, name))
                return found;
        return nullptr;
    };
    auto *clockNode = findNode(preview, "placed-clock"), *textNode = findNode(preview, "placed-text"),
         *ghost = root->findChild<QQuickItem*>("studioGhost");
    QVERIFY(clockNode);
    QVERIFY(textNode);
    QVERIFY(ghost);
    QVERIFY(key(InputManager::NavigateRight));
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("size"));
    auto *widthSlider = findNode(qobject_cast<QQuickItem*>(root.get()), "studioSize-width"),
         *heightSlider = findNode(qobject_cast<QQuickItem*>(root.get()), "studioSize-height");
    QVERIFY(widthSlider);
    QVERIFY(heightSlider);
    QCOMPARE(widthSlider->property("from").toInt(), 1);
    QCOMPARE(widthSlider->property("to").toInt(), 4);
    QCOMPARE(heightSlider->property("from").toInt(), 1);
    QCOMPARE(heightSlider->property("to").toInt(), 3);
    for (int i = 0; i < 3; ++i)
        QVERIFY(key(InputManager::NavigateRight));
    QCOMPARE(map(root->property("candidate"))["width"].toInt(), 4);
    QCOMPARE(session->draft(), start);
    QCOMPARE(session->changeCount(), 0);
    QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::NavigateRight));
    QVERIFY(key(InputManager::NavigateRight));
    QCOMPARE(map(root->property("candidate"))["height"].toInt(), 3);
    QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::Confirm)); // Full occupied page cannot be committed.
    QCOMPARE(root->property("mode").toString(), QString("size"));
    QCOMPARE(session->draft(), start);
    QCOMPARE(session->changeCount(), 0);
    QVERIFY(key(InputManager::Back));
    QVERIFY(key(InputManager::Back)); // Size -> component summary -> canvas.
    QCOMPARE(root->property("mode").toString(), QString("canvas"));
    QCOMPARE(session->draft(), start);
    const QList<QPair<QString, QList<int>>> cancelCases{
        {"move", {InputManager::Confirm, InputManager::Confirm}},
        {"moveOptions", {InputManager::Confirm, InputManager::Confirm, InputManager::Menu}},
        {"geometry", {InputManager::Confirm, InputManager::Confirm, InputManager::Menu, InputManager::Confirm}},
        {"keyboard",
         {InputManager::Confirm,
          InputManager::Confirm,
          InputManager::Menu,
          InputManager::Confirm,
          InputManager::Confirm}},
        {"remove",
         {InputManager::Confirm,
          InputManager::NavigateDown,
          InputManager::NavigateDown,
          InputManager::NavigateDown,
          InputManager::Confirm}},
        {"catalog", {InputManager::Search}},
        {"move",
         {InputManager::Search,
          InputManager::NavigateRight,
          InputManager::Confirm,
          InputManager::Confirm}} // App row now fits the four-column fixture.,
    };
    for (const auto& entry : cancelCases)
    {
        for (int command : entry.second)
            QVERIFY(key(command));
        QCOMPARE(root->property("mode").toString(), entry.first);
        QVERIFY(key(InputManager::Back));
        if (entry.first == "keyboard" || entry.first == "collisionDetails")
            QVERIFY(key(InputManager::Back));
        if (root->property("mode").toString() == "inspector")
        {
            QVERIFY(key(InputManager::Back));
            QVERIFY(key(InputManager::Back));
        }
        QCOMPARE(root->property("mode").toString(), QString("canvas"));
        QCOMPARE(root->property("selectedId").toString(), QString("clock"));
        QCOMPARE(session->draft(), start);
        QCOMPARE(session->changeCount(), 0);
    }
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("context"));
    QVariant menu;
    QVERIFY(QMetaObject::invokeMethod(root.get(), "dialogLabels", Q_RETURN_ARG(QVariant, menu)));
    const auto menuLabels =
        (menu.metaType().id() == qMetaTypeId<QJSValue>() ? menu.value<QJSValue>().toVariant() : menu).toStringList();
    QCOMPARE(menuLabels, QStringList({"Move", "Edit component", "Duplicate", "Delete…"}));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("move"));
    QVERIFY(!clockNode->isVisible());
    QVERIFY(textNode->isVisible());
    auto *ghostCard = findNode(ghost, "studioGhostCard"), *composed = preview->findChild<QQuickItem*>("composedHome");
    QVERIFY(ghostCard);
    QVERIFY(composed);
    QCOMPARE(ghostCard->property("unit").toReal(), composed->property("unit").toReal());
    QVERIFY(key(InputManager::NavigateRight));
    QCOMPARE(session->draft(), start);
    const auto liveProposal = map(root->property("collisionPreview"));
    QVERIFY(liveProposal["valid"].toBool());
    QCOMPARE(session->changeCount(), 0);
    QVERIFY(!textNode->isVisible());
    QVERIFY(key(InputManager::Back));
    QCOMPARE(session->draft(), start);
    QVERIFY(textNode->isVisible());
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::NavigateRight));
    QVERIFY(QMetaObject::invokeMethod(root.get(), "acceptCandidate", Q_ARG(QVariant, QString("cancel"))));
    QCOMPARE(root->property("mode").toString(), QString("collision"));
    QVERIFY(!clockNode->isVisible());
    QVERIFY(!textNode->isVisible());
    QVERIFY(!ghost->isVisible());
    auto* proposedClock = findNode(qobject_cast<QQuickItem*>(root.get()), "studioProposal-clock");
    QVERIFY(proposedClock);
    QVERIFY(proposedClock->isVisible());
    auto* proposedCard = findNode(proposedClock, "studioProposedCard-clock");
    QVERIFY(proposedCard);
    QCOMPARE(proposedCard->property("unit").toReal(), composed->property("unit").toReal());
    for (int i = 0; i < 3; ++i)
        QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("collisionDetails"));
    QCOMPARE(session->draft(), start);
    QVERIFY(key(InputManager::Back));
    QCOMPARE(root->property("mode").toString(), QString("collision"));
    QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(session->draft(), start);
    QCOMPARE(session->changeCount(), 0);
    QVERIFY(clockNode->isVisible());
    QVERIFY(textNode->isVisible());
    QCOMPARE(root->property("selectedId").toString(), QString("clock"));
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::NavigateRight));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("canvas"));
    QCOMPARE(session->changeCount(), 1);
    QVERIFY(session->undo());
    QCOMPARE(session->draft(), start);
    QVERIFY(QMetaObject::invokeMethod(root.get(), "beginGesture", Q_ARG(QVariant, true)));
    QVERIFY(key(InputManager::NavigateRight));
    QVERIFY(QMetaObject::invokeMethod(root.get(), "acceptCandidate", Q_ARG(QVariant, QString("cancel"))));
    QCOMPARE(root->property("mode").toString(), QString("collision"));
    QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(session->draft(), start);
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::Confirm));
    for (int i = 0; i < 100; ++i)
        QVERIFY(key(InputManager::NavigateRight));
    QCOMPARE(map(root->property("candidate"))["x"].toInt(), 3);
    QVERIFY(root->property("message").toString().contains("boundary"));
    QCOMPARE(session->draft(), start);
    QCOMPARE(session->changeCount(), 0);
    QVERIFY(key(InputManager::Back));
    QCOMPARE(session->draft(), start);
    QCOMPARE(root->property("selectedId").toString(), QString("clock"));
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::Confirm));
    for (int i = 0; i < 3; ++i)
        QVERIFY(key(InputManager::NavigateRight));
    QVERIFY(key(InputManager::Confirm));
    const auto beforeAnchor = session->draft();
    QCOMPARE(session->changeCount(), 1);
    for (bool accept : {false, true})
    {
        QVERIFY(QMetaObject::invokeMethod(root.get(), "beginGesture", Q_ARG(QVariant, true)));
        QVERIFY(key(InputManager::Menu));
        QCOMPARE(root->property("mode").toString(), QString("moveOptions"));
        for (int i = 0; i < 4; ++i)
            QVERIFY(key(InputManager::NavigateDown));
        QVERIFY(key(InputManager::Confirm));
        QCOMPARE(root->property("mode").toString(), QString("anchors"));
        QVERIFY(key(InputManager::NavigateDown));
        QVERIFY(key(InputManager::Confirm));
        QVERIFY(key(InputManager::NavigateRight));
        const auto candidate = map(root->property("candidate"));
        QCOMPARE(candidate["x"].toInt(), 2);
        QCOMPARE(candidate["width"].toInt(), 2);
        QVERIFY(key(accept ? InputManager::Confirm : InputManager::Back));
        if (!accept)
        {
            QCOMPARE(session->draft(), beforeAnchor);
            QCOMPARE(session->changeCount(), 1);
        }
    }
    QCOMPARE(session->changeCount(), 2);
    QVERIFY(session->undo());
    QCOMPARE(session->draft(), beforeAnchor);
    QVERIFY(session->undo());
    QCOMPARE(session->draft(), start);
    // A blocked ordinary drop stays on the canvas. It never forces the old
    // Shift/Swap dialog, changes the draft, or strands the moving item.
    QVERIFY(session->execute("state", {{"id", "text"}, {"key", "locked"}, {"value", true}}));
    const auto locked = session->draft();
    const auto lockedCount = session->changeCount();
    QVERIFY(QMetaObject::invokeMethod(root.get(), "beginGesture", Q_ARG(QVariant, false)));
    QVERIFY(key(InputManager::NavigateRight));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("move"));
    QVERIFY(root->property("message").toString().contains("locked", Qt::CaseInsensitive));
    QCOMPARE(session->draft(), locked);
    QCOMPARE(session->changeCount(), lockedCount);
    QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("canvas"));
    QVERIFY(session->undo());
    QCOMPARE(session->draft(), locked);
    QVERIFY(session->undo());
    QCOMPARE(session->draft(), start);
    // Duplicate and Edit contents must not dispatch to Delete after the
    // coder's context-menu index changes.
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("canvas"));
    QCOMPARE(session->model()->property("items").toList().size(), 3);
    QVERIFY(session->undo());
    QCOMPARE(session->draft(), start);
    QCOMPARE(actions.count(), 0);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QCOMPARE(saved.readAll(), disk);
}
void
HomeNavigationTests::studioRemoteSectionTransferAndCancel()
{
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout home(&registry);
    InputManager input;
    const auto user = dir.filePath("home.json");
    QVERIFY(home.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), user));
    auto* setup = qobject_cast<StudioSession*>(home.beginStudio());
    QVERIFY(setup);
    QVERIFY(setup->execute(
        "convertGrid",
        {{"value", QVariantMap{{"columns", 8}, {"rows", 5}, {"mode", "sections"}}}, {"sectionHeight", 560}}));
    QVERIFY(setup->apply());
    QFile saved(user);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    const auto disk = saved.readAll();
    saved.close();
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    QQmlComponent component(
        &engine, QUrl::fromLocalFile(QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir().filePath("PageStudioView.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(component.createWithInitialProperties(
        {{"layoutModel", QVariant::fromValue(&home)}, {"width", 1280}, {"height", 720}}));
    QVERIFY(root);
    QVERIFY(
        QMetaObject::invokeMethod(root.get(), "show", Q_ARG(QVariant, QString()), Q_ARG(QVariant, QString("clock"))));
    auto key = [&](int value)
    {
        const bool ok = QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value));
        QCoreApplication::processEvents();
        return ok;
    };
    auto* session = qobject_cast<StudioSession*>(root->property("session").value<QObject*>());
    QVERIFY(session);
    const auto start = session->draft();
    QVERIFY(key(InputManager::NavigateRight));
    const QList<int> destinationKeys{InputManager::Confirm,
                                     InputManager::Confirm,
                                     InputManager::Menu,
                                     InputManager::NavigateDown,
                                     InputManager::NavigateDown,
                                     InputManager::NavigateDown,
                                     InputManager::Confirm};
    const auto openDestination = [&]()
    {
        for (int command : destinationKeys)
            if (!key(command))
                return false;
        return true;
    };
    QVERIFY(openDestination());
    QCOMPARE(root->property("mode").toString(), QString("destination"));
    QVERIFY(key(InputManager::Back));
    QCOMPARE(session->draft(), start);
    QCOMPARE(session->changeCount(), 0);
    QCOMPARE(root->property("scopeId").toString(), QString("widgets"));
    auto* viewport = root->findChild<QObject*>("studioPreview");
    QVERIFY(viewport);
    for (bool accept : {false, true})
    {
        QCoreApplication::processEvents();
        const QVariantMap scroll{
            {"legacyY", 0}, {"composed", QVariantMap{{"y", 137}, {"navigationX", 0}}}, {"groups", QVariantMap{}}};
        QVERIFY(QMetaObject::invokeMethod(viewport, "restoreEditorViewport", Q_ARG(QVariant, scroll)));
        QVERIFY(openDestination());
        QCOMPARE(root->property("mode").toString(), QString("destination"));
        for (int i = 0; i < 3; ++i)
            QVERIFY(key(InputManager::NavigateDown));
        QVERIFY(key(InputManager::Confirm));
        QCOMPARE(root->property("mode").toString(), QString("move"));
        QCOMPARE(root->property("scopeId").toString(), QString("inputs"));
        for (int i = 0; i < 4; ++i)
            QVERIFY(key(InputManager::NavigateDown));
        QCOMPARE(session->draft(), start);
        QVERIFY(key(accept ? InputManager::Confirm : InputManager::Back));
        if (!accept)
        {
            QCOMPARE(root->property("scopeId").toString(), QString("widgets"));
            QCOMPARE(session->draft(), start);
            QCOMPARE(session->changeCount(), 0);
            QTest::qWait(50);
            QVariant restored;
            QVERIFY(QMetaObject::invokeMethod(viewport, "editorViewport", Q_RETURN_ARG(QVariant, restored)));
            const auto value = restored.value<QJSValue>().toVariant().toMap();
            QCOMPARE(value["composed"].toMap()["y"].toInt(), 137);
        }
    }
    QCOMPARE(session->changeCount(), 1);
    QCOMPARE(QJsonDocument::fromJson(session->draft())
                 .object()["components"]
                 .toArray()
                 .first()
                 .toObject()["categoryId"]
                 .toString(),
             QString("inputs"));
    QVERIFY(session->undo());
    QCoreApplication::processEvents();
    QCOMPARE(session->draft(), start);
    QTRY_COMPARE(root->property("scopeId").toString(), QString("widgets"));
    QCOMPARE(root->property("selectedId").toString(), QString("clock"));
    QVERIFY(saved.open(QIODevice::ReadOnly));
    QCOMPARE(saved.readAll(), disk);
}
void
HomeNavigationTests::studioScrollingAddMoveAndCancel()
{
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout home(&registry);
    InputManager input;
    const auto defaults = QFINDTESTDATA("../config/studio-test-baseline-home.json"), user = dir.filePath("home.json");
    QVERIFY(home.load(defaults, user));
    auto doc = QJsonDocument::fromJson(home.committedDocument()).object();
    doc["categories"] = QJsonArray{};
    doc["composition"] = QJsonObject{{"schemaVersion", 1},
                                     {"enabled", true},
                                     {"grid", QJsonObject{{"columns", 4}, {"rows", 3}, {"mode", "screen"}}}};
    QJsonArray nodes;
    for (int i = 0; i < 12; ++i)
    {
        const auto node = ComponentSchema::component(
            {{"id", QString("cell-%1").arg(i)},
             {"kind", "widget"},
             {"componentType", "button"},
             {"widgetType", "button"},
             {"name", QString("Item %1").arg(i)},
             {"action", QVariantMap{{"type", "root-page"}}},
             {"placement", QVariantMap{{"x", i % 4}, {"y", i / 4}, {"width", 1}, {"height", 1}}}},
            true);
        QVERIFY(!node.isEmpty());
        nodes.append(QJsonObject::fromVariantMap(node));
    }
    doc["components"] = nodes;
    const auto disk = QJsonDocument(doc).toJson();
    QFile file(user);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(disk);
    file.close();
    QVERIFY(home.load(defaults, user));
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    QQmlComponent component(
        &engine, QUrl::fromLocalFile(QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir().filePath("PageStudioView.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(component.createWithInitialProperties(
        {{"layoutModel", QVariant::fromValue(&home)}, {"width", 1280}, {"height", 720}}));
    QVERIFY(root);
    QQuickWindow window;
    window.resize(1280, 720);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    QVERIFY(
        QMetaObject::invokeMethod(root.get(), "show", Q_ARG(QVariant, QString()), Q_ARG(QVariant, QString("cell-0"))));
    auto key = [&](int value)
    {
        const auto ok = QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value));
        QCoreApplication::processEvents();
        return ok;
    };
    const auto variant = [](const QVariant& v)
    {
        return v.metaType().id() == qMetaTypeId<QJSValue>() ? v.value<QJSValue>().toVariant() : v;
    };
    std::function<QQuickItem*(QQuickItem*, const QString&)> findVisual = [&](QQuickItem* item,
                                                                             const QString& name) -> QQuickItem*
    {
        if (item->objectName() == name)
            return item;
        for (auto* child : item->childItems())
            if (auto* found = findVisual(child, name))
                return found;
        return nullptr;
    };
    auto* session = qobject_cast<StudioSession*>(root->property("session").value<QObject*>());
    QVERIFY(session);
    const auto start = session->draft();
    auto* preview = root->findChild<QQuickItem*>("studioPreview");
    QVERIFY(preview);
    auto* composed = preview->findChild<QObject*>("composedHome");
    QVERIFY(composed);
    auto* scrollContent = composed->findChild<QObject*>("composedContent");
    QVERIFY(scrollContent);
    auto* placementGrid = composed->findChild<QQuickItem*>("composedPlacementGrid");
    QVERIFY(placementGrid);
    auto* contentItem = qobject_cast<QQuickItem*>(scrollContent->property("contentItem").value<QObject*>());
    QVERIFY(contentItem);
    auto* flickable = qobject_cast<QQuickItem*>(scrollContent);
    QVERIFY(flickable);
    auto* pageHost = qobject_cast<QQuickItem*>(composed->property("host").value<QObject*>());
    QVERIFY(pageHost);
    QTest::qWait(30);
    const auto initialCell = variant(composed->property("placementCell")).toMap();
    for (bool accept : {false, true})
    {
        QVERIFY(QMetaObject::invokeMethod(
            root.get(), "startAddition", Q_ARG(QVariant, QString("text")), Q_ARG(QVariant, QVariantMap{})));
        QCOMPARE(root->property("mode").toString(), QString("noRoom"));
        QCOMPARE(session->draft(), start);
        QVERIFY(key(InputManager::Confirm));
        QCOMPARE(root->property("mode").toString(), QString("move"));
        QVERIFY(root->property("pendingScrollEnable").toBool());
        QCOMPARE(variant(root->property("candidate")).toMap()["y"].toInt(), 3);
        QCOMPARE(session->draft(), start);
        QCOMPARE(session->changeCount(), 0);
        QVERIFY(key(accept ? InputManager::Confirm : InputManager::Back));
        if (!accept)
        {
            QTest::qWait(30);
            QCOMPARE(session->draft(), start);
            QVERIFY(!root->property("pendingScrollEnable").toBool());
        }
    }
    QCOMPARE(session->changeCount(), 1);
    QVERIFY(session->model()->property("composition").toMap()["verticalScrolling"].toBool());
    QVERIFY(session->undo());
    QCOMPARE(session->draft(), start);
    root->setProperty("selectedId", "cell-0");
    QCoreApplication::processEvents();
    // Enter the history-budget dialog while an Add is provisional: cancel
    // must clear the pending policy as well as the component.
    QVERIFY(QMetaObject::invokeMethod(
        root.get(), "startAddition", Q_ARG(QVariant, QString("text")), Q_ARG(QVariant, QVariantMap{})));
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(root->property("pendingScrollEnable").toBool());
    root->setProperty("mode", "history");
    root->setProperty("choice", 0);
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("canvas"));
    QVERIFY(!root->property("pendingScrollEnable").toBool());
    QCOMPARE(session->draft(), start);
    // Exercise the real page-property checkbox and its draft preview panel.
    QVERIFY(QMetaObject::invokeMethod(root.get(), "openInspector", Q_ARG(QVariant, true)));
    auto* inspector = root->findChild<QObject*>("studioInspector");
    QVERIFY(inspector);
    inspector->setProperty("selected", 3);
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(inspector->property("view").toString(), QString("fields"));
    const auto fields = variant(inspector->property("fields")).toList();
    QVERIFY(!fields.isEmpty());
    QCOMPARE(fields[0].toMap()["key"].toString(), QString("verticalScrolling"));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("scrolling"));
    auto* toggle = root->findChild<QObject*>("studioScrollingToggle");
    QVERIFY(toggle);
    QVERIFY(!toggle->property("checked").toBool());
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(toggle->property("checked").toBool());
    QCOMPARE(session->draft(), start);
    QVERIFY(key(InputManager::Back));
    QCOMPARE(session->draft(), start);
    QVERIFY(!session->proposalModel());
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("inspector"));
    QCOMPARE(session->changeCount(), 1);
    QVERIFY(key(InputManager::Back));
    QVERIFY(key(InputManager::Back));
    QCOMPARE(root->property("mode").toString(), QString("canvas"));
    const auto enabled = session->draft();
    QCOMPARE(variant(composed->property("placementCell")).toMap()["cellH"], initialCell["cellH"]);
    for (bool accept : {false, true})
    {
        QVERIFY(QMetaObject::invokeMethod(root.get(), "beginGesture", Q_ARG(QVariant, false)));
        for (int i = 0; i < 12; ++i)
            QVERIFY(key(InputManager::NavigateDown));
        QTest::qWait(40);
        QVERIFY(composed->property("scrollOffset").toReal() > 0);
        QCOMPARE(session->draft(), enabled);
        QVariant placed;
        QVERIFY(QMetaObject::invokeMethod(preview,
                                          "placementRectFor",
                                          Q_RETURN_ARG(QVariant, placed),
                                          Q_ARG(QVariant, variant(root->property("candidate"))),
                                          Q_ARG(QVariant, QString()),
                                          Q_ARG(QVariant, QString())));
        const auto visibleRect = variant(placed).toMap(), viewport = variant(preview->property("pageViewport")).toMap();
        auto* rendered = findVisual(qobject_cast<QQuickItem*>(root.get()), "studioProposal-cell-0");
        QVERIFY(rendered);
        QVERIFY(rendered->isVisible());
        const auto actual = rendered->mapToItem(preview, QPointF(0, 0));
        QVERIFY(qAbs(actual.y() - visibleRect["y"].toReal()) < 0.01);
        QVERIFY(qAbs(actual.x() - visibleRect["x"].toReal()) < 0.01);
        QVERIFY(visibleRect["y"].toReal() >= viewport["y"].toReal() - 0.01);
        const auto candidate = variant(root->property("candidate")).toMap();
        const auto metrics = variant(composed->property("placementCell")).toMap();
        const auto gridOrigin = placementGrid->mapToItem(contentItem, QPointF(0, 0));
        const auto contentOrigin = contentItem->mapToItem(preview, QPointF(0, 0));
        const auto viewportOrigin = flickable->mapToItem(preview, QPointF(0, 0));
        const auto viewportHostOrigin = flickable->mapToItem(pageHost, QPointF(0, 0));
        const auto hostOrigin = pageHost->mapToItem(preview, QPointF(0, 0));
        const auto viewportGeometry = composed->property("viewportGeometry").toString();
        const auto detail = QString(
                                "target %1 + %2, viewport %3 + %4, scroll %5, origin %6, content %7/%8, rows %9, "
                                "extent %10, candidate %11 + %12, cell %13 + %14 gap %15 margin %16")
                                .arg(visibleRect["y"].toReal())
                                .arg(visibleRect["height"].toReal())
                                .arg(viewport["y"].toReal())
                                .arg(viewport["height"].toReal())
                                .arg(composed->property("scrollOffset").toReal())
                                .arg(scrollContent->property("originY").toReal())
                                .arg(scrollContent->property("contentHeight").toReal())
                                .arg(scrollContent->property("height").toReal())
                                .arg(composed->property("contentRows").toInt())
                                .arg(preview->property("previewExtentRows").toInt())
                                .arg(candidate["y"].toInt())
                                .arg(candidate["height"].toInt())
                                .arg(metrics["cellH"].toReal())
                                .arg(metrics["cellW"].toReal())
                                .arg(metrics["gap"].toReal())
                                .arg(metrics["margin"].toReal());
        const auto diagnostic =
            detail + QString(", gridY %1, contentY %2, flickable %3/%4, flickableHostY %5, hostY %6, geometry %7")
                         .arg(gridOrigin.y())
                         .arg(contentOrigin.y())
                         .arg(viewportOrigin.y())
                         .arg(flickable->height())
                         .arg(viewportHostOrigin.y())
                         .arg(hostOrigin.y())
                         .arg(viewportGeometry);
        QVERIFY2(visibleRect["y"].toReal() + visibleRect["height"].toReal() <=
                     viewport["y"].toReal() + viewport["height"].toReal() + 0.01,
                 qPrintable(diagnostic));
        QCOMPARE(variant(composed->property("placementCell")).toMap()["cellH"], initialCell["cellH"]);
        QVERIFY(key(accept ? InputManager::Confirm : InputManager::Back));
        if (!accept)
        {
            QTest::qWait(40);
            QCOMPARE(session->draft(), enabled);
            QCOMPARE(composed->property("scrollOffset").toInt(), 0);
        }
    }
    QVERIFY(QMetaObject::invokeMethod(root.get(), "inspectorOperation", Q_ARG(QVariant, QString("scrolling"))));
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(root->property("scrollingDraft").toBool());
    QVERIFY(root->property("message").toString().contains("below"));
    QVERIFY(key(InputManager::Back));
    QVERIFY(file.open(QIODevice::ReadOnly));
    QCOMPARE(file.readAll(), disk);
    // Runtime consumes the same grid/placements as Main, not just Studio's
    // proposal geometry. Offscreen widgets instantiate when focused.
    auto* model = session->model();
    QQmlComponent runtime(&engine, QUrl::fromLocalFile(QStringLiteral(HOME_QML)));
    QVERIFY2(runtime.isReady(), qPrintable(runtime.errorString()));
    QVariantMap properties{{"width", 1280},
                           {"height", 720},
                           {"internetAvailable", false},
                           {"localNetworkAvailable", false},
                           {"hasContextualSources", false}};
    for (const auto& name : QStringList{"items",
                                        "sections",
                                        "brandVisible",
                                        "backgroundStart",
                                        "backgroundEnd",
                                        "tileRoundness",
                                        "appearance",
                                        "composition",
                                        "grid",
                                        "placements"})
        properties[name] = model->property(name.toUtf8().constData());
    std::unique_ptr<QObject> live(runtime.createWithInitialProperties(properties));
    QVERIFY2(live, qPrintable(runtime.errorString()));
    auto* liveItem = qobject_cast<QQuickItem*>(live.get());
    liveItem->setParentItem(window.contentItem());
    QVERIFY(QMetaObject::invokeMethod(live.get(), "restoreFocus", Q_ARG(QVariant, QString("cell-0"))));
    QTest::qWait(50);
    auto* card = findVisual(liveItem, "placed-cell-0");
    QVERIFY(card);
    QVERIFY(card->isVisible());
    const auto actual = card->mapToItem(liveItem, QPointF(0, 0));
    const auto viewport = variant(live->property("pageViewport")).toMap();
    QVERIFY(actual.y() >= viewport["y"].toReal() - 0.01);
    QVERIFY2(actual.y() + card->height() <= viewport["y"].toReal() + viewport["height"].toReal() + 0.01,
             qPrintable(QString("runtime target %1 + %2, viewport %3 + %4")
                            .arg(actual.y())
                            .arg(card->height())
                            .arg(viewport["y"].toReal())
                            .arg(viewport["height"].toReal())));
}
void
HomeNavigationTests::studioLegacyRemoteOrdering()
{
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout home(&registry);
    InputManager input;
    const auto user = dir.filePath("home.json");
    QVERIFY(home.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), user));
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    QQmlComponent component(
        &engine, QUrl::fromLocalFile(QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir().filePath("PageStudioView.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(component.createWithInitialProperties(
        {{"layoutModel", QVariant::fromValue(&home)}, {"width", 1280}, {"height", 720}}));
    QVERIFY(root);
    QQuickWindow window;
    window.resize(1280, 720);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    QVERIFY(
        QMetaObject::invokeMethod(root.get(), "show", Q_ARG(QVariant, QString()), Q_ARG(QVariant, QString("movies"))));
    auto key = [&](int value)
    {
        const bool ok = QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value));
        QCoreApplication::processEvents();
        return ok;
    };
    auto* session = qobject_cast<StudioSession*>(root->property("session").value<QObject*>());
    QVERIFY(session);
    const auto start = session->draft();
    QVERIFY(key(InputManager::NavigateRight));
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("flowMove"));
    auto* preview = root->findChild<QQuickItem*>("studioPreview");
    QVERIFY(preview);
    QCOMPARE(preview->property("suppressedComponentIds").toList().size(), 0);
    auto* insertion = root->findChild<QQuickItem*>("studioInsertionTarget");
    QVERIFY(insertion);
    QTRY_VERIFY(insertion->isVisible());
    QVERIFY(insertion->width() > 0);
    QVERIFY(insertion->height() > 0);
    QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(session->proposalModel());
    QCOMPARE(session->draft(), start);
    QVERIFY(key(InputManager::Back));
    QVERIFY(!session->proposalModel());
    QCOMPARE(session->draft(), start);
    QCOMPARE(session->changeCount(), 0);
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::NavigateDown));
    QCOMPARE(session->draft(), start);
    QCOMPARE(session->changeCount(), 0);
    QVERIFY(session->proposalModel());
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("canvas"));
    QCOMPARE(session->changeCount(), 1);
    QVERIFY(!root->property("gridMode").toBool());
    const auto entries = QJsonDocument::fromJson(session->draft()).object()["components"].toArray();
    QCOMPARE(entries[1].toObject()["id"].toString(), QString("shows"));
    QCOMPARE(entries[2].toObject()["id"].toString(), QString("movies"));
    QVERIFY(session->undo());
    QCOMPARE(session->draft(), start);
    QCOMPARE(root->property("selectedId").toString(), QString("movies"));
    QVERIFY(!QFile::exists(user));
    QVERIFY(QMetaObject::invokeMethod(root.get(), "inspectorOperation", Q_ARG(QVariant, QString("geometry"))));
    QCOMPARE(root->property("mode").toString(), QString("canvas"));
    QCOMPARE(session->draft(), start);
    QVERIFY(!session->proposalModel());
}
void
HomeNavigationTests::studioSectionGeometryMatchesRuntime()
{
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout home(&registry);
    QVERIFY(home.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), dir.filePath("home.json")));
    auto* setup = qobject_cast<StudioSession*>(home.beginStudio());
    QVERIFY(setup);
    QVERIFY2(setup->execute(
                 "convertGrid",
                 {{"value", QVariantMap{{"columns", 8}, {"rows", 5}, {"mode", "sections"}}}, {"sectionHeight", 560}}),
             qPrintable(setup->errorString()));
    QVERIFY(setup->apply());
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    QQmlComponent component(
        &engine, QUrl::fromLocalFile(QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir().filePath("PageStudioView.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(component.createWithInitialProperties(
        {{"layoutModel", QVariant::fromValue(&home)}, {"width", 1280}, {"height", 720}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(1280, 720);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    QVERIFY(
        QMetaObject::invokeMethod(root.get(), "show", Q_ARG(QVariant, QString()), Q_ARG(QVariant, QString("clock"))));
    auto* preview = root->findChild<QQuickItem*>("studioPreview");
    QVERIFY(preview);
    std::function<QQuickItem*(QQuickItem*)> find = [&](QQuickItem* parent) -> QQuickItem*
    {
        if (parent->objectName() == "placed-clock")
            return parent;
        for (auto* child : parent->childItems())
            if (auto* found = find(child))
                return found;
        return nullptr;
    };
    for (const auto size : {QSize(1280, 720), QSize(1920, 1080), QSize(3840, 2160), QSize(1280, 800)})
    {
        root->setProperty("width", size.width());
        root->setProperty("height", size.height());
        QTest::qWait(60);
        auto* placed = find(preview);
        QVERIFY(placed);
        QVERIFY(placed->isVisible());
        QVariant result;
        QVERIFY(
            QMetaObject::invokeMethod(preview,
                                      "placementRectFor",
                                      Q_RETURN_ARG(QVariant, result),
                                      Q_ARG(QVariant, QVariantMap({{"x", 0}, {"y", 0}, {"width", 1}, {"height", 1}})),
                                      Q_ARG(QVariant, QString("widgets")),
                                      Q_ARG(QVariant, QString())));
        const auto rect = result.value<QJSValue>().toVariant().toMap();
        const auto point = placed->mapToItem(preview, QPointF(0, 0));
        QVERIFY(qAbs(point.x() - rect["x"].toDouble()) < 0.01);
        QVERIFY(qAbs(point.y() - rect["y"].toDouble()) < 0.01);
        QVERIFY(qAbs(placed->height() - rect["height"].toDouble()) < 0.01);
        QCOMPARE(preview->width(), qreal(size.width()));
        QCOMPARE(preview->height(), qreal(size.height()));
    }
}
void
HomeNavigationTests::studioRemoteDraftApplyAndCancel()
{
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout home(&registry);
    const auto user = dir.filePath("home.json");
    QVERIFY(home.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), user));
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    const auto path = QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir().filePath("PageStudioView.qml");
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    QQmlComponent component(&engine, QUrl::fromLocalFile(path));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(component.createWithInitialProperties(
        {{"layoutModel", QVariant::fromValue(&home)}, {"width", 1280}, {"height", 720}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(1280, 720);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QMetaObject::invokeMethod(root.get(), "show", Q_ARG(QVariant, QString()), Q_ARG(QVariant, QString())));
    QTest::qWait(80);
    auto command = [&](int key)
    {
        QVERIFY(QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, key)));
        QCoreApplication::processEvents();
    };
    command(InputManager::NavigateDown);
    command(InputManager::NavigateDown);
    command(InputManager::Confirm); // Add component on legacy page opens explicit conversion.
    QCOMPARE(root->property("mode").toString(), QString("convert"));
    command(InputManager::Confirm); // Preview consequences, still no write.
    QCOMPARE(root->property("mode").toString(), QString("conversionPreview"));
    QVERIFY(!QFile::exists(user));
    command(InputManager::Confirm); // Accept into draft only.
    QCOMPARE(root->property("mode").toString(), QString("canvas"));
    QVERIFY(!QFile::exists(user));
    auto* preview = root->findChild<QQuickItem*>("studioPreview");
    QVERIFY(preview);
    std::function<QQuickItem*(QQuickItem*, const QString&)> findVisual = [&](QQuickItem* item,
                                                                             const QString& name) -> QQuickItem*
    {
        if (item->objectName() == name)
            return item;
        for (auto* child : item->childItems())
            if (auto* found = findVisual(child, name))
                return found;
        return nullptr;
    };
    for (const auto& size : {QSize(1280, 720), QSize(1920, 1080), QSize(3840, 2160), QSize(1280, 800)})
    {
        root->setProperty("width", size.width());
        root->setProperty("height", size.height());
        QCoreApplication::processEvents();
        auto* placed = findVisual(preview, "placed-clock");
        QVERIFY(placed);
        QVERIFY2(
            placed->isVisible(),
            qPrintable(QString("Studio visible=%1, grid=%2, preview visible=%3, composed grid=%4")
                           .arg(root->property("visible").toBool())
                           .arg(root->property("gridMode").toBool())
                           .arg(preview->isVisible())
                           .arg(preview->findChild<QObject*>("composedHome")->property("placementMode").toBool())));
        QVariant result;
        QVERIFY(
            QMetaObject::invokeMethod(preview,
                                      "placementRect",
                                      Q_RETURN_ARG(QVariant, result),
                                      Q_ARG(QVariant, QVariantMap({{"x", 0}, {"y", 0}, {"width", 1}, {"height", 1}}))));
        const auto rect = result.metaType().id() == qMetaTypeId<QJSValue>()
                              ? result.value<QJSValue>().toVariant().toMap()
                              : result.toMap();
        const auto point = placed->mapToItem(preview, QPointF(0, 0));
        QVERIFY(qAbs(point.x() - rect["x"].toDouble()) < 0.01);
        QVERIFY(qAbs(point.y() - rect["y"].toDouble()) < 0.01);
        QVERIFY(qAbs(placed->width() - rect["width"].toDouble()) < 0.01);
        QVERIFY(point.y() + placed->height() <= preview->height());
        QVERIFY(placed->width() > 0 && placed->height() > 0);
    }
    root->setProperty("width", 1280);
    root->setProperty("height", 720);
    QVERIFY(QMetaObject::invokeMethod(root.get(), "chooseTool", Q_ARG(QVariant, 0)));
    for (int i = 0; i < 5; ++i)
        command(InputManager::NavigateRight);
    command(InputManager::Confirm); // Basic catalog -> Clock ghost.
    QCOMPARE(root->property("mode").toString(), QString("move"));
    command(InputManager::NavigateDown);
    command(InputManager::NavigateDown);
    command(InputManager::Confirm); // A free third-row cell beyond the default launchers.
    QCOMPARE(root->property("mode").toString(), QString("canvas"));
    QVERIFY(!QFile::exists(user));
    auto* session = qobject_cast<StudioSession*>(root->property("session").value<QObject*>());
    QVERIFY(session);
    QVERIFY(session->isDirty());
    auto* keyboard = root->findChild<QObject*>("studioKeyboard");
    QVERIFY(keyboard);
    QVERIFY(QMetaObject::invokeMethod(root.get(), "context", Q_ARG(QVariant, 6)));
    QVERIFY(QMetaObject::invokeMethod(keyboard, "accepted", Q_ARG(QString, QString("0"))));
    QCoreApplication::processEvents();
    auto* selected = findVisual(preview, "placed-" + root->property("selectedId").toString());
    QVERIFY(selected);
    auto* surface = findVisual(selected, "cardSurface");
    QVERIFY(surface);
    QCOMPARE(surface->property("color").value<QColor>().alpha(), 0);
    QVERIFY(QMetaObject::invokeMethod(root.get(), "context", Q_ARG(QVariant, 7)));
    QVERIFY(QMetaObject::invokeMethod(keyboard, "accepted", Q_ARG(QString, QString("0"))));
    QCoreApplication::processEvents();
    selected = findVisual(preview, "placed-" + root->property("selectedId").toString());
    QVERIFY(selected);
    surface = findVisual(selected, "cardSurface");
    QVERIFY(surface);
    QCOMPARE(surface->property("radius").toReal(), 0.0);
    const auto selectedId = root->property("selectedId").toString();
    QVERIFY(
        QMetaObject::invokeMethod(root.get(), "context", Q_ARG(QVariant, 9))); // Hide, but keep reachable in Layers.
    QVERIFY(QMetaObject::invokeMethod(root.get(), "chooseTool", Q_ARG(QVariant, 2)));
    QVariant labels;
    QVERIFY(QMetaObject::invokeMethod(root.get(), "dialogLabels", Q_RETURN_ARG(QVariant, labels)));
    const auto layerLabels =
        (labels.metaType().id() == qMetaTypeId<QJSValue>() ? labels.value<QJSValue>().toVariant() : labels)
            .toStringList();
    QVERIFY(!layerLabels.isEmpty());
    const auto hidden = std::find_if(layerLabels.cbegin(),
                                     layerLabels.cend(),
                                     [](const QString& label)
                                     {
                                         return label.contains("Hidden");
                                     });
    QVERIFY(hidden != layerLabels.cend());
    for (int i = 0; i < std::distance(layerLabels.cbegin(), hidden); ++i)
        command(InputManager::NavigateDown);
    command(InputManager::Confirm);
    QCOMPARE(root->property("selectedId").toString(), selectedId);
    QCOMPARE(root->property("mode").toString(), QString("layerItem"));
    command(InputManager::Confirm);
    QVERIFY(QMetaObject::invokeMethod(root.get(), "context", Q_ARG(QVariant, 9))); // Show again.
    const auto changed = session->draft();
    QVERIFY(session->undo());
    QVERIFY(session->redo());
    QCOMPARE(session->draft(), changed);
    QVERIFY(QMetaObject::invokeMethod(root.get(), "chooseTool", Q_ARG(QVariant, 7)));
    QCOMPARE(root->property("mode").toString(), QString("apply"));
    root->setProperty("choice", 3);
    command(InputManager::Confirm);
    QCOMPARE(root->property("mode").toString(), QString("preview"));
    command(InputManager::Back);
    QCOMPARE(root->property("mode").toString(), QString("apply"));
    root->setProperty("choice", 1);
    command(InputManager::Confirm);
    QCOMPARE(root->property("mode").toString(), QString("canvas"));
    QVERIFY(!QFile::exists(user));
    QVERIFY(QMetaObject::invokeMethod(root.get(), "chooseTool", Q_ARG(QVariant, 8)));
    command(InputManager::Confirm);
    QVERIFY2(!session->isDirty(), qPrintable(session->errorString()));
    QVERIFY(QFile::exists(user));
    HomeLayout restored(&registry);
    QVERIFY(restored.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), user));
    QCOMPARE(restored.committedDocument(), home.committedDocument());
    command(InputManager::Back);
    command(InputManager::Back); // First Back restores the page menu; second exits.
    QVERIFY(!root->property("open").toBool());
}
void
HomeNavigationTests::studioRemotePointerAndInspectorParity_data()
{
    QTest::addColumn<bool>("nested");
    QTest::newRow("page") << false;
    QTest::newRow("group") << true;
}
void
HomeNavigationTests::studioRemotePointerAndInspectorParity()
{
    QFETCH(bool, nested);
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout home(&registry);
    QVERIFY(home.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), dir.filePath("home.json")));
    auto* setup = qobject_cast<StudioSession*>(home.beginStudio());
    QVERIFY(setup);
    QVERIFY(setup->execute("convertGrid", {{"value", QVariantMap{{"columns", 8}, {"rows", 5}}}}));
    if (nested)
    {
        auto doc = QJsonDocument::fromJson(setup->draft()).object();
        auto group = QJsonObject::fromVariantMap(setup->componentPrototype("container")["root"].toMap());
        group["placement"] = QJsonObject{{"x", 0}, {"y", 0}, {"width", 4}, {"height", 4}};
        auto style = group["presentation"].toObject();
        auto local = style["layout"].toObject();
        local["rows"] = 4;
        style["layout"] = local;
        group["presentation"] = style;
        QJsonArray entries;
        entries.append(group);
        for (const auto& type : QStringList{"clock", "text"})
        {
            auto child = QJsonObject::fromVariantMap(setup->componentPrototype(type)["root"].toMap());
            child["id"] = type;
            child["parentId"] = group["id"];
            child["placement"] = QJsonObject{{"x", type == "clock" ? 0 : 3}, {"y", 0}, {"width", 1}, {"height", 1}};
            entries.append(child);
        }
        doc["components"] = entries;
        doc["categories"] = QJsonArray{};
        QVERIFY2(setup->pushEdit(QJsonDocument(doc).toJson()), qPrintable(setup->errorString()));
    }
    QVERIFY(setup->apply());
    const auto baseline = home.committedDocument();
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    QQmlComponent component(
        &engine, QUrl::fromLocalFile(QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir().filePath("PageStudioView.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(component.createWithInitialProperties(
        {{"layoutModel", QVariant::fromValue(&home)}, {"width", 1280}, {"height", 720}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(1280, 720);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    auto show = [&]
    {
        QVERIFY(QMetaObject::invokeMethod(
            root.get(), "show", Q_ARG(QVariant, QString()), Q_ARG(QVariant, QString("clock"))));
        QTest::qWait(80);
    };
    auto command = [&](int key)
    {
        QVERIFY(QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, key)));
        QCoreApplication::processEvents();
    };
    auto session = [&]
    {
        return qobject_cast<StudioSession*>(root->property("session").value<QObject*>());
    };
    show();
    command(InputManager::NavigateRight);
    command(InputManager::Confirm);
    command(InputManager::Confirm);
    command(InputManager::NavigateDown);
    command(InputManager::NavigateDown);
    command(InputManager::Confirm);
    QCOMPARE(root->property("mode").toString(), QString("canvas"));
    QVERIFY(session());
    const auto remote = session()->draft();
    QVERIFY(remote != baseline);
    QVERIFY(QMetaObject::invokeMethod(root.get(), "close"));

    show();
    command(InputManager::NavigateRight); // Collapse the page menu before direct dragging.
    auto* preview = root->findChild<QQuickItem*>("studioPreview");
    QVERIFY(preview);
    auto center = [&](int row)
    {
        QVariant result;
        QMetaObject::invokeMethod(preview,
                                  "placementRectFor",
                                  Q_RETURN_ARG(QVariant, result),
                                  Q_ARG(QVariant, QVariantMap({{"x", 0}, {"y", row}, {"width", 1}, {"height", 1}})),
                                  Q_ARG(QVariant, QString()),
                                  Q_ARG(QVariant, nested ? QString("group") : QString()));
        const auto rect = result.metaType().id() == qMetaTypeId<QJSValue>()
                              ? result.value<QJSValue>().toVariant().toMap()
                              : result.toMap();
        return preview
            ->mapToItem(window.contentItem(),
                        QPointF(rect["x"].toDouble() + rect["width"].toDouble() / 2,
                                rect["y"].toDouble() + rect["height"].toDouble() / 2))
            .toPoint();
    };
    const auto from = center(0), to = center(2);
    QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, from);
    QTest::mouseMove(&window, to, 60);
    QTest::qWait(80);
    QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, to);
    QCoreApplication::processEvents();
    QCOMPARE(root->property("mode").toString(), QString("canvas"));
    QCOMPARE(session()->draft(), remote);
    QVERIFY(QMetaObject::invokeMethod(root.get(), "close"));

    show();
    command(InputManager::NavigateRight);
    command(InputManager::Menu);
    command(InputManager::NavigateDown);
    command(InputManager::Confirm); // Edit component.
    auto* inspector = root->findChild<QObject*>("studioInspector");
    QVERIFY(inspector);
    if (inspector->property("collapsed").toBool())
        command(InputManager::Confirm);
    command(InputManager::NavigateDown);
    command(InputManager::NavigateDown);
    command(InputManager::Confirm); // Layout group.
    command(InputManager::Confirm);
    QCOMPARE(root->property("mode").toString(), QString("size"));
    for (int i = 0; i < 4; ++i)
        command(InputManager::NavigateDown);
    command(InputManager::Confirm); // Optional exact position controls.
    QCOMPARE(root->property("mode").toString(), QString("geometry"));
    command(InputManager::NavigateDown);
    command(InputManager::Confirm);
    auto* keyboard = root->findChild<QObject*>("studioKeyboard");
    QVERIFY(keyboard);
    QVERIFY(QMetaObject::invokeMethod(keyboard, "accepted", Q_ARG(QString, QString("3"))));
    for (int i = 0; i < 3; ++i)
        command(InputManager::NavigateDown);
    command(InputManager::Confirm);
    QCOMPARE(root->property("mode").toString(), QString("inspector"));
    QCOMPARE(session()->draft(), remote);
    QCOMPARE(home.committedDocument(), baseline);
}
void
HomeNavigationTests::studioPreservesLegacyGridMetadataWithoutConversion()
{
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout home(&registry);
    InputManager input;
    const auto defaults = QFINDTESTDATA("../config/studio-test-baseline-home.json"), user = dir.filePath("home.json");
    QVERIFY(home.load(defaults, user));
    const auto baseline = QJsonDocument::fromJson(home.committedDocument()).object();
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    QQmlComponent component(
        &engine, QUrl::fromLocalFile(QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir().filePath("PageStudioView.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    for (int placedCount : {0, 1, 16})
    {
        auto document = baseline;
        document["composition"] = QJsonObject{
            {"schemaVersion", 1}, {"enabled", placedCount != 16}, {"grid", QJsonObject{{"columns", 8}, {"rows", 5}}}};
        if (placedCount)
        {
            auto entries = document["components"].toArray();
            for (int i = 0; i < qMin(placedCount, int(entries.size())); ++i)
            {
                auto entry = entries[i].toObject();
                entry["placement"] = QJsonObject{{"x", i % 8}, {"y", i / 8}, {"width", 1}, {"height", 1}};
                entries[i] = entry;
            }
            document["components"] = entries;
        }
        const auto original = QJsonDocument(document).toJson();
        QFile file(user);
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(original), original.size());
        file.close();
        QVERIFY(home.load(defaults, user));
        std::unique_ptr<QObject> root(component.createWithInitialProperties(
            {{"layoutModel", QVariant::fromValue(&home)}, {"width", 1280}, {"height", 720}}));
        QVERIFY2(root, qPrintable(component.errorString()));
        QQuickWindow window;
        window.resize(1280, 720);
        qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
        window.show();
        QVERIFY(QMetaObject::invokeMethod(
            root.get(), "show", Q_ARG(QVariant, QString()), Q_ARG(QVariant, QString("clock"))));
        QTest::qWait(40);
        QVERIFY(!root->property("gridMode").toBool());
        auto* preview = root->findChild<QQuickItem*>("studioPreview");
        QVERIFY(preview);
        auto* composed = preview->findChild<QObject*>("composedHome");
        QVERIFY(composed);
        if (placedCount == 16)
            QVERIFY(!composed->property("visible").toBool());
        else
            QVERIFY(!composed->property("placementMode").toBool());
        QVERIFY(QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, InputManager::NavigateRight)));
        QCoreApplication::processEvents();
        QVERIFY(!root->property("toolbarFocus").toBool());
        auto rectValue = preview->property("editRect");
        const auto rect =
            (rectValue.metaType().id() == qMetaTypeId<QJSValue>() ? rectValue.value<QJSValue>().toVariant() : rectValue)
                .toMap();
        QVERIFY(rect["width"].toDouble() > 0);
        QVERIFY(rect["height"].toDouble() > 0);
        QSignalSpy activated(preview, SIGNAL(actionActivated(QVariant, QString)));
        QVERIFY(activated.isValid());
        const auto center = preview->mapToScene(QPointF(rect["x"].toDouble() + rect["width"].toDouble() / 2,
                                                        rect["y"].toDouble() + rect["height"].toDouble() / 2));
        const auto targetValue = preview->property("editTarget");
        auto* target = qobject_cast<QQuickItem*>(targetValue.metaType().id() == qMetaTypeId<QJSValue>()
                                                     ? targetValue.value<QJSValue>().toQObject()
                                                     : targetValue.value<QObject*>());
        QVERIFY(target);
        const auto actualCenter = target->mapToScene(QPointF(target->width() / 2, target->height() / 2));
        QVERIFY2(QLineF(center, actualCenter).length() < 1,
                 qPrintable(QString("Outline %1,%2 differs from %3 center %4,%5")
                                .arg(center.x())
                                .arg(center.y())
                                .arg(target->objectName())
                                .arg(actualCenter.x())
                                .arg(actualCenter.y())));
        QVERIFY2(window.contentItem()->contains(center),
                 qPrintable(QString("Legacy selection outside viewport: %1,%2").arg(center.x()).arg(center.y())));
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, center.toPoint());
        QTRY_COMPARE(root->property("mode").toString(), QString("context"));
        QCOMPARE(root->property("selectedId").toString(), QString("clock"));
        QCOMPARE(activated.count(), 0);
        QVERIFY(QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, InputManager::Back)));
        QCOMPARE(root->property("mode").toString(), QString("canvas"));
        QCOMPARE(root->property("selectedId").toString(), QString("clock"));
        QVERIFY(QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, InputManager::Back)));
        QVERIFY(QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, InputManager::Back)));
        QVERIFY(!root->property("open").toBool());
        QVERIFY(file.open(QIODevice::ReadOnly));
        QCOMPARE(file.readAll(), original);
        file.close();
    }
    auto* session = qobject_cast<StudioSession*>(home.beginStudio());
    QVERIFY(session);
    QVERIFY(session->execute("convertGrid", {{"value", QVariantMap{{"columns", 8}, {"rows", 5}}}}));
    QVERIFY(session->apply());
    auto combined = home.items();
    combined.append(QVariantMap{{"id", "transient-notice"}, {"name", "Notice"}});
    QQmlComponent runtime(&engine, QUrl::fromLocalFile(QStringLiteral(HOME_QML)));
    std::unique_ptr<QObject> root(
        runtime.createWithInitialProperties({{"items", combined},
                                             {"authoredItems", home.items()},
                                             {"sections", home.sections()},
                                             {"composition", home.composition()},
                                             {"grid", home.grid()},
                                             {"placements", home.placements()},
                                             {"appearance", home.appearance()},
                                             {"brandVisible", false},
                                             {"backgroundStart", QColor(home.backgroundStart())},
                                             {"backgroundEnd", QColor(home.backgroundEnd())},
                                             {"tileRoundness", 0.18},
                                             {"internetAvailable", false},
                                             {"localNetworkAvailable", false},
                                             {"hasContextualSources", true},
                                             {"width", 1280},
                                             {"height", 720}}));
    QVERIFY2(root, qPrintable(runtime.errorString()));
    auto* composed = root->findChild<QObject*>("composedHome");
    QVERIFY(composed);
    QVERIFY(composed->property("placementMode").toBool());
    const auto value = composed->property("placedItems");
    const auto rendered = value.metaType().id() == qMetaTypeId<QJSValue>()
                              ? value.value<QJSValue>().toVariant().toList()
                              : value.toList();
    QCOMPARE(rendered.size(), home.items().size());
}
void
HomeNavigationTests::studioNestedGroupCanvasAndRemoteScope()
{
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout home(&registry);
    QVERIFY(home.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), dir.filePath("home.json")));
    auto* setup = qobject_cast<StudioSession*>(home.beginStudio());
    QVERIFY(setup);
    auto doc = QJsonDocument::fromJson(setup->draft()).object();
    doc["components"] = QJsonArray{};
    doc["categories"] = QJsonArray{};
    doc["composition"] =
        QJsonObject{{"schemaVersion", 1},
                    {"enabled", true},
                    {"grid", QJsonObject::fromVariantMap(home.studioOptions()["defaultGrid"].toMap())}};
    QVERIFY(setup->pushEdit(QJsonDocument(doc).toJson()));
    QVERIFY(setup->execute(
        "addResolved",
        {{"type", "input-panel"}, {"placement", QVariantMap{{"x", 0}, {"y", 0}, {"width", 4}, {"height", 3}}}}));
    QVERIFY(setup->apply());
    InputManager input;
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    QQmlComponent component(
        &engine, QUrl::fromLocalFile(QFileInfo(QStringLiteral(HOME_QML)).dir().filePath("PageStudioView.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(component.createWithInitialProperties(
        {{"layoutModel", QVariant::fromValue(&home)}, {"width", 1280}, {"height", 720}}));
    QVERIFY2(root, qPrintable(component.errorString()));
    QQuickWindow window;
    window.resize(1280, 720);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QMetaObject::invokeMethod(
        root.get(), "show", Q_ARG(QVariant, QString()), Q_ARG(QVariant, QString("inputs-panel"))));
    auto* session = qobject_cast<StudioSession*>(root->property("session").value<QObject*>());
    QVERIFY(session);
    const auto baseline = session->draft();
    auto key = [&](int value)
    {
        return QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, value));
    };
    std::function<QQuickItem*(QQuickItem*, const QString&)> find = [&](QQuickItem* parent,
                                                                       const QString& name) -> QQuickItem*
    {
        if (parent->objectName() == name)
            return parent;
        for (auto* child : parent->childItems())
            if (auto* result = find(child, name))
                return result;
        return nullptr;
    };
    auto* visual = qobject_cast<QQuickItem*>(root.get());
    QTRY_VERIFY(find(visual, "placed-input-8"));
    auto* last = find(visual, "placed-input-8");
    QVERIFY(last->width() > 0);
    QVERIFY(last->height() > 0);
    QVERIFY(QMetaObject::invokeMethod(root.get(), "context", Q_ARG(QVariant, 14)));
    QCOMPARE(root->property("parentScopeId").toString(), QString("inputs-panel"));
    QCOMPARE(root->property("selectedId").toString(), QString("input-1"));
    QTRY_VERIFY(find(visual, "studioSelectionName-input-1"));
    QVERIFY(!find(visual, "studioSelectionName-input-1")->isVisible());
    QVERIFY(root->property("footerText").toString().contains("HDMI 1"));
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("move"));
    QVERIFY(key(InputManager::NavigateRight));
    QVERIFY(key(InputManager::Back));
    QCOMPARE(session->draft(), baseline);
    QCOMPARE(session->changeCount(), 0);
    QVERIFY(key(InputManager::Back));
    QCOMPARE(root->property("selectedId").toString(), QString("inputs-panel"));
    QCOMPARE(root->property("parentScopeId").toString(), QString());
    QVERIFY(!session->isDirty());
    root->setProperty("mode", "view");
    root->setProperty("choice", 0);
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(session->draft(), baseline);
    QCOMPARE(session->changeCount(), 0);
    root->setProperty("choice", 6);
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(session->draft(), baseline);
    QVERIFY(key(InputManager::Back));
    const QVariantMap narrowPlacement{{"x", 0}, {"y", 0}, {"width", 1}, {"height", 3}};
    const QVariantList narrowChanges{QVariantMap{{"id", "inputs-panel"}, {"placement", narrowPlacement}}};
    QVERIFY(session->execute("place", {{"placements", narrowChanges}}));
    const auto panel = QJsonDocument::fromJson(session->draft()).object()["components"].toArray().first().toObject();
    auto internal = panel["presentation"].toObject()["layout"].toObject().toVariantMap();
    internal["gap"] = 100;
    QVERIFY(session->execute("childLayout", {{"id", "inputs-panel"}, {"value", internal}}));
    auto* preview = root->findChild<QObject*>("studioPreview");
    QVERIFY(preview);
    QTRY_VERIFY(!preview->property("layoutError").toString().isEmpty());
    QVERIFY(session->undo());
    QVERIFY(session->undo());
    QCOMPARE(session->draft(), baseline);
    QTRY_VERIFY(preview->property("layoutError").toString().isEmpty());
    QVERIFY(QMetaObject::invokeMethod(root.get(), "close"));
    auto* named = qobject_cast<StudioSession*>(home.beginStudio());
    QVERIFY(named);
    auto interface = QJsonDocument::fromJson(named->draft()).object();
    auto page = interface;
    for (const auto& key : QStringList{"pages", "homePageId", "rootPage", "studioAppearance"})
        page.remove(key);
    interface["pages"] = QJsonArray{QJsonObject{{"id", "nested-page"}, {"name", "Nested page"}, {"layout", page}}};
    QVERIFY2(named->pushEdit(QJsonDocument(interface).toJson()), qPrintable(named->errorString()));
    QVERIFY(named->apply());
    QQmlComponent runtime(&engine,
                          QUrl::fromLocalFile(QFileInfo(QStringLiteral(HOME_QML)).dir().filePath("PageSurface.qml")));
    QVERIFY2(runtime.isReady(), qPrintable(runtime.errorString()));
    std::unique_ptr<QObject> surface(
        runtime.createWithInitialProperties({{"layoutModel", QVariant::fromValue(&home)},
                                             {"provider", QVariant::fromValue<QObject*>(nullptr)},
                                             {"availableApps", QVariantList{}},
                                             {"artwork", QVariantList{}},
                                             {"themes", QVariantList{}},
                                             {"width", 1280},
                                             {"height", 720}}));
    QVERIFY2(surface, qPrintable(runtime.errorString()));
    qobject_cast<QQuickItem*>(surface.get())->setParentItem(window.contentItem());
    QVERIFY(QMetaObject::invokeMethod(surface.get(),
                                      "showPage",
                                      Q_ARG(QVariant, QString("nested-page")),
                                      Q_ARG(QVariant, QString()),
                                      Q_ARG(QVariant, true)));
    auto* content = surface->findChild<QObject*>("pageContent");
    QVERIFY(content);
    QVERIFY(QMetaObject::invokeMethod(surface.get(), "handleCommand", Q_ARG(QVariant, InputManager::Confirm)));
    QVERIFY(content->property("groupActive").toBool());
    QVERIFY(QMetaObject::invokeMethod(surface.get(), "handleCommand", Q_ARG(QVariant, InputManager::Back)));
    QVERIFY(!content->property("groupActive").toBool());
    QCOMPARE(surface->property("activeId").toString(), QString("nested-page"));
    QCOMPARE(content->property("focusedItemId").toString(), QString("inputs-panel"));
}
QTEST_MAIN(HomeNavigationTests)
#include "tst_home_navigation.moc"

void
HomeNavigationTests::studioCatalogAndContextualInspector()
{
    QTemporaryDir dir;
    AppRegistry registry;
    HomeLayout home(&registry);
    InputManager input;
    QVERIFY(home.load(QFINDTESTDATA("../config/studio-test-baseline-home.json"), dir.filePath("home.json")));
    const auto pageId = home.createPage("Canvas", "blank");
    QVERIFY(!pageId.isEmpty());
    auto* createdPage = qobject_cast<PageModel*>(home.pageModel(pageId));
    QVERIFY(createdPage);
    QVERIFY(createdPage->setGrid({{"columns", 8}, {"rows", 5}, {"mode", "screen"}}));
    const auto disk = home.committedDocument();
    QQmlEngine engine;
    engine.rootContext()->setContextProperty("inputManager", &input);
    engine.rootContext()->setContextProperty("homeLayout", &home);
    engine.rootContext()->setContextProperty("isoldeVersion", "test");
    QQmlComponent component(
        &engine, QUrl::fromLocalFile(QFileInfo(QStringLiteral(CUSTOMIZE_QML)).dir().filePath("PageStudioView.qml")));
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
    std::unique_ptr<QObject> root(component.createWithInitialProperties(
        {{"layoutModel", QVariant::fromValue(&home)}, {"width", 1280}, {"height", 720}}));
    QVERIFY(root);
    QQuickWindow window;
    window.resize(1280, 720);
    qobject_cast<QQuickItem*>(root.get())->setParentItem(window.contentItem());
    window.show();
    QVERIFY(QMetaObject::invokeMethod(root.get(), "show", Q_ARG(QVariant, pageId), Q_ARG(QVariant, QString())));
    auto key = [&](int c)
    {
        const auto ok = QMetaObject::invokeMethod(root.get(), "handleCommand", Q_ARG(QVariant, c));
        QCoreApplication::processEvents();
        return ok;
    };
    auto* session = qobject_cast<StudioSession*>(root->property("session").value<QObject*>());
    QVERIFY(session);
    const auto baseline = session->draft();
    auto *catalog = root->findChild<QObject*>("studioCatalog"),
         *inspector = root->findChild<QObject*>("studioInspector");
    QVERIFY(catalog);
    QVERIFY(inspector);
    auto list = [](const QVariant& v)
    {
        return (v.metaType().id() == qMetaTypeId<QJSValue>() ? v.value<QJSValue>().toVariant() : v).toList();
    };
    QVERIFY(session->execute("newPage", {{"name", "Destination"}, {"preset", "blank"}}));
    QCoreApplication::processEvents();
    const auto namedActions = list(catalog->property("actions"));
    QVERIFY(std::any_of(namedActions.cbegin(),
                        namedActions.cend(),
                        [](const QVariant& v)
                        {
                            return v.toMap()["name"].toString().contains("Destination");
                        }));
    QVERIFY(session->undo());
    QCOMPARE(session->draft(), baseline);
    QVERIFY(key(InputManager::Search));
    QCOMPARE(root->property("mode").toString(), QString("catalog"));
    QCOMPARE(list(catalog->property("families")).size(), 7);
    QCOMPARE(list(catalog->property("families")).last().toMap()["id"].toString(), QString("more"));
    // Inspect the content-bearing primary families; Clock places directly.
    for (int i = 0; i < 5; ++i)
    {
        catalog->setProperty("selected", i);
        QVERIFY(key(InputManager::Confirm));
        QVERIFY(catalog->property("view").toString() != "families");
        QVERIFY(key(InputManager::Back));
        QCOMPARE(session->draft(), baseline);
    }
    const auto unassigned = session->componentPrototype("button", {{"action", QVariantMap()}});
    QVERIFY(!unassigned.value("root").toMap().isEmpty());
    QVERIFY(!unassigned.value("root").toMap().contains("action"));
    QCOMPARE(session->draft(), baseline);
    const auto families = list(catalog->property("families"));
    int buttonFamily = -1;
    for (int index = 0; index < families.size(); ++index)
        if (families[index].toMap()["id"] == "button")
            buttonFamily = index;
    QVERIFY(buttonFamily >= 0);
    catalog->setProperty("selected", 0);
    for (int index = 0; index < buttonFamily; ++index)
        QVERIFY(key(InputManager::NavigateRight));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(catalog->property("view").toString(), QString("variants"));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(catalog->property("view").toString(), QString("links"));
    for (int i = 0; i < 4; ++i)
        QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("move"));
    QCOMPARE(session->draft(), baseline);
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("canvas"));
    QCOMPARE(session->changeCount(), 1);
    const auto selected = root->property("selectedId").toString();
    QVERIFY(!selected.isEmpty());
    QVERIFY(key(InputManager::Confirm));
    QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(root->property("mode").toString(), QString("inspector"));
    if (inspector->property("collapsed").toBool())
        QVERIFY(key(InputManager::Confirm));
    QVERIFY(QMetaObject::invokeMethod(inspector, "showDetails"));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(inspector->property("view").toString(), QString("fields"));
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(inspector->property("view").toString(), QString("keyboard"));
    auto* keyboard = inspector->findChild<QObject*>("inspectorKeyboard");
    QVERIFY(keyboard);
    QVERIFY(QMetaObject::invokeMethod(keyboard, "accepted", Q_ARG(QString, QString("My button"))));
    QCoreApplication::processEvents();
    QCOMPARE(inspector->property("view").toString(), QString("fields"));
    auto* model = qobject_cast<HomeLayout*>(session->model());
    auto* page = qobject_cast<PageModel*>(model->pageModel(pageId));
    QVERIFY(page);
    QCOMPARE(page->items()[0].toMap()["name"].toString(), QString("My button"));
    QVERIFY(key(InputManager::Back));
    QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::Confirm)); // Appearance
    for (int i = 0; i < 100; ++i)
        QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::NavigateUp));
    QVERIFY(key(InputManager::NavigateUp));
    QVERIFY(key(InputManager::Confirm));
    for (int i = 0; i < 100; ++i)
        QVERIFY(key(InputManager::NavigateUp));
    const auto fields = list(inspector->property("fields"));
    int opacity = -1;
    for (int i = 0; i < fields.size(); ++i)
        if (fields[i].toMap()["key"] == "surfaceOpacity")
            opacity = i;
    QVERIFY(opacity >= 0);
    const auto opacityBaseline = session->draft();
    for (int i = 0; i < opacity; ++i)
        QVERIFY(key(InputManager::NavigateDown));
    QVERIFY(key(InputManager::NavigateLeft));
    QCOMPARE(inspector->property("view").toString(), QString("scalar"));
    QCOMPARE(session->draft(), opacityBaseline);
    inspector->setProperty("scalarControl", 2);
    QVERIFY(key(InputManager::Confirm));
    QCOMPARE(page->items()[0].toMap()["presentation"].toMap()["surfaceOpacity"].toDouble(), 0.95);
    QVERIFY(key(InputManager::Menu));
    QVERIFY(!page->items()[0].toMap()["presentation"].toMap().contains("surfaceOpacity"));
    QVERIFY(key(InputManager::Back));
    QVERIFY(key(InputManager::Back));
    QCOMPARE(root->property("selectedId").toString(), selected);
    QCOMPARE(home.committedDocument(), disk);
    while (session->canUndo())
        QVERIFY(session->undo());
    QCOMPARE(session->draft(), baseline);
    std::function<QQuickItem*(QQuickItem*, const QString&)> find = [&](QQuickItem* item,
                                                                       const QString& name) -> QQuickItem*
    {
        if (item->objectName() == name)
            return item;
        for (auto* child : item->childItems())
            if (auto* match = find(child, name))
                return match;
        return nullptr;
    };
    for (const auto& family : QStringList{"button", "image", "library", "carousel", "app-bar"})
    {
        const auto prototype = session->componentPrototype(family);
        QVERIFY(!prototype.isEmpty());
        QVERIFY2(session->execute(
                     "addResolved", {{"type", family}, {"placement", prototype["root"].toMap()["placement"]}}, pageId),
                 qPrintable(session->errorString()));
        QCoreApplication::processEvents();
        QTRY_VERIFY(find(qobject_cast<QQuickItem*>(root.get()), "placed-" + prototype["rootId"].toString()));
        QVERIFY(session->undo());
        QCOMPARE(session->draft(), baseline);
    }
}
