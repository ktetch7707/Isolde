#include "settings/SoftwareUpdates.h"
#include "settings/SearchSettings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QTimeZone>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>

namespace
{
constexpr qint64 MaxReplyBytes = 512 * 1024;

// Require the project's four numeric components; never treat prereleases as stable.
QVersionNumber stableVersion(const QString& tag)
{
    static const QRegularExpression pattern(QStringLiteral("^v([0-9]{1,5}(?:\\.[0-9]{1,5}){3})$"));
    const auto match = pattern.match(tag);
    return match.hasMatch() ? QVersionNumber::fromString(match.captured(1)) : QVersionNumber{};
}

// Only known Ubuntu layouts have a corresponding release artifact.
QString installationPlatform()
{
    if (QSysInfo::productType() != QStringLiteral("ubuntu") ||
        QSysInfo::productVersion() != QStringLiteral("26.04"))
        return {};
    const QFileInfo executable(QFileInfo(QCoreApplication::applicationFilePath()).canonicalFilePath());
    const auto arch = QSysInfo::currentCpuArchitecture();
    const auto packageArch = arch == QStringLiteral("x86_64") ? QStringLiteral("amd64")
        : (arch == QStringLiteral("arm64") || arch == QStringLiteral("aarch64"))
            ? QStringLiteral("arm64") : QString{};
    if (packageArch.isEmpty())
        return {};
    if (executable.canonicalFilePath() == QStringLiteral("/opt/isolde/bin/isolde"))
        return QStringLiteral("desktop-") + packageArch;
    const QDir release = executable.dir().dirName() == QStringLiteral("bin")
        ? QDir(executable.dir().filePath(QStringLiteral(".."))) : QDir();
    const QFileInfo releaseInfo(release.absolutePath());
    const QDir releases = releaseInfo.dir();
    const QFileInfo current(releases.filePath(QStringLiteral("../current")));
    if (releases.dirName() != QStringLiteral("releases") || !current.isSymLink() ||
        current.canonicalFilePath() != releaseInfo.canonicalFilePath())
        return {};
    return QStringLiteral("linux-") + packageArch;
}

// Keep desktop packages distinct from appliance archives when matching candidates.
QString releaseAsset(const QString& version, const QString& platform)
{
    if (platform == QStringLiteral("desktop-amd64") || platform == QStringLiteral("desktop-arm64"))
        return QStringLiteral("isolde_%1_%2.deb").arg(version, platform.mid(8));
    if (platform == QStringLiteral("linux-amd64") || platform == QStringLiteral("linux-arm64"))
        return QStringLiteral("isolde-%1-%2.tar.gz").arg(version, platform);
    return {};
}

QString statePath()
{
    const auto root = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return root.isEmpty() ? QString{} : QDir(root).filePath(QStringLiteral("software-updates.ini"));
}

// Resolve only the key shipped alongside the running executable by default.
QString packagedPublicKey()
{
    const QDir executable(QCoreApplication::applicationDirPath());
    const QFileInfo key(executable.filePath(QStringLiteral("../share/isolde/isolde-signing-key.pub")));
    return key.isFile() && key.isReadable() ? key.canonicalFilePath() : QString{};
}

// Extract the "owner/repo" part from a GitHub API endpoint such as
// https://api.github.com/repos/ktetch7707/Isolde/releases/latest.
QString githubRepoFromEndpoint(const QUrl& endpoint)
{
    const auto path = endpoint.path();
    const auto parts = path.split(QStringLiteral("/"), Qt::SkipEmptyParts);
    // Expected: ["repos", "owner", "repo", ...]
    if (parts.size() >= 3 && parts[0] == QStringLiteral("repos"))
        return parts[1] + QStringLiteral("/") + parts[2];
    return QString{};
}
} // namespace

SoftwareUpdates::SoftwareUpdates(SearchSettings* settings, const QString& installedVersion, QObject* parent,
                                 QNetworkAccessManager* network, const QUrl& endpoint,
                                 const QString& stateFile, const QString& platform,
                                 const QString& publicKeyPath, const QString& prefix)
    : QObject(parent), m_settings(settings), m_network(network ? network : new QNetworkAccessManager(this)),
      m_timer(new QTimer(this)), m_endpoint(endpoint),
      m_stateFile(stateFile.isEmpty() ? statePath() : stateFile),
      m_prefix(prefix.isEmpty() ? QDir::homePath() + QStringLiteral("/.local/share/isolde-appliance") : prefix),
      m_platform(platform.isNull() ? installationPlatform() : platform),
      m_publicKeyPath(publicKeyPath.isNull() ? packagedPublicKey() : publicKeyPath),
      m_installed(stableVersion(QStringLiteral("v") + installedVersion))
{
    if (!m_stateFile.isEmpty())
    {
        QSettings state(m_stateFile, QSettings::IniFormat);
        m_dismissed = state.value(QStringLiteral("dismissedVersion")).toString();
    }
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &SoftwareUpdates::check);
    if (m_settings)
        connect(m_settings, &SearchSettings::changed, this, &SoftwareUpdates::webChanged);
    webChanged();
}

bool SoftwareUpdates::available() const
{
    return !m_latest.isEmpty() &&
        QVersionNumber::compare(stableVersion(QStringLiteral("v") + m_latest),
                                stableVersion(QStringLiteral("v") + m_dismissed)) > 0;
}
bool SoftwareUpdates::checking() const { return m_reply != nullptr; }
QString SoftwareUpdates::latestVersion() const { return m_latest; }
QString SoftwareUpdates::status() const { return m_status; }
QString SoftwareUpdates::releaseDownloadUrl() const { return m_downloadBase; }
bool SoftwareUpdates::installing() const { return m_installing; }
QString SoftwareUpdates::publicKeyPath() const { return m_publicKeyPath; }

// Only a completed desktop package update offers relaunch from this process.
bool SoftwareUpdates::restartReady() const { return m_restartReady; }

// Keep the current desktop session usable if launching the new executable fails.
void SoftwareUpdates::restart()
{
    if (!m_restartReady || m_installing)
        return;
    if (!QProcess::startDetached(QCoreApplication::applicationFilePath(),
                                 QCoreApplication::arguments().mid(1)))
    {
        fail(tr("Isolde couldn't restart. Open it again from your applications menu."));
        return;
    }
    QCoreApplication::quit();
}

// Web OFF cancels any in-flight request and prevents automatic or manual checks.
void SoftwareUpdates::webChanged()
{
    if (!m_settings || !m_settings->webEnabled())
    {
        m_webEnabled = false;
        m_timer->stop();
        if (m_reply)
        {
            disconnect(m_reply, nullptr, this, nullptr);
            m_reply->abort();
            m_reply->deleteLater();
            m_reply = nullptr;
        }
        m_status = QStringLiteral("Web is off. Turn it on to check for updates.");
        emit changed();
        return;
    }
    if (!m_webEnabled)
    {
        m_webEnabled = true;
        QTimer::singleShot(0, this, &SoftwareUpdates::check);
    }
}

void SoftwareUpdates::check()
{
    if (!m_settings || !m_settings->webEnabled())
    {
        webChanged();
        emit webEnableRequested();
        return;
    }
    if (m_reply)
        return;
    if (m_retryAfter.isValid() && QDateTime::currentDateTimeUtc() < m_retryAfter)
    {
        fail(QStringLiteral("Update checks are temporarily rate limited. Try again later."));
        return;
    }
    if (m_installed.isNull() || m_platform.isEmpty())
    {
        fail(QStringLiteral("Update checks are not supported for this installation."));
        return;
    }
    QNetworkRequest request(m_endpoint);
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("User-Agent", "Isolde-Software-Updates");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(15000);
    m_reply = m_network->get(request);
    m_status = QStringLiteral("Checking for updates...");
    connect(m_reply, &QNetworkReply::downloadProgress, this, [this](qint64 received, qint64 total) {
        if (m_reply && (received > MaxReplyBytes || total > MaxReplyBytes))
            m_reply->abort();
    });
    connect(m_reply, &QNetworkReply::finished, this, &SoftwareUpdates::finished);
    emit changed();
}

// A response is only a candidate: signed metadata and payload verification are
// required before installation.
void SoftwareUpdates::finished()
{
    auto* reply = m_reply;
    m_reply = nullptr;
    const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const auto retryAfter = reply->rawHeader("Retry-After");
    const auto reset = reply->rawHeader("X-RateLimit-Reset");
    if (code == 429 || (code == 403 && reply->rawHeader("X-RateLimit-Remaining") == "0"))
    {
        const auto now = QDateTime::currentDateTimeUtc();
        bool ok = false;
        const auto seconds = retryAfter.toLongLong(&ok);
        auto until = ok ? now.addSecs(qBound(qint64(1), seconds, qint64(86400)))
                        : QDateTime::fromString(QString::fromLatin1(retryAfter), Qt::RFC2822Date).toUTC();
            if (!until.isValid())
            {
                const auto epoch = reset.toLongLong(&ok);
                if (ok)
                    until = QDateTime::fromSecsSinceEpoch(epoch, QTimeZone::UTC);
            }
        if (!until.isValid() || until <= now)
            until = now.addSecs(3600);
        m_retryAfter = qMin(until, now.addSecs(86400));
    }
    const auto bytes = reply->readAll();
    const auto networkError = reply->error();
    reply->deleteLater();
    scheduleNext();
    if (code == 404)
    {
        m_latest.clear();
        m_downloadBase.clear();
        m_status = QStringLiteral("No published stable release is available yet.");
    }
    else if (networkError != QNetworkReply::NoError || code != 200 || bytes.size() > MaxReplyBytes)
        m_status = QStringLiteral("Could not check for updates. Check your connection and try again later.");
    else
    {
        QJsonParseError error;
        const auto document = QJsonDocument::fromJson(bytes, &error);
        const auto release = document.object();
        const auto tag = release.value(QStringLiteral("tag_name")).toString();
        const auto version = stableVersion(tag);
        m_downloadBase.clear();
        if (!tag.isEmpty())
        {
            const auto repo = githubRepoFromEndpoint(m_endpoint);
            if (!repo.isEmpty())
                m_downloadBase = QStringLiteral("https://github.com/") + repo +
                    QStringLiteral("/releases/download/") + tag;
        }
        if (error.error != QJsonParseError::NoError || !document.isObject() ||
            !release.value(QStringLiteral("draft")).isBool() || !release.value(QStringLiteral("prerelease")).isBool() ||
            release.value(QStringLiteral("draft")).toBool() || release.value(QStringLiteral("prerelease")).toBool() ||
            version.isNull() || !release.value(QStringLiteral("assets")).isArray())
            m_status = QStringLiteral("The release information is invalid. Try again later.");
        else
        {
            const auto payload = releaseAsset(version.toString(), m_platform);
            bool hasPayload = false, hasManifest = false, hasSignature = false;
            for (const auto& entry : release.value(QStringLiteral("assets")).toArray())
            {
                const auto name = entry.toObject().value(QStringLiteral("name")).toString();
                hasPayload |= !payload.isEmpty() && name == payload;
                hasManifest |= name == QStringLiteral("update-manifest.json");
                hasSignature |= name == QStringLiteral("update-manifest.sig");
            }
            if (QVersionNumber::compare(version, m_installed) > 0 && hasPayload && hasManifest && hasSignature)
            {
                m_latest = version.toString();
                m_status = QStringLiteral("A verified update is ready to install.");
            }
            else
            {
                m_latest.clear();
                m_downloadBase.clear();
                m_status = QVersionNumber::compare(version, m_installed) > 0
                    ? QStringLiteral("The latest release has no update for this device.")
                    : QStringLiteral("Isolde is up to date.");
            }
        }
    }
    emit changed();
}

// Persist dismissal per device rather than modifying any profile's Home layout.
void SoftwareUpdates::dismiss()
{
    if (m_latest.isEmpty())
        return;
    if (m_stateFile.isEmpty())
    {
        fail(QStringLiteral("Could not save the dismissal. The device settings location is unavailable."));
        return;
    }
    const QFileInfo file(m_stateFile);
    if (!QDir().mkpath(file.absolutePath()))
    {
        fail(QStringLiteral("Could not save the dismissal. Check available storage and try again."));
        return;
    }
    QSettings state(m_stateFile, QSettings::IniFormat);
    state.setAtomicSyncRequired(true);
    state.setValue(QStringLiteral("dismissedVersion"), m_latest);
    state.sync();
    if (state.status() != QSettings::NoError)
    {
        fail(QStringLiteral("Could not save the dismissal. Check available storage and try again."));
        return;
    }
    m_dismissed = m_latest;
    m_status = QStringLiteral("Notification dismissed. The update remains listed here.");
    emit changed();
}

void SoftwareUpdates::scheduleNext()
{
    m_timer->start((5 * 60 * 60 + QRandomGenerator::global()->bounded(60 * 60)) * 1000);
}

void SoftwareUpdates::fail(const QString& message)
{
    m_status = message;
    emit changed();
}

// Start the trusted update flow: download, verify signature, verify hash,
// install the payload, atomically switch releases. Runs update-appliance.py
// as an external process so the GUI never executes unverified code directly.
void SoftwareUpdates::install()
{
    if (m_installing)
        return;
    if (!available())
    {
        fail(QStringLiteral("No update is available to install."));
        return;
    }
    if (m_publicKeyPath.isEmpty())
    {
        fail(QStringLiteral("No trusted signing key is installed. Updates cannot be verified."));
        return;
    }
    if (m_downloadBase.isEmpty())
    {
        fail(QStringLiteral("No download URL is available for this release."));
        return;
    }
    // Determine the architecture string for the update tool.
    const auto arch = QSysInfo::currentCpuArchitecture() == QStringLiteral("x86_64")
        ? QStringLiteral("amd64") : QStringLiteral("arm64");
    m_installing = true;
    m_installVersion = m_latest;
    m_installArch = arch;
    m_installOutput.clear();
    m_desktopInstallStage.clear();
    m_desktopInstallPercent = -1;
    m_status = QStringLiteral("Downloading and verifying update %1…").arg(m_latest);
    emit changed();

    // Locate the update-appliance.py script next to this module's install dir.
    const bool desktop = m_platform.startsWith(QStringLiteral("desktop-"));
    const QString scriptPath = QFileInfo(applianceScriptPath()).canonicalFilePath();
    if (!QFileInfo(scriptPath).isFile())
    {
        m_installing = false;
        fail(QStringLiteral("The packaged update installer is missing."));
        return;
    }

    m_installProcess = new QProcess(this);
    connect(m_installProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &SoftwareUpdates::installProcessFinished);
    connect(m_installProcess, &QProcess::readyReadStandardOutput, this, &SoftwareUpdates::installProcessReadyRead);
    connect(m_installProcess, &QProcess::readyReadStandardError, this, &SoftwareUpdates::installProcessReadyRead);

    QStringList args;
    args << scriptPath
         << QStringLiteral("install")
         << QStringLiteral("--prefix")
         << m_prefix
         << QStringLiteral("--type")
         << (desktop ? QStringLiteral("desktop") : QStringLiteral("appliance"))
         << QStringLiteral("--release-url") << m_downloadBase
         << QStringLiteral("--version") << m_installVersion
         << QStringLiteral("--arch") << m_installArch
         << QStringLiteral("--public-key") << m_publicKeyPath;
    if (desktop)
    {
        // Run only the system package's helper with graphical authorization and isolated Python imports.
        args.prepend(QStringLiteral("-I"));
        args.prepend(QStringLiteral("/usr/bin/python3"));
        args.prepend(QStringLiteral("--disable-internal-agent"));
        m_installProcess->start(QStringLiteral("/usr/bin/pkexec"), args);
    }
    else
        m_installProcess->start(QStringLiteral("python3"), args);
    if (!m_installProcess->waitForStarted(5000))
    {
        m_installing = false;
        m_installProcess->deleteLater();
        m_installProcess = nullptr;
        fail(QStringLiteral("Could not start the update installer."));
        emit changed();
    }
}

// Roll back to the previous release using update-appliance.py.
void SoftwareUpdates::rollback()
{
    if (m_installing)
        return;
    m_installing = true;
    m_status = QStringLiteral("Rolling back to the previous release…");
    emit changed();

    QString scriptPath = QCoreApplication::applicationDirPath() + QStringLiteral("/../share/isolde/update-appliance.py");
    if (!QFileInfo(scriptPath).isFile())
    {
        m_installing = false;
        fail(QStringLiteral("The packaged update installer is missing."));
        return;
    }

    m_installProcess = new QProcess(this);
    connect(m_installProcess, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &SoftwareUpdates::installProcessFinished);
    connect(m_installProcess, &QProcess::readyReadStandardOutput, this, &SoftwareUpdates::installProcessReadyRead);
    connect(m_installProcess, &QProcess::readyReadStandardError, this, &SoftwareUpdates::installProcessReadyRead);

    QStringList args;
    args << scriptPath
         << QStringLiteral("rollback")
         << QStringLiteral("--prefix")
         << QDir::homePath() + QStringLiteral("/.local/share/isolde-appliance");
    m_installProcess->start(QStringLiteral("python3"), args);
    if (!m_installProcess->waitForStarted(5000))
    {
        m_installing = false;
        m_installProcess->deleteLater();
        m_installProcess = nullptr;
        fail(QStringLiteral("Could not start the rollback tool."));
        emit changed();
    }
}

// Construct the GitHub release download base URL from the release tag.
QString SoftwareUpdates::downloadBaseForTag(const QString& tag) const
{
    const auto repo = githubRepoFromEndpoint(m_endpoint);
    if (repo.isEmpty() || tag.isEmpty())
        return QString{};
    return QStringLiteral("https://github.com/") + repo + QStringLiteral("/releases/download/") + tag;
}

void SoftwareUpdates::startInstall()
{
    // Kept for API symmetry; install() performs the full start inline.
    Q_UNUSED(this);
}

void SoftwareUpdates::installProcessFinished(int exitCode, QProcess::ExitStatus exitStatus)
{
    m_installing = false;
    auto* process = m_installProcess;
    m_installProcess = nullptr;
    if (exitCode == 0 && exitStatus == QProcess::NormalExit)
    {
        m_restartReady = m_platform.startsWith(QStringLiteral("desktop-"));
        m_status = QStringLiteral("Update %1 installed. Restart Isolde to use it.").arg(m_installVersion);
        m_latest.clear();
        m_downloadBase.clear();
        emit installFinished(true, m_status);
    }
    else
    {
        const bool desktop = m_platform.startsWith(QStringLiteral("desktop-"));
        if (desktop && exitCode == 126 && exitStatus == QProcess::NormalExit)
            m_status = tr("Update canceled. You can install it later.");
        else if (desktop && exitCode == 127 && exitStatus == QProcess::NormalExit)
            m_status = tr("Ubuntu couldn't authorize the update. Sign in to your desktop and try again.");
        else if (desktop && m_desktopInstallStage == QStringLiteral("download"))
            m_status = tr("The update couldn't be downloaded. Check your internet connection and try again.");
        else if (desktop && (m_desktopInstallStage == QStringLiteral("manifest")
                            || m_desktopInstallStage == QStringLiteral("verify")))
            m_status = tr("The update couldn't be verified. Check for updates again later.");
        else if (desktop && m_desktopInstallStage == QStringLiteral("install"))
            m_status = tr("Ubuntu couldn't finish installing the update. Close App Center or wait for other updates to finish, then try again.");
        else
            m_status = tr("The update couldn't be installed. Check for updates and try again.");
        emit installFinished(false, m_status);
    }
    process->deleteLater();
    emit changed();
}

// Translate the desktop helper protocol without showing raw package manager output.
void SoftwareUpdates::installProcessReadyRead()
{
    auto* process = qobject_cast<QProcess*>(sender());
    if (!process || !m_installProcess)
        return;
    const auto bytes = process->readAllStandardOutput();
    const auto error = QString::fromLocal8Bit(process->readAllStandardError());
    if (m_platform.startsWith(QStringLiteral("desktop-"))) {
        m_installOutput += bytes;
        qsizetype newline;
        while ((newline = m_installOutput.indexOf('\n')) >= 0) {
            const auto line = m_installOutput.first(newline).trimmed();
            m_installOutput.remove(0, newline + 1);
            if (line.startsWith("ISOLDE_STAGE ")) {
                m_desktopInstallStage = QString::fromLatin1(line.mid(13));
                if (m_desktopInstallStage == QStringLiteral("download"))
                    m_status = tr("Downloading Isolde…");
                else if (m_desktopInstallStage == QStringLiteral("verify")
                         || m_desktopInstallStage == QStringLiteral("manifest"))
                    m_status = tr("Verifying the update…");
                else if (m_desktopInstallStage == QStringLiteral("install"))
                    m_status = tr("Ubuntu is preparing Isolde and its dependencies…");
            } else if (m_desktopInstallStage == QStringLiteral("install") && line.startsWith("pmstatus:")) {
                static const QRegularExpression progress(
                    QStringLiteral("^pmstatus:[^:]+(?::[a-z][a-z0-9-]*)?:([0-9.]+):"));
                bool ok = false;
                const auto percent = progress.match(QString::fromLatin1(line)).captured(1).toDouble(&ok);
                if (ok && percent >= 0 && percent <= 100 && percent >= m_desktopInstallPercent) {
                    m_desktopInstallPercent = static_cast<int>(percent);
                    m_status = tr("Installing Isolde and its dependencies · %1%").arg(m_desktopInstallPercent);
                }
            }
        }
        if (m_installOutput.size() > 4096)
            m_installOutput.clear();
        emit changed();
        return;
    }
    const auto output = QString::fromLocal8Bit(bytes);
    if (!output.isEmpty())
        m_status = QStringLiteral("Installing: %1").arg(output.trimmed().left(200));
    else if (!error.isEmpty())
        m_status = QStringLiteral("Installer: %1").arg(error.trimmed().left(200));
    emit changed();
}

QString SoftwareUpdates::applianceScriptPath() const
{
    return QCoreApplication::applicationDirPath() + QStringLiteral("/../share/isolde/update-appliance.py");
}

QStringList SoftwareUpdates::pinnedVersions() const
{
    const QFileInfo pinned(m_prefix + QStringLiteral("/pinned"));
    if (!pinned.isFile())
        return {};
    QFile file(pinned.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    QJsonParseError error;
    const auto document = QJsonDocument::fromJson(file.readAll(), &error);
    file.close();
    if (error.error != QJsonParseError::NoError || !document.isArray())
        return {};
    QStringList result;
    for (const auto& value : document.array())
        result << value.toString();
    return result;
}

QString SoftwareUpdates::currentInstalledVersion() const
{
    const QFileInfo current(m_prefix + QStringLiteral("/current"));
    if (!current.isSymLink() || !current.exists())
        return QString{};
    const QFileInfo versionFile(current.canonicalFilePath() + QStringLiteral("/version"));
    if (!versionFile.isFile())
        return QString{};
    QFile file(versionFile.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return QString{};
    const auto version = QString::fromUtf8(file.readAll()).trimmed();
    file.close();
    return version;
}

QVariantList SoftwareUpdates::savedVersions() const
{
    const auto pinned = pinnedVersions();
    const auto current = currentInstalledVersion();
    QVariantList list;
    for (const auto& version : pinned) {
        QVariantMap entry;
        entry["version"] = version;
        entry["current"] = (version == current);
        list.append(entry);
    }
    return list;
}

void SoftwareUpdates::runApplianceTool(const QStringList& args, bool installOperation)
{
    QStringList allArgs;
    allArgs << applianceScriptPath()
            << QStringLiteral("--prefix") << m_prefix;
    allArgs << args;
    auto* process = new QProcess(this);
    connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, process, installOperation](int exitCode, QProcess::ExitStatus exitStatus) {
        if (installOperation)
            m_installing = false;
        if (exitCode != 0 || exitStatus != QProcess::NormalExit) {
            auto output = process->readAllStandardError();
            fail(QStringLiteral("Update appliance tool failed: ") + QString::fromLocal8Bit(output).trimmed());
        } else {
            emit changed();
        }
        process->deleteLater();
    });
    connect(process, &QProcess::errorOccurred, this, [this, process, installOperation](QProcess::ProcessError error) {
        Q_UNUSED(error);
        if (installOperation)
            m_installing = false;
        fail(QStringLiteral("Could not start the update appliance tool."));
        process->deleteLater();
    });
    process->start(QStringLiteral("python3"), allArgs);
}

void SoftwareUpdates::saveVersion(const QString& version)
{
    if (version.isEmpty())
        return;
    runApplianceTool({ QStringLiteral("save"), QStringLiteral("--version"), version }, false);
}

void SoftwareUpdates::dropVersion(const QString& version)
{
    if (version.isEmpty())
        return;
    runApplianceTool({ QStringLiteral("drop"), QStringLiteral("--version"), version }, false);
}

void SoftwareUpdates::restoreVersion(const QString& version)
{
    if (version.isEmpty())
        return;
    const auto pinned = pinnedVersions();
    if (!pinned.contains(version)) {
        fail(QStringLiteral("Version %1 is not saved. Save it before restoring.").arg(version));
        return;
    }
    m_installing = true;
    m_status = QStringLiteral("Restoring to version %1…").arg(version);
    emit changed();
    runApplianceTool({ QStringLiteral("restore"), QStringLiteral("--version"), version }, true);
}
