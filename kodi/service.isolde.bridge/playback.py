"""Managed playback only: library IDs, local readable files, owned video player."""
import json
import hashlib
import os
import re
import time
from urllib.parse import urlsplit, parse_qsl
from urllib.request import build_opener, ProxyHandler, HTTPRedirectHandler, Request
from urllib.error import HTTPError, URLError


MUSIC_SETTINGS = {
    "crossfade": ("musicplayer.crossfade", range(16)),
    "replaygain": ("musicplayer.replaygaintype", range(3)),
}


class Playback:
    def __init__(self, execute, builtin, managed=False, clock=time.monotonic, subtitle_loader=None):
        self.execute, self.builtin, self.managed, self.clock = execute, builtin, managed, clock
        self.subtitle_loader = subtitle_loader
        self.movie = None
        self.media_type = "movie"
        self.state = "idle"
        self.deadline = 0
        self.seen = False
        self.home = False
        self.pending_stop = None
        self.scheduled_offset = None
        self.opened_at = 0
        self.failure_reason = ""
        self.control_error = ""
        self.can_pause = self.can_seek = False
        self.natural_end = False
        self.stop_requested = False
        self.stop_window_hidden = False
        self.missing_since = None
        self.generation = 0
        self.audio_playlist_start = None
        self.record_listening = None
        self.listening_sample = None
        self.last_recorded_listening = None
        self.stream_url = None
        self.channel_delta = 0
        self.channel_request = 0
        self.options_request = 0
        self.ordered_video_queue = None
        self.ordered_video_position = 0
        self.queue_navigation = None
        self.picture_files = frozenset()

    def owned_item(self, item):
        if self.stream_url is not None:
            return item.get("file") == self.stream_url
        return item.get("type") == self.media_type and item.get("id") == self.movie

    def player_item(self, player):
        params = {"playerid": player}
        if self.stream_url is not None:
            params["properties"] = ["file"]
        return self.rpc("Player.GetItem", params).get("item", {})

    def probe_stream(self, url):
        if urlsplit(url).scheme not in {"http", "https"}:
            return None
        class NoRedirect(HTTPRedirectHandler):
            def redirect_request(self, *args, **kwargs): return None
        try:
            # Only an explicit Tune probes the enabled source. No environment
            # proxies, response body, automatic refresh or redirect chain.
            with build_opener(ProxyHandler({}), NoRedirect()).open(Request(url, method="HEAD"), timeout=2): pass
        except HTTPError as error:
            error.close()
            if error.code in (401,403):
                return {"sourceState":"authentication-required", "reason":"This live source requires authentication or entitlement. Open its supported provider app or choose an accessible stream. Cached listings are unchanged."}
            if error.code in (404,410):
                return {"sourceState":"unavailable", "reason":"The live source no longer provides this stream. Review its URL and retry; cached listings are unchanged."}
            if error.code in (301,302,303,307,308,405,501): return None
            return {"sourceState":"connection-failed", "reason":"The live source reported a connection or server failure. Retry later; cached listings are unchanged."}
        except (URLError, OSError, TimeoutError):
            return {"sourceState":"connection-failed", "reason":"Cannot connect to this live source. Check the connection and retry; cached listings are unchanged."}
        return None

    def rpc(self, method, params=None):
        reply = json.loads(self.execute(json.dumps({"jsonrpc": "2.0", "id": 1,
                                                   "method": method, "params": params or {}})))
        if "error" in reply or "result" not in reply:
            raise ValueError("Kodi rejected playback operation")
        return reply["result"]

    def pause_available(self):
        # Kodi exposes CanPause through its read-only GUI boolean, not a
        # Player.GetProperties field. Unknown capability must not break status.
        try:
            return self.rpc("XBMC.GetInfoBooleans", {"booleans": ["Player.PauseEnabled"]}).get("Player.PauseEnabled") is True
        except (ValueError, TypeError, AttributeError):
            return False

    def handle(self, method, params):
        if method == "Isolde.GetPlaybackOptions" and not params:
            return self.playback_options()
        if method == "Isolde.SetPlaybackOption" and set(params) == {"kind", "value"}:
            return self.set_playback_option(params["kind"], params["value"])
        if not self.managed:
            raise ValueError("Playback requires Isolde frontend mode")
        if method == "Isolde.PlayVideoPage" and set(params) == {"items"}:
            return self.play_video_page(params["items"])
        if method == "Isolde.LoadSubtitle":
            path = params.get("path")
            if (set(params) != {"path"} or not isinstance(path, str) or
                not os.path.isabs(path) or not path.lower().endswith(".srt") or
                not os.path.isfile(path) or os.path.getsize(path) > 8 * 1024 * 1024):
                raise ValueError("A readable local SRT is required")
            if self.movie is None or self.media_type not in ("movie", "episode", "musicvideo") or self.stream_url is not None:
                raise ValueError("An Isolde-managed local video must be playing")
            if not self.owned_item(self.player_item(1)):
                raise ValueError("The active Kodi video is not the Isolde-managed media item")
            if self.subtitle_loader is None:
                raise ValueError("Kodi subtitle loading is unavailable")
            self.subtitle_loader(path)
            return {"loaded": True}
        if method == "Isolde.GetSubtitleTracks" and not params:
            return self.subtitle_tracks()
        if method == "Isolde.SetSubtitleTrack" and set(params) == {"subtitleId"}:
            subtitle_id = params["subtitleId"]
            if subtitle_id != "off" and (type(subtitle_id) is not int or subtitle_id < 0):
                raise ValueError("A valid subtitle track id or off is required")
            return self.set_subtitle_track(subtitle_id)
        scheduled = method == "Isolde.PlayScheduled"
        offset = None
        if method == "Isolde.PlayGuideStream":
            url = params.get("url")
            if set(params) != {"url"} or not isinstance(url, str) or not 1 <= len(url) <= 4096:
                raise ValueError("A reviewed compatible stream URL is required")
            parsed = urlsplit(url)
            if (parsed.scheme not in {"http", "https", "rtsp", "rtp", "udp"} or not parsed.hostname
                or parsed.username not in (None, "") or parsed.password is not None or parsed.fragment
                or (parsed.port is not None and not 1 <= parsed.port <= 65535)
                or "|" in url or any(c.isspace() or ord(c) < 32 or ord(c) == 127 for c in url)):
                raise ValueError("Stream credentials, player options and unsupported protocols are refused")
            for key, _ in parse_qsl(parsed.query, keep_blank_values=True, max_num_fields=256):
                key = key.casefold().replace("-", "").replace("_", "")
                if key in {"key","auth","user","username","pass","sig","jwt","ticket"} or any(part in key for part in ("password","secret","token","signature","credential","authorization","apikey","session","bearer")):
                    raise ValueError("Credential-bearing stream URLs require a configured PVR backend or provider app")
            if self.movie is not None or self.rpc("Player.GetActivePlayers"):
                raise ValueError("Another playback session is active")
            failure = self.probe_stream(url)
            if failure:
                self.state, self.home, self.failure_reason = "failed", False, failure["reason"]
                return {"state":"failed", "home":False, **failure}
            if self.rpc("Player.Open", {"item": {"file": url}}) != "OK":
                raise ValueError("Kodi did not accept the live stream")
            self.stream_url, self.movie, self.media_type = url, 1, "stream"
            self.ordered_video_queue = None
            self.queue_navigation = None
            self.channel_delta = 0
            self.state, self.seen, self.home = "starting", False, False
            self.generation += 1
            self.options_request = 0
            self.pending_stop = self.scheduled_offset = self.missing_since = None
            self.failure_reason = self.control_error = ""
            self.can_pause = self.can_seek = self.natural_end = self.stop_requested = False
            self.stop_window_hidden = False
            self.opened_at = self.clock()
            self.deadline = self.clock() + 20
            return self.status()
        if scheduled:
            if (set(params) != {"mediaType", "mediaId", "offsetSeconds"}
                or params.get("mediaType") not in {"movie", "episode", "musicvideo", "song"}
                or type(params.get("mediaId")) is not int or not 1 <= params["mediaId"] <= 2147483647
                or type(params.get("offsetSeconds")) is not int or not 0 <= params["offsetSeconds"] < 86400):
                raise ValueError("Scheduled playback requires a Kodi media identity and a bounded elapsed offset")
            media_type = params["mediaType"]
            offset = params["offsetSeconds"]
            method = {"movie":"Isolde.PlayMovie", "episode":"Isolde.PlayEpisode", "musicvideo":"Isolde.PlayMusicVideo", "song":"Isolde.PlaySong"}[media_type]
            params = {media_type+"id":params["mediaId"], "resume":False}
        if method in ("Isolde.PlayMovie", "Isolde.PlayEpisode", "Isolde.PlayMusicVideo", "Isolde.PlaySong", "Isolde.PlayChannel") or scheduled:
            media_type = "movie" if method == "Isolde.PlayMovie" else "musicvideo" if method == "Isolde.PlayMusicVideo" else "song" if method == "Isolde.PlaySong" else "channel" if method == "Isolde.PlayChannel" else "episode"
            key = media_type + "id"
            checked_pvr = media_type == "channel" and set(params) == {key,"resume","clientid","uniqueid"}
            if (not checked_pvr and set(params) != {key,"resume"}) or type(params.get(key)) is not int or not 1<=params[key]<=2147483647 or type(params.get("resume")) is not bool:
                raise ValueError("A library ID and explicit resume choice are required")
            if checked_pvr and any(type(params[field]) is not int or not -2147483648<=params[field]<=2147483647 for field in ("clientid","uniqueid")):
                raise ValueError("Invalid PVR source identity")
            if media_type in {"song","channel"} and params["resume"]:
                raise ValueError("Music and live TV do not use video resume")
            if self.movie is not None or self.rpc("Player.GetActivePlayers"):
                raise ValueError("Another playback session is active")
            if media_type == "channel":
                details = self.rpc("PVR.GetChannelDetails", {key:params[key],"properties":["channeltype","locked","hidden"]+(["clientid","uniqueid"] if checked_pvr else [])}).get("channeldetails",{})
                if details.get("channeltype") != "tv" or details.get("locked") is not False or details.get("hidden") is not False:
                    raise ValueError("Choose an available unlocked Kodi TV channel")
                if checked_pvr and any(type(details.get(field)) is not int or details[field]!=params[field] for field in ("clientid","uniqueid")):
                    raise ValueError("PVR channel identity changed. Refresh and review its source mapping before tuning")
            else:
                duration_field = "duration" if media_type == "song" else "runtime"
                details = self.rpc("VideoLibrary.GetMovieDetails" if media_type == "movie" else "VideoLibrary.GetMusicVideoDetails" if media_type == "musicvideo" else "AudioLibrary.GetSongDetails" if media_type == "song" else "VideoLibrary.GetEpisodeDetails",
                                   {key: params[key], "properties": ["file", duration_field] if scheduled else ["file"]})
                path = details.get(media_type + "details", {}).get("file", "")
                if not isinstance(path, str) or not os.path.isabs(path) or not os.path.isfile(path) or not os.access(path, os.R_OK):
                    if scheduled:
                        # An explicit negative acknowledgement, not an RPC or
                        # player failure. Never expose the local path.
                        return {"state":"failed", "home":False, "availability":"unavailable",
                                "reason":"Scheduled local media is unavailable. Return to the guide to review a replacement."}
                    raise ValueError("This media is not an available local file")
                if scheduled:
                    duration = details.get(media_type+"details", {}).get(duration_field)
                    if type(duration) is not int or not 0 <= offset < duration <= 86400:
                        raise ValueError("Scheduled media duration changed or is unavailable; repair its slot before tuning")
            resume = {"hours":offset//3600, "minutes":offset//60%60, "seconds":offset%60, "milliseconds":0} if scheduled else params["resume"]
            if self.rpc("Player.Open", {"item": {key: params[key]}, "options": {"resume": resume}}) != "OK":
                raise ValueError("Kodi did not accept playback")
            self.movie, self.state, self.seen, self.home = params[key], "starting", False, False
            self.stream_url = None
            self.ordered_video_queue = None
            self.queue_navigation = None
            self.channel_delta = 0
            self.generation += 1
            self.options_request = 0
            self.media_type = media_type
            self.pending_stop = None
            self.scheduled_offset = offset
            self.opened_at = self.clock()
            self.failure_reason = ""
            self.control_error = ""
            self.can_pause = self.can_seek = False
            self.natural_end = self.stop_requested = False
            self.stop_window_hidden = False
            self.missing_since = None
            self.deadline = self.clock() + 20
            return self.status()
        if method == "Isolde.PlaybackStatus" and not params:
            return self.status()
        if method == "Isolde.PlaybackControl" and set(params) == {"action", "position"} and params["action"] == "seek":
            return self.seek_to(params["position"])
        if method == "Isolde.PlaybackControl" and set(params) == {"action"}:
            return self.control(params["action"])
        if method == "Isolde.GetRecordings":
            return self.get_recordings(params)
        if method == "Isolde.DeleteRecording":
            return self.delete_recording(params)
        if method == "Isolde.GetTimers":
            return self.get_timers(params)
        if method == "Isolde.AddTimer":
            return self.add_timer(params)
        if method == "Isolde.DeleteTimer":
            return self.delete_timer(params)
        if method == "Isolde.GetChapters":
            return self.get_chapters(params)
        if method == "Isolde.SeekChapter":
            return self.seek_chapter(params)
        if method == "Isolde.GetMusicOptions":
            return self.get_music_options(params)
        if method == "Isolde.SetMusicOption":
            return self.set_music_option(params)
        if method == "Isolde.GetPVRGroups":
            return self.get_pvr_groups(params)
        if method == "Isolde.GetGroupMembers":
            return self.get_group_members(params)
        if method in ("Isolde.GetChannelMembership", "Isolde.SetChannelMembership"):
            return self.channel_membership(params, method == "Isolde.SetChannelMembership")
        raise ValueError("Unsupported playback request")

    def owned_player(self):
        if not self.managed or self.movie is None:
            raise ValueError("An Isolde-managed player is required")
        for player in self.rpc("Player.GetActivePlayers"):
            ident=player.get("playerid")
            if player.get("type")==("audio" if self.media_type=="song" else "video") and type(ident) is int and self.owned_item(self.player_item(ident)):
                return ident
        raise ValueError("The managed player is no longer active")

    def owned_video_player(self):
        if self.media_type=="song":raise ValueError("An Isolde-managed video is required")
        return self.owned_player()

    def queue_playback_options(self, player):
        """Expose supported queue controls only for music or the owned native video list."""
        audio = self.media_type == "song"
        if not audio and self.ordered_video_queue is None:
            return {}
        fields = ["shuffled", "repeat"] if audio else ["playlistid", "shuffled", "repeat"]
        props = self.rpc("Player.GetProperties", {"playerid": player, "properties": fields})
        if not audio and props.get("playlistid") != 1:
            return {}
        options = {}
        if type(props.get("shuffled")) is bool:
            options["shuffled"] = props["shuffled"]
        if props.get("repeat") in ("off", "one", "all"):
            options["repeat"] = props["repeat"]
        return options

    def playback_options(self):
        """Read the current owned player's controls so the UI displays confirmed state."""
        player=self.owned_player()
        if self.media_type=="song":
            result = {"audio": [], "subtitles": [], "views": [], "view": "normal", "subtitleEnabled": False}
            result.update(self.queue_playback_options(player))
            return result
        props=self.rpc("Player.GetProperties",{"playerid":player,"properties":["audiostreams","currentaudiostream","subtitles","currentsubtitle","subtitleenabled","speed"]})
        result={"audio":[],"subtitles":[],"views":["normal","zoom","stretch4:3","widezoom","stretch16:9","original"],"subtitleEnabled":props.get("subtitleenabled") is True}
        result.update(self.queue_playback_options(player))
        for key,current in (("audiostreams","currentaudiostream"),("subtitles","currentsubtitle")):
            rows=props.get(key)
            if not isinstance(rows,list) or len(rows)>64:raise ValueError("Invalid track inventory")
            selected=props.get(current,{})
            if not isinstance(selected,dict):raise ValueError("Invalid current track")
            seen=set()
            for row in rows:
                if not isinstance(row,dict) or type(row.get("index")) is not int or row["index"]<0 or row["index"] in seen:raise ValueError("Invalid track identity")
                seen.add(row["index"])
                language = row.get("language", "")
                language = language.partition("\x00")[0].strip()[:32] if isinstance(language, str) else ""
                track={"id":row["index"],"name":str(row.get("name", ""))[:160],"language":language,"selected":row["index"]==selected.get("index") and (key=="audiostreams" or result["subtitleEnabled"])}
                if key=="audiostreams" and type(row.get("channels")) is int and 1 <= row["channels"] <= 32:
                    track["channels"]=row["channels"]
                if key=="subtitles" and row.get("isforced") is True:
                    track["forced"]=True
                result["audio" if key=="audiostreams" else "subtitles"].append(track)
        view=self.rpc("Player.GetViewMode")
        native_view = view.get("viewmode", "normal")
        result["view"] = {"stretch4x3": "stretch4:3", "stretch16x9": "stretch16:9"}.get(native_view, native_view)
        speed = props.get("speed")
        if type(speed) is int:
            result["speed"] = speed
        try:
            delay = self.rpc("Player.GetAudioDelay")
            offset = delay.get("offset") if isinstance(delay, dict) else None
            if type(offset) in (int, float) and -10 <= offset <= 10:
                self.owned_video_player()
                result["audioOffsetMs"] = round(offset * 1000)
        except ValueError:
            pass
        try:
            result["subtitleDelayMs"] = self.subtitle_delay()
        except ValueError:
            pass
        return result

    def subtitle_delay(self):
        """Read Kodi's fixed-format seconds label so the overlay can show its real delay."""
        label = "Player.SubtitleDelay"
        labels = self.rpc("XBMC.GetInfoLabels", {"labels": [label]})
        value = labels.get(label) if isinstance(labels, dict) else None
        match = re.fullmatch(r"(-?)([0-9]{1,3})\.([0-9]{3}) s", value) if isinstance(value, str) else None
        if match is None:
            raise ValueError("Kodi did not supply a subtitle delay")
        milliseconds = int(match[2]) * 1000 + int(match[3])
        return -milliseconds if match[1] else milliseconds

    def step_subtitle_delay(self, direction, before, player):
        """Send a fixed Kodi action and wait briefly for the owned player's confirmed change."""
        if self.owned_video_player() != player:
            raise ValueError("The managed video player changed")
        action = "subtitledelayplus" if direction > 0 else "subtitledelayminus"
        if self.rpc("Input.ExecuteAction", {"action": action}) != "OK":
            raise ValueError("Kodi refused the subtitle delay action")
        for attempt in range(5):
            if attempt:
                time.sleep(0.025)
            if self.owned_video_player() != player:
                raise ValueError("The managed video player changed")
            delay = self.subtitle_delay()
            if (delay - before) * direction > 0:
                self.owned_video_player()
                return {**self.playback_options(), "subtitleDelayMs": delay}
        raise ValueError("Kodi did not confirm a subtitle delay change")

    def set_playback_option(self,kind,value):
        """Apply only a supported option to the currently owned player, then read it back."""
        if kind in ("shuffle", "repeat"):
            player = self.owned_player()
            available = self.queue_playback_options(player)
            if kind == "shuffle" and type(value) is bool and "shuffled" in available:
                method, field = "Player.SetShuffle", "shuffled"
            elif kind == "repeat" and value in ("off", "one", "all") and "repeat" in available:
                method, field = "Player.SetRepeat", "repeat"
            else:
                raise ValueError("Choose an available Kodi queue option")
            if self.media_type != "song" and sorted(self.video_queue()) != sorted(self.ordered_video_queue):
                raise ValueError("The native video queue no longer matches the reviewed items")
            if self.rpc(method, {"playerid": player, kind: value}) != "OK":
                raise ValueError("Kodi did not acknowledge the queue option")
            options = self.playback_options()
            if options.get(field) != value:
                raise ValueError("Kodi did not retain the queue option")
            return options
        before=self.playback_options();player=self.owned_video_player()
        if kind=="audio" and type(value) is int and any(row["id"]==value for row in before["audio"]):
            method="Player.SetAudioStream";params={"playerid":player,"stream":value}
        elif kind=="subtitle" and (value=="off" or type(value) is int and any(row["id"]==value for row in before["subtitles"])):
            method="Player.SetSubtitle";params={"playerid":player,"subtitle":value,"enable":value!="off"}
        elif kind=="view" and type(value) is str and value in before["views"]:
            # Preserve the existing Isolde option IDs while using Kodi's native enum spelling.
            method="Player.SetViewMode"
            params={"viewmode": {"stretch4:3": "stretch4x3", "stretch16:9": "stretch16x9"}.get(value, value)}
        elif kind=="audiooffset" and type(value) is int and -2000 <= value <= 2000:
            result = self.rpc("Player.SetAudioDelay", {"playerid": player, "offset": value / 1000})
            offset = result.get("offset") if isinstance(result, dict) else None
            if type(offset) not in (int, float) or not -2 <= offset <= 2:
                raise ValueError("Kodi did not confirm the audio offset")
            return {**self.playback_options(), "audioOffsetMs": round(offset * 1000)}
        elif kind=="speed" and type(value) in (int,float) and value in (1, 2, 4, 8):
            result = self.rpc("Player.SetSpeed", {"playerid": player, "speed": int(value)})
            speed = result.get("speed") if isinstance(result, dict) else None
            if type(speed) is not int or speed not in (1, 2, 4, 8):
                raise ValueError("Kodi did not confirm the playback speed")
            return {**self.playback_options(), "speed": speed}
        elif kind=="subtitleoffset" and type(value) is int and value in (-1, 1) and "subtitleDelayMs" in before:
            return self.step_subtitle_delay(value, before["subtitleDelayMs"], player)
        else:raise ValueError("Choose an available playback option")
        if self.rpc(method,params)!="OK":raise ValueError("Kodi did not acknowledge the option")
        return self.playback_options()

    def subtitle_tracks(self):
        if (self.movie is None or self.stream_url is not None or
                self.media_type not in ("movie", "episode", "musicvideo")):
            raise ValueError("Subtitle tracks require an Isolde-managed local video")
        for player in self.rpc("Player.GetActivePlayers"):
            if player.get("type") != "video":
                continue
            player_id = player.get("playerid")
            if type(player_id) is not int or not self.owned_item(self.player_item(player_id)):
                continue
            props = self.rpc("Player.GetProperties", {
                "playerid": player_id,
                "properties": ["subtitles", "currentsubtitle", "subtitleenabled"],
            })
            available = props.get("subtitles")
            if not isinstance(available, list) or len(available) > 64:
                raise ValueError("Kodi returned an invalid subtitle track list")
            selected = props.get("currentsubtitle", {})
            selected_id = selected.get("index") if isinstance(selected, dict) else None
            tracks = []
            seen = set()
            for entry in available:
                if not isinstance(entry, dict):
                    continue
                track_id = entry.get("index")
                if type(track_id) is not int or track_id < 0 or track_id in seen:
                    continue
                seen.add(track_id)
                tracks.append({
                    "id": track_id,
                    "name": str(entry.get("name", ""))[:160],
                    "language": str(entry.get("language", ""))[:32],
                    "external": entry.get("isexternal") is True,
                    "selected": track_id == selected_id and props.get("subtitleenabled") is True,
                })
            return {
                "tracks": tracks,
                "enabled": props.get("subtitleenabled") is True,
                "selectedId": selected_id if type(selected_id) is int else -1,
            }
        raise ValueError("The Isolde-managed video player is no longer active")

    def set_subtitle_track(self, subtitle_id):
        snapshot = self.subtitle_tracks()
        if subtitle_id != "off" and not any(track["id"] == subtitle_id for track in snapshot["tracks"]):
            raise ValueError("That subtitle track is not available on the managed video")
        for player in self.rpc("Player.GetActivePlayers"):
            if player.get("type") != "video":
                continue
            player_id = player.get("playerid")
            if type(player_id) is int and self.owned_item(self.player_item(player_id)):
                if self.rpc("Player.SetSubtitle", {
                    "playerid": player_id,
                    "subtitle": subtitle_id,
                    "enable": subtitle_id != "off",
                }) != "OK":
                    raise ValueError("Kodi did not confirm the subtitle track change")
                return self.subtitle_tracks()
        raise ValueError("The Isolde-managed video player is no longer active")

    def stopped_notification(self, data, generation):
        # Called only for Kodi's trusted Player.OnStop notification by service.
        # Missing/foreign identities never authorize another playback launch.
        if (type(generation) is not int or generation != self.generation
            or not self.managed or self.movie is None or not self.seen or self.stop_requested
            or not isinstance(data, dict) or data.get("end") is not True):
            return
        item = data.get("item")
        if (not isinstance(item, dict) or type(item.get("id")) is not int
            or item["id"] != self.movie or item.get("type") != self.media_type):
            return
        if self.rpc("Player.GetActivePlayers"):
            return
        self.natural_end = True

    @staticmethod
    def timeline_seconds(value):
        """Convert a bounded Kodi time object, leaving unknown timestamps unavailable."""
        limits = {"hours": 168, "minutes": 59, "seconds": 59}
        if not isinstance(value, dict) or any(type(value.get(k)) is not int or not 0 <= value[k] <= limit for k, limit in limits.items()):
            return None
        return value["hours"] * 3600 + value["minutes"] * 60 + value["seconds"]

    def seek_to(self, position):
        """Commit a previewed time only against the currently owned, seekable player."""
        if type(position) is not int or not 0 <= position <= 604800:
            raise ValueError("Invalid seek position")
        player = self.owned_player()
        props = self.rpc("Player.GetProperties", {"playerid": player, "properties": ["canseek", "totaltime"]})
        duration = self.timeline_seconds(props.get("totaltime"))
        if props.get("canseek") is not True or not duration or position >= duration:
            raise ValueError("This seek position is no longer available")
        if not self.owned_item(self.player_item(player)):
            raise ValueError("Playback ownership changed")
        hours, remainder = divmod(position, 3600)
        minutes, seconds = divmod(remainder, 60)
        self.rpc("Player.Seek", {"playerid": player, "value": {"time": {"hours": hours, "minutes": minutes, "seconds": seconds, "milliseconds": 0}}})
        self.rebase_listening_after_seek()
        self.control_error = ""
        return self.status()

    def watch_audio_playlist_start(self, playlists, name, state):
        """Attribute confirmed playback to the playlist explicitly opened by the user."""
        self.audio_playlist_start = (self.generation, playlists, name)
        if state == "playing":
            self.confirm_audio_playlist_start()

    def confirm_audio_playlist_start(self):
        """Consume the pending attribution once without interrupting playback on a storage failure."""
        pending = self.audio_playlist_start
        self.audio_playlist_start = None
        if pending is not None and pending[0] == self.generation:
            try:
                pending[1].record_audio_playlist_start(pending[2])
            except (OSError, ValueError):
                pass

    def observe_listening(self, position, duration, speed):
        """Count one qualified play per owned session from elapsed audio, excluding pauses and seeks."""
        if self.record_listening is None or position is None or duration is None or duration < 2:
            return
        now = self.clock()
        identity = (self.generation, self.movie)
        if identity == self.last_recorded_listening:
            return
        sample = self.listening_sample
        if sample is None or sample[0] != identity:
            self.listening_sample = (identity, now, position, 0, False)
            return
        _, measured_at, previous, heard, recorded = sample
        if recorded:
            return
        if previous is None or speed != 1 or self.pending_stop is not None:
            self.listening_sample = (identity, now, position, heard, False)
            return
        progress = position - previous
        if progress == 0:
            return
        elapsed = now - measured_at
        # Use timeline progress only if it can be explained by wall-clock
        # playback at normal speed. Drop long gaps and seek jumps.
        if 0 < elapsed <= 3 and 0 < progress <= elapsed + 0.25:
            heard += min(elapsed, progress)
        if heard >= min(30, duration / 2):
            recorded = True
            try:
                if self.record_listening(self.movie):
                    self.last_recorded_listening = identity
            except (OSError, ValueError):
                pass
        self.listening_sample = (identity, now, position, heard, recorded)

    def rebase_listening_after_seek(self):
        """Discard unmeasured seek progress while preserving time already heard."""
        if self.listening_sample is not None:
            identity, _, _, heard, recorded = self.listening_sample
            self.listening_sample = (identity, self.clock(), None, heard, recorded)

    def status(self):
        """Reconcile the owned native player before reporting its state to Isolde."""
        if self.queue_navigation is not None and self.clock() >= self.queue_navigation[1]:
            self.queue_navigation = None
        if self.movie is not None and self.media_type == "picture":
            return self.picture_status()
        timeline = {}
        if self.movie is not None:
            players = self.rpc("Player.GetActivePlayers")
            videos = [p for p in players if p.get("type") == ("audio" if self.media_type == "song" else "video")]
            if videos:
                self.missing_since = None
                player = videos[0]["playerid"]
                item = self.player_item(player)
                owned = self.owned_item(item)
                if self.ordered_video_queue is not None:
                    # Follow only an item Kodi reports at the matching position in the reviewed queue.
                    props = self.rpc("Player.GetProperties", {"playerid": player, "properties": ["playlistid", "position", "shuffled"]})
                    position = props.get("position")
                    owned = False
                    audio = self.media_type == "song"
                    rows = self.ordered_video_queue
                    if props.get("playlistid") == (0 if audio else 1) and type(position) is int and 0 <= position < len(rows):
                        if (position != self.ordered_video_position or
                                (item.get("type"), item.get("id")) != rows[position][:2]):
                            # Kodi may shuffle positions while retaining the reviewed duplicate membership.
                            current = self.library_queue(True) if audio else self.video_queue()
                            valid_order = sorted(current) == sorted(rows) if props.get("shuffled") is True else current == rows
                            rows = current if valid_order else []
                    else:
                        rows = []
                    if rows:
                        kind, ident, _ = rows[position]
                        owned = item.get("type") == kind and item.get("id") == ident
                        pending = self.queue_navigation
                        if (not owned and pending is not None and position == pending[0]
                                and (self.owned_item(item) or item.get("id") in (None, -1, 0))):
                            # Kodi can publish the new slot before it updates Player.GetItem.
                            return {"state": self.state, "home": self.home, "canPause": False, "canSeek": False}
                        if owned and (position != self.ordered_video_position or ident != self.movie or kind != self.media_type):
                            self.media_type, self.movie = kind, ident
                            self.ordered_video_position = position
                            self.natural_end = False
                            self.generation += 1
                        if owned:
                            if self.queue_navigation is not None and position == self.queue_navigation[0]:
                                self.queue_navigation = None
                            if self.queue_navigation is not None:
                                return {"state": self.state, "home": self.home, "canPause": False, "canSeek": False}
                            timeline.update(queuePrevious=position > 0, queueNext=position + 1 < len(rows),
                                            queuePosition=position)
                if not owned:
                    if not self.seen and self.clock() < self.deadline:
                        starting = {"state": "starting", "home": self.home}
                        if self.ordered_video_queue is not None:
                            starting.update(queueMediaType=self.media_type, queueMediaId=self.movie)
                        return starting
                    # Never stop a different player/item that we do not own.
                    self.movie, self.state = None, "replaced"
                else:
                    verify_seek = self.scheduled_offset is not None and self.scheduled_offset > 0 and not self.seen and self.pending_stop is None
                    props = self.rpc("Player.GetProperties", {"playerid": player, "properties": ["speed", "canseek", "time", "totaltime"]})
                    position = self.timeline_seconds(props.get("time"))
                    duration = self.timeline_seconds(props.get("totaltime"))
                    if duration and position is not None:
                        timeline.update(position=min(position, duration), duration=duration)
                    label = item.get("label")
                    if isinstance(label, str):
                        timeline["title"] = label[:256]
                    self.can_pause = self.pause_available()
                    self.can_seek = props.get("canseek") is True
                    if verify_seek:
                        position = props.get("time", {})
                        valid_position = (isinstance(position,dict)
                            and all(type(position.get(k)) is int for k in ("hours","minutes","seconds"))
                            and 0 <= position["hours"] <= 24 and 0 <= position["minutes"] < 60 and 0 <= position["seconds"] < 60)
                        seconds = position["hours"]*3600+position["minutes"]*60+position["seconds"] if valid_position else -1
                        elapsed = max(0,self.clock()-self.opened_at)
                        verified = (props.get("canseek") is True and valid_position
                            and self.scheduled_offset+elapsed-3 <= seconds <= self.scheduled_offset+elapsed+3)
                        if not verified:
                            # The owned player can appear before its demuxer
                            # reports seek capability or applies the open offset.
                            if self.clock() >= self.deadline:
                                # This is still the exact owned item checked above.
                                # Never report a restart-at-zero as a live tune.
                                self.rpc("Player.Stop", {"playerid":player})
                                self.movie, self.state = None, "failed"
                                self.failure_reason = "The player could not seek to this channel's broadcast position. Return to the guide and retry."
                                self.builtin("Minimize")
                                return {"state":self.state,"home":self.home,"reason":self.failure_reason}
                            return {"state":"starting","home":self.home}
                    if not self.seen and self.pending_stop is None:
                        self.builtin("ActivateWindow(visualisation)" if self.media_type == "song" else "ActivateWindow(fullscreenvideo)")
                    self.seen = True
                    self.state = "paused" if props.get("speed") == 0 else "playing"
                    if self.media_type == "song":
                        self.observe_listening(timeline.get("position"), timeline.get("duration"), props.get("speed"))
                    if self.state == "playing" and self.media_type == "song" and self.pending_stop is None:
                        self.confirm_audio_playlist_start()
                    if self.pending_stop is not None:
                        self.home = self.pending_stop == "home"
                        self.pending_stop = None
                        self.stop_owned_player(player)
            elif self.seen or self.clock() >= self.deadline:
                if (self.ordered_video_queue is not None and self.queue_navigation is not None
                        and self.clock() < self.queue_navigation[1]):
                    return {"state": self.state, "home": self.home, "canPause": False, "canSeek": False}
                if (self.seen and not self.stop_requested and self.ordered_video_queue is not None
                        and self.ordered_video_position + 1 < len(self.ordered_video_queue)):
                    if self.missing_since is None:
                        self.missing_since = self.clock()
                    if self.clock() - self.missing_since < 2:
                        return {"state": self.state, "home": self.home, "canPause": False, "canSeek": False}
                # Give the callback pump one bounded interval to deliver Kodi's
                # identity-bearing end event. Unknown disappearance is a stop,
                # never implicit permission to continue a scheduled channel.
                if self.seen and self.scheduled_offset is not None and not self.stop_requested and not self.natural_end:
                    if self.missing_since is None: self.missing_since = self.clock()
                    if self.clock()-self.missing_since < 0.5:
                        return {"state":self.state,"home":self.home,"canPause":False,"canSeek":False}
                if not self.seen and self.stream_url is not None:
                    self.failure_reason = "The live stream could not start. Check its connection, sign-in requirements and supported format, then retry. Cached listings are unchanged."
                self.movie, self.state = None, "ended" if self.seen else "failed"
                self.ordered_video_queue = None
                self.queue_navigation = None
                if not self.stop_window_hidden:
                    self.builtin("Minimize")
        result = {"state": self.state, "home": self.home}
        if self.options_request:result["optionsRequest"]=self.options_request
        if self.channel_delta:
            result.update(channelDelta=self.channel_delta, channelRequest=self.channel_request)
        result["canPause"] = self.movie is not None and self.can_pause
        result["canSeek"] = self.movie is not None and self.can_seek
        if self.movie is not None:
            result.update(timeline)
            if self.ordered_video_queue is not None:
                result.update(queueMediaType=self.media_type, queueMediaId=self.movie)
        if self.state == "ended": result["naturalEnd"] = self.natural_end and not self.stop_requested
        if self.control_error: result["controlError"] = self.control_error
        if self.failure_reason: result["reason"] = self.failure_reason
        return result

    def stop_owned_player(self, player_id):
        """Hide managed playback before Stop can reveal Kodi's library window."""
        if self.managed and not self.stop_window_hidden:
            self.builtin("Minimize")
            self.stop_window_hidden = True
        self.rpc("Player.Stop", {"playerid": player_id})

    def control(self, action):
        if self.movie is not None and self.media_type == "picture":
            return self.picture_control(action)
        if action=="options":
            self.owned_player()
            self.options_request=self.options_request%2147483647+1
            return self.status()
        if action in ("queue-next", "queue-previous"):
            return self.move_native_queue(1 if action == "queue-next" else -1)
        if action in ("channel-next", "channel-previous"):
            self.status()
            if self.movie is not None and self.seen:
                self.channel_delta = 1 if action == "channel-next" else -1
                self.channel_request = self.channel_request % 2147483647 + 1
            return self.status()
        if action not in ("pause", "stop", "home", "forward", "backward"):
            raise ValueError("Unsupported playback control")
        if action in ("stop", "home"):
            self.stop_requested = True
            self.natural_end = False
            self.home = action == "home"
            if self.queue_navigation is not None:
                self.pending_stop = action
                return self.status()
        state = self.status()
        if self.queue_navigation is not None:
            return state
        self.control_error = ""
        if self.movie is None:
            return self.status()
        if action in ("stop", "home") and not self.seen:
            self.pending_stop = action
            self.home = action == "home"
            return self.status()
        players = self.rpc("Player.GetActivePlayers")
        for player in players:
            if player.get("type") != ("audio" if self.media_type == "song" else "video"):
                continue
            pid = player["playerid"]
            item = self.player_item(pid)
            if not self.owned_item(item):
                raise ValueError("Playback ownership changed")
            if action in ("stop", "home"):
                self.home = action == "home"
                self.stop_owned_player(pid)
            elif action == "pause":
                if not self.pause_available():
                    self.control_error = "This source does not support pausing. Playback continues."
                    return self.status()
                props = self.rpc("Player.GetProperties", {"playerid": pid, "properties": ["speed"]})
                self.rpc("Player.PlayPause", {"playerid": pid, "play": props["speed"] == 0})
            else:
                props = self.rpc("Player.GetProperties", {"playerid": pid, "properties": ["canseek"]})
                if props.get("canseek") is not True:
                    self.control_error = "This source does not support seeking. Playback continues."
                    return self.status()
                self.rpc("Player.Seek", {"playerid": pid, "value": {"step": "smallforward" if action == "forward" else "smallbackward"}})
                self.rebase_listening_after_seek()
        return self.status()

    def move_native_queue(self, direction):
        """Navigate a reviewed Kodi queue by its native position without replacing the player."""
        state = self.status()
        capability = "queueNext" if direction > 0 else "queuePrevious"
        if state.get(capability) is not True or self.ordered_video_queue is None or self.queue_navigation is not None:
            raise ValueError("There is no adjacent item in the managed Kodi queue")
        player = self.owned_player()
        audio = self.media_type == "song"
        props = self.rpc("Player.GetProperties", {"playerid": player, "properties": ["playlistid", "position", "shuffled"]})
        position = props.get("position")
        rows = self.library_queue(True) if audio else self.video_queue()
        reviewed = self.ordered_video_queue
        valid_order = sorted(rows) == sorted(reviewed) if props.get("shuffled") is True else rows == reviewed
        if (not valid_order or props.get("playlistid") != (0 if audio else 1) or type(position) is not int
                or position != self.ordered_video_position or not 0 <= position + direction < len(rows)
                or rows[position][:2] != (self.media_type, self.movie)):
            raise ValueError("The native Kodi queue changed. Reopen playback controls and retry.")
        if self.rpc("Player.GoTo", {"playerid": player, "to": position + direction}) != "OK":
            raise ValueError("Kodi did not confirm navigation in the queue")
        self.queue_navigation = (position + direction, self.clock() + 3)
        return self.status()

    def start_pictures(self, directory, roots):
        """Play a bounded, granted local folder through Kodi's native slideshow."""
        if (not self.managed or self.movie is not None or self.rpc("Player.GetActivePlayers")
                or not isinstance(directory, str) or len(directory) > 4096
                or not directory.isprintable() or not os.path.isabs(directory)):
            raise ValueError("An idle managed picture player and a local folder are required")
        directory = os.path.realpath(directory)
        if directory == "/" or not any(
                os.path.commonpath((directory, os.path.realpath(root))) == os.path.realpath(root)
                and os.path.realpath(root) != "/" for root in roots):
            raise ValueError("The picture folder is outside this profile's grants")
        files = set()
        extensions = {".jpg", ".jpeg", ".png", ".gif", ".bmp", ".webp", ".tif", ".tiff"}
        with os.scandir(directory) as entries:
            for index, entry in enumerate(entries):
                if index >= 1024 or len(files) > 256:
                    raise ValueError("Choose a smaller picture folder")
                if entry.is_symlink():
                    raise ValueError("Picture aliases are not allowed")
                if os.path.splitext(entry.name)[1].lower() not in extensions:
                    continue
                if not entry.is_file(follow_symlinks=False):
                    continue
                files.add(os.path.normcase(os.path.normpath(entry.path)))
        if not 1 <= len(files) <= 256:
            raise ValueError("Choose a folder with supported local pictures")
        if self.rpc("Player.GetActivePlayers") or self.rpc(
                "Player.Open", {"item": {"path": directory, "recursive": False, "random": False}}) != "OK":
            raise ValueError("Kodi refused the slideshow")
        self.picture_files = frozenset(files)
        self.media_type, self.movie, self.stream_url = "picture", 1, None
        self.state, self.seen, self.home = "starting", False, False
        self.pending_stop = None
        self.options_request = self.channel_delta = 0
        self.generation += 1
        self.deadline = self.clock() + 15
        return {"state": "starting", "home": False}

    def picture_player(self):
        """Confirm the active slide belongs to the reviewed folder before accepting input."""
        players = self.rpc("Player.GetActivePlayers")
        if len(players) != 1 or players[0].get("playerid") != 2 or players[0].get("type") != "picture":
            return False
        try:
            item = self.rpc("Player.GetItem", {"playerid": 2, "properties": ["file"]}).get("item", {})
        except ValueError:
            return False
        path = item.get("file")
        return isinstance(path, str) and os.path.normcase(os.path.normpath(path)) in self.picture_files

    def picture_status(self):
        """Report playback only after Kodi shows an owned picture and return when it closes."""
        if self.picture_player():
            self.seen, self.state = True, "playing"
            if self.pending_stop is not None:
                self.pending_stop = None
                self.rpc("Player.Stop", {"playerid": 2})
        elif self.seen or self.clock() >= self.deadline:
            active = self.rpc("Player.GetActivePlayers")
            self.movie, self.state = None, "replaced" if active else "ended" if self.seen else "failed"
            self.picture_files = frozenset()
            if not active:
                self.builtin("Minimize")
        return {"state": self.state, "home": self.home, "canSeek": False, "canPause": False}

    def picture_control(self, action):
        """Send only supported slideshow navigation to the verified Kodi picture player."""
        if action not in ("stop", "home", "forward", "backward"):
            raise ValueError("Unsupported slideshow control")
        if action in ("stop", "home"):
            self.pending_stop, self.home = action, action == "home"
        elif self.picture_player():
            self.rpc("Player.GoTo", {"playerid": 2, "to": "next" if action == "forward" else "previous"})
        return self.picture_status()

    def get_recordings(self, params):
        """Read bounded Kodi recordings using the identity and fields in its PVR schema."""
        if params:
            raise ValueError("Recordings listing takes no parameters")
        result = self.rpc("PVR.GetRecordings", {
            "properties": ["title", "channel", "starttime", "endtime", "runtime", "plot", "isdeleted"],
            "limits": {"start": 0, "end": 50},
        })
        recordings = result.get("recordings")
        if not isinstance(recordings, list) or len(recordings) > 50:
            raise ValueError("Invalid recordings list from Kodi")
        items = []
        for rec in recordings:
            if not isinstance(rec, dict):
                continue
            rec_id = rec.get("recordingid")
            if type(rec_id) is not int or rec_id < 1 or rec.get("isdeleted") is True:
                continue
            items.append({
                "id": rec_id,
                "title": str(rec.get("title", ""))[:160],
                "channel": str(rec.get("channel", ""))[:80],
                "startTime": str(rec.get("starttime", ""))[:32],
                "endTime": str(rec.get("endtime", ""))[:32],
                "duration": rec.get("runtime", 0),
                "plot": str(rec.get("plot", ""))[:512],
            })
        return {"recordings": items}

    def delete_recording(self, params):
        """Keep the old bridge entry point safe on Kodi 21, which has no recording delete RPC."""
        raise ValueError("Recording deletion is unavailable through Kodi's API")

    def get_timers(self, params):
        """Read timer identities, status, and capability fields from Kodi's bounded list."""
        if params:
            raise ValueError("Timer listing takes no parameters")
        result = self.rpc("PVR.GetTimers", {
            "properties": ["title", "summary", "channelid", "starttime", "endtime", "state",
                           "istimerrule", "isreminder", "isreadonly"],
            "limits": {"start": 0, "end": 50},
        })
        timers = result.get("timers")
        if not isinstance(timers, list) or len(timers) > 50:
            raise ValueError("Invalid timers list from Kodi")
        items = []
        for timer in timers:
            if not isinstance(timer, dict):
                continue
            timer_id = timer.get("timerid")
            if type(timer_id) is not int or timer_id < 1:
                continue
            items.append({
                "id": timer_id,
                "title": str(timer.get("title", ""))[:160],
                "channel": str(timer.get("channelname", ""))[:80],
                "channelId": timer.get("channelid"),
                "startTime": str(timer.get("starttime", ""))[:32],
                "endTime": str(timer.get("endtime", ""))[:32],
                "type": str(timer.get("type", ""))[:40],
                "state": str(timer.get("state", ""))[:40],
                "plot": str(timer.get("summary", ""))[:512],
                "seriesRule": timer.get("istimerrule") is True,
                "reminder": timer.get("isreminder") is True,
                "readOnly": timer.get("isreadonly") is not False,
            })
        return {"timers": items}

    def add_timer(self, params):
        """Use Kodi's broadcast identity and independently typed timer choices."""
        if (set(params) != {"broadcastid", "timerrule", "reminder"}
                or type(params["broadcastid"]) is not int or not 1 <= params["broadcastid"] <= 2147483647
                or type(params["timerrule"]) is not bool or type(params["reminder"]) is not bool):
            raise ValueError("A Kodi broadcast and explicit timer choices are required")
        result = self.rpc("PVR.AddTimer", params)
        if result != "OK":
            raise ValueError("Kodi did not confirm the timer creation")
        return {"added": True}

    def delete_timer(self, params):
        if set(params) != {"id"} or type(params.get("id")) is not int or params["id"] < 1:
            raise ValueError("A valid timer ID is required")
        result = self.rpc("PVR.DeleteTimer", {"timerid": params["id"]})
        if result != "OK":
            raise ValueError("Kodi did not confirm the timer deletion")
        return {"deleted": True}

    def get_chapters(self, params):
        """List the Kodi demuxer's chapters for only the owned video."""
        if params:
            raise ValueError("Chapter listing takes no parameters")
        player = self.owned_video_player()
        try:
            props = self.rpc("Player.GetProperties", {
                "playerid": player, "properties": ["isoldechapters"],
            })
        except ValueError:
            return {"available": False, "chapters": []}
        chapters = props.get("isoldechapters") if isinstance(props, dict) else None
        if not isinstance(chapters, list) or len(chapters) > 256:
            raise ValueError("Invalid chapter list from Kodi")
        items = []
        for index, row in enumerate(chapters):
            if (not isinstance(row, dict) or type(row.get("index")) is not int or row["index"] != index or
                    not isinstance(row.get("name"), str) or type(row.get("selected")) is not bool):
                raise ValueError("Invalid chapter identity from Kodi")
            items.append({"index": index, "name": row["name"][:160], "selected": row["selected"]})
        if sum(item["selected"] for item in items) > 1 or self.owned_video_player() != player:
            raise ValueError("Kodi chapter inventory changed")
        return {"available": True, "chapters": items}

    def seek_chapter(self, params):
        """Seek to a chapter identity and confirm it against the owned inventory."""
        if set(params) != {"index"} or type(params.get("index")) is not int or params["index"] < 0:
            raise ValueError("A valid chapter index is required")
        index = params["index"]
        player = self.owned_video_player()
        inventory = self.get_chapters({})
        if index >= len(inventory["chapters"]) or self.owned_video_player() != player:
            raise ValueError("Chapter is unavailable in this session")
        if inventory["chapters"][index]["selected"]:
            return inventory
        self.rpc("Player.Seek", {"playerid": player, "value": {"isoldechapter": index + 1}})
        for attempt in range(5):
            if attempt:
                time.sleep(0.025)
            inventory = self.get_chapters({})
            if index < len(inventory["chapters"]) and inventory["chapters"][index]["selected"]:
                return inventory
        raise ValueError("Kodi did not confirm the chapter seek")

    def video_queue(self):
        """Read the native video queue in order, rejecting partial or unsupported snapshots."""
        return self.library_queue(False)

    def library_queue(self, audio, display=None):
        """Read one bounded native queue with identities that can be verified on restore."""
        kinds = ("song",) if audio else ("movie", "episode", "musicvideo")
        rows = []
        total = None
        while total is None or len(rows) < total:
            start = len(rows)
            fields = ["file"] if display is None else ["file", "title", "artist", "album", "duration"]
            result = self.rpc("Playlist.GetItems", {
                "playlistid": 0 if audio else 1, "limits": {"start": start, "end": start + 50}, "properties": fields,
            })
            limits = result.get("limits", {})
            reported = limits.get("total")
            items = result.get("items", [])
            if (type(reported) is not int or not 0 <= reported <= 256 or
                    (total is not None and reported != total) or not isinstance(items, list) or
                    limits.get("start") != start or limits.get("end") != min(start + 50, reported) or
                    len(items) != min(50, reported - start)):
                raise ValueError("Kodi queue changed or exceeds the supported size")
            total = reported
            for item in items:
                kind, ident, path = item.get("type"), item.get("id"), item.get("file")
                if (kind not in kinds or type(ident) is not int or
                        not 1 <= ident <= 2147483647 or not isinstance(path, str) or not path.isprintable() or
                        not os.path.isabs(path) or not os.path.isfile(path)):
                    raise ValueError("The queue contains an unsupported or unavailable library item")
                rows.append((kind, ident, path))
                if display is not None:
                    display.append({key: item[key] for key in ("title", "label", "artist", "album", "duration") if key in item})
        return rows

    @staticmethod
    def audio_queue_revision(rows):
        """Bind a displayed audio queue to its exact ordered native items, including duplicates."""
        return hashlib.sha256(json.dumps(rows, separators=(",", ":")).encode()).hexdigest()

    def editable_audio_position(self, rows):
        """Return the last protected slot, rejecting edits during an unowned or shuffled session."""
        if not self.rpc("Player.GetActivePlayers"):
            if self.movie is not None:
                raise ValueError("Wait for the current player transition")
            return -1
        if self.media_type != "song" or rows != self.ordered_video_queue or self.queue_navigation is not None:
            raise ValueError("Only the upcoming tracks of the managed audio queue can be changed")
        player = self.owned_player()
        props = self.rpc("Player.GetProperties", {"playerid": player, "properties": ["playlistid", "position", "shuffled"]})
        position = props.get("position")
        if (props.get("playlistid") != 0 or props.get("shuffled") is not False or type(position) is not int
                or not 0 <= position < len(rows) or position != self.ordered_video_position
                or rows[position][:2] != ("song", self.movie)):
            raise ValueError("Wait for the current track or turn off shuffle before editing")
        return position

    def audio_queue_page(self, params):
        """Read a bounded page and tell the UI which tracks are safe to move."""
        if (not self.managed or set(params) != {"start", "end"}
                or any(type(value) is not int for value in params.values())
                or not 0 <= params["start"] <= 256 or not 1 <= params["end"] - params["start"] <= 50):
            raise ValueError("Choose a bounded audio queue page")
        display = []
        rows = self.library_queue(True, display)
        current = self.ordered_video_position if self.movie is not None and self.media_type == "song" and rows == self.ordered_video_queue else -1
        try:
            editable = self.editable_audio_position(rows)
        except ValueError:
            editable = len(rows)
        start = params["start"]
        items = [dict(display[index], songid=rows[index][1], queueIndex=index,
                      queueCurrent=index == current, queueMovable=index > editable)
                 for index in range(start, min(params["end"], len(rows)))]
        return dict(audioqueue=items, queueRevision=self.audio_queue_revision(rows),
                    limits=dict(start=start, end=start + len(items), total=len(rows)))

    def move_audio_queue(self, params):
        """Swap adjacent upcoming tracks and publish the resulting owned queue only after read-back."""
        if (not self.managed or set(params) != {"index", "direction", "revision"}
                or type(params["index"]) is not int or type(params["direction"]) is not int
                or params["direction"] not in (-1, 1)):
            raise ValueError("Choose an adjacent audio queue move")
        rows = self.library_queue(True)
        first = params["index"]
        second = first + params["direction"]
        protected = self.editable_audio_position(rows)
        if (params["revision"] != self.audio_queue_revision(rows)
                or not all(protected < index < len(rows) for index in (first, second))
                or rows != self.library_queue(True) or protected != self.editable_audio_position(rows)):
            raise ValueError("Audio queue changed; refresh before moving a track")
        if self.rpc("Playlist.Swap", {"playlistid": 0, "position1": first, "position2": second}) != "OK":
            raise ValueError("Kodi refused the audio queue move")
        ordered = rows[:]
        ordered[first], ordered[second] = ordered[second], ordered[first]
        if self.library_queue(True) != ordered:
            raise ValueError("Kodi did not confirm the new queue order")
        if protected >= 0:
            self.ordered_video_queue = ordered
        return {"moved": True}

    def play_audio_queue(self, params):
        """Start the selected slot in the same queue shown by the page component."""
        if (not self.managed or set(params) != {"index", "revision"} or type(params["index"]) is not int
                or self.movie is not None or self.rpc("Player.GetActivePlayers")):
            raise ValueError("Wait for the current player before opening the audio queue")
        rows = self.library_queue(True)
        position = params["index"]
        if not 0 <= position < len(rows) or params["revision"] != self.audio_queue_revision(rows):
            raise ValueError("Audio queue changed; refresh before playing")
        self.open_native_queue(True, position)
        return self.track_native_queue(rows, position)

    def play_listening_chart(self, params):
        """Start the selected ranked song in a native audio queue so shuffle and repeat cover the chart."""
        if set(params) != {"chartSongs", "selectedSong"}:
            raise ValueError("Expected a chart snapshot and selected song")
        songs, selected = params["chartSongs"], params["selectedSong"]
        if (not isinstance(songs, list) or not 1 <= len(songs) <= 50
                or any(type(song) is not int for song in songs) or len(set(songs)) != len(songs)
                or type(selected) is not int or selected not in songs):
            raise ValueError("Invalid chart membership")
        rows = self.resolve_queue_items([{"kind": "song", "id": song} for song in songs], True)
        if self.movie is not None or self.rpc("Player.GetActivePlayers"):
            raise ValueError("Wait for the current player before opening the chart")
        previous = self.library_queue(True)
        position = songs.index(selected)
        try:
            self.replace_library_queue(rows, True)
            self.open_native_queue(True, position)
        except Exception:
            if not self.rpc("Player.GetActivePlayers"):
                self.replace_library_queue(previous, True)
            raise
        return self.track_native_queue(rows, position)

    def restore_video_queue(self, target):
        """Replace an idle native video queue and recover its previous order on a refused write."""
        return self.restore_library_queue(target, False)

    def restore_library_queue(self, target, audio, play=False):
        """Verify saved identities before touching either native queue and recover on failure."""
        read = (lambda: self.library_queue(True)) if audio else self.video_queue
        replace = (lambda rows: self.replace_library_queue(rows, True)) if audio else self.replace_video_queue
        if self.movie is not None or self.rpc("Player.GetActivePlayers"):
            raise ValueError("Stop playback before restoring a queue")
        for kind, ident, path in set(target):
            method = "AudioLibrary.GetSongDetails" if audio else "VideoLibrary.Get" + {
                "movie": "Movie", "episode": "Episode", "musicvideo": "MusicVideo"}[kind] + "Details"
            if audio and kind != "song":
                raise ValueError("Unsupported audio queue identity")
            details = self.rpc(method, {
                kind + "id": ident, "properties": ["file"],
            })
            if details.get(kind + "details", {}).get("file") != path or not os.path.isfile(path):
                raise ValueError("A saved item no longer resolves to the original Kodi media")
        previous = read()
        if previous == target and not play:
            return {"restored": True, "count": len(target)}
        if read() != previous or self.rpc("Player.GetActivePlayers"):
            raise ValueError("Kodi queue changed before restore")
        try:
            if previous != target:
                replace(target)
            if play:
                self.open_native_queue(audio)
        except Exception:
            if previous != target and not self.rpc("Player.GetActivePlayers"):
                replace(previous)
            raise
        return self.track_native_queue(target) if play else {"restored": True, "count": len(target)}

    def replace_video_queue(self, rows):
        """Use Kodi's item-based playlist API and verify order, including duplicate rows."""
        self.replace_library_queue(rows, False)

    def replace_library_queue(self, rows, audio):
        """Write to the matching native queue and confirm the exact resulting order."""
        params = {"playlistid": 0 if audio else 1}
        if self.rpc("Playlist.Clear", params) != "OK":
            raise ValueError("Kodi refused to clear its queue")
        self.add_library_queue_rows(rows, audio)
        if (self.library_queue(True) if audio else self.video_queue()) != rows:
            raise ValueError("Kodi did not confirm the complete queue order")

    def add_library_queue_rows(self, rows, audio):
        """Avoid Kodi's track-number sort across songs in a single Playlist.Add call."""
        items = [{kind + "id": ident} for kind, ident, _ in rows]
        batches = ([item] for item in items) if audio else (items,)
        for batch in batches:
            if batch and self.rpc("Playlist.Add", {"playlistid": 0 if audio else 1, "item": batch}) != "OK":
                raise ValueError("Kodi refused the queue items")

    def resolve_video_queue_items(self, items, maximum=50, deadline=None):
        """Resolve a bounded set of ordered Kodi identities to readable local files."""
        return self.resolve_queue_items(items, False, maximum, deadline)

    def resolve_queue_items(self, items, audio, maximum=50, deadline=None):
        """Read only library IDs for the selected queue kind and reuse duplicate lookups."""
        methods = ({"song": "AudioLibrary.GetSongDetails"} if audio else
                   {kind: "VideoLibrary.Get" + name + "Details" for kind, name in
                    (("movie", "Movie"), ("episode", "Episode"), ("musicvideo", "MusicVideo"))})
        if not self.managed or not isinstance(items, list) or not 1 <= len(items) <= maximum <= 256:
            raise ValueError("A bounded managed video queue request is required")
        resolved = {}
        rows = []
        for item in items:
            if deadline is not None and time.monotonic() >= deadline:
                raise ValueError("Resolving the remaining video titles timed out")
            if not isinstance(item, dict) or set(item) != {"kind", "id"}:
                raise ValueError("Video queue items must have a library identity")
            kind, ident = item["kind"], item["id"]
            if not isinstance(kind, str) or kind not in methods or type(ident) is not int or not 1 <= ident <= 2147483647:
                raise ValueError("Unsupported video queue identity")
            if (kind, ident) not in resolved:
                details = self.rpc(methods[kind],
                                   {kind + "id": ident, "properties": ["file"]})
                path = details.get(kind + "details", {}).get("file")
                if not isinstance(path, str) or not path.isprintable() or not os.path.isabs(path) or not os.path.isfile(path):
                    raise ValueError("A video queue item is unavailable")
                resolved[kind, ident] = path
            rows.append((kind, ident, resolved[kind, ident]))
        return rows

    def play_video_page(self, items, maximum=50, deadline=None):
        """Replace the idle Kodi video queue with the reviewed page and play its first row."""
        rows = self.resolve_video_queue_items(items, maximum, deadline)
        if self.movie is not None or self.rpc("Player.GetActivePlayers"):
            raise ValueError("Another playback session is active")
        previous = self.video_queue()
        if (self.video_queue() != previous or self.rpc("Player.GetActivePlayers")
                or deadline is not None and time.monotonic() >= deadline):
            raise ValueError("The video queue changed")
        try:
            self.replace_video_queue(rows)
            if deadline is not None and time.monotonic() >= deadline:
                raise ValueError("The verified queue took too long to open")
            self.open_native_queue(False)
        except Exception:
            if not self.rpc("Player.GetActivePlayers"):
                self.replace_video_queue(previous)
            raise
        return self.track_native_queue(rows)

    def open_native_queue(self, audio, position=0):
        """Start the verified Kodi queue at the chosen position in its existing order."""
        if self.rpc("Player.Open", {"item": {"playlistid": 0 if audio else 1, "position": position},
                                    "options": {"shuffled": False, "repeat": "off"}}) != "OK":
            raise ValueError("Kodi did not accept ordered playback")

    def track_native_queue(self, rows, position=0):
        """Associate transport commands with the Kodi items in this launched queue."""
        self.media_type, self.movie, _ = rows[position]
        self.ordered_video_queue = rows
        self.ordered_video_position = position
        self.queue_navigation = None
        self.stream_url = None
        self.state, self.seen, self.home = "starting", False, False
        self.generation += 1
        self.options_request = self.channel_delta = 0
        self.pending_stop = self.scheduled_offset = self.missing_since = None
        self.failure_reason = self.control_error = ""
        self.can_pause = self.can_seek = self.natural_end = self.stop_requested = False
        self.stop_window_hidden = False
        self.opened_at = self.clock()
        self.deadline = self.opened_at + 20
        return self.status()

    def append_video_queue(self, items, audio=False, play_next=False):
        """Update the idle queue or insert one song into the verified upcoming audio queue."""
        rows = self.resolve_queue_items(items, True) if audio else self.resolve_video_queue_items(items)
        if play_next and (not audio or len(rows) != 1):
            raise ValueError("Choose one song to play next")
        read = (lambda: self.library_queue(True)) if audio else self.video_queue
        if self.rpc("Player.GetActivePlayers"):
            if not audio or len(rows) != 1:
                raise ValueError("Select one song to add during managed audio playback")
            previous = read()
            protected = self.editable_audio_position(previous)
            if protected < 0 or len(previous) >= 256 or read() != previous:
                raise ValueError("The audio queue is full or changed")
            position = protected + 1 if play_next else len(previous)
            expected = previous[:position] + rows + previous[position:]
            if position == len(previous):
                self.add_library_queue_rows(rows, True)
            elif self.rpc("Playlist.Insert", {"playlistid": 0, "position": position,
                                               "item": {"songid": rows[0][1]}}) != "OK":
                raise ValueError("Kodi refused the audio queue insertion")
            if read() != expected:
                raise ValueError("Kodi did not confirm the audio queue insertion")
            self.ordered_video_queue = expected
            return {"appended": True, "count": 1, "queue": "audio"}
        previous = read()
        if len(previous) + len(rows) > 256 or read() != previous or self.rpc("Player.GetActivePlayers"):
            raise ValueError("The queue is full or changed")
        try:
            if play_next:
                self.replace_library_queue(rows + previous, True)
            else:
                self.add_library_queue_rows(rows, audio)
            if read() != (rows + previous if play_next else previous + rows):
                raise ValueError("Kodi did not confirm the appended items")
        except Exception:
            if not self.rpc("Player.GetActivePlayers"):
                if audio:
                    self.replace_library_queue(previous, True)
                else:
                    self.replace_video_queue(previous)
            raise
        return {"appended": True, "count": len(rows), **({"queue": "audio"} if audio else {})}

    def get_music_options(self, params):
        """Read independent Kodi music settings so one missing setting does not hide the other."""
        if params or self.media_type != "song":
            raise ValueError("Music options require an Isolde-managed song")
        self.owned_player()
        options = {}
        for kind, (setting, choices) in MUSIC_SETTINGS.items():
            try:
                result = self.rpc("Settings.GetSettingValue", {"setting": setting})
            except ValueError:
                continue
            value = result.get("value") if isinstance(result, dict) else None
            if type(value) is int and value in choices:
                options[kind] = value
        return {"options": options}

    def set_music_option(self, params):
        """Write a supported Kodi enum or duration and require exact read-back."""
        if set(params) != {"kind", "value"} or type(params["kind"]) is not str:
            raise ValueError("Music option requires kind and value")
        kind, value = params["kind"], params["value"]
        if kind not in MUSIC_SETTINGS or type(value) is not int or value not in MUSIC_SETTINGS[kind][1]:
            raise ValueError("Unsupported Kodi music option")
        if kind not in self.get_music_options({})["options"]:
            raise ValueError("Music option is unavailable")
        self.owned_player()
        if self.rpc("Settings.SetSettingValue", {"setting": MUSIC_SETTINGS[kind][0], "value": value}) is not True:
            raise ValueError("Kodi refused the music option")
        confirmed = self.get_music_options({})
        if confirmed["options"].get(kind) != value:
            raise ValueError("Kodi did not confirm the music option")
        return confirmed
    def get_pvr_groups(self, params):
        """Return a bounded page of Kodi's television channel groups."""
        if params:
            raise ValueError("PVR groups listing takes no parameters")
        result = self.rpc("PVR.GetChannelGroups", {"channeltype": "tv", "limits": {"start": 0, "end": 50}})
        groups = result.get("channelgroups")
        if not isinstance(groups, list) or len(groups) > 50:
            raise ValueError("Invalid PVR groups list from Kodi")
        items = []
        for group in groups:
            if not isinstance(group, dict):
                continue
            group_id = group.get("channelgroupid")
            if type(group_id) is not int or group_id < 1:
                continue
            items.append({
                "id": group_id,
                "name": str(group.get("label", ""))[:160],
                "type": "tv",
            })
        return {"groups": items}

    def get_group_members(self, params):
        """Read one group's channels by Kodi group ID and keep the response scoped to that ID."""
        if set(params) != {"id"} or type(params.get("id")) is not int or params["id"] < 1:
            raise ValueError("A valid group ID is required")
        result = self.rpc("PVR.GetChannels", {"channelgroupid": params["id"], "limits": {"start": 0, "end": 50}})
        members = result.get("channels")
        if not isinstance(members, list) or len(members) > 50:
            raise ValueError("Invalid group members list from Kodi")
        items = []
        for member in members:
            if not isinstance(member, dict):
                continue
            member_id = member.get("channelid")
            if type(member_id) is not int or member_id < 1:
                continue
            items.append({
                "id": member_id,
                "title": str(member.get("label", ""))[:160],
                "type": "channel",
            })
        return {"members": items, "groupId": params["id"]}

    def channel_membership(self, params, writing):
        """Allow a typed membership change only after Kodi confirms the current state."""
        fields = {"groupid", "channelid"}
        if writing:
            fields |= {"expected", "present"}
        if (not self.managed or set(params) != fields or
                any(type(params[key]) is not int or not 1 <= params[key] <= 2147483647
                    for key in ("groupid", "channelid")) or
                (writing and any(type(params[key]) is not bool for key in ("expected", "present")))):
            raise ValueError("A managed Kodi channel and group are required")
        identity = {key: params[key] for key in ("groupid", "channelid")}
        if writing:
            result = self.rpc("PVR.SetIsoldeGroupMembership", params)
            if not isinstance(result, dict) or result.get("present") is not params["present"]:
                raise ValueError("Kodi did not acknowledge the membership change")
        confirmed = self.rpc("PVR.GetIsoldeGroupMembership", identity)
        if (not isinstance(confirmed, dict) or
                any(type(confirmed.get(key)) is not bool for key in ("present", "canAdd", "canRemove")) or
                (writing and confirmed["present"] is not params["present"])):
            raise ValueError("Kodi did not confirm channel membership")
        return {**identity, **{key: confirmed[key] for key in ("present", "canAdd", "canRemove")}}
