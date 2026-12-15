#include <QCryptographicHash>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryDir>
#include <QUuid>
#include <algorithm>
#include <functional>
#include <memory>
#include "ComponentSchema.h"
#include "HomeDesignData.h"
#include "HomeLayout.h"
#include "ThemeColors.h"
#include "ManagedGif.h"
#include "settings/ProfileManager.h"

namespace
{
constexpr qint64 limit = 64 * 1024 * 1024;
QJsonObject
readObject(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > limit)
        return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}
bool
writeObject(const QString& path, const QJsonObject& object)
{
    const auto data = QJsonDocument(object).toJson();
    if (data.size() > limit)
        return false;
    QSaveFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}
bool
validName(const QString& name)
{
    return !name.trimmed().isEmpty() && name.trimmed().size() <= 80 && !name.contains(QChar::Null);
}
QVariantList
starterTemplates(const QString& defaultPath)
{
    const auto relative = QStringLiteral("skins/templates.json");
    auto catalog = readObject(QDir(QFileInfo(defaultPath).absolutePath()).filePath(relative));
    if (catalog.isEmpty())
        catalog = readObject(":/config/" + relative);
    const auto entries = catalog["templates"].toArray();
    if (catalog.size() != 2 || catalog["schemaVersion"].toDouble(-1) != 1 || !catalog["templates"].isArray() ||
        entries.isEmpty() || entries.size() > 16)
        return {};
    QVariantList result;
    QSet<QString> ids;
    for (const auto& value : entries)
    {
        const auto entry = value.toObject();
        const auto id = entry["id"].toString();
        if (entry.size() != 3 || !ComponentSchema::safeId(id) || ids.contains(id) ||
            QStringList{"default", "lounge", "pastel"}.contains(id) || !validName(entry["name"].toString()) ||
            !entry["description"].isString() || entry["description"].toString().trimmed().isEmpty() ||
            entry["description"].toString().size() > 240)
            return {};
        ids.insert(id);
        result.append(QVariantMap{{"id", "builtin-" + id},
                                  {"name", entry["name"].toString()},
                                  {"description", entry["description"].toString()},
                                  {"builtIn", true}});
    }
    return result;
}
using HomeDesignData::artwork;
using HomeDesignData::safeArtwork;

// Omit optional artwork fields entirely so the preview still passes the normal layout schema.
QJsonValue withoutPreviewArtwork(const QJsonValue& value)
{
    if (value.isObject())
    {
        auto object = value.toObject();
        object.remove("wallpaper");
        object.remove("customLogo");
        object.remove("captureInputArtwork");
        for (auto it = object.begin(); it != object.end(); ++it)
            it.value() = withoutPreviewArtwork(it.value());
        return object;
    }
    if (value.isArray())
    {
        auto array = value.toArray();
        for (auto it = array.begin(); it != array.end(); ++it)
            *it = withoutPreviewArtwork(*it);
        return array;
    }
    return value;
}

// Reject incomplete or translucent preview swatches at the catalog boundary.
bool validPreviewColors(const QJsonObject& colors)
{
    if (colors.size() != 4)
        return false;
    for (const auto* key : {"background", "cards", "text", "accent"})
    {
        const QColor color(colors.value(key).toString());
        if (!color.isValid() || color.alpha() != 255)
            return false;
    }
    return true;
}

// Load the Quick Build catalog independently of the skin library and page templates.
QJsonObject quickBuildCatalog(const QString& defaultPath)
{
    const auto relative = QStringLiteral("quick-build-layouts.json");
    auto object = readObject(QDir(QFileInfo(defaultPath).absolutePath()).filePath(relative));
    if (object.isEmpty())
        object = readObject(":/config/" + relative);
    const auto entries = object.value("layouts").toArray();
    const auto recommendations = object.value("recommendations").toArray();
    const auto previewTitles = object.value("previewTitles").toArray();
    if (object.size() != 7 || object.value("schemaVersion").toDouble(-1) != 1 ||
        previewTitles.size() != 4 ||
        std::any_of(previewTitles.cbegin(), previewTitles.cend(),
                    [](const auto& value) { return !validName(value.toString()); }) ||
        recommendations.isEmpty() || recommendations.size() > 8 ||
        entries.isEmpty() || entries.size() > 9 || !object.value("pages").isArray() ||
        object.value("pages").toArray().isEmpty() || !object.value("themes").isArray() ||
        object.value("themes").toArray().isEmpty() || object.value("themes").toArray().size() > 12)
        return {};
    QSet<QString> ids;
    for (const auto& value : entries)
    {
        const auto entry = value.toObject();
        const auto id = entry.value("id").toString();
        const auto name = entry.value("name").toString();
        const auto description = entry.value("description").toString();
        const auto layout = entry.value("layout").toObject();
        if (entry.size() != 4 || !id.startsWith("layout-") || !ComponentSchema::safeId(id) ||
            ids.contains(id) || !validName(name) || description.trimmed().isEmpty() ||
            description.size() > 240 || layout.value("schemaVersion").toDouble(-1) != 2 ||
            (layout.contains("pages") && (!layout["pages"].isArray() || !layout["pages"].toArray().isEmpty())) ||
            layout.contains("theme") || layout.contains("activeSkinId"))
            return {};
        ids.insert(id);
    }
    QSet<QString> themeNames;
    QSet<QString> recommendedIds;
    for (const auto& value : recommendations)
    {
        const auto entry = value.toObject();
        const auto id = entry.value("id").toString();
        const auto description = entry.value("description").toString();
        if (entry.size() != 5 || !id.startsWith("builtin-") || !ComponentSchema::safeId(id) ||
            recommendedIds.contains(id) || !validName(entry.value("layout").toString()) ||
            !validName(entry.value("theme").toString()) || description.trimmed().isEmpty() ||
            description.size() > 240 || !validPreviewColors(entry.value("colors").toObject()))
            return {};
        recommendedIds.insert(id);
    }
    if (!recommendedIds.contains(object.value("themePreviewLayout").toString()))
        return {};
    for (const auto& value : object.value("themes").toArray())
    {
        const auto entry = value.toObject();
        const auto name = entry.value("name").toString();
        const auto colors = entry.value("colors").toObject();
        if (entry.size() != 2 || !validName(name) || themeNames.contains(name) || !validPreviewColors(colors))
            return {};
        themeNames.insert(name);
    }
    return object;
}
} // namespace

// Keep page templates available to Studio after retiring them from the skin library.
QVariantList HomeLayout::pageStarterChoices() const
{
    return starterTemplates(m_defaultPath);
}

// Expose structural choices and descriptions without carrying any appearance values into setup.
QVariantList HomeLayout::quickBuildLayouts() const
{
    QVariantList result;
    for (const auto& value : quickBuildCatalog(m_defaultPath).value("layouts").toArray())
    {
        auto entry = value.toObject();
        entry.remove("layout");
        result.append(entry.toVariantMap());
    }
    return result;
}

// Offer the same independently validated themes for every structural layout.
QVariantList HomeLayout::quickBuildThemes() const
{
    return quickBuildCatalog(m_defaultPath).value("themes").toArray().toVariantList();
}

// Offer the same layout catalog in setup and the skin library, with the original pairings first.
QVariantList HomeLayout::skinLayoutChoices() const
{
    const auto catalog = quickBuildCatalog(m_defaultPath);
    QVariantList result;
    for (const auto& value : catalog.value("recommendations").toArray())
    {
        const auto entry = value.toObject();
        const auto id = entry.value("id").toString();
        result.append(QVariantMap{{"id", id}, {"name", entry.value("layout").toString()},
                                  {"description", entry.value("description").toString()},
                                  {"themeId", id}, {"recommended", true},
                                  {"themePreview", id == catalog.value("themePreviewLayout").toString()}});
    }
    return quickBuildLayouts() + result;
}

// Give full themes stable identities while keeping the existing palette catalog available.
QVariantList HomeLayout::skinThemeChoices() const
{
    const auto catalog = quickBuildCatalog(m_defaultPath);
    QVariantList result;
    QMap<QString, QVariantMap> recommended;
    for (const auto& value : catalog.value("recommendations").toArray())
    {
        const auto entry = value.toObject();
        const auto name = entry.value("theme").toString();
        recommended.insert(name, QVariantMap{{"id", entry.value("id").toString()}, {"name", name},
                                              {"colors", entry.value("colors").toObject().toVariantMap()}});
    }
    for (const auto& value : quickBuildThemes())
    {
        auto entry = value.toMap();
        const auto name = entry.value("name").toString();
        if (recommended.contains(name))
            entry = recommended.take(name);
        else
            entry.insert("id", "palette:" + name);
        result.append(entry);
    }
    for (const auto& entry : recommended)
        result.append(entry);
    return result;
}

// Supply fictional labels for the setup renderer without loading artwork or a user's library.
QVariantList HomeLayout::setupPreviewMedia() const
{
    QVariantList result;
    for (const auto& value : quickBuildCatalog(m_defaultPath).value("previewTitles").toArray())
        result.append(QVariantMap{{"title", value.toString()}, {"mediaType", "movie"}});
    return result;
}

QString
HomeLayout::skinDirectory() const
{
    return QDir(QFileInfo(m_userPath).absolutePath()).filePath(m_owner ? "page-skins/" + m_pageId : "skins");
}
QVariantList
HomeLayout::skins() const
{
    QVariantList result{
        QVariantMap{{"id", "builtin-default"},
                    {"name", tr("Isolde simplified")},
                    {"builtIn", true},
                    {"description", tr("The original Home layout")}},
        QVariantMap{{"id", "builtin-lounge"},
                    {"name", tr("Cinema lounge")},
                    {"builtIn", true},
                    {"description", tr("Dark reference design · sample artwork and cards")}},
        QVariantMap{{"id", "builtin-pastel"},
                    {"name", tr("Pastel sky")},
                    {"builtIn", true},
                    {"description", tr("Cloud wallpaper, glass panels, installed apps and Kodi viewing history")}},
        QVariantMap{{"id", "builtin-arctic"},
                    {"name", tr("Arctic")},
                    {"builtIn", true},
                    {"description", tr("Dark Home with reflected poster shelves and a row of installed apps")}}};
    const QDir directory(skinDirectory());
    result.removeIf([&](const QVariant& entry) {
        return directory.exists(entry.toMap()["id"].toString() + ".deleted");
    });
    for (const auto& file : directory.entryList({"*.json"}, QDir::Files, QDir::Name))
    {
        const auto id = QFileInfo(file).completeBaseName();
        const auto object = readObject(directory.filePath(file));
        if (!id.startsWith("user-") || !ComponentSchema::safeId(id) || object["schemaVersion"].toInt() != 1 ||
            !validName(object["name"].toString()))
            continue;
        result.append(QVariantMap{{"id", id},
                                  {"name", object["name"].toString()},
                                  {"builtIn", false},
                                  {"description", tr("Your saved Home design")}});
    }
    return result;
}
QString
HomeLayout::saveSkin(const QString& name)
{
    const auto id = "user-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    return writeSkinSnapshot(id, name) ? id : QString();
}

// Write the whole skin atomically, including artwork used by any of its pages.
bool
HomeLayout::writeSkinSnapshot(const QString& id, const QString& name)
{
    if (!ProfileManager::allows("edit") || !ComponentSchema::safeId(id))
    {
        setError(tr("Editing skins is restricted for this profile."));
        return false;
    }
    if (!validName(name))
    {
        setError(tr("Give your skin a name of 1–80 characters."));
        return false;
    }
    QJsonObject assets;
    bool valid = true;
    auto layout = QJsonDocument::fromJson(documentData()).object();
    layout.remove("activeSkinId");
    artwork(layout,
            [&](const QString& path)
            {
                if (assets.contains(path))
                    return path;
                QFile file(QDir(QFileInfo(m_userPath).absolutePath()).filePath(path));
                if (!safeArtwork(path) || !file.open(QIODevice::ReadOnly) || file.size() > 20 * 1024 * 1024)
                {
                    valid = false;
                    return path;
                }
                const auto bytes = file.readAll();
                if ((QFileInfo(path).suffix() == "gif") != ManagedGif::matches(bytes) ||
                    (ManagedGif::matches(bytes) && ManagedGif::decode(bytes, true).isEmpty()))
                {
                    valid = false;
                    return path;
                }
                assets[path] = QString::fromLatin1(bytes.toBase64());
                return path;
            });
    if (!valid)
    {
        setError(tr("A Home image is missing or too large. Choose it again before saving a skin."));
        return false;
    }
    QDir().mkpath(skinDirectory());
    const auto path = QDir(skinDirectory()).filePath(id + ".json");
    QJsonObject snapshot{{"schemaVersion", 1}, {"name", name.trimmed()},
                         {"layout", layout}, {"assets", assets}};
    const auto pair = readObject(path).value("pair");
    if (pair.isObject())
        snapshot.insert("pair", pair);
    if (!writeObject(path, snapshot))
    {
        setError(tr("Unable to save skin. The current Home has not changed."));
        return false;
    }
    setError({});
    emit skinsChanged();
    return true;
}

// Expose the identity recorded with the current profile's committed layout.
QString HomeLayout::activeSkinId() const
{
    return m_activeSkinId;
}

// Start a blank skin as a separate document, leaving the profile on its current skin.
QString HomeLayout::createSkin(const QString& name)
{
    if (m_owner || !ProfileManager::allows("edit") || !validName(name))
    {
        setError(tr("Enter a valid skin name and check this profile's editing permissions."));
        return {};
    }
    HomeLayout blank(m_registry);
    blank.m_defaultPath = m_defaultPath;
    blank.m_userPath = m_userPath;
    auto layout = skinSnapshot(QStringLiteral("builtin-default"), true).value("layout").toObject();
    layout["schemaVersion"] = 2;
    layout.remove("items");
    layout.remove("grid");
    layout.remove("activeSkinId");
    layout["rootPage"] = QJsonObject{{"name", tr("Home")}, {"visible", true}, {"position", 0}};
    layout["composition"] = QJsonObject{{"schemaVersion", 1}, {"enabled", true}};
    for (const auto* key : {"categories", "components", "pages"})
        layout[key] = QJsonArray{};
    layout["homePageId"] = QString();
    if (!blank.loadDocument(QJsonDocument(layout).toJson(), false))
    {
        setError(blank.errorString());
        return {};
    }
    const auto id = blank.saveSkin(name);
    setError(blank.errorString());
    if (!id.isEmpty())
        emit skinsChanged();
    return id;
}

// Duplicate the selected document, including inactive pages and their artwork.
QString HomeLayout::duplicateSkin(const QString& id, const QString& name)
{
    if (!ProfileManager::allows("edit") || !validName(name))
    {
        setError(tr("Give your skin a name and check this profile's editing permissions."));
        return {};
    }
    if (id == m_activeSkinId)
        return saveSkin(name);
    auto snapshot = skinSnapshot(id);
    if (!isValidSkin(snapshot))
    {
        setError(tr("The selected skin is unavailable."));
        return {};
    }
    snapshot["name"] = name.trimmed();
    snapshot.remove("pagePolicy");
    const auto copy = "user-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QDir().mkpath(skinDirectory());
    if (!writeObject(QDir(skinDirectory()).filePath(copy + ".json"), snapshot))
    {
        setError(tr("Unable to save the skin copy."));
        return {};
    }
    setError({});
    emit skinsChanged();
    return copy;
}

// Switch to the selected skin's own page tree and save the outgoing working copy first.
bool HomeLayout::activateSkin(const QString& id)
{
    if (id == m_activeSkinId)
        return true;
    const auto snapshot = skinSnapshot(id);
    if (m_owner || !isValidSkin(snapshot))
    {
        setError(tr("The selected skin is unavailable."));
        return false;
    }
    QString outgoingName;
    for (const auto& entry : skins())
        if (entry.toMap().value("id") == m_activeSkinId)
            outgoingName = entry.toMap().value("name").toString();
    if (outgoingName.isEmpty())
    {
        // Preserve an existing profile's edits when it switches off a retired skin.
        const auto retired = skinSnapshot(m_activeSkinId, true);
        outgoingName = retired.value("name").toString(tr("Previous skin"));
    }
    if (!writeSkinSnapshot(m_activeSkinId, outgoingName))
        return false;
    auto document = snapshot.value("layout").toObject();
    if (!document.contains("pages"))
        document["pages"] = QJsonArray{};
    document["activeSkinId"] = id;
    return applySkinDocument(document, snapshot.value("assets").toObject());
}

// Give Studio an isolated model whose Save writes the selected skin instead of replacing the live Home.
QObject* HomeLayout::openSkinEditor(const QString& id)
{
    if (id == m_activeSkinId && ProfileManager::allows("edit"))
        return this;
    closeSkinEditor();
    const auto snapshot = skinSnapshot(id);
    if (m_owner || !isValidSkin(snapshot) || !ProfileManager::allows("edit"))
    {
        setError(tr("This skin cannot be edited in the current profile."));
        return nullptr;
    }
    auto* editor = new HomeLayout(m_registry, this);
    editor->m_defaultPath = m_defaultPath;
    editor->m_defaultTheme = m_defaultTheme;
    editor->m_userPath = m_userPath;
    editor->m_skinEditorId = id;
    editor->m_skinEditorName = snapshot.value("name").toString(tr("Isolde simplified"));
    auto layout = snapshot.value("layout").toObject();
    layout.remove("activeSkinId");
    if (!editor->loadDocument(QJsonDocument(layout).toJson(), false) ||
        !editor->applySkinValidateArtwork(layout, snapshot.value("assets").toObject()) ||
        !editor->loadDocument(QJsonDocument(layout).toJson(), false))
    {
        setError(editor->errorString().isEmpty() ? tr("Unable to load the skin artwork.") : editor->errorString());
        editor->deleteLater();
        return nullptr;
    }
    m_skinEditor = editor;
    setError({});
    return editor;
}

// Retire the editor after its views stop using the old draft model.
void HomeLayout::closeSkinEditor()
{
    if (m_skinEditor)
        m_skinEditor->deleteLater();
    m_skinEditor = nullptr;
}

bool
HomeLayout::applySkinDocument(QJsonObject document, const QJsonObject& assets, bool addMissingPages)
{
    if (!ProfileManager::allows("edit"))
    {
        setError(tr("Editing is restricted in Settings > Profiles."));
        return false;
    }
    if (!m_owner && !document.contains("activeSkinId") && m_activeSkinId != QStringLiteral("builtin-default"))
        document["activeSkinId"] = m_activeSkinId;
    const auto previous = documentData();
    QJsonArray mergedPages = m_pages;
    if (addMissingPages && !applySkinAddMissingPages(document, mergedPages))
        return false;
    // Validate the entire document before importing artwork or replacing the current layout.
    if (!loadDocument(QJsonDocument(applySkinWrapSinglePage(document, mergedPages, previous)).toJson(), false))
        return false;
    loadDocument(previous, false);
    if (!applySkinValidateArtwork(document, assets))
    {
        setError(tr("This skin has missing or invalid artwork. Your Home has not changed."));
        return false;
    }
    document = applySkinWrapSinglePage(document, mergedPages, previous);
    if (!loadDocument(QJsonDocument(document).toJson(), false) || !save())
    {
        const auto error = m_errorString;
        loadDocument(previous, false);
        setError(error);
        return false;
    }
    emit layoutChanged();
    return true;
}

// Merge only missing pages and retain existing user pages before applying a skin.
bool
HomeLayout::applySkinAddMissingPages(QJsonObject& document, QJsonArray& mergedPages)
{
    if (m_owner)
    {
        setError(tr("Apply this page-set skin from Home to add its library pages."));
        return false;
    }
    HomeLayout validator(m_registry);
    if (!validator.loadDocument(QJsonDocument(document).toJson(), false))
    {
        setError(validator.errorString());
        return false;
    }
    for (const auto& entry : document["pages"].toArray())
    {
        bool exists = false;
        for (const auto& saved : mergedPages)
            if (saved.toObject()["id"] == entry.toObject()["id"])
                exists = true;
        if (!exists)
            mergedPages.append(entry);
    }
    document.remove("pages");
    return true;
}

QJsonObject
HomeLayout::applySkinWrapSinglePage(QJsonObject document, const QJsonArray& mergedPages,
                                    const QByteArray& previous)
{
    const bool singlePage = !m_owner && !document.contains("pages");
    if (!singlePage)
        return document;
    if (m_homePageId.isEmpty())
    {
        QJsonObject page = document;
        page["pages"] = mergedPages;
        page["homePageId"] = m_homePageId;
        if (!m_rootPage.isEmpty())
            page["rootPage"] = m_rootPage;
        if (!m_studioAppearance.isEmpty())
            page["studioAppearance"] = QJsonObject::fromVariantMap(m_studioAppearance);
        return page;
    }
    QJsonObject page = document;
    page.remove("rootPage");
    page.remove("homePageId");
    page.remove("studioAppearance");
    HomeLayout converted(m_registry);
    converted.m_owner = this;
    if (!converted.loadDocument(QJsonDocument(page).toJson(), false))
        return QJsonObject{};
    page = QJsonDocument::fromJson(converted.documentData()).object();
    auto root = QJsonDocument::fromJson(previous).object();
    auto pages = mergedPages;
    for (int i = 0; i < pages.size(); ++i)
        if (pages[i].toObject()["id"] == m_homePageId)
        {
            auto entry = pages[i].toObject();
            entry["layout"] = page;
            pages[i] = entry;
        }
    root["pages"] = pages;
    return root;
}

bool
HomeLayout::applySkinValidateArtwork(QJsonObject& document, const QJsonObject& assets) const
{
    bool valid = true;
    document =
        artwork(document,
                [&](const QString& path)
                {
                    if (!safeArtwork(path) || !assets[path].isString())
                    {
                        valid = false;
                        return path;
                    }
                    const auto decoded = QByteArray::fromBase64Encoding(assets[path].toString().toLatin1(),
                                                                        QByteArray::AbortOnBase64DecodingErrors);
                    const auto bytes = decoded.decoded;
                    if (!decoded || bytes.isEmpty() || bytes.size() > 20 * 1024 * 1024 ||
                        (!bytes.startsWith("\x89PNG\r\n\x1a\n") && !bytes.startsWith("\xff\xd8\xff") &&
                         !ManagedGif::matches(bytes)))
                    {
                        valid = false;
                        return path;
                    }
                    if ((QFileInfo(path).suffix() == "gif") != ManagedGif::matches(bytes) ||
                        (ManagedGif::matches(bytes) && ManagedGif::decode(bytes, true).isEmpty()))
                    {
                        valid = false;
                        return path;
                    }
                    const auto relative =
                        "artwork/skin-" +
                        QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex()) + "." +
                        QFileInfo(path).suffix();
                    QDir base(QFileInfo(m_userPath).absolutePath());
                    base.mkpath("artwork");
                    QSaveFile file(base.filePath(relative));
                    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
                        valid = false;
                    return relative;
                })
            .toObject();
    return valid;
}
// Refresh exact starter-page matches in memory so stale defaults can advance without rewriting custom pages.
QByteArray HomeLayout::refreshStarterPageLayouts(const QByteArray& data) const
{
    if (data.size() > MaxLayoutSize)
        return data;
    auto document = QJsonDocument::fromJson(data).object();
    auto pages = document["pages"].toArray();
    const auto activeSkin = document["activeSkinId"].toString();
    if (pages.isEmpty() || pages.size() > MaxPages ||
        (!activeSkin.isEmpty() && activeSkin != "builtin-default" && activeSkin != "builtin-pastel"))
        return data;
    const auto relative = QStringLiteral("skins/pastel.json");
    auto preset = readObject(QDir(QFileInfo(m_defaultPath).absolutePath()).filePath(relative));
    if (preset.isEmpty())
        preset = readObject(":/config/" + relative);
    const auto updates = preset["pageLayoutUpdates"].toArray();
    if (preset["schemaVersion"].toInt() != 1 || updates.isEmpty() || updates.size() > MaxPages)
        return data;
    const auto defaults = preset["layout"].toObject()["pages"].toArray();
    bool changed = false;
    for (const auto& value : updates)
    {
        const auto update = value.toObject();
        const auto id = update["pageId"].toString();
        const auto previousLayout = update["previousLayout"].toObject();
        if (!ComponentSchema::safeId(id) || previousLayout.isEmpty())
            continue;
        for (const auto& entry : defaults)
        {
            const auto replacement = entry.toObject();
            if (replacement["id"].toString() != id || !replacement["layout"].isObject())
                continue;
            for (qsizetype index = 0; index < pages.size(); ++index)
            {
                auto page = pages[index].toObject();
                if (page["id"].toString() != id || page["layout"].toObject() != previousLayout)
                    continue;
                page["layout"] = replacement["layout"];
                pages[index] = page;
                changed = true;
            }
        }
    }
    if (!changed)
        return data;
    document["pages"] = pages;
    return QJsonDocument(document).toJson(QJsonDocument::Compact);
}

// Keep deleted packaged skins out of profile workflows while retaining the blank-skin seed.
QJsonObject
HomeLayout::skinSnapshot(const QString& id, bool includeDeleted) const
{
    if (!ComponentSchema::safeId(id) || (!includeDeleted && QDir(skinDirectory()).exists(id + ".deleted")))
        return {};
    auto saved = readObject(QDir(skinDirectory()).filePath(id + ".json"));
    if (isValidSkin(saved))
    {
        if (id == "builtin-pastel")
            saved["layout"] = QJsonDocument::fromJson(
                refreshStarterPageLayouts(QJsonDocument(saved["layout"].toObject()).toJson(QJsonDocument::Compact)))
                                  .object();
        return saved;
    }
    if (id == "builtin-default")
    {
        QFile file(m_defaultPath);
        if (!file.open(QIODevice::ReadOnly) || file.size() > MaxLayoutSize)
            return {};
        return {{"schemaVersion", 1},
                {"layout", QJsonDocument::fromJson(file.readAll()).object()},
                {"assets", QJsonObject{}}};
    }
    QJsonObject skin;
    bool starter = false;
    for (const auto& entry : starterTemplates(m_defaultPath))
        if (entry.toMap()["id"].toString() == id)
            starter = true;
    if (id == "builtin-lounge" || id == "builtin-pastel" || id == "builtin-arctic" || starter)
    {
        const auto relative = "skins/" + id.mid(8) + ".json";
        skin = readObject(QDir(QFileInfo(m_defaultPath).absolutePath()).filePath(relative));
        if (skin.isEmpty())
            skin = readObject(":/config/" + relative);
    }
    else if (id.startsWith("user-") && ComponentSchema::safeId(id))
        skin = readObject(QDir(skinDirectory()).filePath(id + ".json"));
    return skin;
}
// Resolve a skin with the normal layout validator, with artwork isolated from the active profile.
QObject* HomeLayout::openSkinPreview(const QString& id)
{
    closeSkinPreview();
    if (!m_owner && id == m_activeSkinId)
        return this;
    return createSkinPreview(skinSnapshot(id));
}

// Give each preview its own artwork and layout so it cannot edit the live skin.
QObject* HomeLayout::createSkinPreview(const QJsonObject& snapshot)
{
    if (m_owner || !isValidSkin(snapshot))
    {
        setError(tr("This skin is missing or invalid."));
        return nullptr;
    }
    auto scratch = std::make_shared<QTemporaryDir>();
    if (!scratch->isValid())
    {
        setError(tr("Could not create a temporary skin preview."));
        return nullptr;
    }
    auto preview = std::make_unique<HomeLayout>(m_registry, this);
    preview->m_defaultPath = m_defaultPath;
    preview->m_defaultTheme = m_defaultTheme;
    preview->m_userPath = scratch->filePath("preview.json");
    auto layout = snapshot["layout"].toObject();
    if (!preview->loadDocument(QJsonDocument(layout).toJson(), false))
    {
        setError(preview->errorString());
        return nullptr;
    }
    if (!preview->applySkinValidateArtwork(layout, snapshot["assets"].toObject()))
    {
        setError(tr("This skin has missing or invalid artwork."));
        return nullptr;
    }
    if (!preview->loadDocument(QJsonDocument(layout).toJson(), false))
    {
        setError(preview->errorString());
        return nullptr;
    }
    // Keep scratch artwork readable until the preview model and its bindings are retired.
    connect(preview.get(), &QObject::destroyed, [scratch] {});
    m_skinPreview = preview.release();
    setError({});
    return m_skinPreview;
}

// Retire the model after the view has released its bindings and stopped rendering.
void HomeLayout::closeSkinPreview()
{
    if (m_skinPreview)
        m_skinPreview->deleteLater();
    m_skinPreview = nullptr;
}

QVariantMap
HomeLayout::quickSetupTheme(const QVariantMap& colors)
{
    const auto color = [&](const QString& key, const QString& fallback)
    {
        const QColor value(colors.value(key).toString());
        return value.isValid() && value.alpha() == 255 ? value.name() : fallback;
    };
    const QString background = color("background", "#19191e");
    const QString cards = color("cards", "#202126");
    const QString text = color("text", "#f5f1f3");
    const QString accent = color("accent", "#c994a5");
    const QString highlight = color("highlight", accent);
    return {{"backgroundStart", background},
            {"backgroundEnd", background},
            {"surfaceColor", cards},
            {"selectedColor", highlight},
            {"textColor", text},
            {"headingColor", text},
            {"labelColor", text},
            {"bodyColor", text},
            {"mutedColor", text},
            {"focusColor", highlight},
            {"borderColor", highlight},
            {"accentColor", accent},
            {"iconColor", accent}};
}

// Prepare one layout and palette document with the original managed artwork references.
QJsonObject HomeLayout::quickSetupSnapshot(const QString& id, const QVariantMap& colors) const
{
    QJsonObject snapshot;
    if (id.startsWith("layout-"))
    {
        const auto catalog = quickBuildCatalog(m_defaultPath);
        for (const auto& value : catalog.value("layouts").toArray())
        {
            const auto entry = value.toObject();
            if (entry.value("id").toString() == id)
            {
                auto layout = entry.value("layout").toObject();
                // An explicit empty page list opts out of the shared starter library.
                if (!layout.contains("pages"))
                    layout["pages"] = catalog.value("pages");
                layout["rootPage"] = QJsonObject{{"name", tr("Home")}, {"visible", true}, {"position", 0}};
                snapshot = {{"schemaVersion", 1}, {"name", entry.value("name")},
                            {"layout", layout}, {"assets", QJsonObject{}}};
            }
        }
    }
    else if (id.startsWith("builtin-"))
        snapshot = skinSnapshot(id);
    if (!isValidSkin(snapshot) || !snapshot.value("assets").toObject().isEmpty())
        return {};
    auto document = snapshot.value("layout").toObject();
    auto theme = document.value("theme").toObject();
    const auto palette = quickSetupTheme(colors);
    for (auto color = palette.cbegin(); color != palette.cend(); ++color)
        theme.insert(color.key(), QJsonValue::fromVariant(color.value()));
    document["theme"] = theme;
    snapshot["layout"] = document;
    return snapshot;
}

// Preview the palette on a scratch model even when the selected base is already active.
QObject* HomeLayout::openQuickSetupPreview(const QString& id, const QVariantMap& colors)
{
    closeSkinPreview();
    return createSkinPreview(quickSetupSnapshot(id, colors));
}

// Combine the structural document with a named appearance and its managed artwork.
QJsonObject HomeLayout::skinPairSnapshot(const QString& layoutId, const QString& themeId) const
{
    const auto layouts = skinLayoutChoices();
    const auto themes = skinThemeChoices();
    const auto matchesId = [](const QVariant& entry, const QString& id) {
        return entry.toMap().value("id").toString() == id;
    };
    const auto layoutChoice = std::find_if(layouts.cbegin(), layouts.cend(),
                                          [&](const auto& entry) { return matchesId(entry, layoutId); });
    if (layoutChoice == layouts.cend())
        return {};
    const auto theme = std::find_if(themes.cbegin(), themes.cend(),
                                   [&](const auto& entry) { return matchesId(entry, themeId); });
    if (theme == themes.cend())
        return {};

    auto snapshot = layoutId.startsWith("builtin-") ? skinSnapshot(layoutId) : quickSetupSnapshot(layoutId, {});
    if (!isValidSkin(snapshot))
        return {};
    auto document = snapshot.value("layout").toObject();
    document.remove("theme");
    auto layoutAssets = snapshot.value("assets").toObject();
    if (themeId.startsWith("builtin-"))
    {
        const auto appearance = layoutId == themeId ? snapshot : skinSnapshot(themeId);
        if (!isValidSkin(appearance))
            return {};
        const auto appearanceDocument = appearance.value("layout").toObject();
        auto resolvedTheme = appearanceDocument.value("theme");
        if (layoutId != themeId)
        {
            const auto appearanceAssets = appearance.value("assets").toObject();
            const auto importArtwork = [&](const QString& path) -> QString {
                const auto asset = appearanceAssets.value(path);
                if (asset.isUndefined())
                    return path;
                auto target = path;
                if (layoutAssets.contains(path) && layoutAssets.value(path) != asset)
                    target = QStringLiteral("artwork/theme-%1.%2")
                        .arg(QString::fromLatin1(QCryptographicHash::hash(
                                 asset.toString().toLatin1(), QCryptographicHash::Sha256).toHex()),
                             QFileInfo(path).suffix());
                layoutAssets.insert(target, asset);
                return target;
            };
            resolvedTheme = artwork(resolvedTheme, importArtwork);
            auto composition = document.value("composition").toObject();
            const auto wallpaper = appearanceDocument.value("composition").toObject().value("wallpaper").toString();
            if (wallpaper.isEmpty())
                composition.remove("wallpaper");
            else
                composition.insert("wallpaper", importArtwork(wallpaper));
            if (document.contains("composition") || !composition.isEmpty())
                document.insert("composition", composition);
        }
        if (!resolvedTheme.isUndefined())
            document.insert("theme", resolvedTheme);
    }
    else
    {
        // Named swatches use the same live role links as a custom palette.
        const auto colors = theme->toMap().value("colors").toMap();
        QJsonObject palette;
        for (auto it = colors.cbegin(); it != colors.cend(); ++it)
            palette.insert(it.key(), QColor(it.value().toString()).name());
        if (!palette.contains("highlight"))
            palette.insert("highlight", palette.value("accent"));
        document.insert("theme", QJsonObject{{"colorTheme", QJsonObject{{"schemaVersion", 1}, {"colors", palette}}}});
        if (document.contains("composition"))
        {
            auto composition = document.value("composition").toObject();
            composition.remove("wallpaper");
            document.insert("composition", composition);
        }
    }

    snapshot.insert("layout", document);
    snapshot.insert("assets", layoutAssets);
    snapshot.insert("pair", QJsonObject{{"layoutId", layoutId}, {"themeId", themeId}});
    if (layoutId != themeId)
        snapshot.insert("name", tr("%1 · %2").arg(layoutChoice->toMap().value("name").toString(),
                                                   theme->toMap().value("name").toString()).left(80));
    return snapshot;
}

// Recolor only the shared theme. Component overrides, page placement and managed assets stay intact.
QJsonObject HomeLayout::studioPairSnapshot(const QString& layoutId, const QString& themeId,
                                           const QVariantMap& colors) const
{
    auto snapshot = skinPairSnapshot(layoutId, themeId);
    if (snapshot.isEmpty() || colors.isEmpty())
        return snapshot;
    const QStringList roles{"background", "cards", "text", "accent", "highlight"};
    if (colors.size() != roles.size())
        return {};
    for (const auto& key : roles)
    {
        const QColor color(colors.value(key).toString());
        if (!color.isValid() || color.alpha() != 255)
            return {};
    }
    auto layout = snapshot.value("layout").toObject();
    auto theme = layout.value("theme").toObject();
    // Leave supporting roles linked so later Studio swatch edits still propagate.
    for (const auto& keys : ThemeColors::roles())
        for (const auto& key : keys)
            theme.remove(key);
    theme.insert("colorTheme", QJsonObject{{"schemaVersion", 1}, {"colors", QJsonObject::fromVariantMap(colors)}});
    layout.insert("theme", theme);
    snapshot.insert("layout", layout);
    return isValidSkin(snapshot) ? snapshot : QJsonObject{};
}

// Discard the previous scratch model before showing a new combination.
QObject* HomeLayout::previewStudioPair(const QString& layoutId, const QString& themeId, const QVariantMap& colors)
{
    closeSkinPreview();
    return createSkinPreview(studioPairSnapshot(layoutId, themeId, colors));
}

// Save an editable copy so even an unchanged built-in pairing can be undone.
bool HomeLayout::applyStudioPair(const QString& layoutId, const QString& themeId, const QVariantMap& colors)
{
    if (m_owner || !ProfileManager::allows("edit"))
    {
        setError(tr("Editing skins is restricted for this profile."));
        return false;
    }
    const auto snapshot = studioPairSnapshot(layoutId, themeId, colors);
    if (!isValidSkin(snapshot))
    {
        setError(tr("Choose a valid layout and opaque palette before applying."));
        return false;
    }
    return saveAndActivateSkinPair(snapshot);
}

// Render the exact pair that Apply will use while keeping the current profile untouched.
QObject* HomeLayout::previewSkinPair(const QString& layoutId, const QString& themeId)
{
    closeSkinPreview();
    return createSkinPreview(skinPairSnapshot(layoutId, themeId));
}

// Remove imagery from a disposable setup model while retaining the original pairing for Apply.
QObject* HomeLayout::previewSetupSkinPair(const QString& layoutId, const QString& themeId)
{
    return previewSetupColors(layoutId, themeId, {});
}

// Strip artwork after resolving shared colors so setup previews the same palette that will be saved.
QObject* HomeLayout::previewSetupColors(const QString& layoutId, const QString& themeId, const QVariantMap& colors)
{
    closeSkinPreview();
    auto snapshot = studioPairSnapshot(layoutId, themeId, colors);
    if (snapshot.isEmpty())
        return createSkinPreview(snapshot);
    const auto source = snapshot.value("layout");
    auto document = withoutPreviewArtwork(source).toObject();
    const auto originalComponents = source.toObject().value("components").toArray();
    auto components = document.value("components").toArray();
    const auto labels = setupPreviewMedia();
    for (qsizetype index = 0, sample = 0; index < components.size() && !labels.isEmpty(); ++index)
    {
        if (originalComponents.at(index).toObject().value("customLogo").toString().isEmpty())
            continue;
        auto component = components.at(index).toObject();
        component.insert("name", labels.at(sample++ % labels.size()).toMap().value("title").toString());
        auto appearance = component.value("presentation").toObject();
        appearance.remove("label");
        appearance.remove("imageCrop");
        component.insert("presentation", appearance);
        components[index] = component;
    }
    if (document.contains("components"))
        document.insert("components", components);
    snapshot.insert("layout", document);
    snapshot.insert("assets", QJsonObject{});
    return createSkinPreview(snapshot);
}

// Save a new pair through the existing skin activation transaction and retain Undo.
bool HomeLayout::saveAndActivateSkinPair(const QJsonObject& snapshot)
{
    const auto previousSkin = m_activeSkinId;
    const auto newId = "user-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto path = QDir(skinDirectory()).filePath(newId + ".json");
    if (!QDir().mkpath(skinDirectory()) || !writeObject(path, snapshot))
    {
        setError(tr("The new skin could not be saved."));
        return false;
    }
    if (!activateSkin(newId))
    {
        QFile::remove(path);
        return false;
    }
    m_quickBuildPreviousSkin = previousSkin;
    m_quickSetupUndo.clear();
    closeSkinPreview();
    emit skinsChanged();
    return true;
}

// Reuse built-in identity for its original pair and save other combinations as editable skins.
bool HomeLayout::applySkinPair(const QString& layoutId, const QString& themeId)
{
    if (m_owner || !ProfileManager::allows("edit"))
    {
        setError(tr("Editing skins is restricted for this profile."));
        return false;
    }
    const auto snapshot = skinPairSnapshot(layoutId, themeId);
    if (!isValidSkin(snapshot))
    {
        setError(tr("This layout and theme could not be combined."));
        return false;
    }
    if (layoutId == themeId)
        return activateSkin(layoutId);
    return saveAndActivateSkinPair(snapshot);
}

// Publish the starter and palette as one layout write so Back is draft-only
// and Apply cannot leave a profile with only half of the selected setup.
bool
HomeLayout::applyQuickSetup(const QString& id, const QVariantMap& colors)
{
    if (m_owner || !ProfileManager::allows("edit"))
    {
        setError(tr("Quick setup is unavailable for this profile."));
        return false;
    }
    const auto snapshot = quickSetupSnapshot(id, colors);
    if (!isValidSkin(snapshot))
    {
        setError(tr("This quick-setup layout is unavailable."));
        return false;
    }
    if (id.startsWith("layout-"))
        return saveAndActivateSkinPair(snapshot);
    m_quickBuildPreviousSkin.clear();
    const auto previous = documentData();
    const auto document = snapshot.value("layout").toObject();
    const bool applied = applyStudioDraft(QJsonDocument(document).toJson());
    if (applied)
        m_quickSetupUndo = previous;
    else
        m_quickSetupUndo.clear();
    closeSkinPreview();
    return applied;
}

// Keep exactly one reversible setup transaction. Undo writes the retained
// document through the normal atomic Studio pipeline rather than swapping files.
bool
HomeLayout::undoQuickSetup()
{
    if (!m_quickBuildPreviousSkin.isEmpty())
    {
        if (!activateSkin(m_quickBuildPreviousSkin))
            return false;
        m_quickBuildPreviousSkin.clear();
        return true;
    }
    if (m_quickSetupUndo.isEmpty())
    {
        setError(tr("There is no quick-setup change to undo."));
        return false;
    }
    const auto previous = m_quickSetupUndo;
    if (!applyStudioDraft(previous))
        return false;
    m_quickSetupUndo.clear();
    return true;
}

bool
HomeLayout::applySkin(const QString& id)
{
    const auto skin = skinSnapshot(id);
    if (!isValidSkin(skin))
    {
        setError(tr("This skin is missing, invalid, or has an unsupported page policy."));
        return false;
    }
    return applySkinDocument(skin["layout"].toObject(), skin["assets"].toObject(), skin["pagePolicy"] == "add-missing");
}

bool
HomeLayout::isValidSkin(const QJsonObject& skin)
{
    return skin["schemaVersion"].toDouble(-1) == 1 && skin["layout"].isObject() && skin["assets"].isObject() &&
           (!skin.contains("pagePolicy") || skin["pagePolicy"] == "add-missing");
}
QVariantList
HomeLayout::skinPageUpdates(const QString& id) const
{
    if (m_owner || (id != "builtin-pastel" && id != "builtin-lounge"))
        return {};
    const auto relative = "skins/" + id.mid(8) + ".json";
    auto skin = readObject(QDir(QFileInfo(m_defaultPath).absolutePath()).filePath(relative));
    if (skin.isEmpty())
        skin = readObject(":/config/" + relative);
    const auto recipes = skin["pageUpdates"].toArray();
    if (skin["schemaVersion"].toInt() != 1 || recipes.size() > MaxPages)
        return {};
    const auto document = QJsonDocument::fromJson(committedDocument()).object();
    auto home = document;
    if (!m_homePageId.isEmpty())
        for (const auto& entry : document["pages"].toArray())
            if (entry.toObject()["id"] == m_homePageId)
                home = entry.toObject()["layout"].toObject();
    return buildSkinPageUpdateResults(skin, recipes, home["components"].toArray());
}

bool
HomeLayout::validateSkinPageUpdateRecipe(const QJsonObject& recipe) const
{
    const auto componentId = recipe["componentId"].toString();
    const auto pageId = recipe["targetPageId"].toString();
    return recipe.size() == 3 && ComponentSchema::safeId(componentId) &&
           ComponentSchema::safeId(pageId);
}

QJsonObject
HomeLayout::findSkinPageLayout(const QJsonObject& skin, const QString& pageId) const
{
    for (const auto& entry : skin["layout"].toObject()["pages"].toArray())
        if (entry.toObject()["id"] == pageId)
            return entry.toObject();
    return QJsonObject();
}

bool
HomeLayout::validateSkinPageArtwork(const QJsonObject& target) const
{
    bool hasArtwork = false;
    artwork(target,
            [&](const QString& path)
            {
                hasArtwork = true;
                return path;
            });
    return hasArtwork;
}

QVariantList
HomeLayout::buildSkinPageUpdateResults(const QJsonObject& skin, const QJsonArray& recipes,
                                       const QJsonArray& homeComponents) const
{
    QVariantList result;
    for (const auto& value : recipes)
    {
        const auto recipe = value.toObject();
        if (!validateSkinPageUpdateRecipe(recipe))
            return {};
        const auto componentId = recipe["componentId"].toString();
        const auto pageId = recipe["targetPageId"].toString();
        QJsonObject target = findSkinPageLayout(skin, pageId);
        if (target.isEmpty())
            return {};
        if (validateSkinPageArtwork(target))
            return {};
        QString actionError;
        const auto fromAction = ComponentSchema::action(recipe["fromAction"].toObject().toVariantMap(), &actionError);
        if (!actionError.isEmpty() || fromAction.isEmpty())
            return {};
        for (const auto& entry : homeComponents)
        {
            const auto component = entry.toObject();
            if (component["id"] != componentId)
                continue;
            const auto compAction = component.contains("actions") && component["actions"].isArray() &&
                                                !component["actions"].toArray().isEmpty()
                                        ? component["actions"].toArray().first().toObject().toVariantMap()
                                        : component["action"].toObject().toVariantMap();
            if (compAction != fromAction)
                continue;
            result.append(QVariantMap{{"componentId", componentId},
                                      {"name", component["name"].toString()},
                                      {"pageId", pageId},
                                      {"page", target.toVariantMap()}});
        }
    }
    return result;
}
bool
HomeLayout::applySkinPageUpdates(const QString& id)
{
    const auto updates = skinPageUpdates(id);
    if (updates.isEmpty())
    {
        setError(tr("No unchanged starter links need updating."));
        return false;
    }
    auto document = QJsonDocument::fromJson(committedDocument()).object();
    auto pages = document["pages"].toArray();
    auto home = document;
    int homeIndex = -1;
    if (!m_homePageId.isEmpty())
        for (int i = 0; i < pages.size(); ++i)
            if (pages[i].toObject()["id"] == m_homePageId)
            {
                homeIndex = i;
                home = pages[i].toObject()["layout"].toObject();
            }
    auto components = home["components"].toArray();
    for (const auto& value : updates)
    {
        const auto update = value.toMap();
        const auto pageId = update["pageId"].toString();
        bool exists = false;
        for (const auto& page : pages)
            if (page.toObject()["id"] == pageId)
                exists = true;
        if (!exists)
            pages.append(QJsonObject::fromVariantMap(update["page"].toMap()));
        for (int i = 0; i < components.size(); ++i)
            if (components[i].toObject()["id"].toString() == update["componentId"].toString())
            {
                auto component = components[i].toObject();
                component["action"] = QJsonObject{{"type", "open-page"}, {"pageId", pageId}};
                if (component["componentType"].toString() != "button")
                    component["source"] =
                        QJsonObject{{"schemaVersion", 1}, {"kind", "page"}, {"provider", "shell"}, {"id", pageId}};
                components[i] = component;
            }
    }
    home["components"] = components;
    if (homeIndex >= 0)
    {
        auto entry = pages[homeIndex].toObject();
        entry["layout"] = home;
        pages[homeIndex] = entry;
    }
    else
        document["components"] = components;
    document["pages"] = pages;
    return applyStudioDraft(QJsonDocument(document).toJson(), m_focusOrigin);
}
bool
HomeLayout::renameSkin(const QString& id, const QString& name)
{
    if (!id.startsWith("user-") || !ComponentSchema::safeId(id) || !validName(name))
    {
        setError(tr("Choose a saved skin and a name of 1–80 characters."));
        return false;
    }
    const auto path = QDir(skinDirectory()).filePath(id + ".json");
    auto skin = readObject(path);
    if (skin.isEmpty())
    {
        setError(tr("Skin not found."));
        return false;
    }
    skin["name"] = name.trimmed();
    if (!writeObject(path, skin))
    {
        setError(tr("Unable to rename skin."));
        return false;
    }
    setError({});
    emit skinsChanged();
    return true;
}
// Remove inactive skins from this profile without changing shared packaged assets.
bool
HomeLayout::deleteSkin(const QString& id)
{
    if (id == m_activeSkinId)
    {
        setError(tr("Active skins cannot be deleted. Switch to another skin first."));
        return false;
    }
    const auto available = skins();
    const auto entry = std::find_if(available.cbegin(), available.cend(), [&](const QVariant& skin) {
        return skin.toMap()["id"] == id;
    });
    if (m_owner || !ProfileManager::allows("edit") || !ComponentSchema::safeId(id) || entry == available.cend())
    {
        setError(tr("This skin cannot be deleted in the current profile."));
        return false;
    }
    const QDir directory(skinDirectory());
    const bool removed = entry->toMap()["builtIn"].toBool()
        ? QDir().mkpath(directory.path()) && writeObject(directory.filePath(id + ".deleted"), {{"schemaVersion", 1}})
        : QFile::remove(directory.filePath(id + ".json"));
    if (!removed)
    {
        setError(tr("Unable to delete this skin."));
        return false;
    }
    setError({});
    emit skinsChanged();
    return true;
}
