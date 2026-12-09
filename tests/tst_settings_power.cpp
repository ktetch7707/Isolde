#include <QDBusContext>
#include <QDBusConnection>
#include <QProcess>
#include <QScopeGuard>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>
#include <algorithm>
#include "../src/home/ComponentSchema.h"
#include "../src/home/HomeLayout.h"
#include "../src/settings/PowerSettings.h"
#include "../src/settings/LocalCast.h"
#include "../src/settings/NetworkSettings.h"
#include "../src/settings/ProfileManager.h"
#include "../src/settings/SearchSettings.h"
#include "tst_component_common.h"

class PowerBoundaryFixture final : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.login1.Manager")
  public:
    int accepted = 0;
    bool interactive = false, deny = false;
  public slots:
    QString
    CanSuspend() const
    {
        return "no";
    }
    QString
    CanReboot() const
    {
        return "challenge";
    }
    QString
    CanPowerOff() const
    {
        return "yes";
    }
    void
    PowerOff(bool value)
    {
        interactive = value;
        ++accepted;
    }
    void
    Reboot(bool)
    {
        if (deny)
            sendErrorReply("org.freedesktop.DBus.Error.AccessDenied", "Fixture denial");
        else
            ++accepted;
    }
    void
    Suspend(bool)
    {
        ++accepted;
    }
};

class SettingsPowerTests : public QObject
{
    Q_OBJECT
  private slots:
    void
    powerCapabilitiesGuardAndActions();
    void
    settingsNavigationIsBoundedAndProfileLocal();
    void
    settingsRejectsUnsupportedValues();
    void
    settingsDeniedActionsAndProfileSwitch();
    void
    settingsRestrictionsCanBeCleared();
    void
    settingsRestrictionsPersistAfterReopen();
    void localCastAllowsSharedPasswordsAndStartsClosed();
    void localCastSelectsViewsIndependently();
    void wifiJoinKeepsTheEventLoopResponsive();
};

int
main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    SettingsPowerTests test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_settings_power.moc"

// Exercise the real process lifecycle with a disposable nmcli fixture, never the host network.
void SettingsPowerTests::wifiJoinKeepsTheEventLoopResponsive()
{
#ifndef Q_OS_LINUX
    QSKIP("The NetworkManager process fixture runs on Linux.");
#else
    QTemporaryDir fixture;
    QVERIFY(fixture.isValid());
    QFile nmcli(fixture.filePath("nmcli"));
    QVERIFY(nmcli.open(QIODevice::WriteOnly));
    QVERIFY(nmcli.write(R"(#!/bin/sh
case "$*" in
    *'device wifi connect success'*) exit 0 ;;
    *'device wifi connect rejected'*) echo "$*" >&2; exit 4 ;;
    *'device wifi connect timeout'*) exit 3 ;;
    *'device wifi connect pending'*) exec /bin/sleep 20 ;;
    *'STATE,CONNECTIVITY'*) echo 'connected:full' ;;
    *' -f WIFI '*|'-t -f WIFI radio') echo disabled ;;
esac
exit 0
)") > 0);
    nmcli.close();
    QVERIFY(nmcli.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
    const QByteArray originalPath = qgetenv("PATH");
    const auto restorePath = qScopeGuard([&] { qputenv("PATH", originalPath); });
    QVERIFY(qputenv("PATH", fixture.path().toUtf8() + ':' + originalPath));

    NetworkSettings network;
    QSignalSpy results(&network, &NetworkSettings::wifiConnectionFinished);
    QVERIFY(network.connectToWifi("pending", "fixture-secret"));
    QVERIFY(!network.connectToWifi("success"));
    QVERIFY(results.isEmpty());
    network.cancelWifiConnection();
    QCOMPARE(results.takeFirst(), QVariantList({false, QString{}}));

    QVERIFY(network.connectToWifi("rejected", "fixture-secret"));
    QTRY_COMPARE(results.size(), 1);
    QVERIFY(!results.takeFirst().at(0).toBool());
    QVERIFY(network.errorString().contains("password"));
    QVERIFY(!network.errorString().contains("fixture-secret"));

    QVERIFY(network.connectToWifi("timeout"));
    QTRY_COMPARE(results.size(), 1);
    QVERIFY(!results.takeFirst().at(0).toBool());
    QVERIFY(network.errorString().contains("too long"));

    QVERIFY(network.connectToWifi("success"));
    QTRY_COMPARE(results.size(), 1);
    QCOMPARE(results.takeFirst(), QVariantList({true, QString{}}));
    QVERIFY(network.errorString().isEmpty());
#endif
}

// Verify that password edits stay local and allow the same credential for both views.
void SettingsPowerTests::localCastAllowsSharedPasswordsAndStartsClosed()
{
    LocalCast cast;
    QVERIFY(!cast.isListening());
    QVERIFY(cast.address().isEmpty());
    QVERIFY(cast.tvPassword().size() >= 8);
    QVERIFY(cast.remotePassword().size() >= 8);

    const QString password = QStringLiteral("FamilyCast2026");
    cast.setPassword(false, password);
    cast.setPassword(true, password);
    QCOMPARE(cast.tvPassword(), password);
    QCOMPARE(cast.remotePassword(), password);
    cast.setPassword(false, QStringLiteral("short"));
    QVERIFY(!cast.error().isEmpty());
    QCOMPARE(cast.tvPassword(), password);
    QVERIFY(!cast.isListening());
}

// Changing one selection must preserve the other and leave the main switch off.
void SettingsPowerTests::localCastSelectsViewsIndependently()
{
    LocalCast cast;
    QVERIFY(cast.tvSelected());
    QVERIFY(cast.remoteSelected());
    cast.setViewEnabled(false, false);
    QVERIFY(!cast.tvSelected());
    QVERIFY(cast.remoteSelected());
    cast.setViewEnabled(true, false);
    QVERIFY(!cast.tvSelected());
    QVERIFY(!cast.remoteSelected());
    cast.setViewEnabled(false, true);
    QVERIFY(cast.tvSelected());
    QVERIFY(!cast.remoteSelected());
    QVERIFY(!cast.isListening());
}

void SettingsPowerTests::powerCapabilitiesGuardAndActions()
{
#ifdef Q_OS_LINUX
    QProcess daemon;
    daemon.start("dbus-daemon",{"--session","--nofork","--nopidfile","--print-address=1"});
    QVERIFY(daemon.waitForStarted());QVERIFY(daemon.waitForReadyRead());
    const auto address=QString::fromUtf8(daemon.readLine()).trimmed();QVERIFY(!address.isEmpty());
    const auto connection=QString("isolde-power-fixture-%1").arg(QCoreApplication::applicationPid());
    auto bus=QDBusConnection::connectToBus(address,connection);QVERIFY(bus.isConnected());
    auto cleanup=qScopeGuard([&]{bus.unregisterService("org.isolde.PowerFixture");QDBusConnection::disconnectFromBus(connection);daemon.terminate();if(!daemon.waitForFinished(2000)){daemon.kill();daemon.waitForFinished();}});
    PowerBoundaryFixture fixture;
    QVERIFY(bus.registerService("org.isolde.PowerFixture"));
    QVERIFY(bus.registerObject("/org/freedesktop/login1",&fixture,QDBusConnection::ExportAllSlots));
    PowerSettings power(nullptr,bus,"org.isolde.PowerFixture");bool allowed=false;power.setGuard([&]{return allowed;});
    QVERIFY(!power.request("poweroff"));QCOMPARE(fixture.accepted,0);
    power.refresh();QTRY_VERIFY(!power.busy());
    QCOMPARE(power.capabilities().value("poweroff").toString(),QString("yes"));
    QCOMPARE(power.capabilities().value("reboot").toString(),QString("challenge"));
    QVERIFY(!power.request("poweroff"));QVERIFY(!power.request("shell"));QCOMPARE(fixture.accepted,0);
    allowed=true;QVERIFY(!power.request("suspend"));QVERIFY(power.request("poweroff"));QVERIFY(!power.request("poweroff"));
    QTRY_VERIFY(!power.busy());QCOMPARE(fixture.accepted,1);QVERIFY(fixture.interactive);
    fixture.deny=true;QVERIFY(power.request("reboot"));QTRY_VERIFY(!power.busy());
    QCOMPARE(fixture.accepted,1);QVERIFY(power.status().contains("denied"));
    bus.unregisterService("org.isolde.PowerFixture");power.refresh();QTRY_VERIFY(!power.busy());
    QCOMPARE(power.capabilities().value("poweroff").toString(),QString("unavailable"));
    QVERIFY(!power.request("poweroff"));
#else
    QSKIP("login1 power support targets Linux");
#endif
}

void SettingsPowerTests::settingsNavigationIsBoundedAndProfileLocal()
{
    const auto options = QJsonDocument::fromJson(readFile(QFINDTESTDATA("../config/studio-defaults.json"))).object();
    const auto navigation = options["settingsNavigation"].toObject().toVariantMap();
    QVERIFY(ComponentSchema::validSettingsNavigation(navigation));
    for (const auto &version : QVariantList{0, 2, true, "1", 1.5}) {
        auto invalid = navigation; invalid["schemaVersion"] = version;
        QVERIFY(!ComponentSchema::validSettingsNavigation(invalid));
    }
    auto categories = navigation["categories"].toList();
    QVariantList order;
    for (const auto &category : categories) order.append(category.toMap()["id"]);
    auto invalid = navigation;
    auto duplicate = categories; duplicate[1] = duplicate[0]; invalid["categories"] = duplicate;
    QVERIFY(!ComponentSchema::validSettingsNavigation(invalid));
    auto category = categories[0].toMap(); auto rows = category["rows"].toList();
    auto row = rows[0].toMap(); row["route"] = "run-command"; rows[0] = row; category["rows"] = rows;
    auto unsafe = categories; unsafe[0] = category; invalid["categories"] = unsafe;
    QVERIFY(!ComponentSchema::validSettingsNavigation(invalid));
    auto composition = QVariantMap{{"schemaVersion", 1}, {"settingsCategoryOrder", order}};
    QVERIFY(ComponentSchema::validComposition(composition));
    auto duplicateOrder = order; duplicateOrder[1] = duplicateOrder[0];
    QVERIFY(!ComponentSchema::validComposition({{"schemaVersion", 1}, {"settingsCategoryOrder", duplicateOrder}}));
    auto shortOrder = order; shortOrder.removeLast();
    QVERIFY(!ComponentSchema::validComposition({{"schemaVersion", 1}, {"settingsCategoryOrder", shortOrder}}));
    auto unknownOrder = order; unknownOrder[0] = "unknown";
    QVERIFY(!ComponentSchema::validComposition({{"schemaVersion", 1}, {"settingsCategoryOrder", unknownOrder}}));

    QTemporaryDir dir; AppRegistry registry; QVERIFY(registry.loadFromData(apps));
    const auto defaults = QFINDTESTDATA("../config/default-home-layout.json");
    const auto user = dir.filePath("a.json"), otherUser = dir.filePath("b.json");
    HomeLayout home(&registry), other(&registry);
    QVERIFY(home.load(defaults, user)); QVERIFY(other.load(defaults, otherUser));
    QVERIFY(!QFile::exists(user)); QVERIFY(!QFile::exists(otherUser));
    composition = home.composition(); composition["settingsCategoryOrder"] = order;
    QVERIFY2(home.setComposition(composition), qPrintable(home.errorString()));
    const auto original = readFile(user);
    HomeLayout reopened(&registry); QVERIFY(reopened.load(defaults, user));
    QCOMPARE(reopened.composition()["settingsCategoryOrder"].toList(), order);
    QCOMPARE(readFile(user), original); QVERIFY(!QFile::exists(otherUser));
    QVERIFY(!other.composition().contains("settingsCategoryOrder"));
    const auto before = home.composition();
    QVERIFY(QFile::rename(user, user + ".held")); QVERIFY(QDir().mkdir(user));
    std::reverse(order.begin(), order.end()); composition["settingsCategoryOrder"] = order;
    QVERIFY(!home.setComposition(composition)); QCOMPARE(home.composition(), before);
    QCOMPARE(readFile(user + ".held"), original);
    QVERIFY(QDir().rmdir(user)); QVERIFY(QFile::rename(user + ".held", user));
}

// Use disposable profile state to verify the persisted policy contract.
void
SettingsPowerTests::settingsRejectsUnsupportedValues()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ProfileManager manager(directory.path());
    QVERIFY(manager.createProfile("test-profile"));
    const auto testId = manager.profiles().last().toMap().value("id").toString();
    QVERIFY(manager.selectProfile(testId));

    // Restricted destinations accepts only safe IDs.
    QVERIFY(manager.setRestrictedDestinations({"movies", "shows"}));
    QCOMPARE(manager.restrictedDestinations().size(), 2);

    // Unsafe destination IDs are rejected.
    QVERIFY(!manager.setRestrictedDestinations({";rm -rf /", "../escape", ""}));
    QCOMPARE(manager.restrictedDestinations().size(), 2);

    // EditingAllowed accepts only boolean.
    QVERIFY(manager.setEditingAllowed(true));
    QVERIFY(manager.editingAllowed());
    QVERIFY(manager.setEditingAllowed(false));
    QVERIFY(!manager.editingAllowed());
}

// Use disposable profile state to verify the persisted policy contract.
void
SettingsPowerTests::settingsDeniedActionsAndProfileSwitch()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ProfileManager manager(directory.path());
    QVERIFY(manager.createProfile("deny-profile"));
    const auto denyId = manager.profiles().last().toMap().value("id").toString();
    QVERIFY(manager.selectProfile(denyId));

    // Runtime policy denies access to a restricted destination.
    QVERIFY(manager.setRestrictedDestinations({"web-access"}));
    QVERIFY(manager.restrictedDestinations().contains("web-access"));
    QVERIFY(!ProfileManager::allows("destination", "web-access"));

    // Editing policy is stored independently in each profile.
    QVERIFY(manager.createProfile("switch-profile"));
    const auto switchId = manager.profiles().last().toMap().value("id").toString();
    QVERIFY(manager.selectProfile(switchId));
    QVERIFY(manager.setEditingAllowed(true));
    QVERIFY(manager.editingAllowed());

    // Switch to another profile and back - editing state is profile-scoped.
    QVERIFY(manager.createProfile("other-profile"));
    const auto otherId = manager.profiles().last().toMap().value("id").toString();
    QVERIFY(manager.selectProfile(otherId));
    QVERIFY(manager.editingAllowed());
    QVERIFY(manager.setEditingAllowed(false));
    QVERIFY(manager.selectProfile(switchId));
    QCOMPARE(manager.activeId(), switchId);
    QVERIFY(manager.selectProfile(otherId));
    QVERIFY(!manager.editingAllowed());
    QVERIFY(manager.selectProfile(switchId));
    QVERIFY(manager.editingAllowed());
}

// Use disposable profile state to verify the persisted policy contract.
void
SettingsPowerTests::settingsRestrictionsCanBeCleared()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ProfileManager manager(directory.path());
    QVERIFY(manager.createProfile("recovery-profile"));
    const auto recoveryId = manager.profiles().last().toMap().value("id").toString();
    QVERIFY(manager.selectProfile(recoveryId));

    // The active profile can recover by clearing a destination restriction.
    QVERIFY(manager.setRestrictedDestinations({"sources"}));
    QVERIFY(manager.restrictedDestinations().contains("sources"));

    // Remove restriction to recover.
    QVERIFY(manager.setRestrictedDestinations({}));
    QCOMPARE(manager.restrictedDestinations().size(), 0);

    // Editing can proceed after recovery.
    QVERIFY(manager.setEditingAllowed(true));
    QVERIFY(manager.editingAllowed());
}

// Use disposable profile state to verify the persisted policy contract.
void
SettingsPowerTests::settingsRestrictionsPersistAfterReopen()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    ProfileManager manager(directory.path());
    QVERIFY(manager.createProfile("pointer-profile"));
    const auto pointerId = manager.profiles().last().toMap().value("id").toString();
    QVERIFY(manager.selectProfile(pointerId));

    // Web access toggle is profile-scoped and persists after reopen.
    QVERIFY(manager.setRestrictedDestinations({"web-access"}));
    QVERIFY(manager.restrictedDestinations().contains("web-access"));
    QVERIFY(!ProfileManager::allows("destination", "web-access"));

    // Reopen profile - restriction persists.
    ProfileManager reopened(directory.path());
    QCOMPARE(reopened.activeId(), pointerId);
    QVERIFY(reopened.restrictedDestinations().contains("web-access"));
}
