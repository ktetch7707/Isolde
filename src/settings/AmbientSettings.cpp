#include "settings/AmbientSettings.h"
#include "settings/ProfileManager.h"

#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>
#include <QUrl>
#include "home/ComponentSchema.h"

AmbientSettings::AmbientSettings(QObject* parent) : QObject(parent), m_settingsGroup(ProfileManager::ambientGroup())
{
    load();
}

// Read another skin's settings without creating that skin's photo directory.
AmbientSettings::AmbientSettings(const QString& group, bool createPhotoDirectory) : m_settingsGroup(group)
{
    load(createPhotoDirectory);
}

// Give the Settings preview only the data needed to render the screensaver.
QVariantMap AmbientSettings::skinPreview(const QString& id) const
{
    if (!ComponentSchema::safeId(id))
        return {};
    auto group = ProfileManager::ambientGroup();
    if (id != QStringLiteral("builtin-default"))
        group += QStringLiteral("/skins/") + id;
    const AmbientSettings sample(group, false);
    return {{"mode", sample.mode()}, {"pageIds", sample.pageIds()},
            {"slideshowSeconds", sample.slideshowSeconds()}, {"showClock", sample.showClock()},
            {"showDate", sample.showDate()}, {"showSystemHint", sample.showSystemHint()},
            {"photoDirectory", sample.photoDirectory()}, {"photoUrls", sample.photoUrls()},
            {"imageFit", sample.imageFit()}, {"shuffle", sample.shuffle()}};
}

// Keep the original profile settings for its default skin and isolate all other skins.
void AmbientSettings::selectSkin(const QString& id)
{
    if (!ComponentSchema::safeId(id))
        return;
    auto group = ProfileManager::ambientGroup();
    if (id != QStringLiteral("builtin-default"))
        group += QStringLiteral("/skins/") + id;
    if (group == m_settingsGroup)
        return;
    m_settingsGroup = group;
    load();
    emit changed();
}

// Supply a separate object for editing screensaver settings without changing the active idle display.
QObject* AmbientSettings::openSkinEditor(const QString& id)
{
    closeSkinEditor();
    m_editor = new AmbientSettings(this);
    m_editor->selectSkin(id);
    return m_editor;
}

// Release the settings object when its view has returned to the skin list.
void AmbientSettings::closeSkinEditor()
{
    if (m_editor)
        m_editor->deleteLater();
    m_editor = nullptr;
}

// Copy screensaver preferences with a duplicated skin while keeping the stores independent.
void AmbientSettings::copySkinSettings(const QString& sourceId, const QString& targetId)
{
    if (!ComponentSchema::safeId(sourceId) || !ComponentSchema::safeId(targetId) ||
        !targetId.startsWith(QStringLiteral("user-")) || sourceId == targetId || !ProfileManager::allows("edit"))
        return;
    QSettings source, target;
    const auto group = ProfileManager::ambientGroup();
    source.beginGroup(sourceId == QStringLiteral("builtin-default") ? group : group + "/skins/" + sourceId);
    target.beginGroup(group + "/skins/" + targetId);
    for (const auto& key : source.childKeys())
        target.setValue(key, source.value(key));
}

bool
AmbientSettings::enabled() const
{
    return m_enabled;
}
int
AmbientSettings::timeoutMinutes() const
{
    return m_timeoutMinutes;
}
QString
AmbientSettings::mode() const
{
    return m_mode;
}
int
AmbientSettings::slideshowSeconds() const
{
    return m_slideshowSeconds;
}
bool
AmbientSettings::showClock() const
{
    return m_showClock;
}
bool
AmbientSettings::showDate() const
{
    return m_showDate;
}
bool
AmbientSettings::showSystemHint() const
{
    return m_showSystemHint;
}
QString
AmbientSettings::photoDirectory() const
{
    return m_photoDirectory;
}
QVariantList
AmbientSettings::photoUrls() const
{
    return m_photoUrls;
}
// Report the full collection size without narrowing Qt's container count.
qint64
AmbientSettings::photoCount() const
{
    return m_photoUrls.size();
}
QString
AmbientSettings::imageFit() const
{
    return m_imageFit;
}
bool
AmbientSettings::shuffle() const
{
    return m_shuffle;
}
QString
AmbientSettings::errorString() const
{
    return m_errorString;
}

// Save the page link and its runtime mode in one settings transaction.
bool
AmbientSettings::setPageIds(const QStringList& ids, bool activatePages)
{
    if (ids.size() > 64 || (activatePages && ids.size() != 1))
    {
        m_errorString = tr("Select at most 64 pages.");
        emit changed();
        return false;
    }
    QStringList unique;
    for (const auto& id : ids)
    {
        if (!ComponentSchema::safeId(id) || unique.contains(id))
        {
            m_errorString = tr("Choose distinct valid pages.");
            emit changed();
            return false;
        }
        unique.append(id);
    }
    QSettings settings;
    settings.beginGroup(m_settingsGroup);
    const auto previous = settings.value(QStringLiteral("pageIds"));
    const auto previousMode = settings.value(QStringLiteral("mode"));
    settings.setValue(QStringLiteral("pageIds"), unique);
    if (activatePages)
        settings.setValue(QStringLiteral("mode"), QStringLiteral("pages"));
    settings.sync();
    if (settings.status() != QSettings::NoError)
    {
        settings.setValue(QStringLiteral("pageIds"), previous);
        if (activatePages)
            settings.setValue(QStringLiteral("mode"), previousMode);
        m_errorString = tr("Screensaver pages could not be saved. Nothing changed.");
        emit changed();
        return false;
    }
    m_pageIds = unique;
    if (activatePages)
        m_mode = QStringLiteral("pages");
    m_errorString.clear();
    emit changed();
    return true;
}

void
AmbientSettings::toggleEnabled()
{
    m_enabled = !m_enabled;
    save();
    emit changed();
}

void
AmbientSettings::adjustTimeout(int delta)
{
    const auto next = clamp(m_timeoutMinutes + delta, 1, 120);
    if (next == m_timeoutMinutes)
        return;
    m_timeoutMinutes = next;
    save();
    emit changed();
}

void
AmbientSettings::nextMode()
{
    static const QStringList modes{
        QStringLiteral("slideshow"), QStringLiteral("gradient"), QStringLiteral("dim"), QStringLiteral("pages")};
    const auto next = (modes.indexOf(m_mode) + 1) % modes.size();
    m_mode = modes.at(next);
    save();
    emit changed();
}

void
AmbientSettings::adjustSlideshowSeconds(int delta)
{
    const auto next = clamp(m_slideshowSeconds + delta, 5, 300);
    if (next == m_slideshowSeconds)
        return;
    m_slideshowSeconds = next;
    save();
    emit changed();
}

void
AmbientSettings::toggleClock()
{
    m_showClock = !m_showClock;
    save();
    emit changed();
}

void
AmbientSettings::toggleDate()
{
    m_showDate = !m_showDate;
    save();
    emit changed();
}

void
AmbientSettings::toggleSystemHint()
{
    m_showSystemHint = !m_showSystemHint;
    save();
    emit changed();
}

void
AmbientSettings::useManagedPhotoDirectory()
{
    setPhotoDirectory(defaultPhotoDirectory());
}

bool
AmbientSettings::setPhotoDirectory(const QString& path)
{
    const QFileInfo info(path.trimmed());
    if (!info.exists() || !info.isDir())
    {
        m_errorString = tr("Photo folder does not exist.");
        emit changed();
        return false;
    }
    const auto canonical = info.canonicalFilePath();
    if (canonical.isEmpty())
    {
        m_errorString = tr("Photo folder could not be resolved.");
        emit changed();
        return false;
    }
    if (m_photoDirectory == canonical)
        return true;
    m_photoDirectory = canonical;
    m_errorString.clear();
    scanPhotos();
    save();
    emit changed();
    return true;
}

bool
AmbientSettings::importSamplePhotos()
{
    if (m_photoDirectory.isEmpty())
        m_photoDirectory = defaultPhotoDirectory();
    if (!QDir().mkpath(m_photoDirectory))
    {
        m_errorString = tr("Unable to create ambient photo folder.");
        emit changed();
        return false;
    }

    const QVector<QPair<QString, QPair<QColor, QColor>>> samples{
        {QStringLiteral("aurora.png"), {QColor(QStringLiteral("#0A142D")), QColor(QStringLiteral("#438CB4"))}},
        {QStringLiteral("ember.png"), {QColor(QStringLiteral("#37140C")), QColor(QStringLiteral("#BE5F2D"))}},
        {QStringLiteral("meadow.png"), {QColor(QStringLiteral("#08251E")), QColor(QStringLiteral("#5AA87A"))}}};
    for (const auto& sample : samples)
    {
        QImage image(1280, 720, QImage::Format_RGB32);
        for (int y = 0; y < image.height(); ++y)
        {
            const auto t = static_cast<double>(y) / static_cast<double>(image.height() - 1);
            const auto r = static_cast<int>(sample.second.first.red() * (1.0 - t) + sample.second.second.red() * t);
            const auto g = static_cast<int>(sample.second.first.green() * (1.0 - t) + sample.second.second.green() * t);
            const auto b = static_cast<int>(sample.second.first.blue() * (1.0 - t) + sample.second.second.blue() * t);
            for (int x = 0; x < image.width(); ++x)
                image.setPixelColor(x, y, QColor(r, g, b));
        }
        if (!image.save(QDir(m_photoDirectory).filePath(sample.first), "PNG"))
        {
            m_errorString = tr("Unable to write sample ambient photo.");
            emit changed();
            return false;
        }
    }
    m_errorString.clear();
    scanPhotos();
    save();
    emit changed();
    return true;
}

void
AmbientSettings::rescanPhotos()
{
    m_errorString.clear();
    scanPhotos();
    emit changed();
}

void
AmbientSettings::nextImageFit()
{
    static const QStringList modes{QStringLiteral("fill"), QStringLiteral("fit"), QStringLiteral("stretch")};
    const auto next = (modes.indexOf(m_imageFit) + 1) % modes.size();
    m_imageFit = modes.at(next);
    save();
    emit changed();
}

void
AmbientSettings::toggleShuffle()
{
    m_shuffle = !m_shuffle;
    save();
    emit changed();
}

void
AmbientSettings::reset()
{
    if (!setPageIds({}))
        return;
    m_enabled = true;
    m_timeoutMinutes = 5;
    m_mode = QStringLiteral("slideshow");
    m_slideshowSeconds = 15;
    m_showClock = true;
    m_showDate = true;
    m_showSystemHint = true;
    m_photoDirectory = defaultPhotoDirectory();
    m_imageFit = QStringLiteral("fill");
    m_shuffle = false;
    m_errorString.clear();
    QDir().mkpath(m_photoDirectory);
    scanPhotos();
    save();
    emit changed();
}

// Keep browsing read-only while preserving directory setup for the runtime.
void
AmbientSettings::load(bool createPhotoDirectory)
{
    QSettings settings;
    settings.beginGroup(m_settingsGroup);
    m_enabled = settings.value(QStringLiteral("enabled"), true).toBool();
    m_timeoutMinutes = clamp(settings.value(QStringLiteral("timeoutMinutes"), 5).toInt(), 1, 120);
    const auto mode = settings.value(QStringLiteral("mode"), QStringLiteral("slideshow")).toString();
    m_mode = (mode == QStringLiteral("gradient") || mode == QStringLiteral("dim") || mode == QStringLiteral("pages"))
                 ? mode
                 : QStringLiteral("slideshow");
    const auto storedPages = settings.value(QStringLiteral("pageIds")).toStringList();
    m_pageIds.clear();
    if (storedPages.size() <= 64)
        for (const auto& id : storedPages)
            if (ComponentSchema::safeId(id) && !m_pageIds.contains(id))
                m_pageIds.append(id);
    m_slideshowSeconds = clamp(settings.value(QStringLiteral("slideshowSeconds"), 15).toInt(), 5, 300);
    m_showClock = settings.value(QStringLiteral("showClock"), true).toBool();
    m_showDate = settings.value(QStringLiteral("showDate"), true).toBool();
    m_showSystemHint = settings.value(QStringLiteral("showSystemHint"), true).toBool();
    m_photoDirectory = settings.value(QStringLiteral("photoDirectory"), defaultPhotoDirectory()).toString();
    const auto fit = settings.value(QStringLiteral("imageFit"), QStringLiteral("fill")).toString();
    m_imageFit = (fit == QStringLiteral("fit") || fit == QStringLiteral("stretch")) ? fit : QStringLiteral("fill");
    m_shuffle = settings.value(QStringLiteral("shuffle"), false).toBool();
    if (createPhotoDirectory)
        QDir().mkpath(m_photoDirectory);
    scanPhotos();
}

void
AmbientSettings::save() const
{
    QSettings settings;
    settings.beginGroup(m_settingsGroup);
    settings.setValue(QStringLiteral("enabled"), m_enabled);
    settings.setValue(QStringLiteral("timeoutMinutes"), m_timeoutMinutes);
    settings.setValue(QStringLiteral("mode"), m_mode);
    settings.setValue(QStringLiteral("slideshowSeconds"), m_slideshowSeconds);
    settings.setValue(QStringLiteral("showClock"), m_showClock);
    settings.setValue(QStringLiteral("showDate"), m_showDate);
    settings.setValue(QStringLiteral("showSystemHint"), m_showSystemHint);
    settings.setValue(QStringLiteral("photoDirectory"), m_photoDirectory);
    settings.setValue(QStringLiteral("imageFit"), m_imageFit);
    settings.setValue(QStringLiteral("shuffle"), m_shuffle);
}

void
AmbientSettings::scanPhotos()
{
    QVariantList urls;
    const QDir directory(m_photoDirectory);
    const auto files = directory.entryInfoList(
        {QStringLiteral("*.png"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.webp")},
        QDir::Files | QDir::Readable,
        QDir::Name | QDir::IgnoreCase);
    for (const auto& file : files)
        urls.append(QUrl::fromLocalFile(file.absoluteFilePath()).toString());
    m_photoUrls = urls;
}

QString
AmbientSettings::defaultPhotoDirectory() const
{
    if (m_settingsGroup.startsWith("profiles/"))
        return QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation))
            .filePath(m_settingsGroup + "/photos");
    auto pictures = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (pictures.isEmpty())
        pictures = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return QDir(pictures).filePath(QStringLiteral("Isolde Ambient"));
}

int
AmbientSettings::clamp(int value, int minimum, int maximum)
{
    return qBound(minimum, value, maximum);
}
