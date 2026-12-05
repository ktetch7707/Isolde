#pragma once
#include <QJsonArray>
#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>
#include <QTimer>
#include <QUuid>
#include <QVariantList>
#include <functional>

class KodiMedia final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QVariantList movies READ movies NOTIFY changed)
    Q_PROPERTY(QVariantList items READ movies NOTIFY changed)
    Q_PROPERTY(QString mediaKind READ mediaKind NOTIFY changed)
    Q_PROPERTY(QString hierarchyLevel READ hierarchyLevel NOTIFY changed)
    Q_PROPERTY(QString browseTitle READ browseTitle NOTIFY changed)
    Q_PROPERTY(int selectedIndex READ selectedIndex WRITE selectIndex NOTIFY changed)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(QString actionGeneration READ actionGeneration NOTIFY changed)
    Q_PROPERTY(QString scanStatus READ scanStatus NOTIFY changed)
    Q_PROPERTY(QString cleanStatus READ cleanStatus NOTIFY changed)
    Q_PROPERTY(int pageStart READ pageStart NOTIFY changed)
    Q_PROPERTY(int totalMovies READ totalMovies NOTIFY changed)
    Q_PROPERTY(bool hasNextPage READ hasNextPage NOTIFY changed)
    Q_PROPERTY(bool playbackActive READ playbackActive NOTIFY changed)
    Q_PROPERTY(QString playbackStatus READ playbackStatus NOTIFY changed)
    Q_PROPERTY(QString playbackMediaType READ playbackMediaType NOTIFY changed)
    Q_PROPERTY(bool playbackCanPrevious READ playbackCanPrevious NOTIFY changed)
    Q_PROPERTY(bool playbackCanNext READ playbackCanNext NOTIFY changed)
    Q_PROPERTY(QString subtitleStatus READ subtitleStatus NOTIFY changed)
    Q_PROPERTY(QVariantList subtitleTracks READ subtitleTracks NOTIFY changed)
    Q_PROPERTY(QVariantMap playbackOptions READ playbackOptions NOTIFY changed)
    Q_PROPERTY(QString playbackOptionsStatus READ playbackOptionsStatus NOTIFY changed)
    Q_PROPERTY(QVariantList librarySources READ librarySources NOTIFY changed)
    Q_PROPERTY(QVariantList sourceScrapers READ sourceScrapers NOTIFY changed)
    Q_PROPERTY(QStringList sourceRoots READ sourceRoots NOTIFY changed)
    Q_PROPERTY(QString sourceStatus READ sourceStatus NOTIFY changed)
    Q_PROPERTY(bool sourcePreviewReady READ sourcePreviewReady NOTIFY changed)
    Q_PROPERTY(bool playbackCanPause READ playbackCanPause NOTIFY changed)
    Q_PROPERTY(bool playbackCanSeek READ playbackCanSeek NOTIFY changed)
    Q_PROPERTY(QVariantMap playbackTimeline READ playbackTimeline NOTIFY changed)
    Q_PROPERTY(int playbackMediaId READ playbackMediaId NOTIFY changed)
    Q_PROPERTY(bool playbackInBackground READ playbackInBackground NOTIFY changed)
    Q_PROPERTY(QString audioQueueRevision READ audioQueueRevision NOTIFY changed)
    Q_PROPERTY(bool nextEpisodeOptIn READ nextEpisodeOptIn NOTIFY changed)
    Q_PROPERTY(int nextUnwatchedCandidateId READ nextUnwatchedId NOTIFY changed)
    Q_PROPERTY(int audioOffset READ audioOffset NOTIFY changed)
    Q_PROPERTY(double playbackSpeed READ playbackSpeed NOTIFY changed)
    Q_PROPERTY(int subtitleDelay READ subtitleDelay NOTIFY changed)
    Q_PROPERTY(QVariantMap musicOptions READ musicOptions NOTIFY changed)
    Q_PROPERTY(QVariantList channelGroups READ pvrGroups NOTIFY changed)
    Q_PROPERTY(QVariantMap channelMembership READ channelMembership NOTIFY changed)
    Q_PROPERTY(QString channelMembershipStatus READ channelMembershipStatus NOTIFY changed)
    Q_PROPERTY(QVariantList chapterRows READ chapters NOTIFY changed)
    Q_PROPERTY(QString chaptersStatus READ chaptersStatus NOTIFY changed)
    Q_PROPERTY(QString viewKind READ viewKind NOTIFY changed)
    Q_PROPERTY(QString viewValue READ viewValue NOTIFY changed)
    Q_PROPERTY(QVariantList collections READ collections NOTIFY changed)
    Q_PROPERTY(QString collectionStatus READ collectionStatus NOTIFY changed)
    Q_PROPERTY(QString playlistStatus READ playlistStatus NOTIFY changed)
    Q_PROPERTY(bool listeningEnabled READ listeningEnabled NOTIFY changed)
    Q_PROPERTY(bool playlistOrderSaved READ playlistOrderSaved NOTIFY changed)
    Q_PROPERTY(QVariantList playlistPreview READ playlistPreview NOTIFY changed)
    Q_PROPERTY(bool playlistPreviewReady READ playlistPreviewReady NOTIFY changed)
    Q_PROPERTY(QVariantMap smartPlaylist READ smartPlaylist NOTIFY changed)
    Q_PROPERTY(QVariantList playlistMembers READ playlistMembers NOTIFY changed)
  public:
    explicit KodiMedia(const QString& profile, QObject* parent = nullptr, const QString& testDirectory = {});
    ~KodiMedia() override;
    Q_INVOKABLE void
    setNextEpisodeOptIn(bool enabled);
    // Identify scoped TV drilldown separately from global episode search and playlists.
    QString hierarchyLevel() const
    {
        if (m_mediaKind == "seasons" && m_showId > 0)
            return QStringLiteral("seasons");
        if (m_mediaKind == "episodes" && m_showId > 0 && m_season >= 0)
            return QStringLiteral("episodes");
        return {};
    }
    QString
    status() const
    {
        return m_status + (m_mediaKind == "history" ? m_historyNotice : QString());
    }
    QVariantList
    movies() const
    {
        return m_movies;
    }
    QVariantList
    items() const
    {
        return m_movies;
    }
    QString
    mediaKind() const
    {
        return m_mediaKind;
    }
    QString
    browseTitle() const;
    QString
    browseTitlePlaylists() const;
    QString
    browseTitlePlaylistView() const;
    QString
    browseTitleHistory() const;
    QString
    browseTitleMusic() const;
    QString
    browseTitleChannels() const;
    QString
    browseTitleManual() const;
    QString
    browseTitleMoviesShows() const;
    QString
    browseTitleSeasons() const;
    QString
    browseTitleEpisodes() const;
    QString
    browseTitleDefault() const;
    int
    selectedIndex() const
    {
        return m_selectedIndex;
    }
    bool
    canGoBack() const
    {
        return !m_history.isEmpty();
    }
    Q_INVOKABLE void
    selectIndex(int index);
    Q_INVOKABLE void
    openLibrary(const QString& kind);
    Q_INVOKABLE void
    savePlaylist(const QString& name);
    /** Saves the current playback queue as a named playlist.
     * @brief Saves the current playback queue as a named playlist.
     * @details Takes the current ordered list of played/queued media items
     * and persists it as a playlist that can later be restored. Rejects if a
     * save is already in progress or the name is invalid.
     * @param name Playlist name (1-80 chars).
     */
    Q_INVOKABLE void
    saveQueue(const QString& name);
    Q_INVOKABLE bool
    appendCurrentQueue(const QString& kind, int id, bool pageRemainder, bool playPage = false,
                       bool queryRemainder = false, bool playNext = false);
    Q_INVOKABLE bool
    canPlayVideoQueryRemainder() const;
    /** Restores a saved playlist as the current playback queue.
     * @brief Restores a saved playlist as the current playback queue.
     * @details Loads playlist members and queues them for playback. Rejects if
     * a restore is already in progress or the playlist cannot be found.
     * @param name Playlist name.
     */
    Q_INVOKABLE void
    restoreQueue(const QString& name, bool play = false);
    // Apply the active profile's listening-history preference or clear its chart events.
    Q_INVOKABLE void configureListeningHistory(bool enabled, bool clear = false);
    // Expose the bridge's opt-in state from the most recent chart response.
    bool listeningEnabled() const { return m_listeningEnabled; }
    // Keep the verified queue revision private to the active profile's shelf and player.
    QString audioQueueRevision() const { return m_audioQueueRevision; }
    // Move an adjacent upcoming slot against the last rendered queue.
    Q_INVOKABLE void moveAudioQueue(int index, int direction);
    // Open a reviewed slot using the shared audio player.
    void playAudioQueue(int index, const QString& revision);
    void playListeningChart(const QJsonArray& songs, int selectedSong);
    // Return to Isolde while the owned music session keeps playing.
    Q_INVOKABLE bool backgroundAudio();
    // Supply the current song identity to the shared artwork provider.
    int playbackMediaId() const { return m_playbackActive ? m_playingId : 0; }
    // Let the shell route navigation to the page when music is in the background.
    bool playbackInBackground() const { return m_playbackActive && m_playbackInBackground; }
    /** Adds an entry to a playlist.
     * @brief Adds an entry to a playlist.
     * @details Appends a media item to the playlist's member list. Uses
     * revision-based stale-write protection.
     * @param name Playlist name.
     * @param mediaType Media type ("movie", "episode", "song").
     * @param mediaId Media item ID.
     */
    Q_INVOKABLE void
    addPlaylistEntry(const QString& name, const QString& mediaType, int mediaId);
    /** Removes an entry from a playlist by index.
     * @brief Removes an entry from a playlist by index.
     * @details Removes the member at the given index. Uses revision-based
     * stale-write protection.
     * @param name Playlist name.
     * @param index Zero-based member index.
     */
    Q_INVOKABLE void
    removePlaylistEntry(const QString& name, int index);
    /** Sets shuffle mode for music playback.
     * @brief Sets shuffle mode for music playback.
     * @details Toggles shuffle on/off for the current music queue through
     * Kodi's player. Rejects when no music is playing.
     * @param enabled Whether shuffle is enabled.
     */
    Q_INVOKABLE void
    setShuffle(bool enabled);
    /** Sets repeat mode for music playback.
     * @brief Sets repeat mode for music playback.
     * @details Cycles repeat mode (off / one / all) for the current music
     * queue through Kodi's player. Rejects when no music is playing.
     * @param mode Repeat mode string ("off", "one", "all").
     */
    Q_INVOKABLE void
    setRepeatMode(const QString& mode);
    /** Returns whether shuffle is enabled.
     * @brief Returns shuffle state.
     * @return true when shuffle is enabled.
     */
    Q_INVOKABLE bool
    shuffleEnabled() const;
    /** Returns the current repeat mode.
     * @brief Returns repeat mode.
     * @return Repeat mode string ("off", "one", "all").
     */
    Q_INVOKABLE QString
    repeatMode() const;
    /** Loads lyrics for the current song.
     * @brief Loads lyrics for the current song.
     * @details Requests lyrics from Kodi's lyrics add-on or embedded tags.
     * Returns empty when no lyrics provider is available. Skinnable slot.
     * @return Lyrics text or empty string when unavailable.
     */
    Q_INVOKABLE QString
    loadLyrics();
    /** Returns whether a lyrics provider is available.
     * @brief Returns lyrics availability.
     * @return true when lyrics can be loaded.
     */
    Q_INVOKABLE bool
    lyricsAvailable() const;
    /** Loads visualization for the current song.
     * @brief Loads visualization for the current song.
     * @details Requests the current visualization add-on and state from Kodi.
     * Returns empty when no visualization provider is available. Skinnable slot.
     * @return Visualization name or empty string when unavailable.
     */
    Q_INVOKABLE QString
    loadVisualization();
    /** Returns whether a visualization provider is available.
     * @brief Returns visualization availability.
     * @return true when visualization can be loaded.
     */
    Q_INVOKABLE bool
    visualizationAvailable() const;
    Q_INVOKABLE void
    setLyricsAvailable(bool available);
    Q_INVOKABLE void
    setLyricsText(const QString& text);
    Q_INVOKABLE void
    setVisualizationAvailable(bool available);
    Q_INVOKABLE void
    setVisualizationName(const QString& name);
    Q_INVOKABLE void
    setPlayingKind(const QString& kind);
    Q_INVOKABLE void
    setQueueMembers(const QVariantList& members);
    /** Starts a picture slideshow from a source path.
     * @brief Starts a picture slideshow.
     * @details Launches Kodi's slideshow for a picture source path. Rejects
     * when no pictures source is configured or playback is active.
     * @param path Absolute picture source path.
     * @return true when slideshow was requested, false otherwise.
     */
    Q_INVOKABLE bool
    startSlideshow(const QString& path);
    /** Returns whether a slideshow is active.
     * @brief Returns slideshow state.
     * @return true when a slideshow is active.
     */
    Q_INVOKABLE bool
    slideshowActive() const;
    Q_INVOKABLE void loadSmartPlaylist(const QString& name);
    Q_INVOKABLE void previewSmartPlaylist(const QVariantMap& draft);
    Q_INVOKABLE void saveLibraryNode(const QVariantMap& draft);
    Q_INVOKABLE void saveSmartPlaylist(const QString& name, const QVariantMap& draft);
    // Expose loaded rules separately from the preview's matching media rows.
    QVariantMap smartPlaylist() const { return m_smartPlaylist; }
    Q_INVOKABLE void
    renamePlaylist(const QString& name, const QString& newName);
    Q_INVOKABLE void renamePlaylistTitle(const QString& name, const QString& title);
    Q_INVOKABLE void
    deletePlaylist(const QString& name);
    Q_INVOKABLE void
    reorderPlaylist(const QString& name, const QVariantList& order);
    Q_INVOKABLE void
    sortPlaylist(const QString& name, const QString& sort, const QString& direction);
    Q_INVOKABLE void
    editPlaylist(const QString& name, const QString& view, const QString& value);
    Q_INVOKABLE void
    previewPlaylist(const QString& name, const QString& view, const QString& value);
    Q_INVOKABLE void
    loadPlaylistMembers(const QString& name);
    QVariantList
    playlistPreview() const
    {
        return m_playlistPreview;
    }
    bool
    playlistPreviewReady() const
    {
        return m_playlistPreviewReady;
    }
    QVariantList
    playlistMembers() const
    {
        return m_playlistMembers;
    }
    QString
    playlistStatus() const
    {
        return m_playlistStatus;
    }
    // Let the editor keep its draft open unless Kodi confirmed the current order save.
    bool playlistOrderSaved() const { return m_playlistOrderSaved; }
    void
    openPlaylists();
    static bool
    validPlaylistName(const QString& name);
    static bool validLibraryNodeName(const QString& name);
    bool
    activateCanProceed(int index);
    void
    activateAlbum(const QVariantMap& item);
    void
    activateShowSeason(const QVariantMap& item);
    Q_INVOKABLE void
    openView(const QString& kind, const QString& view, const QString& value = {});
    bool
    openViewValid(const QString& kind, const QString& view, const QString& value);
    bool
    openViewCanNavigate() const;
    bool
    openViewValidKind(const QString& kind);
    bool
    openViewValidView(const QString& view);
    bool
    openViewValidPlaylist(const QString& kind, const QString& view, const QString& value);
    bool
    openViewValidAlbumsChannels(const QString& kind, const QString& view, const QString& value);
    bool
    openViewValidHistory(const QString& kind, const QString& view, const QString& value);
    bool
    openViewValidEpisodes(const QString& kind, const QString& view);
    bool
    openViewValidValueLength(const QString& value);
    bool
    openViewValidTagGenre(const QString& value, const QString& view);
    void
    openHistory(int count);
    void
    setAppOpenings(const QVariantList& items);
    void
    setHistoryNotice(const QString& notice)
    {
        if (m_retired || m_historyNotice == notice)
            return;
        m_historyNotice = notice;
        emit changed();
    }
    // Permanent profile teardown; unlike an unavailable bridge, this cannot retry.
    void
    retire(const QString& reason);
    Q_INVOKABLE void
    openShowResult(const QString& query, int tvShowId, int pageStart = 0);
    Q_INVOKABLE void
    playMedia(const QString& kind, int id, bool resume = true);
    Q_INVOKABLE void
    loadSubtitle(const QString& path);
    Q_INVOKABLE void
    refreshSubtitleTracks();
    Q_INVOKABLE void
    setSubtitleTrack(int trackId);
    // Guide coordinator only: explicit broadcast offset, never saved resume.
    bool
    playScheduled(const QString& kind, int id, int offsetSeconds);
    bool
    markWatched(const QString& kind, int id, bool watched);
    QString actionGeneration() const;
    bool canDispatchLibraryAction(const QString& kind, int id, const QString& generation) const;
    /** Finds the next unwatched media item via an ordered Kodi query.
     * @brief Finds the next unwatched media item.
     * @details Queries Kodi for an unwatched movie or the first unwatched episode in the open season.
     * Stores the result so it can be activated via activateNextUnwatched().
     * @param kind The media kind (movie, episode, show).
     * @return true when the next unwatched query was dispatched, false when busy or invalid kind.
     */
    Q_INVOKABLE bool
    nextUnwatched(const QString& kind);
    /** Activates the next unwatched item found by the last nextUnwatched() call.
     * @brief Activates next unwatched item.
     * @details Plays the media item returned by the previous nextUnwatched()
     * query. Returns false if no unwatched item was found or navigation is not possible.
     * @return true when activation was dispatched, false otherwise.
     */
    Q_INVOKABLE bool
    activateNextUnwatched();
    /** Returns the Kodi library identity of the next unwatched item.
     * @brief Returns next unwatched media ID.
     * @return The media ID, or 0 if none found.
     */
    Q_INVOKABLE int
    nextUnwatchedId() const;
    /** Returns the media kind of the next unwatched item.
     * @brief Returns next unwatched media kind.
     * @return The media kind string, or empty if none found.
     */
    Q_INVOKABLE QString
    nextUnwatchedKind() const;
    /** Reports that the bridge currently cannot enumerate Kodi video assets. */
    Q_INVOKABLE QVariantList
    mediaVersions(const QString& kind, int id);
    /** Guards callers from selecting a version before the bridge exposes a Kodi asset identity. */
    Q_INVOKABLE bool
    selectMediaVersion(const QString& kind, int id, const QString& version);
    /** Edits a single metadata field on a Kodi library item.
     * @brief Edits a metadata field via Kodi's VideoLibrary API.
     * @details Submits an allowlisted typed patch against the selected media
     * identity. Only safe, non-destructive fields may be edited. Retains the
     * prior confirmed view until Kodi acknowledges. Reports errors through
     * errorString().
     * @param kind The media kind (movie, episode, show).
     * @param id The Kodi library identity.
     * @param field The metadata field key (title, plot, etc.).
     * @param value The new field value.
     * @return true when the edit request was dispatched, false when it cannot proceed.
     */
    Q_INVOKABLE bool
    editMetadata(const QString& kind, int id, const QString& field, const QString& value);
    /** Refreshes metadata for a library item from Kodi.
     * @brief Refreshes metadata from Kodi.
     * @details Re-reads the item's details from Kodi, replacing the local
     * cached view with Kodi's confirmed values. Used after an edit succeeds
     * or when the user explicitly requests a refresh.
     * @param kind The media kind.
     * @param id The Kodi library identity.
     * @return true when the refresh request was dispatched, false otherwise.
     */
    Q_INVOKABLE bool
    refreshMetadata(const QString& kind, int id);
    /** Resets metadata for a library item to Kodi's confirmed values.
     * @brief Resets metadata to Kodi's confirmed values.
     * @details Discards any local draft and reloads the item's details from
     * Kodi. Used to abandon an in-progress edit.
     * @param kind The media kind.
     * @param id The Kodi library identity.
     * @return true when the reset request was dispatched, false otherwise.
     */
    Q_INVOKABLE bool
    resetMetadata(const QString& kind, int id);
    bool
    playPvr(int id, int clientId, int uniqueId);
    bool
    playGuideStream(const QString& url);
    Q_INVOKABLE void
    activate(int index);
    Q_INVOKABLE bool
    goBack();
    Q_INVOKABLE void
    playSelected(bool resume = true);
    bool
    busy() const
    {
        return m_busy;
    }
    bool
    connected() const
    {
        return m_connected;
    }
    QString
    scanStatus() const
    {
        return m_scanStatus;
    }
    QString
    cleanStatus() const
    {
        return m_cleanStatus;
    }
    int
    pageStart() const
    {
        return m_pageStart;
    }
    int
    totalMovies() const
    {
        return m_totalMovies;
    }
    bool
    hasNextPage() const
    {
        return m_connected && m_pageStart + m_pageCount < m_totalMovies;
    }
    Q_INVOKABLE void
    nextPage();
    Q_INVOKABLE void
    previousPage();
    bool
    playbackActive() const
    {
        return m_playbackActive;
    }
    Q_INVOKABLE void
    setPlaybackActive(bool active)
    {
        m_playbackActive = active;
    }
    QString
    playbackStatus() const
    {
        return m_playbackStatus;
    }
    QString
    playbackMediaType() const
    {
        return m_playingKind;
    }
    bool
    playbackCanPrevious() const;
    bool
    playbackCanNext() const;
    bool
    canPlayAdjacent(int direction) const;
    Q_INVOKABLE bool
    playAdjacent(int direction);
    QString
    subtitleStatus() const
    {
        return m_subtitleStatus;
    }
    QVariantList
    subtitleTracks() const
    {
        return m_subtitleTracks;
    }
    QVariantMap
    playbackOptions() const
    {
        return m_playbackOptions;
    }
    QString
    playbackOptionsStatus() const
    {
        return m_playbackOptionsStatus;
    }
    Q_INVOKABLE void
    refreshPlaybackOptions();
    Q_INVOKABLE void
    setPlaybackOption(const QString& kind, const QVariant& value);
    /** Sets the audio offset (delay) in milliseconds for the current playback.
     * @brief Sets audio offset for playback sync.
     * @details Adjusts audio delay relative to video via Player.SetAudioDelay.
     * Bounded to -2000..2000 ms. Rejects when no video is playing.
     * @param delayMs Audio delay in milliseconds (negative = audio earlier, positive = later).
     */
    Q_INVOKABLE void
    setAudioOffset(int delayMs);
    /** Returns the current audio offset in milliseconds.
     * @brief Returns audio offset.
     * @return Audio offset in milliseconds, or 0 if not set.
     */
    int
    audioOffset() const;
    /** Sets the playback speed multiplier for the current video playback.
     * @brief Sets playback speed via Player.SetSpeed.
     * @details Offers the positive Kodi speed steps 1x, 2x, 4x and 8x.
     * Rejects when no video is playing.
     * @param speed One of the supported Kodi speed steps.
     */
    Q_INVOKABLE void
    setPlaybackSpeed(double speed);
    /** Returns the current playback speed multiplier.
     * @brief Returns playback speed.
     * @return Speed multiplier, or 1.0 if not set.
     */
    double
    playbackSpeed() const;
    /** Step the owned video's subtitle timing through Kodi's native delay control. */
    Q_INVOKABLE void
    stepSubtitleDelay(int direction);
    /** Returns the current subtitle delay in milliseconds.
     * @brief Returns subtitle delay.
     * @return Subtitle delay in milliseconds, or 0 if not set.
     */
     int
     subtitleDelay() const;
    /** Present Kodi-confirmed settings for this song's managed profile. */
    QVariantMap musicOptions() const;
    /** Load supported Kodi music settings for the playback overlay. */
    Q_INVOKABLE void refreshMusicOptions();
    /** Apply a supported setting through Kodi and await read-back. */
    Q_INVOKABLE void setMusicOption(const QString& kind, int value);
     /** Returns the list of PVR groups/favorites.
      * @brief Returns PVR groups list.
      * @details Lists PVR groups from Kodi's PVR backend via PVR.GetPVRGroups.
      * Returns an empty list when no PVR backend is configured or no groups exist.
      * @return List of group objects with id, name, type, memberCount.
      */
     Q_INVOKABLE QVariantList
     pvrGroups() const;
     /** Returns the members of a PVR group/favorite by ID.
      * @brief Returns PVR group members.
      * @details Lists members of a specific PVR group via PVR.GetGroupMembers.
      * @param id The PVR group ID.
      * @return List of member objects with id, title, type.
      */
     Q_INVOKABLE QVariantList
     pvrGroupMembers(int id);
    /** Refuse a group write when the managed Kodi interface provides no mutation capability. */
    Q_INVOKABLE bool addToPVRGroup(int groupId, int memberId, const QString& type);
    /** Surface the same capability gap for membership removal. */
    Q_INVOKABLE bool removeFromPVRGroup(int groupId, int memberId, const QString& type);
    /** Bind the editor to the last confirmed group/channel identity. */
    QVariantMap channelMembership() const { return m_channelMembership; }
    /** Show a failed lookup or write without claiming a Kodi change. */
    QString channelMembershipStatus() const { return m_channelMembershipStatus; }
    /** Read current membership and both native edit capabilities. */
    Q_INVOKABLE bool readChannelMembership(int groupId, int channelId);
    /** Apply a confirmed choice against the last observed membership. */
    Q_INVOKABLE bool setChannelMembership(bool present);
     /** Refreshes the PVR groups list from Kodi.
      * @brief Refreshes PVR groups.
      * @details Fetches PVR groups via Isolde.GetPVRGroups -> PVR.GetPVRGroups.
      * @return true when the refresh request was dispatched, false otherwise.
      */
     Q_INVOKABLE bool
     refreshPVRGroups();
     /** Refreshes the members of a PVR group/favorite by ID.
      * @brief Refreshes PVR group members.
      * @details Fetches group members via Isolde.GetGroupMembers -> PVR.GetGroupMembers.
      * @param id The PVR group ID.
      * @return true when the refresh request was dispatched, false otherwise.
      */
     Q_INVOKABLE bool
     refreshPVRGroupMembers(int id);
    /** Present the Kodi-confirmed chapter inventory. */
    QVariantList chapters() const;
    /** Explain availability or progress without showing stale choices. */
    QString chaptersStatus() const { return m_chaptersStatus; }
    /** Refresh chapters from the owned Kodi playback session. */
    Q_INVOKABLE void refreshChapters();
    /** Select a chapter in the current inventory. */
    Q_INVOKABLE bool seekChapter(int index);
     /** Returns the list of PVR recordings.
     * @brief Returns PVR recordings.
     * @details Lists recordings from Kodi's PVR backend via PVR.GetRecordings.
     * Returns an empty list when no PVR backend is configured or no recordings exist.
     * @return List of recording objects with id, title, channel, startTime, endTime, duration, plot.
     */
    Q_INVOKABLE QVariantList
    recordings() const;
    // Reload the recording list from the active Kodi profile.
    Q_INVOKABLE bool refreshRecordings();
    // Report the availability of recording deletion for the requested identity.
    Q_INVOKABLE bool
    deleteRecording(int id);
    /** Returns the list of PVR timers.
     * @brief Returns PVR timers.
     * @details Lists timers from Kodi's PVR backend via PVR.GetTimers.
     * Returns an empty list when no PVR backend is configured or no timers exist.
     * @return List of timer objects with id, title, channel, startTime, endTime, type, state, plot.
     */
    Q_INVOKABLE QVariantList
    timers() const;
    /** Refreshes the PVR timer list from Kodi.
     * @brief Refreshes PVR timers.
     * @details Fetches timers via Isolde.GetTimers → PVR.GetTimers.
     * @return true when the refresh request was dispatched, false otherwise.
     */
    Q_INVOKABLE bool
    refreshTimers();
    // Create a recording timer, reminder or series rule for a Kodi broadcast.
    Q_INVOKABLE bool
    addTimer(int broadcastId, bool seriesRule, bool reminder);
    /** Deletes a PVR timer by ID.
     * @brief Deletes a timer.
     * @details Removes a timer via PVR.DeleteTimer. Rejects when the ID is invalid.
     * @param id The timer ID to delete.
     * @return true when the deletion request was dispatched, false otherwise.
     */
    Q_INVOKABLE bool
    deleteTimer(int id);
    Q_INVOKABLE void
    requestVideoPresentation()
    {
        if (m_playbackActive && m_playbackVisible)
        {
            m_playbackInBackground = false;
            emit changed();
            emit playbackPresentationRequested();
        }
    }
    QVariantList
    librarySources() const
    {
        return m_librarySources;
    }
    QVariantList
    sourceScrapers() const
    {
        return m_sourceScrapers;
    }
    QStringList
    sourceRoots() const
    {
        return m_sourceRoots;
    }
    QString
    sourceStatus() const
    {
        return m_sourceStatus;
    }
    bool
    sourcePreviewReady() const
    {
        return m_sourcePreviewReady;
    }
    void
    setSourceEditGuard(std::function<bool()> guard)
    {
        m_sourceGuard = std::move(guard);
    }
    Q_INVOKABLE void
    refreshSources();
    Q_INVOKABLE void
    previewSource(const QVariantMap& source);
    Q_INVOKABLE void
    applySource(const QVariantMap& source);
    Q_INVOKABLE void
    cancelSourcePreview();
    bool
    playbackCanPause() const
    {
        return m_playbackActive && m_playbackCanPause;
    }
    bool
    playbackCanSeek() const
    {
        return m_playbackActive && m_playbackCanSeek;
    }
    bool
    nextEpisodeOptIn() const
    {
        return m_nextEpisodeOptIn;
    }
    bool
    lastPlaybackNaturalEnd() const
    {
        return m_lastPlaybackNaturalEnd;
    }
    QString
    viewKind() const
    {
        return m_viewKind;
    }
    QString
    viewValue() const
    {
        return m_viewValue;
    }
    QVariantList
    collections() const;
    QString
    collectionStatus() const
    {
        return m_collectionStatus;
    }
    Q_INVOKABLE void
    setView(const QString& kind, const QString& value = {});
    /** Sets the sort field and direction for the current browse view.
     * @brief Sets sort field and direction for browsing.
     * @details Validates the field against the known sort keys and the direction
     * against ascending/descending, then stores them so they are applied to the
     * next Kodi browse request. An empty field clears the sort override and falls
     * back to the default sort for the current view kind.
     * @why B02 spec item 1: typed query options for sort field/direction must be
     * exposed to Studio and the remote UI so users can reorder results.
     * @param field The sort field key (e.g. "title", "year", "dateadded").
     * @param direction "ascending" or "descending".
     */
    Q_INVOKABLE void
    setSort(const QString& field, const QString& direction);
    /** Enables or disables the watched filter for the current browse view.
     * @brief Sets watched filter state.
     * @details When enabled, Kodi returns only watched items; when disabled, all
     * items are returned. Stored and applied to the next browse request.
     * @why B02 spec item 1: watch filter is a typed query option exposed to the UI.
     * @param enabled Whether to filter to watched items only.
     */
    Q_INVOKABLE void
    setWatchFilter(bool enabled);
    /** Sets a facet value for filtering results.
     * @brief Sets a facet filter value.
     * @details Stores a facet key/value pair that is applied to browse requests.
     * Facets let Studio and the remote UI filter by genre, tag, year, etc.
     * @why B02 spec item 1: supported facets must be exposed as typed query options.
     * @param facetId The facet identifier.
     * @param value The facet value to filter by (empty clears the facet).
     */
    Q_INVOKABLE void
    setFacet(const QString& facetId, const QVariant& value);
    Q_INVOKABLE QStringList
    sortKeys() const;
    Q_INVOKABLE QStringList
    sortLabels() const;
    Q_INVOKABLE QString
    sortField() const;
    Q_INVOKABLE QString
    sortOrder() const;
    Q_INVOKABLE bool
    watchFilter() const;
    Q_INVOKABLE QVariantMap
    facets() const;
    Q_INVOKABLE QVariantMap
    browseOptions() const;
    Q_INVOKABLE bool
    applyBrowseOptions(const QString& sort, bool descending, bool watchedOnly, const QVariantMap& facets);
    Q_INVOKABLE void
    saveCollection(const QString& name);
    Q_INVOKABLE void
    createManualMovieCollection(const QString& name, int movieId);
    Q_INVOKABLE void
    addMovieToCollection(const QString& collectionId, int movieId);
    Q_INVOKABLE void
    removeMovieFromCollection(const QString& collectionId, int movieId);
    Q_INVOKABLE void
    createManualCollection(const QString& name, const QString& mediaType, int itemId);
    Q_INVOKABLE void
    addManualCollectionMember(const QString& collectionId, const QString& mediaType, int itemId);
    Q_INVOKABLE void
    removeManualCollectionMember(const QString& collectionId, int itemId);
    Q_INVOKABLE void
    renameCollection(const QString& id, const QString& name);
    Q_INVOKABLE void
    removeCollection(const QString& id);
    Q_INVOKABLE void
    openCollection(const QString& id);
    Q_INVOKABLE void
    configureShelf(const QString& id, bool pinned, int count = 6);
    Q_INVOKABLE void
    moveCollection(const QString& id, int offset);
    Q_INVOKABLE void
    playCollectionMovie(const QString& id, int movieId);
    Q_INVOKABLE void
    openCollectionShow(const QString& id, int tvShowId);
    Q_INVOKABLE void
    playMovie(int movieId, bool resume = true);
    Q_INVOKABLE void
    playbackControl(const QString& action);
    // Commit the chosen timestamp through the owned Kodi session.
    Q_INVOKABLE void seekPlayback(int position);
    // Expose the latest Kodi sample without a second polling loop.
    QVariantMap playbackTimeline() const { return m_playbackActive ? m_playbackTimeline : QVariantMap{}; }
    void
    presentationFailed();
    Q_INVOKABLE void
    invalidate(const QString& reason);
    Q_INVOKABLE void
    refresh();
    Q_INVOKABLE void
    scanMovies();
    Q_INVOKABLE void
    scanMusic();
    Q_INVOKABLE bool
    clean();
    void
    quitIfIdle();
  signals:
    void
    sourceApplied();
    void
    playbackOptionsRequested();
    void
    playbackPresentationRequested();
    // Lower Kodi without issuing a stop or changing the playback owner.
    void playbackBackgroundRequested();
    // Refresh audio queue shelves after native operations are confirmed.
    void audioQueueUpdated();
    void
    changed();
    void
    collectionsChanged();
    // Derived views re-read Kodi after it confirms the watch-state write.
    void
    watchStateUpdated();
    void
    quitReply(bool accepted);
    void
    playbackStarted();
    void
    playbackReturned(bool home);
    void
    scheduledMediaUnavailable(const QString& kind, int id);
    void
    guideSurfRequested(int direction);
    void
    playbackFailed(const QString& reason);
    void
    playlistSaved(const QString& filename);
    // Refresh opt-in playlist shelves after a confirmed catalog mutation.
    void playlistCatalogChanged();
    void libraryNodeSaved(const QString& name);

  private:
    bool
    adjacentScope() const;
    void
    finishAdjacent();
    void
    startScan(const QString& kind);
    void
    request(const QString& method, const QJsonObject& params = {});
    void
    consume();
    bool
    handleErrorResponse(const QJsonObject& response);
    bool
    handleSourceResponse(const QJsonObject& result);
    bool
    validateSourceRevision(const QJsonObject& result);
    bool
    validatePreviewSource(const QJsonObject& result);
    bool
    validateSourceList(const QJsonObject& result);
    bool
    validateSourceRows(const QJsonArray& sources);
    bool
    validateScraperRows(const QJsonArray& scrapers);
    bool
    validateRootRows(const QJsonArray& roots);
    void
    applySourceResult(const QJsonObject& result, bool valid, int stage);
    bool
    handlePlaybackControlError();
    bool
    handlePlaylistOperationError();
    bool
    handleSubtitleLoadError();
    bool
    handleSourceOperationError();
    bool
    handlePlaybackOptionsError();
    bool
    handleSubtitleTracksError();
    bool
    handlePlaylistSaveError();
    bool
    handlePlaylistKindError();
    bool
    handleManualMovieError();
    bool
    handleMarkWatchedResponse(const QJsonObject& result);
    bool
    handleMetadataEditResponse(const QJsonObject& result);
    bool
    handleMetadataRefreshResponse(const QJsonObject& result);
    bool
    handlePlaybackOptionsResponse(const QJsonObject& result);
    bool
    handleRecordingsResponse(const QJsonObject& result);
    bool
    handleTimersResponse(const QJsonObject& result);
    bool
    handleAddTimerResponse(const QJsonObject& result);
    bool
    handleDeleteTimerResponse(const QJsonObject& result);
    bool
    handleNextUnwatchedResponse(const QJsonObject& result);
    bool
    handleFirstUnwatchedSeason(const QJsonObject& result);
    void
    requestUnwatchedSeasonPage(int start);
    bool
    handleGetChaptersResponse(const QJsonObject& result);
    bool
    handleGetMusicOptionsResponse(const QJsonObject& result);
    bool
    handlePVRGroupsResponse(const QJsonObject& result);
    bool
    handlePVRGroupMembersResponse(const QJsonObject& result);
    /** Validate the selected identities before updating the editor. */
    bool handleChannelMembershipResponse(const QJsonObject& result);
    bool
    validatePlaybackOptions(const QJsonObject& result);
    bool
    validatePlaybackOptionRows(const QJsonArray& rows, QSet<int>& seen);
    void
    applyPlaybackOptionsResult(const QJsonObject& result, bool valid);
    bool
    handlePlaylistResponse(const QJsonObject& result);
    void
    handlePlaylistSavedResponse(const QJsonObject& result, int stage);
    bool
    validatePlaylistRows(const QJsonArray& rows, int stage);
    void
    applyPlaylistResult(const QJsonObject& result, int stage, bool valid);
    bool
    handlePlaylistSaveResponse(const QJsonObject& result);
    bool
    handlePlaylistRenameResponse(const QJsonObject& result);
    bool
    handlePlaylistDeleteResponse(const QJsonObject& result);
    bool
    handlePlaylistReorderResponse(const QJsonObject& result);
    bool
    handleSubtitleLoadResponse(const QJsonObject& result);
    bool
    handleSubtitleTracksResponse(const QJsonObject& result);
    bool
    handlePlaybackStatusResponse(const QJsonObject& result);
    bool
    validatePlaybackState(const QJsonObject& result);
    void
    applyPlaybackCommonFields(const QJsonObject& result);
    void
    handlePlaybackPlayingState(const QJsonObject& result, const QString& state);
    bool
    handlePlaybackStoppedState(const QJsonObject& result, const QString& state);
    bool
    handleAdjacentTitle(const QJsonObject& result, const QString& state);
    void
    handlePlaybackEnded(const QJsonObject& result, const QString& state);
    void
    handleChannelSurfRequest(const QJsonObject& result);
    void
    flushPendingControl();
    bool
    handleQuitResponse(const QJsonObject& result);
    bool
    handleManualMovieResponse(const QJsonObject& result);
    bool
    handleScanResponse(const QJsonObject& result);
    bool
    handleCleanResponse(const QJsonObject& result);
    bool
    handleVersionResponse(const QJsonObject& result);
    bool
    handleLibraryListResponse(const QJsonObject& result);
    bool
    validateLibraryPaging(const QJsonArray& entries, int total, const QJsonObject& limits);
    bool
    validateAndNormalizeEntries(const QJsonArray& entries, const QString& defaultType,
                                QVariantList& normalized, QSet<QString>& ids);
    QString
    resolveLibraryListKey() const;
    QString
    resolveDefaultType() const;
    QVariantMap
    normalizeLibraryEntry(const QJsonValue& value, const QString& type, const QString& defaultType);
    bool
    processHistoryLibraryResults(QVariantList& normalized);
    QString
    computeLibraryStatus() const;
    void
    handlePendingLibraryActions();
    void
    fail(const QString& message, bool forceDisconnect = false);
    bool
    failSourcePreview(const QString& message, bool forceDisconnect);
    bool
    failPlaybackOptions(const QString& message, bool forceDisconnect);
    bool
    failSubtitle(const QString& message, bool forceDisconnect);
    void
    failPlaylist(const QString& message);
    bool
    canPlayCollectionMovie(const QString& id, int movieId);
    void
    failScan(const QString& message);
    void
    failRestoreHistory();
    bool
    canDeletePlaylist(const QString& name) const;
    bool
    canLoadPlaylistMembers(const QString& name) const;
    bool
    canRenamePlaylist(const QString& name, const QString& newName) const;
    bool
    canPreviewSource() const;
    bool
    validateHistoryCount(int count) const;
    void
    releaseSocket();
    void
    loadPage(int start);
    QString
    loadPageMethodFields(const QString& mediaKind, QString& method, QJsonArray& fields);
    void
    loadPageHistoryFields(const QString& mediaKind, QJsonArray& fields);
    QString
    loadPageSort(const QString& mediaKind, const QString& viewKind);
    QString
    loadPageSortOrder(const QString& viewKind);
    int
    loadPageLimit(const QString& mediaKind);
    void
    loadPageViewFilter(const QString& viewKind, const QString& viewValue, QJsonObject& params);
    void
    loadPageTvShowId(const QString& mediaKind, int showId, QJsonObject& params);
    void
    loadPageSeason(const QString& mediaKind, int season, QJsonObject& params);
    void
    loadPageMusicFilter(const QString& mediaKind, const QString& viewKind, const QString& viewValue, QJsonObject& params);
    void
    loadPageChannels(const QString& mediaKind, QJsonObject& params);
    void
    finishManualPage();
    void
    finishManualPendingMovie();
    void
    finishManualPendingShow();
    bool
    setViewCanProceed(const QString& kind, const QString& value);
    QString
    setViewViewValue(const QString& kind, const QString& text);
    void
    setViewShowsToEpisodes(const QString& kind);
    void
    loadManualPage(int start);
    void
    loadNextManualMovie();
    void
    beginRead(int start);
    void
    playLibraryItem(const QString& kind, int id, bool resume, bool requireListed = true,
                    const QJsonObject& orderedRequest = {});
    bool
    canNavigate() const;
    QString
    browseOptionsKey() const;
    QStringList
    browseOptionSortFields() const;
    bool
    validBrowseFacets(const QVariantMap& facets) const;
    struct BrowseState
    {
        QString kind, view, value, showTitle;
        int show, season, start, selected;
        QString selectedType{};
        int selectedId = -1;
    };
    BrowseState
    browseState() const;
    void
    restoreBrowse(const BrowseState& state);
    bool
    storeCollections(const QVariantList& entries);
    QString m_profile, m_viewKind = "all", m_viewValue, m_collectionStatus;
    QString m_returnSelectionType;
    int m_returnSelectionId = -1;
    QString m_playlistStatus;
    bool m_listeningEnabled = false;
    QString m_audioQueueRevision;
    bool m_playlistOrderSaved = false;
    QVariantList m_playlistPreview, m_playlistMembers;
    QVariantMap m_smartPlaylist;
    QString m_smartPlaylistName, m_smartPlaylistRevision;
    QString m_playlistOrderName, m_playlistRevision;
    QString m_playlistRuleName, m_playlistRuleView, m_playlistRuleValue, m_playlistRuleRevision;
    bool m_playlistPreviewReady = false;
    int m_lastGuideSurfRequest = 0;
    QString m_directory, m_status = "Open Kodi with the Isolde bridge enabled to browse this profile's library.";
    QLocalSocket m_socket;
    QTimer m_timeout;
    QByteArray m_received, m_request;
    QVariantList m_movies;
    QVariantList m_recentResults;
    QVariantList m_appOpenings;
    QString m_historyNotice;
    QString m_historySelection;
    void
    restoreHistorySelection();
    int m_historyLimit = 50;
    bool m_retired = false;
    bool m_recentEpisodes = false;
    int m_descriptor = -1, m_id = 0, m_stage = 0;
    quint64 m_generation = 0;
    quint64 m_actionPageGeneration = 0;
    const QString m_actionScope = QUuid::createUuid().toString(QUuid::WithoutBraces);
    bool m_busy = false, m_connected = false;
    QString m_scanStatus;
    QString m_cleanStatus;
    bool m_observedScan = false;
    int m_scanPolls = 0;
    QString m_scanKind = "Video";
    int m_pageStart = 0, m_requestedStart = 0, m_totalMovies = 0, m_pageCount = 0;
    bool m_playbackActive = false, m_playbackVisible = false;
    bool m_playbackInBackground = false;
    bool m_orderedVideoPage = false;
    QJsonObject m_videoPageQuery;
    bool m_playbackCanPause = false, m_playbackCanSeek = false;
    bool m_nextEpisodeOptIn = false;
    QVariantMap m_playbackTimeline;
    bool m_lastPlaybackNaturalEnd = false;
    bool m_scheduledPlayback = false;
    QString m_scheduledKind;
    int m_scheduledId = 0;
    QString m_playbackStatus;
    QString m_playingKind;
    int m_playingId = 0, m_adjacentGlobal = -1, m_adjacentAfterRead = -1;
    bool m_adjacentTransition = false, m_returnHomeRequested = false;
    QString m_subtitleStatus = QStringLiteral("Subtitle track discovery is not active.");
    QVariantList m_subtitleTracks;
    QVariantMap m_playbackOptions;
    QString m_sortField, m_sortOrder, m_watchFilter;
    QVariantMap m_facets;
    QString m_playbackOptionsStatus;
    int m_optionsRequest = 0;
    int m_audioOffset = 0;
    double m_playbackSpeed = 1.0;
    int m_subtitleDelay = 0;
    QVariantMap m_musicOptions;
    QVariantList m_pvrGroups;
    QString m_pvrGroupsStatus;
    QVariantList m_pvrGroupMembers;
    QString m_pvrGroupMembersStatus;
    int m_pvrGroupId = 0;
    int m_membershipGroupId = 0, m_membershipChannelId = 0;
    bool m_membershipRequested = false;
    QVariantMap m_channelMembership;
    QString m_channelMembershipStatus;
    QVariantList m_recordings;
    QString m_recordingsStatus;
    QVariantList m_timers;
    QString m_timersStatus;
    QVariantList m_chapters;
    QString m_chaptersStatus;
    QVariantList m_librarySources, m_sourceScrapers;
    QStringList m_sourceRoots;
    QString m_sourceStatus, m_sourceRevision;
    QVariantMap m_sourceDraft;
    bool m_sourcePreviewReady = false;
    std::function<bool()> m_sourceGuard;
    QString m_pendingControl;
    QString m_presentationError;
    QTimer m_playbackPoll;
    int m_pendingMovie = 0, m_pendingShow = 0;
    QString m_pendingDirectKind;
    int m_pendingDirectId = 0;
    bool m_pendingDirectResume = true;
    QVariantList m_manualMembers;
    QVariantList m_manualResults;
    int m_manualNextIndex = 0;
    int m_manualCurrentId = 0, m_manualMissingCount = 0;
    QString m_manualType = "movie";
    QString m_mediaKind = "movies", m_showTitle;
    int m_showId = -1, m_season = -1, m_selectedIndex = 0;
    QList<BrowseState> m_history;
    QString m_pendingEditKind, m_pendingEditField, m_pendingEditValue;
    int m_pendingEditId = 0;
    QString m_queueSaveName, m_queueRestoreName, m_queueRevision;
    QVariantList m_queueMembers;
    bool m_queueOperationInProgress = false;
    QString m_addEntryMediaType;
    int m_addEntryMediaId = 0;
    bool m_shuffleEnabled = false;
    QString m_repeatMode = "off";
    bool m_lyricsAvailable = false;
    bool m_visualizationAvailable = false;
    QString m_lyricsText;
    QString m_visualizationName;
    int m_nextUnwatchedId = 0;
    quint64 m_nextUnwatchedGeneration = 0;
    int m_unwatchedSeasonPage = 0;
    int m_previousUnwatchedSeasonNumber = -1;
    int m_nextUnwatchedSeasonNumber = -1;
    QString m_nextUnwatchedKind;
};
