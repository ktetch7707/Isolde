#include "LocalCast.h"

#include "input/InputManager.h"

#include <QCryptographicHash>
#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QProcessEnvironment>
#include <QScreen>
#include <chrono>
#include <memory>
#include <QFileInfo>
#include <QNetworkInterface>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSslSocket>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QVariant>

#ifdef Q_OS_LINUX
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace {
constexpr quint16 castPort = 8443;
constexpr int maximumRequest = 8192;
constexpr int maximumClients = 12;

// Limit casting to addresses reserved for private IPv4 networks.
bool privateAddress(const QHostAddress& address)
{
    return address.protocol() == QAbstractSocket::IPv4Protocol &&
           (address.isInSubnet(QHostAddress("10.0.0.0"), 8) ||
            address.isInSubnet(QHostAddress("172.16.0.0"), 12) ||
            address.isInSubnet(QHostAddress("192.168.0.0"), 16));
}

// Exclude tunnel, bridge and virtual overlay interfaces from address selection.
bool hardwareLink(const QNetworkInterface& link)
{
    const auto flags = link.flags();
    return flags.testFlag(QNetworkInterface::IsUp) && flags.testFlag(QNetworkInterface::IsRunning) &&
           !flags.testFlag(QNetworkInterface::IsPointToPoint) &&
           (link.type() == QNetworkInterface::Ethernet || link.type() == QNetworkInterface::Wifi) &&
           QFileInfo::exists("/sys/class/net/" + link.name() + "/device");
}

// Supply a random initial password without ambiguous characters on a TV.
QString initialPassword()
{
    const QString alphabet = QStringLiteral("23456789ABCDEFGHJKLMNPQRSTUVWXYZ");
    QString password;
    for (int i = 0; i < 16; ++i)
        password += alphabet.at(QRandomGenerator::system()->bounded(int(alphabet.size())));
    return password;
}

// Compare the full credential regardless of the first incorrect character.
bool authorized(const QByteArray& actual, const QByteArray& expected)
{
    if (actual.size() != expected.size())
        return false;
    unsigned difference = 0;
    for (qsizetype i = 0; i < expected.size(); ++i)
        difference |= static_cast<unsigned char>(actual[i] ^ expected[i]);
    return difference == 0;
}

// Prevent other origins, frames and intermediaries from reusing Cast content.
QByteArray responseHeaders()
{
    return "Connection: close\r\nCache-Control: no-store\r\n"
           "X-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n"
           "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; "
           "script-src 'nonce-localcast'; connect-src 'self'; media-src 'self' blob:; "
           "frame-ancestors 'none'; base-uri 'none'; form-action 'none'\r\n";
}

// Complete each small response without leaving a reusable HTTP connection.
void reply(QSslSocket* socket, const QByteArray& status, const QByteArray& body = {},
           const QByteArray& headers = {})
{
    socket->write("HTTP/1.1 " + status + "\r\n" + responseHeaders() + headers +
                  "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
    socket->disconnectFromHost();
}

// Keep the browser views self-contained so pairing and control work offline.
QByteArray page(bool remote)
{
    QByteArray html = R"HTML(<!doctype html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Isolde Cast</title><style>
body{background:#11141b;color:white;font:18px system-ui;text-align:center;margin:1rem}
button{min-height:52px;padding:.55rem 1rem;border:0;border-radius:.7rem;background:#293348;color:white;font:inherit;touch-action:manipulation}
button:focus-visible{outline:3px solid #abd8ff}main{max-width:26rem;margin:auto}
.pad{display:grid;grid-template-columns:repeat(3,1fr);gap:.5rem;margin:1rem 0}
video{background:#000;width:100%;max-height:82vh}
</style></head><body>)HTML";
    if (remote)
        return html + R"HTML(<main><h1>Isolde remote</h1><div class="pad">
<span></span><button data-key="up">Up</button><span></span>
<button data-key="left">Left</button><button data-key="ok">OK</button><button data-key="right">Right</button>
<span></span><button data-key="down">Down</button><span></span>
<button data-key="back">Back</button><button data-key="home">Home</button><button data-key="menu">Menu</button>
<button data-key="search">Search</button><button data-key="play">Play / Pause</button><button data-key="mute">Mute</button>
<button data-key="quieter">Volume −</button><button data-key="louder">Volume +</button>
</div><p role="status" id="status"></p></main><script nonce="localcast">
let busy = false;
document.querySelectorAll('[data-key]').forEach(button => button.addEventListener('click', async () => {
  if (busy) return;
  busy = true;
  try {
    const response = await fetch('/remote/' + button.dataset.key, {method:'POST'});
    document.getElementById('status').textContent = response.ok ? '' : 'Command not accepted. Try again.';
  } catch (error) {
    document.getElementById('status').textContent = 'Connection lost. Check Cast on Isolde.';
  } finally { busy = false; }
}));
</script></body></html>)HTML";
    return html + R"HTML(<video id="screen" controls playsinline></video>
<p><button id="start">Start TV view</button> <button id="full">Full screen</button></p>
<p id="status" role="status"></p><script nonce="localcast">
const screen = document.getElementById('screen');
const status = document.getElementById('status');
const codec = 'video/mp4; codecs="avc1.42C01F, mp4a.40.2"';
const unavailable = 'Stream unavailable. Close Network settings on Isolde and try again.';
let streaming = false;

// Feed the fragments directly to browsers with Media Source Extensions.
async function streamFragments(media) {
  const response = await fetch('/tv/live', {cache:'no-store'});
  if (!response.ok || !response.body) throw new Error('Stream unavailable');
  const source = media.addSourceBuffer(codec);
  const reader = response.body.getReader();
  try {
    for (;;) {
      const {done, value} = await reader.read();
      if (done) break;
      await update(source, () => source.appendBuffer(value));
      if (!source.buffered.length) continue;
      const end = source.buffered.end(source.buffered.length - 1);
      if (!screen.paused && end - screen.currentTime > 3) screen.currentTime = end - 0.8;
      const old = end - 10;
      if (old > source.buffered.start(0) + 2) {
        await update(source, () => source.remove(0, old));
      }
    }
    if (media.readyState === 'open') media.endOfStream();
  } finally {
    await reader.cancel();
  }
}

// Wait for each buffer write so the browser never queues an unbounded stream.
function update(source, action) {
  return new Promise((resolve, reject) => {
    const cleanup = () => {
      source.removeEventListener('updateend', complete);
      source.removeEventListener('error', fail);
      source.removeEventListener('abort', fail);
    };
    const complete = () => { cleanup(); resolve(); };
    const fail = () => { cleanup(); reject(new Error('Video buffer unavailable')); };
    source.addEventListener('updateend', complete);
    source.addEventListener('error', fail);
    source.addEventListener('abort', fail);
    try { action(); } catch (error) { fail(); }
  });
}

document.getElementById('start').onclick = () => {
  if (streaming) return;
  status.textContent = '';
  if (window.MediaSource && MediaSource.isTypeSupported(codec)) {
    streaming = true;
    const media = new MediaSource();
    const url = URL.createObjectURL(media);
    media.addEventListener('sourceopen', () => {
      URL.revokeObjectURL(url);
      streamFragments(media).catch(() => status.textContent = unavailable)
                            .finally(() => streaming = false);
    }, {once:true});
    screen.src = url;
  } else {
    screen.src = '/tv/live';
  }
  screen.play().catch(() => status.textContent = unavailable);
};
screen.onerror = () => status.textContent = unavailable;
screen.onended = () => status.textContent = 'Stream ended. Select Start TV view to reconnect.';
document.getElementById('full').onclick = () => {
  if (screen.requestFullscreen) screen.requestFullscreen().catch(() => {});
  else if (screen.webkitEnterFullscreen) screen.webkitEnterFullscreen();
};
</script></body></html>)HTML";
}

// Limit remote input to the same commands exposed by the on-screen buttons.
const QHash<QByteArray, InputManager::Command> commands{
    {"up", InputManager::NavigateUp}, {"down", InputManager::NavigateDown},
    {"left", InputManager::NavigateLeft}, {"right", InputManager::NavigateRight},
    {"ok", InputManager::Confirm}, {"back", InputManager::Back}, {"home", InputManager::Home},
    {"menu", InputManager::Menu}, {"search", InputManager::Search}, {"play", InputManager::PlayPause},
    {"mute", InputManager::Mute}, {"quieter", InputManager::VolumeDown}, {"louder", InputManager::VolumeUp}
};
}

LocalCast::LocalCast(QObject* parent)
    : QTcpServer(parent), m_tvPassword(initialPassword()), m_remotePassword(initialPassword())
{
    setMaxPendingConnections(maximumClients);
    m_linkCheck.setInterval(1000);
    connect(&m_linkCheck, &QTimer::timeout, this, [this] {
        // Revoke existing clients too when the selected link changes.
        if (!linkAvailable()) {
            m_error = QStringLiteral("Cast stopped because the local network changed.");
            stop();
            emit changed();
        }
    });
}

LocalCast::~LocalCast()
{
    stop();
}

QString LocalCast::address() const
{
    return isListening() ? QStringLiteral("https://%1:%2").arg(m_local.toString()).arg(castPort) : QString{};
}

QString LocalCast::error() const { return m_error; }
QString LocalCast::tvPassword() const { return m_tvPassword; }
QString LocalCast::remotePassword() const { return m_remotePassword; }
bool LocalCast::tvSelected() const { return m_tvSelected; }
bool LocalCast::remoteSelected() const { return m_remoteSelected; }

bool LocalCast::viewAvailable(bool remote) const
{
    return isListening() && (remote ? m_remoteSelected : m_tvSelected);
}

void LocalCast::setViewEnabled(bool remote, bool enabled)
{
    auto& selected = remote ? m_remoteSelected : m_tvSelected;
    if (selected == enabled)
        return;
    selected = enabled;
    if (!enabled) {
        if (!remote)
            stopVideo();
        for (auto* socket : findChildren<QSslSocket*>(QString(), Qt::FindDirectChildrenOnly)) {
            const auto view = socket->property("castRemote");
            if (view.isValid() && view.toBool() == remote)
                socket->abort();
        }
    }
    emit changed();
}

QString LocalCast::fingerprint() const
{
    return QString::fromLatin1(m_certificate.digest(QCryptographicHash::Sha256).toHex(' '));
}

void LocalCast::setPassword(bool remote, const QString& password)
{
    if (viewAvailable(remote))
        return;
    static const QRegularExpression allowed(QStringLiteral("^[!-~]{8,64}$"));
    if (!allowed.match(password).hasMatch())
        m_error = QStringLiteral("Use 8–64 letters, numbers or symbols without spaces.");
    else {
        (remote ? m_remotePassword : m_tvPassword) = password;
        m_error.clear();
    }
    emit changed();
}

void LocalCast::setPairingVisible(bool visible)
{
    m_pairingVisible = visible;
    if (visible)
        stopVideo();
}

bool LocalCast::linkAvailable() const
{
    const auto link = QNetworkInterface::interfaceFromName(m_device);
    if (!hardwareLink(link))
        return false;
    for (const auto& entry : link.addressEntries()) {
        if (entry.ip() == m_local && entry.prefixLength() == m_prefix)
            return true;
    }
    return false;
}

void LocalCast::stop()
{
    close();
    m_linkCheck.stop();
    stopVideo();
    for (auto* socket : findChildren<QSslSocket*>(QString(), Qt::FindDirectChildrenOnly))
        socket->abort();
}

void LocalCast::setEnabled(bool enabled)
{
    if (enabled == isListening())
        return;
    m_error.clear();
    if (!enabled) {
        stop();
        emit changed();
        return;
    }
#ifdef Q_OS_LINUX
    // Establish the LAN-only TLS boundary independently of TV capture availability.
    const auto prepare = [this]() -> QString {
        if (QStandardPaths::findExecutable("openssl").isEmpty() || !QSslSocket::supportsSsl())
            return QStringLiteral("Cast requires OpenSSL support.");

        m_local.clear();
        for (const auto& link : QNetworkInterface::allInterfaces()) {
            if (!hardwareLink(link))
                continue;
            for (const auto& entry : link.addressEntries()) {
                if (!privateAddress(entry.ip()) || entry.prefixLength() < 8 || entry.prefixLength() > 30)
                    continue;
                m_local = entry.ip();
                m_prefix = entry.prefixLength();
                m_device = link.name();
                break;
            }
            if (!m_local.isNull())
                break;
        }
        if (m_local.isNull())
            return QStringLiteral("Connect Isolde to a private IPv4 Ethernet or Wi-Fi network.");

        if (m_certificate.isNull() || m_certificateIp != m_local) {
            QTemporaryDir privateFiles;
            if (!privateFiles.isValid())
                return QStringLiteral("Could not create private storage for the Cast certificate.");
            const auto keyPath = privateFiles.filePath("key.pem");
            const auto certPath = privateFiles.filePath("cert.pem");
            QProcess openssl;
            openssl.start("openssl", {"req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:P-256",
                                      "-noenc", "-days", "30", "-subj", "/CN=Isolde Local Cast",
                                      "-addext", "subjectAltName=IP:" + m_local.toString(),
                                      "-addext", "basicConstraints=critical,CA:FALSE",
                                      "-addext", "extendedKeyUsage=serverAuth",
                                      "-keyout", keyPath, "-out", certPath});
            if (!openssl.waitForFinished(1800) || openssl.exitStatus() != QProcess::NormalExit ||
                openssl.exitCode() != 0)
                return QStringLiteral("Could not create the local Cast certificate.");
            QFile keyFile(keyPath);
            const auto certificates = QSslCertificate::fromPath(certPath);
            if (certificates.isEmpty() || !keyFile.open(QIODevice::ReadOnly))
                return QStringLiteral("Could not load the local Cast certificate.");
            m_key = QSslKey(&keyFile, QSsl::Ec);
            if (m_key.isNull())
                return QStringLiteral("Could not load the local Cast key.");
            m_certificate = certificates.first();
            m_certificateIp = m_local;
        }

        const int descriptor = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
        if (descriptor < 0)
            return QStringLiteral("Could not create the private Cast listener.");
        const auto device = m_device.toLocal8Bit();
        const int ttl = 1;
        const int reuse = 1;
        sockaddr_in endpoint{};
        endpoint.sin_family = AF_INET;
        endpoint.sin_port = htons(castPort);
        endpoint.sin_addr.s_addr = htonl(m_local.toIPv4Address());
        if (device.size() >= IFNAMSIZ ||
            ::setsockopt(descriptor, SOL_SOCKET, SO_BINDTODEVICE, device.constData(),
                         static_cast<socklen_t>(device.size() + 1)) != 0 ||
            ::setsockopt(descriptor, IPPROTO_IP, IP_TTL, &ttl, sizeof(ttl)) != 0 ||
            ::setsockopt(descriptor, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) != 0 ||
            ::bind(descriptor, reinterpret_cast<const sockaddr*>(&endpoint), sizeof(endpoint)) != 0 ||
            ::listen(descriptor, maximumClients) != 0 || !setSocketDescriptor(descriptor)) {
            ::close(descriptor);
            return QStringLiteral("Could not bind Cast exclusively to the local interface on port 8443.");
        }
        return {};
    };
    m_error = prepare();
    if (isListening())
        m_linkCheck.start();
#else
    m_error = QStringLiteral("Cast is available in the Isolde Linux appliance session.");
#endif
    emit changed();
}

void LocalCast::incomingConnection(qintptr descriptor)
{
#ifdef Q_OS_LINUX
    auto* socket = new QSslSocket(this);
    if (!socket->setSocketDescriptor(descriptor)) {
        ::close(int(descriptor));
        socket->deleteLater();
        return;
    }
    const auto peer = socket->peerAddress();
    const int ttl = 1;
    if (findChildren<QSslSocket*>(QString(), Qt::FindDirectChildrenOnly).size() > maximumClients ||
        !linkAvailable() || socket->localAddress() != m_local || !privateAddress(peer) ||
        !peer.isInSubnet(m_local, m_prefix) ||
        ::setsockopt(int(descriptor), IPPROTO_IP, IP_TTL, &ttl, sizeof(ttl)) != 0) {
        socket->abort();
        socket->deleteLater();
        return;
    }
    socket->setReadBufferSize(maximumRequest);
    socket->setLocalCertificate(m_certificate);
    socket->setPrivateKey(m_key);
    socket->setProtocol(QSsl::TlsV1_2OrLater);
    socket->setPeerVerifyMode(QSslSocket::VerifyNone);
    auto* timeout = new QTimer(socket);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, socket, &QSslSocket::abort);
    connect(socket, &QSslSocket::readyRead, this, [this, socket] { readRequest(socket); });
    connect(socket, &QSslSocket::disconnected, this, [this, socket] {
        // Closing the browser must release the encoder and free the TV slot.
        if (m_viewer == socket)
            stopVideo();
        socket->deleteLater();
    });
    timeout->start(5000);
    socket->startServerEncryption();
#else
    Q_UNUSED(descriptor);
#endif
}

void LocalCast::readRequest(QSslSocket* socket)
{
    if (!socket->isEncrypted() || !linkAvailable()) {
        socket->abort();
        return;
    }
    const QByteArray request = socket->peek(maximumRequest);
    const auto end = request.indexOf("\r\n\r\n");
    if (end < 0) {
        if (request.size() >= maximumRequest)
            socket->abort();
        return;
    }

    // Dispatch at most one header-only request, with unambiguous security headers.
    disconnect(socket, &QSslSocket::readyRead, this, nullptr);
    if (end + 4 != request.size()) {
        reply(socket, "400 Bad Request");
        return;
    }
    socket->readAll();
    auto lines = request.left(end).split('\n');
    const auto first = lines.takeFirst().trimmed().split(' ');
    if (first.size() != 3 || first[2] != "HTTP/1.1") {
        reply(socket, "400 Bad Request");
        return;
    }
    QHash<QByteArray, QByteArray> headers;
    for (const auto& raw : lines) {
        const auto line = raw.endsWith('\r') ? raw.chopped(1) : raw;
        const auto colon = line.indexOf(':');
        const auto name = line.left(colon).toLower();
        if (colon < 1 || headers.contains(name) || name.contains(' ') || name.contains('\t')) {
            reply(socket, "400 Bad Request");
            return;
        }
        headers.insert(name, line.mid(colon + 1).trimmed());
    }
    const auto host = m_local.toString().toLatin1() + ':' + QByteArray::number(castPort);
    if (headers.value("host") != host || headers.contains("transfer-encoding") ||
        headers.value("content-length", "0") != "0") {
        reply(socket, "400 Bad Request");
        return;
    }

    const auto method = first[0];
    const auto path = first[1];
    const bool remote = path.startsWith("/remote/");
    const auto command = commands.value(path.mid(8), InputManager::None);
    const bool action = remote && command != InputManager::None && method == "POST";
    const bool view = method == "GET" && (path == "/tv/" || path == "/tv/live" || path == "/remote/");
    if ((!action && !view) || !viewAvailable(remote)) {
        reply(socket, "404 Not Found");
        return;
    }
    if (action && headers.value("origin") != "https://" + host) {
        reply(socket, "403 Forbidden");
        return;
    }
    socket->setProperty("castRemote", remote);
    const QByteArray user = remote ? "remote" : "tv";
    const auto expected = "Basic " + (user + ':' + (remote ? m_remotePassword : m_tvPassword).toUtf8()).toBase64();
    if (!authorized(headers.value("authorization"), expected)) {
        reply(socket, "401 Unauthorized", "Enter the Cast username and password shown on Isolde.",
              "WWW-Authenticate: Basic realm=\"Isolde " + user + "\"\r\nContent-Type: text/plain\r\n");
        return;
    }
    if (action) {
        const auto now = std::chrono::steady_clock::now().time_since_epoch();
        const auto milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(now).count();
        if (milliseconds - m_lastCommand < 70) {
            reply(socket, "429 Too Many Requests");
            return;
        }
        m_lastCommand = milliseconds;
        reply(socket, "204 No Content");
        emit remoteCommand(command);
    } else if (path == "/tv/live") {
        if (m_pairingVisible || m_viewer) {
            reply(socket, "503 Service Unavailable");
            return;
        }
        startVideo(socket);
    } else {
        reply(socket, "200 OK", page(remote), "Content-Type: text/html; charset=utf-8\r\n");
    }
}

void LocalCast::startVideo(QSslSocket* socket)
{
    const auto display = qEnvironmentVariable("DISPLAY");
    const auto fail = [this, socket](const QString& error) {
        m_error = error;
        reply(socket, "503 Service Unavailable");
        emit changed();
    };
    if (QGuiApplication::platformName() != QStringLiteral("xcb") ||
        !QRegularExpression(QStringLiteral("^:[0-9]+(?:\\.0)?$")).match(display).hasMatch() ||
        QStandardPaths::findExecutable("ffmpeg").isEmpty()) {
        fail(QStringLiteral("TV view requires Isolde’s local X11 display and FFmpeg."));
        return;
    }
    auto* screen = QGuiApplication::primaryScreen();
    if (!screen) {
        reply(socket, "503 Service Unavailable");
        return;
    }
    const auto desktop = screen->virtualGeometry();
    const auto width = desktop.width();
    const auto height = desktop.height();
    if (desktop.topLeft() != QPoint{} || width < 2 || height < 2 || width > 7680 || height > 4320) {
        reply(socket, "503 Service Unavailable");
        return;
    }

    // Resolve the local sound output only when a TV requests a stream.
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("PULSE_SERVER", "unix:" + QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) +
                                         "/pulse/native");
    QProcess pulse;
    pulse.setProcessEnvironment(environment);
    pulse.start("pactl", {"get-default-sink"});
    if (!pulse.waitForFinished(1200) || pulse.exitStatus() != QProcess::NormalExit || pulse.exitCode() != 0) {
        fail(QStringLiteral("Could not find the local audio output for TV view."));
        return;
    }
    const auto monitor = QString::fromUtf8(pulse.readAllStandardOutput()).trimmed() + ".monitor";

    // Capture the root display so Kodi video and the Isolde overlay share the same view.
    auto* encoder = new QProcess(this);
    m_encoder = encoder;
    m_viewer = socket;
    encoder->setProcessEnvironment(environment);
    encoder->setStandardErrorFile(QProcess::nullDevice());
    auto* watchdog = socket->findChild<QTimer*>();
    const auto sentHeaders = std::make_shared<bool>(false);
    connect(encoder, &QProcess::readyReadStandardOutput, this, [this, encoder, socket, watchdog, sentHeaders] {
        const auto bytes = encoder->readAllStandardOutput();
        // Bound slow viewers and stop immediately if the interface changes.
        if (!linkAvailable() || socket->bytesToWrite() + socket->encryptedBytesToWrite() + bytes.size() > 1024 * 1024) {
            stopVideo();
            return;
        }
        if (!*sentHeaders) {
            socket->write("HTTP/1.1 200 OK\r\n" + responseHeaders() + "Content-Type: video/mp4\r\n\r\n");
            *sentHeaders = true;
        }
        socket->write(bytes);
        watchdog->start(5000);
    });
    const auto failed = [this, socket, sentHeaders] {
        // Provide an HTTP error when the encoder never delivered a first frame.
        if (!*sentHeaders && m_viewer == socket) {
            m_viewer.clear();
            reply(socket, "503 Service Unavailable");
        }
        stopVideo();
        m_error = QStringLiteral("Cast video stopped. Check the local display and audio output.");
        emit changed();
    };
    connect(encoder, &QProcess::errorOccurred, this, failed);
    connect(encoder, &QProcess::finished, this, failed);
    watchdog->start(5000);
    encoder->start("ffmpeg", {"-nostdin", "-loglevel", "error",
        "-thread_queue_size", "64", "-f", "x11grab", "-draw_mouse", "0", "-framerate", "20",
        "-video_size", QString("%1x%2").arg(width).arg(height), "-i", display,
        "-thread_queue_size", "64", "-f", "pulse", "-i", monitor,
        "-vf", "scale=1280:720:force_original_aspect_ratio=decrease:force_divisible_by=2",
        "-c:v", "libx264", "-profile:v", "baseline", "-level:v", "3.1", "-preset", "ultrafast",
        "-tune", "zerolatency", "-pix_fmt", "yuv420p", "-g", "10", "-sc_threshold", "0",
        "-b:v", "2200k", "-maxrate", "2500k", "-bufsize", "1250k", "-c:a", "aac", "-b:a", "96k",
        "-movflags", "empty_moov+default_base_moof+frag_keyframe", "-flush_packets", "1", "-f", "mp4", "pipe:1"});
}

void LocalCast::stopVideo()
{
    auto* viewer = m_viewer.data();
    m_viewer.clear();
    if (viewer)
        viewer->abort();
    if (auto* encoder = m_encoder.data()) {
        m_encoder.clear();
        // Disconnect before killing so an intentional stop cannot report encoder failure.
        encoder->disconnect(this);
        encoder->kill();
        encoder->waitForFinished(500);
        encoder->deleteLater();
    }
}
