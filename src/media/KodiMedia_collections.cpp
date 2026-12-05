#include "KodiMedia.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include "settings/ProfileManager.h"

// Read the selected playlist before editing so the existing rules are preserved in the draft.
void KodiMedia::loadSmartPlaylist(const QString& name)
{
    if (m_busy || m_playbackActive || !validPlaylistName(name))
        return;
    m_smartPlaylist.clear();
    m_smartPlaylistRevision.clear();
    m_smartPlaylistName = name;
    ++m_generation;
    m_busy = true;
    m_stage = 25;
    m_playlistStatus = "Loading playlist rules…";
    emit changed();
    request("Isolde.PreviewPlaylistRule", {{"name", name}, {"load", true}});
}

// Publish the validated draft as a native Kodi filter only after the viewer confirms Save.
void KodiMedia::saveLibraryNode(const QVariantMap& draft)
{
    if (m_busy || m_playbackActive || m_retired)
        return;
    if (!ProfileManager::allows("edit"))
    {
        m_playlistStatus = tr("Library node editing is restricted in this profile.");
        emit changed();
        return;
    }
    ++m_generation;
    m_busy = true;
    m_stage = 56;
    m_playlistStatus = tr("Saving the library node in Kodi…");
    emit changed();
    request("Isolde.CreateLibraryNode", {{"draft", QJsonObject::fromVariantMap(draft)}});
}

// Read a bounded preview from Kodi without writing a playlist file.
void KodiMedia::previewSmartPlaylist(const QVariantMap& draft)
{
    if (m_busy || m_playbackActive)
        return;
    ++m_generation;
    m_busy = true;
    m_stage = 17;
    m_playlistPreview.clear();
    m_playlistPreviewReady = false;
    m_playlistRuleName.clear();
    m_playlistRuleRevision.clear();
    m_playlistStatus = "Previewing the first 50 matching Kodi items…";
    emit changed();
    request("Isolde.PreviewPlaylistRule", {{"draft", QJsonObject::fromVariantMap(draft)}});
}

// Keep the existing file identity on edits so shelves continue following the playlist.
void KodiMedia::saveSmartPlaylist(const QString& name, const QVariantMap& draft)
{
    if (m_busy || m_playbackActive)
        return;
    if (!ProfileManager::allows("edit"))
    {
        m_playlistStatus = "Smart playlist editing is restricted in this profile.";
        emit changed();
        return;
    }
    if (!name.isEmpty() && (m_smartPlaylistName != name || m_smartPlaylistRevision.size() != 64))
    {
        m_playlistStatus = "Reload this playlist before saving.";
        emit changed();
        return;
    }
    ++m_generation;
    m_busy = true;
    m_stage = name.isEmpty() ? 9 : 26;
    m_playlistStatus = "Saving smart playlist…";
    emit changed();
    const auto data = QJsonObject::fromVariantMap(draft);
    if (name.isEmpty())
        request("Isolde.CreatePlaylist", {{"draft", data}});
    else
        request("Isolde.EditPlaylist", {{"name", name}, {"draft", data}, {"revision", m_smartPlaylistRevision}});
}

void
KodiMedia::savePlaylist(const QString& name)
{
    if (m_busy || m_playbackActive || !QStringList{"movies", "shows"}.contains(m_mediaKind) ||
        !QStringList{"all", "recent", "continue", "watched", "search", "tag", "genre"}.contains(m_viewKind) ||
        name.trimmed().isEmpty() || name.trimmed().size() > 80)
    {
        m_playlistStatus = "Choose a movie/show library view and a playlist name of 1–80 characters, then retry.";
        emit changed();
        return;
    }
    ++m_generation;
    m_busy = true;
    m_stage = 9;
    m_playlistStatus = "Saving playlist in this Kodi profile…";
    emit changed();
    request("Isolde.CreatePlaylist",
            {{"name", name.trimmed()}, {"kind", m_mediaKind}, {"view", m_viewKind}, {"value", m_viewValue}});
}
void
KodiMedia::renamePlaylist(const QString& name, const QString& newName)
{
    if (!canRenamePlaylist(name, newName))
    {
        m_playlistStatus = "Cannot rename this playlist. Choose a valid name and retry.";
        emit changed();
        return;
    }
    ++m_generation;
    m_busy = true;
    m_stage = 10;
    m_playlistStatus = "Renaming Kodi playlist…";
    emit changed();
    request("Isolde.RenamePlaylist", {{"name", name.trimmed()}, {"newName", newName.trimmed()}});
}

// Rename the displayed playlist title without invalidating shelves bound to its filename.
void
KodiMedia::renamePlaylistTitle(const QString& name, const QString& title)
{
    const auto trimmed = title.trimmed();
    if (m_busy || m_playbackActive || !ProfileManager::allows("edit") || !validPlaylistName(name) ||
        (!name.endsWith(".xsp", Qt::CaseInsensitive) && !name.endsWith(".m3u8", Qt::CaseInsensitive)) ||
        trimmed.isEmpty() || trimmed.size() > 80)
    {
        m_playlistStatus = "Choose a managed playlist and a title of 1–80 characters.";
        emit changed();
        return;
    }
    ++m_generation;
    m_busy = true;
    m_stage = 10;
    m_playlistStatus = "Renaming Kodi playlist…";
    emit changed();
    request("Isolde.RenamePlaylist", {{"name", name}, {"title", trimmed}});
}

bool
KodiMedia::canRenamePlaylist(const QString& name, const QString& newName) const
{
    return !m_busy && !m_playbackActive && validPlaylistName(name) && validPlaylistName(newName) && name != newName;
}
void
KodiMedia::deletePlaylist(const QString& name)
{
    if (!canDeletePlaylist(name))
    {
        m_playlistStatus = "Cannot delete this playlist. Choose a valid playlist and retry.";
        emit changed();
        return;
    }
    ++m_generation;
    m_busy = true;
    m_stage = 11;
    m_playlistStatus = "Deleting Kodi playlist…";
    emit changed();
    request("Isolde.DeletePlaylist", {{"name", name.trimmed()}});
}

bool
KodiMedia::canDeletePlaylist(const QString& name) const
{
    return !m_busy && !m_playbackActive && validPlaylistName(name);
}
// Validate a complete permutation before writing against the loaded Kodi revision.
void
KodiMedia::reorderPlaylist(const QString& name, const QVariantList& order)
{
    m_playlistOrderSaved = false;
    if (m_busy || m_playbackActive || !validPlaylistName(name) || order.isEmpty() || order.size() != m_playlistMembers.size() ||
        name != m_playlistOrderName || m_playlistRevision.size() != 64)
    {
        m_playlistStatus = "Cannot reorder this playlist. Choose a valid playlist and order, then retry.";
        emit changed();
        return;
    }
    QJsonArray ints;
    QSet<int> seen;
    for (const auto& value : order)
    {
        const QJsonValue index = QJsonValue::fromVariant(value);
        const int position = index.toInt(-1);
        if (position < 0 || position >= order.size() || seen.contains(position))
        {
            m_playlistStatus = "Playlist order must include every member exactly once.";
            emit changed();
            return;
        }
        ints.append(position);
        seen.insert(position);
    }
    ++m_generation;
    m_busy = true;
    m_stage = 12;
    m_playlistStatus = "Reordering Kodi playlist…";
    emit changed();
    request("Isolde.ReorderPlaylist", {{"name", name.trimmed()}, {"order", ints}, {"revision", m_playlistRevision}});
}
void
KodiMedia::sortPlaylist(const QString& name, const QString& sort, const QString& direction)
{
    if (m_busy || m_playbackActive || !validPlaylistName(name))
        return;
    ++m_generation;
    m_busy = true;
    m_stage = 19;
    m_playlistStatus = "Saving smart-playlist order…";
    emit changed();
    request("Isolde.SortPlaylist", {{"name", name}, {"sort", sort}, {"direction", direction}});
}
void
KodiMedia::editPlaylist(const QString& name, const QString& view, const QString& value)
{
    if (m_busy || m_playbackActive || !validPlaylistName(name))
        return;
    if (!m_playlistPreviewReady || name != m_playlistRuleName || view != m_playlistRuleView ||
        value != m_playlistRuleValue || m_playlistRuleRevision.size() != 64)
    {
        m_playlistStatus = "Preview this rule before saving.";
        emit changed();
        return;
    }
    ++m_generation;
    m_busy = true;
    m_stage = 16;
    m_playlistStatus = "Saving playlist rule…";
    emit changed();
    request("Isolde.EditPlaylist",
            {{"name", name}, {"view", view}, {"value", value}, {"revision", m_playlistRuleRevision}});
}
void
KodiMedia::previewPlaylist(const QString& name, const QString& view, const QString& value)
{
    if (m_busy || m_playbackActive || !validPlaylistName(name))
        return;
    m_playlistRuleName = name;
    m_playlistRuleView = view;
    m_playlistRuleValue = value;
    m_playlistRuleRevision.clear();
    ++m_generation;
    m_busy = true;
    m_stage = 17;
    m_playlistPreview.clear();
    m_playlistPreviewReady = false;
    m_playlistStatus = "Previewing the first 50 matching Kodi items…";
    emit changed();
    request("Isolde.PreviewPlaylistRule", {{"name", name}, {"view", view}, {"value", value}});
}
void
KodiMedia::loadPlaylistMembers(const QString& name)
{
    if (!canLoadPlaylistMembers(name))
        return;
    ++m_generation;
    m_busy = true;
    m_stage = 18;
    m_playlistOrderName = name;
    m_playlistRevision.clear();
    m_playlistMembers.clear();
    m_playlistStatus = "Loading playlist members…";
    emit changed();
    request("Isolde.GetPlaylistOrder", {{"name", name}});
}

bool
KodiMedia::canLoadPlaylistMembers(const QString& name) const
{
    return !m_busy && !m_playbackActive && validPlaylistName(name);
}
QVariantList
KodiMedia::collections() const
{
    if (m_retired)
        return {};
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, "Isolde", "Collections");
    const auto doc = QJsonDocument::fromJson(settings.value("profiles/" + m_profile + "/v1").toByteArray());
    QVariantList result;
    QSet<QString> ids, names;
    static const QRegularExpression safeId("^[A-Za-z0-9_-]{1,80}$");
    for (const auto& entry : doc.array())
    {
        if (result.size() >= 64)
            break;
        const auto object = entry.toObject();
        const auto id = object.value("id").toString();
        const auto name = object.value("name").toString().trimmed();
        const auto kind = object.value("kind").toString();
        const auto media = object.value("media").toString("movies");
        const auto value = object.value("value").toString().trimmed();
        const bool manual = kind == "manual";
        QVariantList members;
        QSet<int> memberIds;
        bool validMembers = true;
        if (manual && !object.value("members").isArray())
            validMembers = false;
        for (const auto& member : object.value("members").toArray())
        {
            const double memberId = member.toDouble(-1);
            if (!member.isDouble() || !std::isfinite(memberId) || memberId < 1 || memberId > 2147483647 ||
                std::floor(memberId) != memberId || memberIds.contains(static_cast<int>(memberId)) ||
                members.size() >= 256)
            {
                validMembers = false;
                break;
            }
            memberIds.insert(static_cast<int>(memberId));
            members.append(static_cast<int>(memberId));
        }
        if (!safeId.match(id).hasMatch() || ids.contains(id) || name.isEmpty() || name.size() > 80 ||
            names.contains(name.toCaseFolded()) || (!manual && !QStringList{"search", "tag", "genre"}.contains(kind)) ||
            !QStringList{"movies", "shows"}.contains(media) || (!manual && (value.isEmpty() || value.size() > 160)) ||
            (manual && !value.isEmpty()) || !validMembers)
            continue;
        ids.insert(id);
        names.insert(name.toCaseFolded());
        result.append(QVariantMap{{"id", id},
                                  {"name", name},
                                  {"kind", kind},
                                  {"media", media},
                                  {"value", value},
                                  {"members", members},
                                  {"home", object.value("home").toBool(false)},
                                  {"count", qBound(1, object.value("count").toInt(6), 12)}});
    }
    return result;
}
bool
KodiMedia::storeCollections(const QVariantList& entries)
{
    if (m_retired)
        return false;
    QSettings settings(QSettings::defaultFormat(), QSettings::UserScope, "Isolde", "Collections");
    settings.setValue("profiles/" + m_profile + "/v1",
                      QJsonDocument(QJsonArray::fromVariantList(entries)).toJson(QJsonDocument::Compact));
    settings.sync();
    m_collectionStatus = settings.status() == QSettings::NoError
                             ? "Collection saved. Kodi and media files are unchanged."
                             : "Could not save collections.";
    emit changed();
    if (settings.status() == QSettings::NoError)
        emit collectionsChanged();
    return settings.status() == QSettings::NoError;
}
void
KodiMedia::configureShelf(const QString& id, bool pinned, int count)
{
    if (count < 1 || count > 12)
        return;
    auto entries = collections();
    int pins = 0;
    for (const auto& entry : entries)
        if (entry.toMap().value("home").toBool() && entry.toMap().value("id") != id)
            ++pins;
    if (pinned && pins >= 8)
    {
        m_collectionStatus = "Up to eight Home shelves are supported.";
        emit changed();
        return;
    }
    for (auto& entry : entries)
    {
        auto map = entry.toMap();
        if (map.value("id") == id)
        {
            map["home"] = pinned;
            map["count"] = count;
            entry = map;
            storeCollections(entries);
            return;
        }
    }
}
void
KodiMedia::moveCollection(const QString& id, int offset)
{
    if (offset != -1 && offset != 1)
        return;
    auto entries = collections();
    for (qsizetype i = 0; i < entries.size(); ++i)
        if (entries[i].toMap().value("id") == id)
        {
            const auto target = i + offset;
            if (target < 0 || target >= entries.size())
                return;
            entries.move(i, target);
            storeCollections(entries);
            return;
        }
}
void
KodiMedia::playCollectionMovie(const QString& id, int movieId)
{
    if (!canPlayCollectionMovie(id, movieId))
        return;
    for (const auto& entry : collections())
    {
        if (entry.toMap().value("id") == id && entry.toMap().value("media", "movies").toString() == "movies")
        {
            openCollection(id);
            if (m_busy)
                m_pendingMovie = movieId;
            return;
        }
    }
}

bool
KodiMedia::canPlayCollectionMovie(const QString& id, int movieId)
{
    Q_UNUSED(id);
    return movieId >= 1 && !m_playbackActive && !(m_busy && m_stage != 0 && m_stage != 1);
}
void
KodiMedia::openCollectionShow(const QString& id, int tvShowId)
{
    if (tvShowId < 1 || !canNavigate())
        return;
    bool isShowCollection = false;
    for (const auto& entry : collections())
    {
        const auto definition = entry.toMap();
        if (definition.value("id") == id && definition.value("media", "movies").toString() == "shows")
        {
            isShowCollection = true;
            break;
        }
    }
    if (!isShowCollection)
        return;
    openCollection(id);
    if (m_busy)
        m_pendingShow = tvShowId;
}
void
KodiMedia::saveCollection(const QString& name)
{
    auto entries = collections();
    const auto clean = name.trimmed();
    if (!QStringList{"movies", "shows"}.contains(m_mediaKind) || clean.isEmpty() || clean.size() > 80 ||
        entries.size() >= 64 || !QStringList{"search", "tag", "genre"}.contains(m_viewKind))
    {
        m_collectionStatus =
            "Choose a Movies or Shows title, tag or genre view and a name of 1–80 characters. Maximum 64 collections.";
        emit changed();
        return;
    }
    for (const auto& entry : entries)
        if (entry.toMap().value("name").toString().compare(clean, Qt::CaseInsensitive) == 0)
        {
            m_collectionStatus = "A collection already has that name.";
            emit changed();
            return;
        }
    entries.append(QVariantMap{{"id", QUuid::createUuid().toString(QUuid::WithoutBraces)},
                               {"name", clean},
                               {"kind", m_viewKind},
                               {"media", m_mediaKind},
                               {"value", m_viewValue}});
    storeCollections(entries);
}
void
KodiMedia::createManualMovieCollection(const QString& name, int movieId)
{
    createManualCollection(name, "movie", movieId);
}
void
KodiMedia::createManualCollection(const QString& name, const QString& mediaType, int itemId)
{
    const auto clean = name.trimmed();
    auto entries = collections();
    bool listed = false;
    const QString expectedKind = mediaType == "movie" ? "movies" : mediaType == "tvshow" ? "shows" : "";
    const auto identity = mediaType == "movie" ? "movieid" : "tvshowid";
    for (const auto& item : m_movies)
        listed |= item.toMap().value(identity).toInt() == itemId;
    if (itemId < 1 || expectedKind.isEmpty() || m_mediaKind != expectedKind || !listed || clean.isEmpty() ||
        clean.size() > 80 || entries.size() >= 64)
    {
        m_collectionStatus =
            "Choose a listed movie or TV show and a collection name of 1–80 characters. Maximum 64 collections.";
        emit changed();
        return;
    }
    for (const auto& entry : entries)
        if (entry.toMap().value("name").toString().compare(clean, Qt::CaseInsensitive) == 0)
        {
            m_collectionStatus = "A collection already has that name.";
            emit changed();
            return;
        }
    entries.append(QVariantMap{{"id", QUuid::createUuid().toString(QUuid::WithoutBraces)},
                               {"name", clean},
                               {"kind", "manual"},
                               {"media", expectedKind},
                               {"value", QString()},
                               {"members", QVariantList{itemId}}});
    storeCollections(entries);
}
void
KodiMedia::addMovieToCollection(const QString& collectionId, int movieId)
{
    addManualCollectionMember(collectionId, "movie", movieId);
}
void
KodiMedia::addManualCollectionMember(const QString& collectionId, const QString& mediaType, int itemId)
{
    const QString expectedKind = mediaType == "movie" ? "movies" : mediaType == "tvshow" ? "shows" : "";
    const auto identity = mediaType == "movie" ? "movieid" : "tvshowid";
    if (itemId < 1 || expectedKind.isEmpty() || m_mediaKind != expectedKind)
        return;
    bool listed = false;
    for (const auto& item : m_movies)
        listed |= item.toMap().value(identity).toInt() == itemId;
    if (!listed)
    {
        m_collectionStatus = "Choose an item from the current Kodi results first.";
        emit changed();
        return;
    }
    auto entries = collections();
    for (auto& entry : entries)
    {
        auto map = entry.toMap();
        if (map.value("id") != collectionId || map.value("kind") != "manual" || map.value("media") != expectedKind)
            continue;
        auto members = map.value("members").toList();
        for (const auto& member : members)
            if (member.toInt() == itemId)
            {
                m_collectionStatus = "This item is already in the collection.";
                emit changed();
                return;
            }
        if (members.size() >= 256)
        {
            m_collectionStatus = "Manual collections can contain up to 256 items.";
            emit changed();
            return;
        }
        members.append(itemId);
        map["members"] = members;
        entry = map;
        if (storeCollections(entries) && m_viewKind == "manual" && m_viewValue == map.value("name"))
            openCollection(collectionId);
        return;
    }
}
void
KodiMedia::removeMovieFromCollection(const QString& collectionId, int movieId)
{
    removeManualCollectionMember(collectionId, movieId);
}
void
KodiMedia::removeManualCollectionMember(const QString& collectionId, int itemId)
{
    auto entries = collections();
    for (auto& entry : entries)
    {
        auto map = entry.toMap();
        if (map.value("id") != collectionId || map.value("kind") != "manual")
            continue;
        auto members = map.value("members").toList();
        for (qsizetype index = 0; index < members.size(); ++index)
            if (members[index].toInt() == itemId)
            {
                members.removeAt(index);
                map["members"] = members;
                entry = map;
                if (storeCollections(entries) && m_viewKind == "manual" && m_viewValue == map.value("name"))
                    openCollection(collectionId);
                return;
            }
    }
}
void
KodiMedia::renameCollection(const QString& id, const QString& name)
{
    auto entries = collections();
    const auto clean = name.trimmed();
    if (clean.isEmpty() || clean.size() > 80)
        return;
    for (const auto& entry : entries)
        if (entry.toMap().value("id") != id &&
            entry.toMap().value("name").toString().compare(clean, Qt::CaseInsensitive) == 0)
        {
            m_collectionStatus = "A collection already has that name.";
            emit changed();
            return;
        }
    for (auto& entry : entries)
    {
        auto map = entry.toMap();
        if (map.value("id") == id)
        {
            map["name"] = clean;
            entry = map;
            storeCollections(entries);
            return;
        }
    }
}
void
KodiMedia::removeCollection(const QString& id)
{
    auto entries = collections();
    for (qsizetype i = 0; i < entries.size(); ++i)
        if (entries[i].toMap().value("id") == id)
        {
            entries.removeAt(i);
            storeCollections(entries);
            return;
        }
}
void
KodiMedia::openCollection(const QString& id)
{
    if (!canNavigate())
        return;
    m_pendingShow = 0;
    for (const auto& entry : collections())
    {
        const auto map = entry.toMap();
        if (map.value("id") == id)
        {
            m_mediaKind = map.value("media", "movies").toString();
            if (!QStringList{"movies", "shows"}.contains(m_mediaKind))
                return;
            m_history.clear();
            m_showId = m_season = -1;
            m_showTitle.clear();
            if (map.value("kind") == "manual")
            {
                m_viewKind = "manual";
                m_viewValue = map.value("name").toString();
                m_manualMembers = map.value("members").toList();
                m_selectedIndex = 0;
                beginRead(0);
                return;
            }
            setView(map.value("kind").toString(), map.value("value").toString());
            return;
        }
    }
}

/** Capture the native audio queue from music views and the native video queue elsewhere. */
void
KodiMedia::saveQueue(const QString& name)
{
    const auto title = name.trimmed();
    if (m_busy || m_playbackActive || !ProfileManager::allows("edit") || title.isEmpty() || title.size() > 80)
        return;
    ++m_generation;
    m_busy = true;
    m_stage = 31;
    const bool audio = QStringList{"songs", "albums", "artists", "musicgenres", "musicplaylists"}.contains(m_mediaKind);
    m_playlistStatus = audio ? tr("Saving Kodi audio queue…") : tr("Saving Kodi video queue…");
    emit changed();
    QJsonObject params{{"name", title}};
    if (audio)
        params.insert("queue", "audio");
    request("Isolde.SaveVideoQueue", params);
}

// Only advertise cross-page playback for a real Kodi query with a bounded remainder.
bool
KodiMedia::canPlayVideoQueryRemainder() const
{
    const int remaining = m_totalMovies - m_pageStart - m_selectedIndex;
    return m_connected && !m_busy && !m_playbackActive && !m_videoPageQuery.isEmpty() &&
           m_mediaKind != "history" && !QStringList{"manual", "playlist"}.contains(m_viewKind) &&
           m_selectedIndex >= 0 && m_selectedIndex < m_movies.size() &&
           remaining > m_movies.size() - m_selectedIndex && remaining <= 256;
}

// Resolve queue entries from the selected row and the current page, preserving Kodi's query order.
bool
KodiMedia::appendCurrentQueue(const QString& kind, int id, bool pageRemainder, bool playPage,
                                  bool queryRemainder, bool playNext)
{
    if (m_retired || m_busy || m_playbackActive || !m_connected || !ProfileManager::allows("edit") ||
        id < 1 || m_selectedIndex < 0 || m_selectedIndex >= m_movies.size())
        return false;
    const auto selected = m_movies[m_selectedIndex].toMap();
    if (selected.value("mediaType").toString() != kind || selected.value("mediaId").toInt() != id)
        return false;
    const bool audio = kind == "song";
    if (audio && (playPage || queryRemainder))
        return false;
    if (playNext && (!audio || pageRemainder))
        return false;
    const auto supportedKinds = audio ? QStringList{"song"} : QStringList{"movie", "episode", "musicvideo"};
    QJsonArray items;
    const auto end = pageRemainder || playPage ? m_movies.size() : qsizetype(m_selectedIndex) + 1;
    for (qsizetype index = m_selectedIndex; index < end; ++index)
    {
        const auto row = m_movies[index].toMap();
        const auto itemKind = row.value("mediaType").toString();
        const auto itemId = row.value("mediaId").toInt();
        if (!supportedKinds.contains(itemKind) || itemId < 1 || items.size() == 50)
            return false;
        items.append(QJsonObject{{"kind", itemKind}, {"id", itemId}});
    }
    if (playPage)
    {
        QJsonObject request{{"items", items}};
        if (queryRemainder)
        {
            if (!canPlayVideoQueryRemainder())
                return false;
            request.insert("method", m_videoPageQuery.value("method"));
            request.insert("query", m_videoPageQuery.value("query"));
            request.insert("start", m_pageStart + m_selectedIndex);
            request.insert("total", m_totalMovies);
        }
        playLibraryItem(kind, id, false, false, request);
        return m_playbackActive;
    }
    ++m_generation;
    m_busy = true;
    m_stage = 55;
    m_playlistStatus = audio ? tr("Adding to the Kodi audio queue…") : tr("Adding to the Kodi video queue…");
    emit changed();
    QJsonObject params{{"items", items}};
    if (audio)
        params.insert("queue", "audio");
    if (playNext)
        params.insert("next", true);
    request("Isolde.AppendVideoQueue", params);
    return true;
}

// Change only the active profile's private chart settings, then reread the selected window.
void
KodiMedia::configureListeningHistory(bool enabled, bool clear)
{
    if (m_retired || m_busy || m_mediaKind != "listeningchart" || !ProfileManager::allows("edit"))
        return;
    ++m_generation;
    m_busy = true;
    m_stage = 57;
    emit changed();
    request("Isolde.ConfigureListeningHistory", clear ? QJsonObject{{"clear", true}} : QJsonObject{{"enabled", enabled}});
}

// Dispatch a one-step queue edit only when the visible page still supplies a revision.
void
KodiMedia::moveAudioQueue(int index, int direction)
{
    if (m_retired || m_busy || m_mediaKind != "audioqueue" || !ProfileManager::allows("edit") ||
        index < 0 || index > 255 || (direction != -1 && direction != 1) || m_audioQueueRevision.size() != 64)
        return;
    ++m_generation;
    m_busy = true;
    m_stage = 58;
    m_playlistStatus = tr("Moving track…");
    emit changed();
    request("Isolde.MoveAudioQueue", {{"index", index}, {"direction", direction}, {"revision", m_audioQueueRevision}});
}

// Start the chosen queue slot on the shared player rather than replacing the current queue.
void
KodiMedia::playAudioQueue(int index, const QString& revision)
{
    if (!m_retired && index >= 0 && index <= 255 && revision.size() == 64)
        playLibraryItem("song", 0, false, false, {{"index", index}, {"revision", revision}});
}

// Give Kodi the ranked chart membership and selected track in a single playback request.
void
KodiMedia::playListeningChart(const QJsonArray& songs, int selectedSong)
{
    if (!m_retired && !songs.isEmpty() && songs.size() <= 50 && selectedSong > 0)
        playLibraryItem("song", selectedSong, false, false, {{"chartSongs", songs}, {"selectedSong", selectedSong}});
}

/** Restore the selected saved queue and start it only after explicit playback confirmation. */
void
KodiMedia::restoreQueue(const QString& name, bool play)
{
    if (m_retired || m_busy || m_playbackActive || !ProfileManager::allows("edit") || !validPlaylistName(name))
        return;
    if (play)
    {
        playLibraryItem({}, 0, false, false, {{"name", name}, {"play", true}});
        return;
    }
    ++m_generation;
    m_busy = true;
    m_stage = 32;
    m_playlistStatus = tr("Restoring saved Kodi queue…");
    emit changed();
    request("Isolde.RestoreVideoQueue", {{"name", name}});
}

/** Adds an entry to a playlist.
 * @brief Adds an entry to a playlist.
 * @details Appends a media item to the playlist's member list. Uses
 * revision-based stale-write protection.
 * @param name Playlist name.
 * @param mediaType Media type ("movie", "episode", "song").
 * @param mediaId Media item ID.
 */
void
KodiMedia::addPlaylistEntry(const QString& name, const QString& mediaType, int mediaId)
{
    if (m_busy || m_playbackActive || m_queueOperationInProgress || !validPlaylistName(name) || mediaId < 1 ||
        !QStringList{"movie", "episode", "song"}.contains(mediaType))
        return;
    ++m_generation;
    m_queueOperationInProgress = true;
    m_queueSaveName = name.trimmed();
    m_queueRevision.clear();
    m_addEntryMediaType = mediaType;
    m_addEntryMediaId = mediaId;
    m_busy = true;
    m_stage = 33;
    m_playlistStatus = "Adding entry to playlist…";
    emit changed();
    request("Isolde.GetPlaylistOrder", {{"name", m_queueSaveName}});
}

/** Removes an entry from a playlist by index.
 * @brief Removes an entry from a playlist by index.
 * @details Removes the member at the given index. Uses revision-based
 * stale-write protection.
 * @param name Playlist name.
 * @param index Zero-based member index.
 */
void
KodiMedia::removePlaylistEntry(const QString& name, int index)
{
    if (m_busy || m_playbackActive || m_queueOperationInProgress || name != m_playlistOrderName ||
        m_playlistRevision.size() != 64 || index < 0 || index >= m_playlistMembers.size())
        return;
    ++m_generation;
    m_queueOperationInProgress = true;
    m_queueSaveName = name.trimmed();
    m_queueRevision = m_playlistRevision;
    m_playlistOrderSaved = false;
    m_busy = true;
    m_stage = 36;
    m_playlistStatus = "Removing entry from playlist…";
    emit changed();
    request("Isolde.RemovePlaylistEntry", {{"name", m_queueSaveName}, {"index", index}, {"revision", m_queueRevision}});
}

/** Sets shuffle mode for music playback.
 * @brief Sets shuffle mode for music playback.
 * @details Toggles shuffle on/off for the current music queue through
 * Kodi's player. Rejects when no music is playing.
 * @param enabled Whether shuffle is enabled.
 */
void
KodiMedia::setShuffle(bool enabled)
{
    if (m_playbackActive && m_playingKind == "song")
        setPlaybackOption("shuffle", enabled);
}

/** Sets repeat mode for music playback.
 * @brief Sets repeat mode for music playback.
 * @details Cycles repeat mode (off / one / all) for the current music
 * queue through Kodi's player. Rejects when no music is playing.
 * @param mode Repeat mode string ("off", "one", "all").
 */
void
KodiMedia::setRepeatMode(const QString& mode)
{
    if (m_playbackActive && m_playingKind == "song" &&
        QStringList{"off", "one", "all"}.contains(mode))
        setPlaybackOption("repeat", mode);
}

/** Returns whether shuffle is enabled.
 * @brief Returns shuffle state.
 * @return true when shuffle is enabled.
 */
bool
KodiMedia::shuffleEnabled() const
{
    return m_shuffleEnabled;
}

/** Returns the current repeat mode.
 * @brief Returns repeat mode.
 * @return Repeat mode string ("off", "one", "all").
 */
QString
KodiMedia::repeatMode() const
{
    return m_repeatMode;
}

/** Loads lyrics for the current song.
 * @brief Loads lyrics for the current song.
 * @details Requests lyrics from Kodi's lyrics add-on or embedded tags.
 * Returns empty when no lyrics provider is available. Skinnable slot.
 * @return Lyrics text or empty string when unavailable.
 */
QString
KodiMedia::loadLyrics()
{
    if (m_playbackActive && m_playingKind == "song" && m_lyricsAvailable)
        return m_lyricsText;
    return QString();
}

/** Returns whether a lyrics provider is available.
 * @brief Returns lyrics availability.
 * @return true when lyrics can be loaded.
 */
bool
KodiMedia::lyricsAvailable() const
{
    return m_lyricsAvailable;
}

/** Loads visualization for the current song.
 * @brief Loads visualization for the current song.
 * @details Requests the current visualization add-on and state from Kodi.
 * Returns empty when no visualization provider is available. Skinnable slot.
 * @return Visualization name or empty string when unavailable.
 */
QString
KodiMedia::loadVisualization()
{
    if (m_playbackActive && m_playingKind == "song" && m_visualizationAvailable)
        return m_visualizationName;
    return QString();
}

/** Returns whether a visualization provider is available.
 * @brief Returns visualization availability.
 * @return true when visualization can be loaded.
 */
bool
KodiMedia::visualizationAvailable() const
{
    return m_visualizationAvailable;
}

/** Starts a picture slideshow from a source path.
 * @brief Starts a picture slideshow.
 * @details Launches Kodi's slideshow for a picture source path. Rejects
 * when no pictures source is configured or playback is active.
 * @param path Absolute picture source path.
 * @return true when slideshow was requested, false otherwise.
 */
bool
KodiMedia::startSlideshow(const QString& path)
{
    if (m_retired || m_busy || m_playbackActive || path.size() > 4096 || !path.startsWith('/'))
        return false;
    ++m_generation;
    m_playingKind = "picture";
    m_playingId = -1;
    m_returnHomeRequested = false;
    m_scheduledPlayback = m_orderedVideoPage = false;
    m_optionsRequest = 0;
    m_playbackOptions.clear();
    m_presentationError.clear();
    m_playbackVisible = false;
    m_playbackActive = m_busy = true;
    m_stage = 5;
    m_playbackStatus = tr("Opening the Kodi slideshow…");
    emit changed();
    request("Isolde.StartPictures", {{"directory", path}});
    return true;
}

/** Returns whether a slideshow is active.
 * @brief Returns slideshow state.
 * @return true when a slideshow is active.
 */
bool
KodiMedia::slideshowActive() const
{
    return m_playbackActive && m_playbackVisible && m_playingKind == "picture";
}
