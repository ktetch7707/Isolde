#include "KodiMedia.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <algorithm>

QVariantList sortedHistory(QVariantList items, int limit);

// Give skin bindings consistent watch state without treating missing Kodi metadata as unwatched.
static void
addVideoWatchState(QVariantMap& entry, const QJsonObject& item, const QString& type)
{
    if (type != "movie" && type != "episode")
        return;

    const int playCount = item.value("playcount").toInt(-1);
    const double resumeSeconds = item.value("resume").toObject().value("position").toDouble();
    QString state = "unknown";
    if (playCount > 0)
        state = "watched";
    else if (playCount == 0)
        state = resumeSeconds > 0 ? "inProgress" : "unwatched";
    entry["watchState"] = state;
}

// Accept source edits only after validating the bounded bridge response and revision.
bool
KodiMedia::handleSourceResponse(const QJsonObject& result)
{
    const int stage = m_stage;
    m_busy = false;
    releaseSocket();
    const auto revision = result.value("revision").toString();
    bool valid = QRegularExpression("^[0-9a-f]{64}$").match(revision).hasMatch();
    if (stage == 23)
    {
        valid = valid && result.value("preview").toBool() &&
                result.value("source").toObject().toVariantMap() == m_sourceDraft;
        if (valid)
        {
            m_sourceRevision = revision;
            m_sourcePreviewReady = true;
            m_sourceStatus = "Preview ready · source/content/scanner settings apply only after confirmation. "
                             "Removing a source preserves media and library titles.";
        }
    }
    else
    {
        const auto sources = result.value("sources");
        const auto scrapers = result.value("scrapers");
        const auto roots = result.value("roots");
        valid = valid && sources.isArray() && sources.toArray().size() <= 128 &&
                scrapers.isArray() && scrapers.toArray().size() <= 384 &&
                roots.isArray() && roots.toArray().size() <= 128;
        for (const auto& value : sources.toArray())
        {
            const auto row = value.toObject();
            valid = valid && row["name"].isString() && row["name"].toString().size() <= 160 &&
                    row["path"].isString() && row["path"].toString().size() <= 4096 && row["editable"].isBool();
        }
        for (const auto& value : scrapers.toArray())
        {
            const auto row = value.toObject();
            valid = valid && row["id"].isString() && row["id"].toString().size() <= 160 &&
                    row["name"].isString() && row["name"].toString().size() <= 160 &&
                    QStringList{"movies", "tvshows", "musicvideos"}.contains(row["content"].toString());
        }
        for (const auto& value : roots.toArray())
            valid = valid && value.isString() && value.toString().startsWith('/') && value.toString().size() <= 4096;
        if (stage == 24)
            valid = valid && result.value("applied").toBool();
        if (valid)
        {
            m_librarySources = sources.toArray().toVariantList();
            m_sourceScrapers = scrapers.toArray().toVariantList();
            m_sourceRoots.clear();
            for (const auto& value : roots.toArray())
                m_sourceRoots.append(value.toString());
            m_sourceStatus = stage == 24
                ? "Kodi source settings saved. Scan the library when ready; files and watched/resume state were not changed."
                : "Choose a source or add an allowed local media folder. Existing remote/multipath sources are preserved.";
        }
    }
    if (!valid)
    {
        m_sourcePreviewReady = false;
        m_sourceStatus = "Invalid source response. Refresh before retrying.";
    }
    if (valid && stage == 24)
        emit sourceApplied();
    emit changed();
    return valid;
}

void
KodiMedia::consume()
{
    if (!m_busy)
        return;
    m_received += m_socket.readAll();
    if (m_received.size() > 4 * 1024 * 1024)
    {
        fail("Kodi returned too much data.");
        return;
    }
    if (!m_received.endsWith('\n'))
        return;
    const auto response = QJsonDocument::fromJson(m_received).object();
    if (response.value("jsonrpc") != "2.0" || response.value("id").toInt(-1) != m_id)
    {
        qWarning() << "Kodi bridge reply rejected: stage" << m_stage << "expected id" << m_id << "received id"
                   << response.value("id").toInt(-1) << "bytes" << m_received.size();
        fail(m_mediaKind == "channels" ? "TV guide unavailable. Configure a PVR TV source in Kodi, then refresh."
                                       : "Kodi returned an incompatible response.");
        return;
    }
    if (response.contains("error"))
    {
        if (!handleErrorResponse(response))
            fail(m_mediaKind == "channels" ? "TV guide unavailable. Configure a PVR TV source in Kodi, then refresh."
                                           : "Kodi returned an incompatible response.");
        return;
    }
    // Scan, quit and clean use Kodi's scalar acknowledgement instead of a result object.
    const bool scalarAcknowledgement = m_stage == 2 || m_stage == 4 || m_stage == 30;
    if (!scalarAcknowledgement && !response.value("result").isObject())
    {
        fail("Kodi returned an incompatible response.");
        return;
    }
    const auto result = scalarAcknowledgement ? response : response.value("result").toObject();
    m_timeout.stop();
    using StageHandler = bool (KodiMedia::*)(const QJsonObject&);
    static const QHash<int, StageHandler> stageHandlers{
        {22, &KodiMedia::handleSourceResponse},
        {23, &KodiMedia::handleSourceResponse},
        {24, &KodiMedia::handleSourceResponse},
        {20, &KodiMedia::handlePlaybackOptionsResponse},
        {21, &KodiMedia::handlePlaybackOptionsResponse},
        {16, &KodiMedia::handlePlaylistResponse},
        {17, &KodiMedia::handlePlaylistResponse},
        {18, &KodiMedia::handlePlaylistResponse},
        {19, &KodiMedia::handlePlaylistResponse},
        {25, &KodiMedia::handlePlaylistResponse},
        {26, &KodiMedia::handlePlaylistResponse},
        {9, &KodiMedia::handlePlaylistSaveResponse},
        {10, &KodiMedia::handlePlaylistRenameResponse},
        {11, &KodiMedia::handlePlaylistDeleteResponse},
        {12, &KodiMedia::handlePlaylistReorderResponse},
        {31, &KodiMedia::handlePlaylistSaveResponse},
        {32, &KodiMedia::handlePlaylistResponse},
        {33, &KodiMedia::handlePlaylistResponse},
        {35, &KodiMedia::handlePlaylistSaveResponse},
        {36, &KodiMedia::handlePlaylistSaveResponse},
        {37, &KodiMedia::handlePlaybackOptionsResponse},
        {38, &KodiMedia::handlePlaybackOptionsResponse},
        {39, &KodiMedia::handlePlaybackOptionsResponse},
        {40, &KodiMedia::handleRecordingsResponse},
        {41, &KodiMedia::handleAddTimerResponse},
        {42, &KodiMedia::handleDeleteTimerResponse},
        {43, &KodiMedia::handleTimersResponse},
        {44, &KodiMedia::handleNextUnwatchedResponse},
        {47, &KodiMedia::handleGetChaptersResponse},
        {48, &KodiMedia::handleGetChaptersResponse},
        {49, &KodiMedia::handleGetMusicOptionsResponse},
        {50, &KodiMedia::handleGetMusicOptionsResponse},
        {51, &KodiMedia::handleChannelMembershipResponse},
        {52, &KodiMedia::handleChannelMembershipResponse},
        {53, &KodiMedia::handlePVRGroupsResponse},
        {54, &KodiMedia::handlePVRGroupMembersResponse},
        {55, &KodiMedia::handlePlaylistResponse},
        {56, &KodiMedia::handlePlaylistResponse},
        {57, &KodiMedia::handlePlaylistResponse},
        {58, &KodiMedia::handlePlaylistResponse},
        {13, &KodiMedia::handleSubtitleLoadResponse},
        {14, &KodiMedia::handleSubtitleTracksResponse},
        {15, &KodiMedia::handleSubtitleTracksResponse},
        {27, &KodiMedia::handleMarkWatchedResponse},
        {28, &KodiMedia::handleMetadataEditResponse},
        {29, &KodiMedia::handleMetadataRefreshResponse},
        {30, &KodiMedia::handleCleanResponse},
        {5, &KodiMedia::handlePlaybackStatusResponse},
        {6, &KodiMedia::handlePlaybackStatusResponse},
        {7, &KodiMedia::handlePlaybackStatusResponse},
        {4, &KodiMedia::handleQuitResponse},
        {8, &KodiMedia::handleManualMovieResponse},
        {3, &KodiMedia::handleScanResponse},
        {2, &KodiMedia::handleScanResponse},
        {0, &KodiMedia::handleVersionResponse},
    };
    auto it = stageHandlers.constFind(m_stage);
    if (it != stageHandlers.cend())
    {
        (this->*it.value())(result);
        return;
    }
    handleLibraryListResponse(result);
}

bool
KodiMedia::handleErrorResponse(const QJsonObject& /*response*/)
{
    static const QSet<int> playbackControlStages{7};
    static const QSet<int> manualMovieStages{8};
    static const QSet<int> subtitleLoadStages{13};
    static const QSet<int> playlistOperationStages{9, 10, 11, 12, 16, 17, 18, 19, 25, 26, 31, 32, 33, 35, 36, 55, 56};
    static const QSet<int> subtitleTracksStages{14, 15};
    static const QSet<int> playbackOptionsStages{20, 21, 37, 38, 39, 40, 41, 42, 43, 47, 48, 49, 50, 53, 54};
    static const QSet<int> sourceOperationStages{22, 23, 24};
    static const QSet<int> watchedWriteStages{27, 28};
    static const QSet<int> metadataReadStages{29};
    if (playbackControlStages.contains(m_stage))
        return handlePlaybackControlError();
    if (manualMovieStages.contains(m_stage))
        return handleManualMovieError();
    if (subtitleLoadStages.contains(m_stage))
        return handleSubtitleLoadError();
    if (playlistOperationStages.contains(m_stage))
        return handlePlaylistOperationError();
    if (subtitleTracksStages.contains(m_stage))
        return handleSubtitleTracksError();
    if (playbackOptionsStages.contains(m_stage))
        return handlePlaybackOptionsError();
    if (sourceOperationStages.contains(m_stage))
        return handleSourceOperationError();
    if (m_stage == 51 || m_stage == 52)
        return handleChannelMembershipResponse({});
    if (watchedWriteStages.contains(m_stage))
    {
        m_busy = false;
        m_timeout.stop();
        releaseSocket();
        m_playbackStatus = m_stage == 28 ? tr("Kodi rejected the metadata edit. Review the value and retry.")
                                         : tr("Kodi rejected the watched-state write.");
        emit changed();
        return true;
    }
    if (metadataReadStages.contains(m_stage))
    {
        m_busy = false;
        m_timeout.stop();
        releaseSocket();
        m_playbackStatus = "Kodi rejected the metadata read.";
        emit changed();
        return true;
    }
    if (m_stage == 30)
    {
        m_busy = false;
        m_timeout.stop();
        releaseSocket();
        m_cleanStatus = "Kodi rejected the clean request.";
        emit changed();
        return true;
    }
    if (m_stage == 44)
        return handleNextUnwatchedResponse({});
    if (m_stage == 58)
    {
        m_playlistStatus = tr("The queue changed or the move was refused. Review the refreshed order.");
        beginRead(m_pageStart);
        return true;
    }
    if (m_mediaKind == "playlists" || m_viewKind == "playlist")
        return handlePlaylistKindError();
    return false;
}

bool
KodiMedia::handlePlaybackControlError()
{
    m_busy = false;
    m_timeout.stop();
    releaseSocket();
    m_playbackStatus =
        "Kodi could not apply that playback control. Playback and the library connection are "
        "retained; retry or stop when ready.";
    emit changed();
    return true;
}

// Expire rejected write revisions so the next attempt must reload Kodi state.
bool
KodiMedia::handlePlaylistOperationError()
{
    if (m_stage == 12 || m_stage == 36)
        m_playlistRevision.clear();
    if (m_stage == 33 || m_stage == 35 || m_stage == 36)
        m_queueOperationInProgress = false;
    if (m_stage == 26)
        m_smartPlaylistRevision.clear();
    m_busy = false;
    m_timeout.stop();
    releaseSocket();
    m_playlistStatus = m_stage == 56 ? tr("Kodi did not confirm the library node. Check its rules and try again.") :
        tr("Playlist operation failed. Reload and check the name, supported rules/order and storage before retrying. No change was confirmed.");
    emit changed();
    return true;
}

bool
KodiMedia::handleSubtitleLoadError()
{
    m_busy = false;
    m_timeout.stop();
    releaseSocket();
    m_playbackStatus =
        QStringLiteral("Kodi could not load this local subtitle. Keep your video playing and retry.");
    emit changed();
    return true;
}

bool
KodiMedia::handleSourceOperationError()
{
    m_busy = false;
    m_timeout.stop();
    releaseSocket();
    m_sourcePreviewReady = false;
    m_sourceStatus =
        "Source operation unavailable. Stop playback/scanning, check the managed Kodi "
        "installation, refresh and retry. Previous unfinished edits must recover first.";
    emit changed();
    return true;
}

bool
KodiMedia::handlePlaybackOptionsError()
{
    m_busy = false;
    m_timeout.stop();
    releaseSocket();
    if (m_stage == 47 || m_stage == 48)
    {
        m_chapters.clear();
        m_chaptersStatus = tr("Kodi could not confirm chapters. Reopen the chapter menu to retry.");
    }
    m_playbackOptionsStatus = "Kodi could not read or change this video's options. Refresh and retry.";
    emit changed();
    return true;
}

bool
KodiMedia::handleSubtitleTracksError()
{
    m_busy = false;
    m_timeout.stop();
    releaseSocket();
    m_subtitleStatus = QStringLiteral("Kodi could not read or change the managed video's subtitle tracks.");
    emit changed();
    return true;
}

bool
KodiMedia::handlePlaylistSaveError()
{
    m_busy = false;
    m_timeout.stop();
    releaseSocket();
    m_playlistStatus =
        "Could not save this Kodi playlist. Previous playlists are unchanged. Check storage and retry.";
    emit changed();
    return true;
}

bool
KodiMedia::handlePlaylistKindError()
{
    fail(
        "Kodi video playlist unavailable. Refresh to retry; choose a library playlist of the selected kind. "
        "Catalog limit: 128 saved playlists.");
    return true;
}

bool
KodiMedia::handleManualMovieError()
{
    m_timeout.stop();
    releaseSocket();
    ++m_manualMissingCount;
    const auto generation = m_generation;
    QTimer::singleShot(0,
                       this,
                       [this, generation]
                       {
                           if (generation == m_generation && m_busy && m_stage == 8)
                               loadNextManualMovie();
                       });
    return true;
}

// Refresh the selected page from Kodi after a confirmed write so indicators use backend state.
bool
KodiMedia::handleMarkWatchedResponse(const QJsonObject& result)
{
    m_timeout.stop();
    releaseSocket();
    m_busy = false;
    ++m_generation;
    if (!result.value("ok").isBool() || !result.value("ok").toBool())
    {
        m_playbackStatus = "Kodi rejected the watched-state write.";
        emit changed();
        return true;
    }
    m_playbackStatus = "Watched state updated.";
    if (m_connected)
    {
        const auto selection = browseState();
        beginRead(selection.start);
        m_returnSelectionType = selection.selectedType;
        m_returnSelectionId = selection.selectedId;
    }
    else
        emit changed();
    emit watchStateUpdated();
    return true;
}

bool
KodiMedia::handleMetadataEditResponse(const QJsonObject& result)
{
    m_timeout.stop();
    releaseSocket();
    m_busy = false;
    ++m_generation;
    if (!result.value("ok").isBool() || !result.value("ok").toBool())
    {
        m_playbackStatus = "Kodi rejected the metadata edit.";
        emit changed();
        return true;
    }
    // Refresh a visible item from its Kodi identity so the skin sees confirmed values.
    const bool listed = std::any_of(m_movies.cbegin(), m_movies.cend(), [this](const QVariant& value)
    {
        const auto item = value.toMap();
        return item.value("mediaType").toString() == m_pendingEditKind &&
               item.value("mediaId").toInt() == m_pendingEditId;
    });
    if (listed && refreshMetadata(m_pendingEditKind, m_pendingEditId))
        return true;
    m_playbackStatus = "Metadata updated.";
    emit changed();
    return true;
}

bool
KodiMedia::handleMetadataRefreshResponse(const QJsonObject& result)
{
    m_timeout.stop();
    releaseSocket();
    m_busy = false;
    ++m_generation;
    const auto details = result.value(m_pendingEditKind + "details").toObject();
    const auto identity = details.value(m_pendingEditKind + "id");
    if (details.isEmpty() || !identity.isDouble() || identity.toInt(-1) != m_pendingEditId)
    {
        m_playbackStatus = "Kodi returned no metadata for the item.";
        emit changed();
        return true;
    }
    // Keep pagination, selection, and derived playback fields intact while updating the matching row.
    for (auto& value : m_movies)
    {
        auto item = value.toMap();
        if (item.value("mediaType").toString() != m_pendingEditKind ||
            item.value("mediaId").toInt() != m_pendingEditId)
            continue;
        for (const auto& field : QStringList{"title", "plot", "genre", "year", "rating", "art", "uniqueid"})
            if (details.contains(field))
                item.insert(field, details.value(field).toVariant());
        value = item;
        break;
    }
    m_playbackStatus = "Metadata refreshed.";
    emit changed();
    return true;
}

bool
KodiMedia::validateSourceRevision(const QJsonObject& result)
{
    const auto revision = result["revision"].toString();
    return QRegularExpression("^[0-9a-f]{64}$").match(revision).hasMatch();
}

bool
KodiMedia::validatePreviewSource(const QJsonObject& result)
{
    return result["preview"].toBool() && result["source"].toObject().toVariantMap() == m_sourceDraft;
}

bool
KodiMedia::validateSourceList(const QJsonObject& result)
{
    if (!result["sources"].isArray() || !result["scrapers"].isArray() || !result["roots"].isArray())
        return false;
    const auto sources = result["sources"].toArray();
    const auto scrapers = result["scrapers"].toArray();
    const auto roots = result["roots"].toArray();
    if (sources.size() > 128 || scrapers.size() > 384 || roots.size() > 128)
        return false;
    return validateSourceRows(sources) && validateScraperRows(scrapers) && validateRootRows(roots);
}

bool
KodiMedia::validateSourceRows(const QJsonArray& sources)
{
    for (const auto& value : sources)
    {
        const auto row = value.toObject();
        if (!row["name"].isString() || row["name"].toString().size() > 160 || !row["path"].isString() ||
            row["path"].toString().size() > 4096 || !row["editable"].isBool())
            return false;
    }
    return true;
}

bool
KodiMedia::validateScraperRows(const QJsonArray& scrapers)
{
    for (const auto& value : scrapers)
    {
        const auto row = value.toObject();
        if (!row["id"].isString() || row["id"].toString().size() > 160 || !row["name"].isString() ||
            row["name"].toString().size() > 160 ||
            !QStringList{"movies", "tvshows", "musicvideos"}.contains(row["content"].toString()))
            return false;
    }
    return true;
}

bool
KodiMedia::validateRootRows(const QJsonArray& roots)
{
    for (const auto& value : roots)
    {
        if (!value.isString() || !value.toString().startsWith('/') || value.toString().size() > 4096)
            return false;
    }
    return true;
}

void
KodiMedia::applySourceResult(const QJsonObject& result, bool valid, int stage)
{
    const auto revision = result["revision"].toString();
    if (stage == 23 && valid)
    {
        m_sourceRevision = revision;
        m_sourcePreviewReady = true;
        m_sourceStatus =
            "Preview ready · source/content/scanner settings apply only after confirmation. "
            "Removing a source preserves media and library titles.";
    }
    else if (stage != 23 && valid)
    {
        m_librarySources = result["sources"].toArray().toVariantList();
        m_sourceScrapers = result["scrapers"].toArray().toVariantList();
        m_sourceRoots.clear();
        for (const auto& value : result["roots"].toArray())
            m_sourceRoots.append(value.toString());
        m_sourceStatus = stage == 24 ? "Kodi source settings saved. Scan the library when ready; files and "
                                       "watched/resume state were not changed."
                                      : "Choose a source or add an allowed local media folder. Existing "
                                        "remote/multipath sources are preserved.";
    }
    if (!valid)
    {
        m_sourcePreviewReady = false;
        m_sourceStatus = "Invalid source response. Refresh before retrying.";
    }
    if (valid && stage == 24)
        emit sourceApplied();
}

bool
KodiMedia::handlePlaybackOptionsResponse(const QJsonObject& result)
{
    const bool valid = validatePlaybackOptions(result);
    m_busy = false;
    releaseSocket();
    applyPlaybackOptionsResult(result, valid);
    emit changed();
    return true;
}

bool
KodiMedia::handleRecordingsResponse(const QJsonObject& result)
{
    m_busy = false;
    releaseSocket();
    const auto recs = result["recordings"].toArray();
    if (!result["recordings"].isArray() || recs.size() > 50)
    {
        m_recordingsStatus = "Invalid recordings list from Kodi.";
        m_recordings.clear();
        emit changed();
        return true;
    }
    QVariantList items;
    for (const auto& value : recs)
    {
        const auto rec = value.toObject();
        const auto id = rec["id"].toInt(-1);
        if (id < 1)
            continue;
        QVariantMap item;
        item["id"] = id;
        item["title"] = rec["title"].isString() ? rec["title"].toString() : QString();
        item["channel"] = rec["channel"].toString();
        item["startTime"] = rec["startTime"].toString();
        item["endTime"] = rec["endTime"].toString();
        item["duration"] = rec["duration"].isDouble() ? rec["duration"].toDouble() : 0;
        item["plot"] = rec["plot"].isString() ? rec["plot"].toString() : QString();
        items.append(item);
    }
    m_recordings = items;
    m_recordingsStatus = QString("Recordings · %1 item(s)").arg(m_recordings.size());
    emit changed();
    return true;
}

bool
KodiMedia::handleTimersResponse(const QJsonObject& result)
{
    m_busy = false;
    releaseSocket();
    const auto tmr = result["timers"].toArray();
    if (!result["timers"].isArray() || tmr.size() > 50)
    {
        m_timersStatus = "Invalid timers list from Kodi.";
        m_timers.clear();
        emit changed();
        return true;
    }
    QVariantList items;
    for (const auto& value : tmr)
    {
        const auto timer = value.toObject();
        const auto id = timer["id"].toInt(-1);
        if (id < 1)
            continue;
        QVariantMap item;
        item["id"] = id;
        item["title"] = timer["title"].isString() ? timer["title"].toString() : QString();
        item["channelId"] = timer["channelId"].toInt(-1);
        item["startTime"] = timer["startTime"].toString();
        item["endTime"] = timer["endTime"].toString();
        item["seriesRule"] = timer["seriesRule"].toBool();
        item["reminder"] = timer["reminder"].toBool();
        item["readOnly"] = timer["readOnly"].toBool(true);
        item["type"] = timer["type"].isString() ? timer["type"].toString() : QString();
        item["state"] = timer["state"].isString() ? timer["state"].toString() : QString();
        item["plot"] = timer["plot"].isString() ? timer["plot"].toString() : QString();
        items.append(item);
    }
    m_timers = items;
    m_timersStatus = QString("Timers · %1 item(s)").arg(m_timers.size());
    emit changed();
    return true;
}

bool
KodiMedia::handleAddTimerResponse(const QJsonObject& result)
{
    m_busy = false;
    releaseSocket();
    if (result["added"] != QJsonValue(true))
    {
        m_timersStatus = "Kodi did not confirm the timer creation.";
        emit changed();
        return true;
    }
    m_timersStatus = "Timer added.";
    emit changed();
    return true;
}

bool
KodiMedia::handleDeleteTimerResponse(const QJsonObject& result)
{
    m_busy = false;
    releaseSocket();
    if (result["deleted"] != QJsonValue(true))
    {
        m_timersStatus = "Kodi did not confirm the timer deletion.";
        emit changed();
        return true;
    }
    m_timersStatus = "Timer deleted.";
    emit changed();
    return true;
}

// Accept only the requested playable type and require Kodi to confirm it is unwatched.
bool
KodiMedia::handleNextUnwatchedResponse(const QJsonObject& result)
{
    if (m_nextUnwatchedKind == "season")
        return handleFirstUnwatchedSeason(result);
    m_busy = false;
    releaseSocket();
    const auto rows = result.value(m_nextUnwatchedKind == "episode" ? "episodes" : "movies");
    const auto items = rows.toArray();
    const auto item = items.isEmpty() ? QJsonObject{} : items.first().toObject();
    const auto identity = item.value(m_nextUnwatchedKind + "id");
    const int id = identity.toInt(-1);
    m_nextUnwatchedId = 0;
    if (rows.isArray() && items.isEmpty())
        m_playbackStatus = "No unwatched items found.";
    else if (items.size() != 1 || id < 1 || identity.toDouble() != id ||
             item.value("playcount").toInt(-1) != 0)
        m_playbackStatus = "Kodi did not confirm an unwatched item.";
    else
    {
        m_nextUnwatchedId = id;
        m_playbackStatus = QString("Next unwatched: %1").arg(item.value("title").toString());
    }
    emit changed();
    return true;
}

// Confirm season order and counts before proposing the first season that still has unwatched episodes.
bool
KodiMedia::handleFirstUnwatchedSeason(const QJsonObject& result)
{
    releaseSocket();
    const auto rows = result.value("seasons").toArray();
    const auto limits = result.value("limits").toObject();
    const int start = limits.value("start").toInt(-1);
    const int end = limits.value("end").toInt(-1);
    const int total = limits.value("total").toInt(-1);
    bool valid = result.value("seasons").isArray() && start == m_unwatchedSeasonPage &&
                 rows.size() <= 50 && end == start + rows.size() && total >= end;
    if (valid)
    {
        for (const auto& value : rows)
        {
            const auto row = value.toObject();
            const int season = row.value("season").toInt(-1);
            const int episodes = row.value("episode").toInt(-1);
            const int watched = row.value("watchedepisodes").toInt(-1);
            const int id = row.value("seasonid").toInt(-1);
            if (season <= m_previousUnwatchedSeasonNumber || episodes < 0 || watched < 0 || watched > episodes || id < 1)
            {
                valid = false;
                break;
            }
            m_previousUnwatchedSeasonNumber = season;
            if (watched < episodes)
            {
                m_nextUnwatchedId = id;
                m_nextUnwatchedSeasonNumber = season;
                m_playbackStatus = season == 0 ? "First unwatched season: Specials"
                                                : QString("First unwatched season: Season %1").arg(season);
                break;
            }
        }
    }
    if (m_nextUnwatchedId < 1)
    {
        if (valid && end > start && end < total && end < 500)
        {
            requestUnwatchedSeasonPage(end);
            return true;
        }
        m_playbackStatus = valid && end == total ? "No seasons with unwatched episodes."
                                                : "Kodi could not confirm the first unwatched season.";
    }
    m_busy = false;
    emit changed();
    return true;
}

// Validate the inventory so malformed rows cannot point at another chapter.
bool
KodiMedia::handleGetChaptersResponse(const QJsonObject& result)
{
    m_busy = false;
    releaseSocket();
    m_chapters.clear();
    const auto chapters = result["chapters"];
    const auto rows = chapters.toArray();
    bool valid = result["available"].toBool() && chapters.isArray() && rows.size() <= 256;
    QVariantList items;
    int selections = 0;
    for (int index = 0; valid && index < rows.size(); ++index)
    {
        auto row = rows.at(index).toObject();
        const auto name = row["name"].toString();
        valid = row["index"].toInt(-1) == index && row["selected"].isBool() &&
                row["name"].isString() && name.size() <= 160;
        if (name.isEmpty())
            row["name"] = tr("Chapter %1").arg(index + 1);
        selections += row["selected"].toBool();
        items.append(row.toVariantMap());
    }
    if (valid && selections <= 1)
    {
        m_chapters = items;
        m_chaptersStatus = items.isEmpty() ? tr("No chapters in this video.") : QString();
    }
    else
    {
        m_chaptersStatus = tr("Chapters are unavailable from Kodi.");
    }
    emit changed();
    return true;
}
// Confirm both reads and writes from typed Kodi data before changing presentation.
bool
KodiMedia::handleGetMusicOptionsResponse(const QJsonObject& result)
{
    m_busy = false;
    releaseSocket();
    const auto options = result["options"].toObject();
    QVariantMap confirmed;
    const int crossfade = options["crossfade"].toInt(-1);
    const int replayGain = options["replaygain"].toInt(-1);
    if (crossfade >= 0 && crossfade <= 15)
        confirmed.insert("crossfade", crossfade);
    if (replayGain >= 0 && replayGain <= 2)
        confirmed.insert("replaygain", replayGain);
    m_musicOptions = confirmed;
    m_playbackOptionsStatus = confirmed.isEmpty() ? tr("Music settings are unavailable from Kodi.") : QString();
    emit changed();
    return true;
}
bool
KodiMedia::handlePVRGroupsResponse(const QJsonObject& result)
{
    m_busy = false;
    releaseSocket();
    const auto groups = result["groups"].toArray();
    if (!result["groups"].isArray() || groups.size() > 50)
    {
        m_pvrGroupsStatus = "Invalid PVR groups list from Kodi.";
        m_pvrGroups.clear();
        emit changed();
        return true;
    }
    QVariantList items;
    for (const auto& value : groups)
    {
        const auto group = value.toObject();
        const auto id = group["id"].toInt(-1);
        if (group["id"].toDouble() != id || id < 1)
            continue;
        QVariantMap item;
        item["id"] = id;
        item["name"] = group["name"].toString();
        item["type"] = group["type"].isString() ? group["type"].toString() : QString();
        items.append(item);
    }
    m_pvrGroups = items;
    m_pvrGroupsStatus = QString("PVR groups · %1 item(s)").arg(m_pvrGroups.size());
    emit changed();
    return true;
}

bool
KodiMedia::handlePVRGroupMembersResponse(const QJsonObject& result)
{
    m_busy = false;
    releaseSocket();
    const auto members = result["members"].toArray();
    if (!result["members"].isArray() || result["groupId"].toInt(-1) != m_pvrGroupId || members.size() > 50)
    {
        m_pvrGroupMembersStatus = "Invalid group members list from Kodi.";
        m_pvrGroupMembers.clear();
        emit changed();
        return true;
    }
    QVariantList items;
    for (const auto& value : members)
    {
        const auto member = value.toObject();
        const auto id = member["id"].toInt(-1);
        if (member["id"].toDouble() != id || id < 1)
            continue;
        QVariantMap item;
        item["id"] = id;
        item["title"] = member["title"].isString() ? member["title"].toString() : QString();
        item["type"] = member["type"].isString() ? member["type"].toString() : QString();
        items.append(item);
    }
    m_pvrGroupMembers = items;
    m_pvrGroupMembersStatus = QString("Group members · %1 item(s)").arg(m_pvrGroupMembers.size());
    emit changed();
    return true;
}

// Reject mismatched or stale replies so a selection never inherits another channel's state.
bool
KodiMedia::handleChannelMembershipResponse(const QJsonObject& result)
{
    m_busy = false;
    m_timeout.stop();
    releaseSocket();
    const bool confirmed = result["groupid"].toInt(-1) == m_membershipGroupId &&
                           result["channelid"].toInt(-1) == m_membershipChannelId &&
                           result["present"].isBool() && result["canAdd"].isBool() &&
                           result["canRemove"].isBool() &&
                           (m_stage != 52 || result["present"].toBool() == m_membershipRequested);
    m_channelMembership = confirmed ? result.toVariantMap() : QVariantMap{};
    m_channelMembershipStatus = !confirmed ? tr("Kodi could not confirm this membership. Go back and retry.")
                                          : m_stage == 52 ? tr("Kodi confirmed the group change.") : QString();
    emit changed();
    return true;
}

bool
KodiMedia::validatePlaybackOptions(const QJsonObject& result)
{
    if (!result["audio"].isArray() || !result["subtitles"].isArray() || !result["views"].isArray() ||
        !result["subtitleEnabled"].isBool() || !result["view"].isString())
        return false;
    for (const auto& key : QStringList{"audio", "subtitles"})
    {
        const auto rows = result[key].toArray();
        QSet<int> seen;
        if (rows.size() > 64 || !validatePlaybackOptionRows(rows, seen))
            return false;
    }
    const QStringList allowed{"normal", "zoom", "stretch4:3", "widezoom", "stretch16:9", "original"};
    const auto views = result["views"].toArray();
    if (views.size() > allowed.size())
        return false;
    for (const auto& view : views)
        if (!view.isString() || !allowed.contains(view.toString()))
            return false;
    return true;
}

bool
KodiMedia::validatePlaybackOptionRows(const QJsonArray& rows, QSet<int>& seen)
{
    for (const auto& value : rows)
    {
        const auto row = value.toObject();
        const auto id = row["id"].toInt(-1);
        if (!row["id"].isDouble() || row["id"].toDouble() != id || id < 0 || seen.contains(id) ||
            !row["name"].isString() || row["name"].toString().size() > 160 || !row["language"].isString() ||
            row["language"].toString().size() > 32 || !row["selected"].isBool())
            return false;
        seen.insert(id);
    }
    return true;
}

// Update controls from the confirmed Kodi snapshot, including supported native queue modes.
void
KodiMedia::applyPlaybackOptionsResult(const QJsonObject& result, bool valid)
{
    if (valid)
    {
        m_playbackOptions = result.toVariantMap();
        m_shuffleEnabled = result.value("shuffled").toBool();
        m_repeatMode = result.value("repeat").toString("off");
        m_audioOffset = result.value("audioOffsetMs").toInt(m_audioOffset);
        m_subtitleDelay = result.value("subtitleDelayMs").toInt();
        m_playbackSpeed = result.value("speed").toDouble(m_playbackSpeed);
        m_playbackOptionsStatus = "Choose an option. Confirm applies it to the managed Kodi player.";
    }
    else
    {
        m_playbackOptions.clear();
        m_playbackOptionsStatus = "Kodi returned invalid playback options. Refresh to retry.";
    }
}

bool
KodiMedia::handlePlaylistResponse(const QJsonObject& result)
{
    const int stage = m_stage;
    m_busy = false;
    releaseSocket();
    if (stage == 58)
    {
        m_playlistStatus = result["moved"].toBool() ? tr("Track moved.") : tr("The move could not be confirmed.");
        emit audioQueueUpdated();
        beginRead(m_pageStart);
        return true;
    }
    if (stage == 57)
    {
        if (result["enabled"].isBool())
        {
            m_listeningEnabled = result["enabled"].toBool();
            beginRead(0);
        }
        else
        {
            m_playlistStatus = tr("Listening history change could not be confirmed.");
            emit changed();
        }
        return true;
    }
    if (stage == 56)
    {
        const auto name = result["nodeName"].toString();
        const bool saved = result["saved"].toBool() && validLibraryNodeName(name);
        m_playlistStatus = saved ? tr("Library node saved in Kodi.") : tr("Kodi did not confirm the new library node.");
        if (saved)
            emit libraryNodeSaved(name);
        emit changed();
        return true;
    }
    if (stage == 55)
    {
        const int count = result["count"].toInt(-1);
        m_playlistStatus = result["appended"].toBool() && count > 0 && count <= 50
                               ? (result["queue"].toString() == "audio" ? tr("Added %1 items to the Kodi audio queue.")
                                                                          : tr("Added %1 items to the Kodi video queue.")).arg(count)
                               : tr("Kodi did not confirm the queue change.");
        if (result["queue"] == "audio" && result["appended"].toBool())
            emit audioQueueUpdated();
        emit changed();
        return true;
    }
    if (stage == 25)
    {
        const auto revision = result["revision"].toString();
        const auto draft = result["draft"].toObject();
        const auto inspection = result["inspection"].toObject();
        const auto rows = inspection["rows"].toArray();
        if (QRegularExpression("^[0-9a-f]{64}$").match(revision).hasMatch() &&
            draft["rules"].isArray() && draft["rules"].toArray().size() <= 16)
        {
            m_smartPlaylistRevision = revision;
            m_smartPlaylist = draft.toVariantMap();
        }
        else if (!inspection["title"].toString().isEmpty() && inspection["title"].toString().size() <= 320 &&
                 inspection["rows"].isArray() && rows.size() <= 17 &&
                 std::all_of(rows.cbegin(), rows.cend(), [](const QJsonValue& row) {
                     return row.isString() && row.toString().size() <= 480;
                 }))
            m_smartPlaylist = {{"inspection", inspection.toVariantMap()}};
        if (m_smartPlaylist.contains("inspection"))
            m_playlistStatus = tr("This playlist uses Kodi rules or options Isolde cannot safely edit. The original is preserved.");
        else
            m_playlistStatus = m_smartPlaylist.isEmpty() ? tr("This playlist could not be loaded for editing.") : tr("Playlist loaded.");
        emit changed();
        return true;
    }
    if (stage == 26)
    {
        const auto name = result["name"].toString();
        const bool saved = result["edited"].toBool() && name == m_smartPlaylistName;
        m_playlistStatus = saved ? "Smart playlist saved." : "Kodi did not confirm the change.";
        m_smartPlaylistRevision.clear();
        if (saved)
            emit playlistSaved(name);
        emit changed();
        return true;
    }
    if (stage == 16 || stage == 19)
    {
        handlePlaylistSavedResponse(result, stage);
        emit changed();
        return true;
    }
    if (stage == 32)
    {
        const int count = result["count"].toInt(-1);
        m_playlistStatus = result["restored"].toBool() && count > 0 && count <= 256
                               ? (result["queue"].toString() == "audio" ? tr("Kodi audio queue restored · %1 items")
                                                                          : tr("Kodi video queue restored · %1 items")).arg(count)
                               : tr("Kodi did not confirm the restored queue.");
        emit changed();
        return true;
    }
    if (stage == 33)
    {
        const auto rows = result["members"];
        const auto array = rows.isArray() ? rows.toArray() : QJsonArray{};
        const auto revision = result["revision"].toString();
        const bool valid = validatePlaylistRows(array, stage) &&
                           QRegularExpression("^[0-9a-f]{64}$").match(revision).hasMatch();
        if (!valid)
        {
            m_playlistStatus = "Kodi returned invalid playlist data. Reload before retrying.";
            m_queueOperationInProgress = false;
            m_busy = false;
            emit changed();
            return true;
        }
        m_queueMembers = array.toVariantList();
        m_queueRevision = revision;
        m_stage = 35;
        m_busy = true;
        request("Isolde.AddPlaylistEntry",
                {{"name", m_queueSaveName}, {"mediaType", m_addEntryMediaType},
                 {"mediaId", m_addEntryMediaId}, {"revision", m_queueRevision}});
        return true;
    }
    const auto rows = result[stage == 17 ? "items" : "members"];
    const auto array = rows.isArray() ? rows.toArray() : QJsonArray{};
    const bool valid = validatePlaylistRows(array, stage) &&
                       (stage != 18 || !array.isEmpty()) &&
                       (stage != 17 ||
                        (result["total"].isDouble() &&
                         result["total"].toDouble() >= double(array.size()) &&
                         result["total"].toDouble() <= 10000000));
    applyPlaylistResult(result, stage, valid);
    emit changed();
    return true;
}

void
KodiMedia::handlePlaylistSavedResponse(const QJsonObject& result, int stage)
{
    const bool ok = result[stage == 16 ? "edited" : "reordered"].toBool();
    m_playlistStatus =
        ok ? "Playlist saved in Kodi." : "Kodi did not confirm the change. Reload before retrying.";
}

bool
KodiMedia::validatePlaylistRows(const QJsonArray& rows, int stage)
{
    const int maxSize = stage == 17 ? 50 : 256;
    if (rows.size() > maxSize)
        return false;
    for (int i = 0; i < rows.size(); ++i)
    {
        const auto row = rows[i].toObject();
        const auto title = row["title"].toString();
        if (title.isEmpty() || title.size() > 160)
            return false;
        if (stage == 17)
        {
            if (!QStringList{"movie", "tvshow", "episode"}.contains(row["mediaType"].toString()) ||
                row["mediaId"].toInt() <= 0)
                return false;
        }
        else
        {
            if (!row["index"].isDouble() || row["index"].toDouble() != i)
                return false;
        }
    }
    return true;
}

void
KodiMedia::applyPlaylistResult(const QJsonObject& result, int stage, bool valid)
{
    const auto array = result[stage == 17 ? "items" : "members"].toArray();
    if (stage == 18)
        valid = valid && QRegularExpression("^[0-9a-f]{64}$").match(result["revision"].toString()).hasMatch();
    if (!valid)
    {
        m_playlistStatus = "Kodi returned invalid playlist data. Reload before retrying.";
        return;
    }
    if (stage == 17)
    {
        m_playlistRuleRevision = result["revision"].toString();
        m_playlistPreviewReady = true;
        m_playlistPreview = array.toVariantList();
        m_playlistStatus =
            QString("Preview · %1 of %2 items · not saved").arg(array.size()).arg(result["total"].toInt());
    }
    else
    {
        m_playlistMembers = array.toVariantList();
        m_playlistRevision = result["revision"].toString();
        m_playlistStatus =
            "Choose an item, move it with Up/Down, then Confirm. Save order applies the complete draft.";
    }
}

bool
KodiMedia::handlePlaylistSaveResponse(const QJsonObject& result)
{
    m_busy = false;
    releaseSocket();
    const auto filename = result["playlistName"].toString();
    if (m_stage == 31 || m_stage == 35 || m_stage == 36)
    {
        const bool ok = m_stage == 31 ? result["saved"].toBool() && validPlaylistName(filename) &&
                                          filename.endsWith(".m3u8")
                                      : result[m_stage == 35 ? "added" : "removed"].toBool();
        m_queueOperationInProgress = false;
        if (m_stage == 36)
        {
            m_playlistOrderSaved = ok;
            m_playlistRevision.clear();
        }
        if (!ok)
        {
            m_playlistStatus = "Kodi did not confirm the queue change. Reload before retrying.";
            emit changed();
            return true;
        }
        m_playlistStatus = m_stage == 31 ? "Queue saved as playlist." :
                            (m_stage == 35 ? "Entry added to playlist." : "Entry removed from playlist.");
        if (m_stage == 31)
        {
            emit playlistSaved(filename);
            emit playlistCatalogChanged();
        }
        emit changed();
        return true;
    }
    if (!result["saved"].toBool() || !validPlaylistName(filename) || !filename.startsWith("Isolde-"))
    {
        m_playlistStatus =
            "Kodi returned an invalid playlist-save acknowledgement. Refresh the playlist list before retrying.";
        emit changed();
        return true;
    }
    m_playlistStatus = "Playlist saved in Kodi · " + result["name"].toString();
    emit changed();
    emit playlistSaved(filename);
    return true;
}

bool
KodiMedia::handlePlaylistRenameResponse(const QJsonObject& result)
{
    m_busy = false;
    releaseSocket();
    if (!result["renamed"].toBool())
    {
        m_playlistStatus = "Kodi did not confirm the playlist rename. Previous playlists are unchanged.";
        emit changed();
        return true;
    }
    m_playlistStatus = "Playlist renamed in Kodi · " + result["newName"].toString();
    emit changed();
    emit playlistCatalogChanged();
    return true;
}

bool
KodiMedia::handlePlaylistDeleteResponse(const QJsonObject& result)
{
    m_busy = false;
    releaseSocket();
    if (!result["deleted"].toBool())
    {
        m_playlistStatus = "Kodi did not confirm the playlist deletion. Previous playlists are unchanged.";
        emit changed();
        return true;
    }
    m_playlistStatus = "Playlist deleted from Kodi · " + result["name"].toString();
    emit changed();
    emit playlistCatalogChanged();
    return true;
}

// Clear the old revision after reordering so it cannot be reused.
bool
KodiMedia::handlePlaylistReorderResponse(const QJsonObject& result)
{
    m_playlistRevision.clear();
    m_busy = false;
    releaseSocket();
    if (!result["reordered"].toBool())
    {
        m_playlistStatus = "Kodi did not confirm the playlist reorder. Previous playlists are unchanged.";
        emit changed();
        return true;
    }
    m_playlistOrderSaved = true;
    m_playlistStatus = "Playlist reordered in Kodi · " + result["name"].toString();
    emit changed();
    return true;
}

bool
KodiMedia::handleSubtitleLoadResponse(const QJsonObject& result)
{
    m_busy = false;
    releaseSocket();
    m_playbackStatus = result.value("loaded").toBool()
                           ? QStringLiteral("Subtitle loaded in Kodi.")
                           : QStringLiteral("Kodi did not confirm loading the subtitle.");
    emit changed();
    return true;
}

bool
KodiMedia::handleSubtitleTracksResponse(const QJsonObject& result)
{
    const auto tracks = result.value(QStringLiteral("tracks")).toArray();
    if (tracks.size() > 64 || !result.value(QStringLiteral("enabled")).isBool())
    {
        fail(QStringLiteral("Kodi returned an invalid subtitle track response."));
        return true;
    }
    QVariantList normalized;
    for (const auto& value : tracks)
    {
        if (!value.isObject())
            continue;
        const auto track = value.toObject();
        if (!track.value(QStringLiteral("id")).isDouble() || track.value(QStringLiteral("id")).toInt(-1) < 0)
            continue;
        normalized.append(
            QVariantMap{{QStringLiteral("id"), track.value(QStringLiteral("id")).toInt()},
                        {QStringLiteral("name"), track.value(QStringLiteral("name")).toString()},
                        {QStringLiteral("language"), track.value(QStringLiteral("language")).toString()},
                        {QStringLiteral("external"), track.value(QStringLiteral("external")).toBool()},
                        {QStringLiteral("selected"), track.value(QStringLiteral("selected")).toBool()}});
    }
    m_subtitleTracks = normalized;
    m_busy = false;
    releaseSocket();
    m_subtitleStatus = m_stage == 14
                           ? QStringLiteral("%1 subtitle track(s) discovered from Kodi.").arg(normalized.size())
                           : QStringLiteral("Kodi subtitle selection updated.");
    emit changed();
    return true;
}

bool
KodiMedia::handlePlaybackStatusResponse(const QJsonObject& result)
{
    if (!validatePlaybackState(result))
        return true;
    const auto state = result.value("state").toString();
    m_busy = false;
    releaseSocket();
    applyPlaybackCommonFields(result);
    if (state == "starting" || state == "playing" || state == "paused")
    {
        handlePlaybackPlayingState(result, state);
    }
    else
    {
        if (handlePlaybackStoppedState(result, state))
            return true;
    }
    emit changed();
    handleChannelSurfRequest(result);
    flushPendingControl();
    return true;
}

bool
KodiMedia::validatePlaybackState(const QJsonObject& result)
{
    const auto state = result.value("state").toString();
    if (!QStringList{"starting", "playing", "paused", "ended", "failed", "replaced", "idle"}.contains(state) ||
        !result.value("home").isBool())
    {
        fail("Invalid playback status.");
        return false;
    }
    return true;
}

void
KodiMedia::applyPlaybackCommonFields(const QJsonObject& result)
{
    // A restored queue supplies its identities through Kodi, independently of the browsing selection.
    const auto kind = result.value("queueMediaType").toString();
    const int id = result.value("queueMediaId").toInt();
    if (m_orderedVideoPage && id > 0 && QStringList{"movie", "episode", "musicvideo", "song"}.contains(kind))
    {
        m_playingKind = kind;
        m_playingId = id;
    }
    m_playbackStatus = m_presentationError.isEmpty() ? result.value("state").toString() : m_presentationError;
    m_playbackCanPause = result.value("canPause").isBool() && result.value("canPause").toBool();
    m_playbackCanSeek = result.value("canSeek").isBool() && result.value("canSeek").toBool();
    m_playbackTimeline = {{"title", result.value("title").toString().left(256)},
                          {"state", result.value("state").toString()}};
    if (m_orderedVideoPage && result.value("queuePrevious").isBool() && result.value("queueNext").isBool())
    {
        m_playbackTimeline.insert("nativeQueue", true);
        m_playbackTimeline.insert("queuePrevious", result.value("queuePrevious").toBool());
        m_playbackTimeline.insert("queueNext", result.value("queueNext").toBool());
        const int slot = result.value("queuePosition").toInt(-1);
        if (slot >= 0 && slot < 256)
            m_playbackTimeline.insert("queuePosition", slot);
    }
    const int duration = result.value("duration").toInt(-1);
    const int position = result.value("position").toInt(-1);
    if (duration > 0 && duration <= 604800 && position >= 0 && position <= duration)
    {
        m_playbackTimeline.insert("duration", duration);
        m_playbackTimeline.insert("position", position);
    }
    if (result.value("controlError").isString())
        m_playbackStatus = result.value("controlError").toString().left(512);
    if (result.value("state").toString() == "failed" && result.value("reason").isString())
        m_playbackStatus = result.value("reason").toString().left(512);
}

void
KodiMedia::handlePlaybackPlayingState(const QJsonObject& result, const QString& state)
{
    m_playbackPoll.start();
    const auto optionRequest = result["optionsRequest"].toInt();
    if (optionRequest > 0 && optionRequest != m_optionsRequest)
    {
        m_optionsRequest = optionRequest;
        const auto generation = m_generation;
        QTimer::singleShot(0,
                           this,
                           [this, generation]
                           {
                               if (generation == m_generation && m_playbackActive)
                                   emit playbackOptionsRequested();
                           });
    }
    // Keep the Isolde surface visible while Kodi resolves and opens the owned item.
    if (state != "starting" && !m_playbackVisible)
    {
        m_adjacentTransition = false;
        m_playbackVisible = true;
        emit playbackStarted();
    }
}

bool
KodiMedia::handlePlaybackStoppedState(const QJsonObject& result, const QString& state)
{
    // Reuse the paged adjacent-title transition only for a natural end in an ordered season.
    const bool autoNext = !m_orderedVideoPage && m_nextEpisodeOptIn && m_stage == 6 && m_playingKind == "episode" &&
                          m_mediaKind == "episodes" && m_viewKind == "all" && m_showId > 0 && m_season >= 0 &&
                          (m_sortField.isEmpty() || (m_sortField == "episode" && m_sortOrder == "ascending")) &&
                          state == "ended" && result.value("naturalEnd").toBool() &&
                          !m_returnHomeRequested && !result.value("home").toBool() && playbackCanNext();
    if (autoNext)
    {
        m_adjacentGlobal = m_pageStart + m_selectedIndex + 1;
        m_adjacentTransition = true;
    }
    m_playbackPoll.stop();
    m_playbackActive = m_playbackVisible = false;
    m_playbackInBackground = false;
    m_orderedVideoPage = false;
    m_audioOffset = m_subtitleDelay = 0;
    m_chapters.clear();
    m_chaptersStatus.clear();
    m_musicOptions.clear();
    m_playbackSpeed = 1.0;
    m_subtitleTracks.clear();
    m_lastPlaybackNaturalEnd =
        state == "ended" && result.value("naturalEnd").isBool() && result.value("naturalEnd").toBool();
    if (m_stage == 5 && m_scheduledPlayback && state == "failed" && !result.value("home").toBool() &&
        result.value("availability") == "unavailable")
        emit scheduledMediaUnavailable(m_scheduledKind, m_scheduledId);
    if (state == "failed")
        emit playbackFailed(m_playbackStatus);
    if (handleAdjacentTitle(result, state))
        return true;
    m_adjacentGlobal = m_adjacentAfterRead = -1;
    m_adjacentTransition = false;
    const bool home = result.value("home").toBool() || m_returnHomeRequested;
    m_returnHomeRequested = false;
    emit playbackReturned(home);
    handlePlaybackEnded(result, state);
    return false;
}

bool
KodiMedia::handleAdjacentTitle(const QJsonObject& result, const QString& state)
{
    if (state == "ended" && m_adjacentGlobal >= 0 && !m_returnHomeRequested && !result.value("home").toBool())
    {
        m_adjacentAfterRead = m_adjacentGlobal;
        m_adjacentGlobal = -1;
        m_playbackStatus = "Loading the adjacent title from the same library view…";
        const auto generation = m_generation;
        const int target = m_adjacentAfterRead;
        QTimer::singleShot(0,
                           this,
                           [this, generation, target]
                           {
                               if (generation == m_generation && m_adjacentTransition && !m_busy &&
                                   !m_playbackActive)
                               {
                                   m_selectedIndex = target % 50;
                                   loadPage((target / 50) * 50);
                               }
                           });
        emit changed();
        return true;
    }
    return false;
}

void
KodiMedia::handlePlaybackEnded(const QJsonObject& result, const QString& state)
{
    Q_UNUSED(result);
    if (state == "ended" && !m_scheduledPlayback)
    {
        const auto generation = m_generation;
        QTimer::singleShot(1200,
                           this,
                           [this, generation]
                           {
                               if (generation == m_generation && m_connected && !m_busy && !m_playbackActive)
                                   loadPage(m_pageStart);
                           });
    }
}

void
KodiMedia::handleChannelSurfRequest(const QJsonObject& result)
{
    const auto surfRequest = result.value("channelRequest");
    if (m_playbackActive && surfRequest.isDouble() && surfRequest.toDouble() == surfRequest.toInt() &&
        surfRequest.toInt() > 0 && surfRequest.toInt() != m_lastGuideSurfRequest &&
        result.value("channelDelta").isDouble() &&
        (result.value("channelDelta").toDouble() == 1 || result.value("channelDelta").toDouble() == -1))
    {
        m_lastGuideSurfRequest = surfRequest.toInt();
        const int direction = result.value("channelDelta").toInt();
        const auto generation = m_generation;
        QTimer::singleShot(0,
                           this,
                           [this, direction, generation]
                           {
                               if (generation == m_generation && m_playbackActive)
                                   emit guideSurfRequested(direction);
                           });
    }
}

void
KodiMedia::flushPendingControl()
{
    if (!m_pendingControl.isEmpty())
    {
        const auto action = m_pendingControl;
        m_pendingControl.clear();
        const auto generation = m_generation;
        QTimer::singleShot(0,
                           this,
                           [this, action, generation]
                           {
                               if (generation == m_generation)
                                   playbackControl(action);
                           });
    }
}

bool
KodiMedia::handleQuitResponse(const QJsonObject& result)
{
    const bool accepted = result.value("result") == "OK";
    m_busy = false;
    releaseSocket();
    emit quitReply(accepted);
    return true;
}

bool
KodiMedia::handleManualMovieResponse(const QJsonObject& result)
{
    const bool shows = m_manualType == "tvshow";
    const auto item = result.value(shows ? "tvshowdetails" : "moviedetails").toObject();
    const auto idKey = shows ? QString("tvshowid") : QString("movieid");
    if (item.value(idKey).toInt(-1) != m_manualCurrentId || item.value("title").toString().isEmpty())
    {
        m_timeout.stop();
        releaseSocket();
        ++m_manualMissingCount;
        const auto generation = m_generation;
        QTimer::singleShot(0,
                           this,
                           [this, generation]
                           {
                               if (generation == m_generation && m_busy && m_stage == 8)
                                   loadNextManualMovie();
                           });
        return true;
    }
    auto entry = item.toVariantMap();
    entry["mediaType"] = shows ? "tvshow" : "movie";
    entry["mediaId"] = m_manualCurrentId;
    addVideoWatchState(entry, item, entry.value("mediaType").toString());
    m_manualResults.append(entry);
    releaseSocket();
    const auto generation = m_generation;
    QTimer::singleShot(0,
                       this,
                       [this, generation]
                       {
                           if (generation == m_generation && m_busy && m_stage == 8)
                               loadNextManualMovie();
                       });
    return true;
}

bool
KodiMedia::handleScanResponse(const QJsonObject& result)
{
    if (m_stage == 2)
    {
        if (result.value("result") != "OK")
        {
            fail("Kodi did not accept the scan.");
            return true;
        }
        m_stage = 3;
        m_scanStatus = "Scan requested. Waiting for Kodi's scan status…";
    }
    else
    {
        const auto scanning = result.value("Library.IsScanning" + m_scanKind);
        if (!scanning.isBool())
        {
            fail("Kodi returned an invalid scan status.");
            return true;
        }
        ++m_scanPolls;
        m_observedScan = m_observedScan || scanning.toBool();
        if ((!scanning.toBool() && (m_observedScan || m_scanPolls >= 5)) || m_scanPolls >= 1800)
        {
            m_scanStatus = scanning.toBool() ? "Kodi is still scanning. Monitoring stopped after 30 minutes."
                               : m_observedScan  ? "Kodi finished scanning. Your files were not moved or renamed."
                                                 : "Kodi accepted the scan and is idle. A short scan may have finished "
                                                   "between checks; new library items are not guaranteed.";
            m_busy = false;
            releaseSocket();
            refresh();
            return true;
        }
        if (scanning.toBool())
            m_scanStatus = m_scanKind == "Music"
                               ? "Kodi is scanning configured music folders and tags. You can keep using Isolde."
                               : "Kodi is scanning configured video folders. You can keep using Isolde.";
    }
    releaseSocket();
    emit changed();
    const auto generation = m_generation;
    QTimer::singleShot(1000,
                       this,
                       [this, generation]
                       {
                           if (m_busy && generation == m_generation)
                               request("XBMC.GetInfoBooleans",
                                       {{"booleans", QJsonArray{"Library.IsScanning" + m_scanKind}}});
                       });
    return true;
}

bool
KodiMedia::handleCleanResponse(const QJsonObject& result)
{
    m_timeout.stop();
    releaseSocket();
    m_busy = false;
    ++m_generation;
    if (result.value("result") != "OK")
    {
        m_cleanStatus = "Kodi did not accept the clean.";
        emit changed();
        return true;
    }
    m_cleanStatus = "Kodi accepted the clean. Library files were not moved or deleted.";
    refresh();
    emit changed();
    return true;
}

bool
KodiMedia::handleVersionResponse(const QJsonObject& result)
{
    if (result.value("version").toObject().value("major").toInt() != 13)
    {
        fail("This Kodi API version has not been validated. Open Kodi directly for now.");
        return true;
    }
    m_stage = 1;
    const auto generation = m_generation;
    QTimer::singleShot(0,
                       this,
                       [this, generation]
                       {
                           if (!m_busy || generation != m_generation)
                               return;
                           loadPage(m_requestedStart);
                       });
    return true;
}

bool
KodiMedia::validateLibraryPaging(const QJsonArray& entries, int total, const QJsonObject& limits)
{
    const int maxSize = m_mediaKind == "playlists" ? 128 : m_mediaKind == "history" ? m_historyLimit : 50;
    if (entries.size() > maxSize || total < 0)
        return false;
    if (limits.value("start").toInt(-1) != m_requestedStart)
        return false;
    if (limits.value("end").toInt(-1) != m_requestedStart + entries.size())
        return false;
    if (total < m_requestedStart + entries.size())
        return false;
    if (entries.isEmpty() && total > m_requestedStart)
        return false;
    return true;
}

bool
KodiMedia::validateAndNormalizeEntries(const QJsonArray& entries, const QString& defaultType,
                                       QVariantList& normalized, QSet<QString>& ids)
{
    for (const auto& value : entries)
    {
        auto entry = normalizeLibraryEntry(value, QString(), defaultType);
        if (entry.isEmpty())
            continue;
        const QString type = entry.value("mediaType").toString();
        if ((m_viewKind == "playlist" || m_viewKind == "node") &&
            !(m_mediaKind == "movies" ? QStringList{"movie"} : QStringList{"tvshow", "episode"}).contains(type))
        {
            fail("Kodi returned an invalid playlist media kind.");
            return false;
        }
        if ((m_mediaKind == "playlists" || m_mediaKind == "musicplaylists") &&
            !validPlaylistName(entry.value("playlistName").toString()))
        {
            fail("Kodi returned an invalid playlist name.");
            return false;
        }
        if (m_mediaKind == "nodes" && (!validLibraryNodeName(entry.value("nodeName").toString()) ||
            !QStringList{"movies", "shows"}.contains(entry.value("kind").toString())))
        {
            fail(tr("Kodi returned an invalid library node."));
            return false;
        }
        const auto identityKey = m_mediaKind == "seasons" ? "season" : QString(type) + "id";
        const int identity = entry.value(identityKey, -1).toInt();
        const auto queueIndex = entry.value("queueIndex", -1).toInt();
        if (m_mediaKind == "audioqueue" && queueIndex != m_requestedStart + normalized.size())
        {
            fail(tr("Kodi returned an invalid audio queue position."));
            return false;
        }
        const auto identityToken = type + ":" + QString::number(m_mediaKind == "audioqueue" ? queueIndex : identity);
        if (identity < (m_mediaKind == "seasons" ? 0 : 1) || ids.contains(identityToken))
        {
            fail("Kodi returned invalid or duplicate library identities.");
            return false;
        }
        ids.insert(identityToken);
        normalized.append(entry);
    }
    return true;
}

bool
KodiMedia::handleLibraryListResponse(const QJsonObject& result)
{
    if (m_mediaKind == "audioqueue")
        m_audioQueueRevision = result["queueRevision"].toString();
    if (m_mediaKind == "listeningchart")
        m_listeningEnabled = result["listeningEnabled"].toBool();
    const auto listKey = resolveLibraryListKey();
    const auto limits = result.value("limits").toObject();
    if (!result.value(listKey).isArray() && !(result.value(listKey).isUndefined() && limits.value("total").isDouble() &&
                                              limits.value("total").toInt(-1) == 0))
    {
        fail("Kodi returned an invalid library list.");
        return true;
    }
    const auto entries = result.value(listKey).toArray();
    const int total = limits.value("total").toInt(-1);
    if (entries.isEmpty() && total >= 0 && total < m_requestedStart)
    {
        const auto generation = m_generation;
        QTimer::singleShot(0,
                           this,
                           [this, generation]
                           {
                               if (m_busy && generation == m_generation)
                                   loadPage(0);
                           });
        return true;
    }
    if (!validateLibraryPaging(entries, total, limits))
    {
        fail("Kodi returned invalid library paging information. Refresh to retry.");
        return true;
    }
    m_pageStart = m_requestedStart;
    m_pageCount = static_cast<int>(entries.size());
    m_totalMovies = total;
    const auto defaultType = resolveDefaultType();
    QVariantList normalized;
    QSet<QString> ids;
    if (!validateAndNormalizeEntries(entries, defaultType, normalized, ids))
        return true;
    if (processHistoryLibraryResults(normalized))
        return true;
    m_movies = normalized;
    restoreHistorySelection();
    // Kodi can reorder the saved page while the child is open. Prefer the original identity over its old index.
    if (m_returnSelectionId > 0)
    {
        for (int index = 0; index < m_movies.size(); ++index)
        {
            const auto row = m_movies[index].toMap();
            if (row.value("mediaId").toInt() == m_returnSelectionId &&
                row.value("mediaType").toString() == m_returnSelectionType)
            {
                m_selectedIndex = index;
                break;
            }
        }
        m_returnSelectionId = -1;
    }
    m_selectedIndex = qBound(-1, m_selectedIndex, qMax(-1, int(m_movies.size()) - 1));
    m_status = computeLibraryStatus();
    m_busy = false;
    m_connected = true;
    releaseSocket();
    finishAdjacent();
    emit changed();
    handlePendingLibraryActions();
    return true;
}

QString
KodiMedia::resolveLibraryListKey() const
{
    return m_mediaKind == "history" ? (m_recentEpisodes ? "episodes" : "movies")
            : m_mediaKind == "shows" ? "tvshows"
            : m_mediaKind == "musicgenres" ? "genres"
                                     : m_mediaKind;
}

QString
KodiMedia::resolveDefaultType() const
{
    return (m_mediaKind == "playlists" || m_mediaKind == "musicplaylists") ? "playlist"
            : m_mediaKind == "nodes" ? "node"
            : m_mediaKind == "channels" ? "channel"
            : m_mediaKind == "albums"   ? "album"
            : m_mediaKind == "artists"  ? "artist"
            : m_mediaKind == "musicgenres" ? "genre"
            : m_mediaKind == "sets"     ? "set"
            : (m_mediaKind == "songs" || m_mediaKind == "listeningchart" || m_mediaKind == "audioqueue") ? "song"
            : m_mediaKind == "musicvideos" ? "musicvideo"
            : m_mediaKind == "history"  ? (m_recentEpisodes ? "episode" : "movie")
            : m_mediaKind == "movies"   ? "movie"
            : m_mediaKind == "shows"    ? "tvshow"
            : m_mediaKind == "seasons"  ? "season"
                                        : "episode";
}

QVariantMap
KodiMedia::normalizeLibraryEntry(const QJsonValue& value, const QString& /*type*/, const QString& defaultType)
{
    const auto item = value.toObject();
    auto entry = item.toVariantMap();
    const QString type =
        (m_viewKind == "playlist" || m_viewKind == "node") ? entry.value("playlistMediaType").toString() : QString(defaultType);
    entry["mediaType"] = type;
    entry["mediaId"] = entry.value(QString(type) + "id", -1);
    if (type == "set" && entry.value("title").toString().isEmpty())
        entry["title"] = entry.value("label");
    addVideoWatchState(entry, item, type);
    if (m_mediaKind == "history")
    {
        const auto date = entry.value("lastplayed").toString();
        const auto parsed = QDateTime::fromString(date, "yyyy-MM-dd HH:mm:ss");
        if (!parsed.isValid() || parsed.toString("yyyy-MM-dd HH:mm:ss") != date || date < "1970-01-02 00:00:00")
            return {};
        entry["viewedAt"] = date;
        entry["providerId"] = "kodi";
    }
    if (entry.value("title").toString().isEmpty())
        entry["title"] = m_mediaKind == "seasons"
                             ? (entry.value("season").toInt() == 0 ? QString("Specials")
                                                                   : "Season " + QString::number(entry.value("season").toInt()))
                             : entry.value("label");
    if (m_mediaKind == "channels")
    {
        // Match the Guide's fail-closed policy before channel metadata reaches a skin.
        if (!item.value("hidden").isBool() || !item.value("locked").isBool() ||
            item.value("hidden").toBool() || item.value("locked").toBool())
            return {};
        const auto now = entry.value("broadcastnow").toMap(), next = entry.value("broadcastnext").toMap();
        entry["title"] =
            QString::number(entry.value("channelnumber").toInt()) + " · " + entry.value("title").toString();
        entry["subtitle"] =
            now.value("title").toString() +
            (next.value("title").toString().isEmpty() ? QString() : " · Next: " + next.value("title").toString());
        entry["plot"] = now.value("plot");
    }
    return entry;
}

bool
KodiMedia::processHistoryLibraryResults(QVariantList& normalized)
{
    if (m_mediaKind != "history")
        return false;
    m_recentResults.append(normalized);
    if (!m_recentEpisodes)
    {
        m_recentEpisodes = true;
        releaseSocket();
        const auto generation = m_generation;
        QTimer::singleShot(0,
                           this,
                           [this, generation]
                           {
                               if (m_busy && generation == m_generation)
                                   loadPage(0);
                           });
        return true;
    }
    m_recentResults.append(m_appOpenings);
    normalized = sortedHistory(m_recentResults, m_historyLimit);
    m_recentResults.clear();
    m_pageStart = 0;
    m_pageCount = static_cast<int>(normalized.size());
    m_totalMovies = static_cast<int>(normalized.size());
    return false;
}

QString
KodiMedia::computeLibraryStatus() const
{
    if (m_movies.isEmpty())
    {
        if (m_mediaKind == "channels")
            return "No TV channels in this profile. Open TV Guide to set up a source, then refresh.";
        if (m_mediaKind == "albums")
            return "No albums in this profile. Open Settings, then Media & Playback to add a music source and scan.";
        if (m_mediaKind == "musicplaylists")
            return tr("No music playlists yet. Add songs to the queue, then choose Save current queue.");
        if (m_mediaKind == "listeningchart")
            return m_listeningEnabled ? tr("No qualifying plays in this time window yet.")
                                      : tr("Enable listening history to start building this chart.");
        if (m_mediaKind == "audioqueue")
            return tr("Your queue is empty. Use a song’s menu to add it.");
        if (m_mediaKind == "history")
            return "Nothing viewed in this profile yet. Kodi viewing history appears here.";
        if (m_viewKind == "all")
            return "No items in this library view. Open Settings, then Media & Playback to add or scan sources.";
        if (m_viewKind == "continue")
            return "No items with saved progress in this profile.";
        return "Not found in your Kodi library.";
    }
    return QString("%1 · %2–%3 of %4")
        .arg(browseTitle())
        .arg(m_pageStart + 1)
        .arg(m_pageStart + m_movies.size())
        .arg(m_totalMovies);
}

void
KodiMedia::handlePendingLibraryActions()
{
    if (m_pendingMovie > 0)
    {
        const int movie = m_pendingMovie;
        m_pendingMovie = 0;
        const auto generation = m_generation;
        QTimer::singleShot(0,
                           this,
                           [this, generation, movie]
                           {
                               if (generation != m_generation)
                                   return;
                               bool listed = false;
                               for (const auto& entry : m_movies)
                                   listed |= entry.toMap().value("movieid").toInt() == movie;
                               if (listed)
                                   playMovie(movie, true);
                               else
                               {
                                   m_status =
                                       "This movie is no longer in the current collection page. Choose a movie from "
                                       "the refreshed list.";
                                   emit changed();
                               }
                           });
    }
    if (m_pendingShow > 0)
    {
        const int tvShowId = m_pendingShow;
        m_pendingShow = 0;
        const auto generation = m_generation;
        QTimer::singleShot(
            0,
            this,
            [this, generation, tvShowId]
            {
                if (generation != m_generation)
                    return;
                for (int index = 0; index < m_movies.size(); ++index)
                {
                    if (m_movies[index].toMap().value("tvshowid").toInt() == tvShowId)
                    {
                        m_selectedIndex = index;
                        activate(index);
                        return;
                    }
                }
                m_status = "This show is no longer in the selected collection. Choose a show from the refreshed list.";
                emit changed();
            });
    }
    if (!m_pendingDirectKind.isEmpty())
    {
        const auto kind = m_pendingDirectKind;
        const auto id = m_pendingDirectId;
        const auto resume = m_pendingDirectResume;
        m_pendingDirectKind.clear();
        m_pendingDirectId = 0;
        const auto generation = m_generation;
        QTimer::singleShot(0,
                           this,
                           [this, generation, kind, id, resume]
                           {
                               if (generation == m_generation && !m_busy && !m_playbackActive)
                                   playMedia(kind, id, resume);
                           });
    }
}
