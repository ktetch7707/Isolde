#include <QtTest>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include "media/AudioCaptureAdapter.h"
#include "media/CaptureController.h"
#include "media/VideoCaptureAdapter.h"

class FakeAudioAdapter final : public AudioCaptureAdapter
{
  public:
    QVariantList available;
    int stops = 0;
    int configurations = 0;
    QString current;
    bool failConfigure = false;
    bool emitConfigureError = false;
    QVariantList
    devices() const override
    {
        return available;
    }
    bool
    monitoringSupported() const override
    {
        return true;
    }
    QString
    name() const override
    {
        return "fixture audio";
    }
    bool
    configure(QObject*, const QString& id) override
    {
        ++configurations;
        current = id;
        if (emitConfigureError)
            emit errorOccurred("synchronous fixture failure");
        if (failConfigure)
            return false;
        if (id.isEmpty())
            return true;
        for (const auto& entry : available)
            if (entry.toMap().value("id").toString() == id)
                return true;
        return false;
    }
    void
    stop(QObject*) override
    {
        ++stops;
    }
    void
    publish()
    {
        emit devicesChanged();
    }
    void
    fail()
    {
        emit errorOccurred("fixture audio failure");
    }
};

class FakeVideoAdapter final : public VideoCaptureAdapter
{
  public:
    QVariantList available;
    QVariantList formatList;
    QObject audioBridge;
    int starts = 0;
    int stops = 0;
    bool failStart = false;
    QString startedDevice;
    QObject* output = nullptr;
    QVariantList
    devices() const override
    {
        return available;
    }
    QVariantList
    formats(const QString& id) const override
    {
        return id == "fixture-video" && !available.isEmpty() ? formatList : QVariantList{};
    }
    QString
    name() const override
    {
        return "fixture video";
    }
    void
    setOutput(QObject* value) override
    {
        output = value;
    }
    bool
    start(const QString& device, const QString&) override
    {
        ++starts;
        startedDevice = device;
        return !failStart;
    }
    void
    stop() override
    {
        ++stops;
    }
    QObject*
    audioContext() override
    {
        return &audioBridge;
    }
    void
    publish()
    {
        emit devicesChanged();
    }
    void
    frame()
    {
        emit frameReceived();
    }
    void
    fail()
    {
        emit errorOccurred("fixture failure");
    }
};

class CaptureTests final : public QObject
{
    Q_OBJECT
  private slots:
    void
    encodesSwitchCommands();
    void
    rejectsUnsafeOrAmbiguousCommands();
    void
    validatesInputLabels();
    void
    injectedAudioDiscoveryAndHotplug();
    void
    injectablePreviewLifecycle();
    void
    directCaptureWithoutSerialPort();
};

void
CaptureTests::encodesSwitchCommands()
{
    QCOMPARE(CaptureController::commandForInput("{input}\\r", 3), QByteArray("3\r"));
    QCOMPARE(CaptureController::commandForInput("HDMI {input}\\r\\n", 8), QByteArray("HDMI 8\r\n"));
    QCOMPARE(CaptureController::commandForInput("SW {input}\\\\r", 2), QByteArray("SW 2\\r"));
}

void
CaptureTests::rejectsUnsafeOrAmbiguousCommands()
{
    QString error;
    QVERIFY(CaptureController::commandForInput("input 1\\r", 1, &error).isEmpty());
    QVERIFY(!error.isEmpty());
    QVERIFY(CaptureController::commandForInput("{input} {input}\\r", 1).isEmpty());
    QVERIFY(CaptureController::commandForInput("{input}\\x", 1).isEmpty());
    QVERIFY(CaptureController::commandForInput("{input}\n", 1).isEmpty());
    QVERIFY(CaptureController::commandForInput(QString::fromUtf8("HDMI é {input}\\r"), 1).isEmpty());
    QVERIFY(CaptureController::commandForInput(QString(130, QLatin1Char('A')) + "{input}", 1).isEmpty());
    QVERIFY(CaptureController::commandForInput("{input}", 0).isEmpty());
    QVERIFY(CaptureController::commandForInput("{input}", 9).isEmpty());
}

void
CaptureTests::validatesInputLabels()
{
    QVERIFY(CaptureController::isValidInputLabel("Living room console"));
    QVERIFY(CaptureController::isValidInputLabel(QString(40, QLatin1Char('A'))));
    QVERIFY(!CaptureController::isValidInputLabel(""));
    QVERIFY(!CaptureController::isValidInputLabel("   "));
    QVERIFY(!CaptureController::isValidInputLabel(QString(41, QLatin1Char('A'))));
    QVERIFY(!CaptureController::isValidInputLabel("Two\nlines"));
    QVERIFY(!CaptureController::isValidInputLabel("Two\twords"));
    QVERIFY(!CaptureController::isValidInputLabel(QString(QChar::Null)));
    QVERIFY(!CaptureController::isValidInputLabel(QString(QChar(0x7f))));
    QVERIFY(!CaptureController::isValidInputLabel(QString(QChar(0x85))));
}

void
CaptureTests::injectedAudioDiscoveryAndHotplug()
{
    FakeAudioAdapter audio;
    audio.available = {QVariantMap{{"id", "fixture-a"}, {"name", "Fixture audio"}}};
    {
        CaptureController controller(&audio, nullptr);
        QCOMPARE(controller.audioDevices().size(), 1);
        QCOMPARE(controller.audioDevices().first().toMap().value("id").toString(), QString("fixture-a"));
        QCOMPARE(controller.capabilities().value("audioAdapter").toString(), QString("fixture audio"));
        QVERIFY(controller.capabilities().value("audioMonitoringSupported").toBool());
        QVERIFY(!controller.setAudioDevice("missing"));
        audio.available.clear();
        audio.publish();
        QVERIFY(controller.audioDevices().isEmpty());
        audio.available = {QVariantMap{{"id", "fixture-b"}, {"name", "Reconnected audio"}}};
        audio.publish();
        QCOMPARE(controller.audioDevices().first().toMap().value("id").toString(), QString("fixture-b"));
        controller.stopPreview();
        QVERIFY(audio.stops > 0);
    }
}

void
CaptureTests::injectablePreviewLifecycle()
{
    FakeVideoAdapter video;
    FakeAudioAdapter audio;
    video.available = {QVariantMap{{"id", "fixture-video"}, {"name", "Fixture video"}}};
    video.formatList = {QVariantMap{{"key", "fixture-format"}, {"name", "Fixture format"}}};
    audio.available = {QVariantMap{{"id", "fixture-a"}, {"name", "Fixture audio"}}};
    CaptureController controller(&video, &audio, nullptr);
    const auto savedVideo = controller.captureDeviceId();
    const auto savedAudio = controller.audioDeviceId();
    QObject surface;
    controller.setVideoOutput(&surface);
    QCOMPARE(controller.capabilities().value("captureAdapter").toString(), QString("fixture video"));
    QVERIFY(!controller.startPreviewFor("fixture-video", "invalid-format", "fixture-a"));
    QCOMPARE(video.starts, 0);
    QVERIFY(!controller.startPreviewFor("fixture-video", "fixture-format", "missing"));
    QCOMPARE(video.starts, 0);
    QVERIFY(controller.startPreviewFor("fixture-video", "fixture-format", "fixture-a"));
    QCOMPARE(audio.current, QString("fixture-a"));
    QCOMPARE(video.starts, 1);
    QVERIFY(controller.capabilities().value("audioMonitoringConfigured").toBool());
    QCOMPARE(controller.captureDeviceId(), savedVideo);
    QCOMPARE(controller.audioDeviceId(), savedAudio);
    QCOMPARE(controller.state(), QString("awaiting-frames"));
    video.frame();
    QCOMPARE(controller.state(), QString("receiving-frames"));
    QVERIFY(!controller.startPreviewFor("fixture-video", "fixture-format", "missing"));
    QVERIFY(controller.previewActive());
    QCOMPARE(video.starts, 1);
    audio.available.clear();
    audio.publish();
    QCOMPARE(controller.state(), QString("receiving-frames"));
    QCOMPARE(controller.audioState(), QString("missing"));
    QVERIFY(!controller.capabilities().value("audioMonitoringConfigured").toBool());
    video.frame();
    QCOMPARE(controller.audioState(), QString("missing"));
    audio.available = {QVariantMap{{"id", "fixture-a"}, {"name", "Fixture audio"}}};
    audio.publish();
    QCOMPARE(audio.current, QString("fixture-a"));
    QCOMPARE(controller.audioState(), QString("ready"));
    QVERIFY(controller.capabilities().value("audioMonitoringConfigured").toBool());
    audio.fail();
    QCOMPARE(controller.state(), QString("receiving-frames"));
    QCOMPARE(controller.audioState(), QString("error"));
    const auto audioFailure = controller.audioStatus();
    QVERIFY(audioFailure.contains("fixture audio failure"));
    QVERIFY(!controller.capabilities().value("audioMonitoringConfigured").toBool());
    video.frame();
    QCOMPARE(controller.state(), QString("receiving-frames"));
    QCOMPARE(controller.audioState(), QString("error"));
    QCOMPARE(controller.audioStatus(), audioFailure);
    const int priorConfigurations = audio.configurations;
    const int priorStarts = video.starts;
    audio.failConfigure = true;
    QVERIFY(!controller.startPreviewFor("fixture-video", "fixture-format", "fixture-a"));
    QCOMPARE(audio.configurations, priorConfigurations + 1);
    QCOMPARE(video.starts, priorStarts);
    QCOMPARE(controller.audioState(), QString("error"));
    QVERIFY(controller.previewActive());
    video.frame();
    QCOMPARE(controller.audioState(), QString("error"));
    audio.failConfigure = false;
    audio.emitConfigureError = true;
    QVERIFY(!controller.startPreviewFor("fixture-video", "fixture-format", "fixture-a"));
    QCOMPARE(audio.configurations, priorConfigurations + 2);
    QVERIFY(controller.audioStatus().contains("synchronous fixture failure"));
    video.frame();
    QVERIFY(controller.audioStatus().contains("synchronous fixture failure"));
    audio.emitConfigureError = false;
    QVERIFY(controller.startPreviewFor("fixture-video", "fixture-format", "fixture-a"));
    QCOMPARE(audio.configurations, priorConfigurations + 3);
    QCOMPARE(video.starts, priorStarts);
    QCOMPARE(controller.audioState(), QString("ready"));
    QVERIFY(controller.capabilities().value("audioMonitoringConfigured").toBool());
    video.formatList.clear();
    video.publish();
    QVERIFY(!controller.previewActive());
    QCOMPARE(controller.state(), QString("format-missing"));
    video.formatList = {QVariantMap{{"key", "fixture-format"}, {"name", "Fixture format"}}};
    video.publish();
    QVERIFY(controller.startPreviewFor("fixture-video", "fixture-format", "fixture-a"));
    controller.stopPreview();
    QVERIFY(!controller.previewActive());
    video.frame();
    QVERIFY(controller.state() != "receiving-frames");
    const auto stoppedAudioState = controller.audioState();
    const auto stoppedAudioStatus = controller.audioStatus();
    audio.fail();
    QCOMPARE(controller.audioState(), stoppedAudioState);
    QCOMPARE(controller.audioStatus(), stoppedAudioStatus);
    QVERIFY(controller.startPreviewFor("fixture-video", "", ""));
    video.fail();
    QVERIFY(!controller.previewActive());
    QCOMPARE(controller.state(), QString("error"));
    QVERIFY(controller.startPreviewFor("fixture-video", "", ""));
    video.available.clear();
    video.publish();
    QVERIFY(!controller.previewActive());
    QCOMPARE(controller.state(), QString("device-missing"));
    video.available = {QVariantMap{{"id", "fixture-video"}, {"name", "Fixture video"}}};
    video.publish();
    audio.failConfigure = true;
    const int startsBeforeAudioFailure = video.starts;
    QVERIFY(!controller.startPreviewFor("fixture-video", "", "fixture-a"));
    QVERIFY(!controller.previewActive());
    QCOMPARE(video.starts, startsBeforeAudioFailure);
    QVERIFY(!controller.capabilities().value("audioMonitoringConfigured").toBool());
    audio.failConfigure = false;
    video.failStart = true;
    QVERIFY(!controller.startPreviewFor("fixture-video", "", ""));
    QVERIFY(!controller.previewActive());
    video.failStart = false;
    QVERIFY(controller.startPreviewFor("fixture-video", "", ""));
    controller.setVideoOutput(nullptr);
    QVERIFY(!controller.previewActive());
    QVERIFY(video.output == nullptr);
}

// Exercise the same configuration and launch paths used by Settings and the HDMI card.
void
CaptureTests::directCaptureWithoutSerialPort()
{
    QTemporaryDir configDirectory;
    QVERIFY(configDirectory.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, configDirectory.path());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    FakeVideoAdapter video;
    FakeAudioAdapter audio;
    video.available = {QVariantMap{{"id", "fixture-video"}, {"name", "Fixture video"}}};
    QVariantMap labels;
    for (int input = 1; input <= 8; ++input)
        labels.insert(QString::number(input), QString("HDMI %1").arg(input));
    const QVariantMap configuration{{"audioDeviceId", QString{}}, {"baudRate", 9600},
                                    {"captureDeviceId", QString("fixture-video")}, {"commandTemplate", QString{}},
                                    {"directCapture", true}, {"inputLabels", labels}, {"selectedInput", 1},
                                    {"serialPortName", QString{}}, {"sessionReturn", QString("origin")},
                                    {"sessionTransition", QString("instant")}, {"transitionDuration", 250},
                                    {"videoFormatKey", QString{}}};
    const auto firstProfile = configDirectory.filePath("first/capture.ini");
    {
        CaptureController controller(&video, &audio, nullptr, firstProfile);
        QVERIFY(!controller.canOpenInput(1));
        QVERIFY(controller.applyConfiguration(configuration));
    }
    {
        CaptureController secondProfile(&video, &audio, nullptr, configDirectory.filePath("second/capture.ini"));
        QVERIFY(!secondProfile.directCapture());
        QVERIFY(!secondProfile.canOpenInput(1));
    }
    QObject surface;
    CaptureController controller(&video, &audio, nullptr, firstProfile);
    controller.setVideoOutput(&surface);
    QVERIFY(controller.canOpenInput(1));
    QVERIFY(!controller.canOpenInput(2));
    QVERIFY(!controller.canSwitchInput(1));
    QVERIFY(controller.serialPortName().isEmpty());
    QVERIFY(controller.openInput(1));
    QCOMPARE(video.starts, 1);
    QCOMPARE(controller.switchState(), QString("idle"));
    video.frame();
    QCOMPARE(controller.state(), QString("receiving-frames"));
    controller.stopPreview();
    QVERIFY(!controller.previewActive());

    const auto route = [](const QString& device)
    {
        return QVariantMap{{"captureDeviceId", device}, {"videoFormatKey", QString{}}, {"audioDeviceId", QString{}}};
    };
    auto mapped = configuration;
    mapped.insert("directRoutes", QVariantMap{{"2", route("fixture-video")}, {"4", route("second-receiver")}});
    QVERIFY(!controller.applyConfiguration(mapped));
    QVERIFY(controller.directRoutes().isEmpty());

    video.available.append(QVariantMap{{"id", "second-receiver"}, {"name", "Second receiver"}});
    video.publish();
    QVERIFY(controller.applyConfiguration(mapped));
    QCOMPARE(controller.availableInputs(), (QSet<int>{1, 2, 4}));
    QVERIFY(controller.openInput(2));
    QCOMPARE(video.startedDevice, QString("fixture-video"));
    QVERIFY(controller.openInput(4));
    QCOMPARE(video.startedDevice, QString("second-receiver"));
    QCOMPARE(controller.switchState(), QString("idle"));
    controller.selectInput(2);
    QVERIFY(controller.retryInput());
    QCOMPARE(video.startedDevice, QString("second-receiver"));
    controller.stopPreview();

    CaptureController reopened(&video, &audio, nullptr, firstProfile);
    QCOMPARE(reopened.availableInputs(), (QSet<int>{1, 2, 4}));
    video.available.removeLast();
    video.publish();
    QCOMPARE(reopened.availableInputs(), (QSet<int>{1, 2}));
    mapped.insert("directRoutes", QVariantMap{{"4", route("second-receiver")}});
    QVERIFY(reopened.applyConfiguration(mapped));
    QCOMPARE(reopened.availableInputs(), (QSet<int>{1}));

    video.available = {QVariantMap{{"id", "second-receiver"}, {"name", "Second receiver"}}};
    video.publish();
    mapped.insert("directRoutes", QVariantMap{{"3", route("second-receiver")}});
    QVERIFY(reopened.applyConfiguration(mapped));
    QCOMPARE(reopened.availableInputs(), (QSet<int>{3}));

    QFile blockedParent(configDirectory.filePath("not-a-directory"));
    QVERIFY(blockedParent.open(QIODevice::WriteOnly));
    blockedParent.close();
    CaptureController unwritable(&video, &audio, nullptr, blockedParent.fileName() + "/capture.ini");
    mapped.insert("captureDeviceId", QString{});
    QVERIFY(!unwritable.applyConfiguration(mapped));
    QVERIFY(unwritable.status().contains("Could not save"));
    QVERIFY(unwritable.directRoutes().isEmpty());
    QVERIFY(unwritable.availableInputs().isEmpty());
}

QTEST_GUILESS_MAIN(CaptureTests)
#include "tst_capture.moc"
