import importlib.util
import json
from pathlib import Path
import tempfile
import unittest
import runpy
import sys
import types
from unittest.mock import patch

spec = importlib.util.spec_from_file_location("playback", Path(__file__).resolve().parents[1] / "kodi/service.isolde.bridge/playback.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class PlaybackTests(unittest.TestCase):
    def test_listening_chart_opens_ranked_native_queue_at_selected_song(self):
        """Keep every visible ranked song in Kodi's audio queue and recover it after a refused open."""
        player = module.Playback(None, None, managed=True)
        previous = [("song", 5, "/fixture/old.flac")]
        ranked = [("song", 12, "/fixture/first.flac"), ("song", 8, "/fixture/second.flac")]
        params = {"chartSongs": [12, 8], "selectedSong": 8}
        with (patch.object(player, "rpc", side_effect=lambda method, _=None: "OK" if method == "Player.Open" else []) as rpc,
              patch.object(player, "resolve_queue_items", return_value=ranked) as resolve,
              patch.object(player, "library_queue", return_value=previous),
              patch.object(player, "replace_library_queue") as replace,
              patch.object(player, "track_native_queue", return_value={"state": "starting"}) as track):
            with self.assertRaises(ValueError):
                player.play_listening_chart(dict(params, selectedSong=5))
            replace.assert_not_called()
            self.assertEqual(player.play_listening_chart(params), {"state": "starting"})
            resolve.assert_called_once_with([{"kind": "song", "id": 12}, {"kind": "song", "id": 8}], True)
            replace.assert_called_once_with(ranked, True)
            self.assertEqual(rpc.call_args.args[0], "Player.Open")
            self.assertEqual(rpc.call_args.args[1]["item"], {"playlistid": 0, "position": 1})
            track.assert_called_once_with(ranked, 1)
            replace.reset_mock()
            rpc.side_effect = lambda method, _=None: "Failed" if method == "Player.Open" else []
            with self.assertRaises(ValueError):
                player.play_listening_chart(params)
            self.assertEqual([call.args for call in replace.call_args_list], [(ranked, True), (previous, True)])

    def test_audio_queue_page_and_revision_preserve_duplicate_song_slots(self):
        """Keep duplicate slots stable and protect the current track during live edits."""
        with tempfile.TemporaryDirectory() as temporary:
            song = Path(temporary) / "fixture.flac"
            song.touch()
            queue = [11, 12, 11]
            active = False

            def execute(raw):
                """Use queue zero and simulate Kodi's native duplicate-preserving swap."""
                request = json.loads(raw)
                method, params = request["method"], request["params"]
                if method == "Playlist.GetItems":
                    self.assertEqual(params["playlistid"], 0)
                    result = {"items": [{"type": "song", "id": value, "file": str(song), "label": str(value)}
                                        for value in queue],
                              "limits": {"start": 0, "end": len(queue), "total": len(queue)}}
                elif method == "Playlist.Swap":
                    self.assertEqual(params["playlistid"], 0)
                    first, second = params["position1"], params["position2"]
                    queue[first], queue[second] = queue[second], queue[first]
                    result = "OK"
                elif method == "Player.GetItem":
                    result = {"item": {"type": "song", "id": queue[0]}}
                elif method == "Player.GetProperties":
                    result = {"playlistid": 0, "position": 0, "shuffled": False}
                else:
                    self.assertEqual(method, "Player.GetActivePlayers")
                    result = [{"type": "audio", "playerid": 0}] if active else []
                return json.dumps({"result": result})

            player = module.Playback(execute, lambda _: None, managed=True)
            page = player.audio_queue_page({"start": 0, "end": 50})
            self.assertEqual([(item["songid"], item["queueIndex"]) for item in page["audioqueue"]],
                             [(11, 0), (12, 1), (11, 2)])
            move = {"index": 1, "direction": 1, "revision": page["queueRevision"]}
            self.assertEqual(player.move_audio_queue(move), {"moved": True})
            self.assertEqual(queue, [11, 11, 12])
            with self.assertRaises(ValueError):
                player.move_audio_queue(move)
            self.assertEqual(queue, [11, 11, 12])
            active = True
            player.media_type, player.movie = "song", 11
            player.ordered_video_queue = player.library_queue(True)
            page = player.audio_queue_page({"start": 0, "end": 50})
            self.assertEqual([item["queueMovable"] for item in page["audioqueue"]], [False, True, True])
            with self.assertRaises(ValueError):
                player.move_audio_queue({"index": 1, "direction": -1, "revision": page["queueRevision"]})
            player.move_audio_queue(dict(move, revision=page["queueRevision"]))
            self.assertEqual(queue, [11, 12, 11])
            self.assertEqual(player.ordered_video_queue, player.library_queue(True))

    def test_listening_threshold_ignores_seeks_pauses_and_duplicate_observations(self):
        """Record each qualifying owned play once, measuring progress rather than the seek position."""
        elapsed = 0
        player = module.Playback(None, None, clock=lambda: elapsed)
        seen = []
        player.record_listening = lambda song: seen.append(song) is None
        player.movie = 11
        player.observe_listening(0, 12, 1)
        elapsed = 1
        player.observe_listening(5, 12, 1)
        elapsed = 10
        player.observe_listening(5, 12, 0)
        for position in range(6, 11):
            elapsed += 1
            player.observe_listening(position, 12, 1)
        self.assertEqual(seen, [])
        elapsed += 1
        player.observe_listening(11, 12, 1)
        player.observe_listening(12, 12, 1)
        self.assertEqual(seen, [11])
        player.generation += 1
        player.observe_listening(0, 12, 1)
        for position in range(1, 7):
            elapsed += 1
            player.observe_listening(position, 12, 1)
        self.assertEqual(seen, [11, 11])

    def test_audio_queue_never_touches_the_video_queue_or_accepts_a_movie(self):
        """Confirm songs append in order, including duplicates, only in Kodi queue zero."""
        with tempfile.TemporaryDirectory() as temporary:
            song = Path(temporary) / "song.flac"
            song.touch()
            queue = [11]

            def execute(raw):
                """Enforce Kodi's song identity and native audio queue request shape."""
                request = json.loads(raw)
                method, params = request["method"], request["params"]
                if method == "AudioLibrary.GetSongDetails":
                    self.assertIn(params["songid"], (11, 12))
                    self.assertEqual(params["properties"], ["file"])
                    result = {"songdetails": {"file": str(song)}}
                elif method == "Player.GetActivePlayers":
                    result = []
                elif method == "Playlist.GetItems":
                    self.assertEqual(params["playlistid"], 0)
                    result = {"items": [{"type": "song", "id": ident, "file": str(song)} for ident in queue],
                              "limits": {"start": 0, "end": len(queue), "total": len(queue)}}
                elif method == "Playlist.Clear":
                    self.assertEqual(params["playlistid"], 0)
                    queue.clear()
                    result = "OK"
                else:
                    self.assertEqual(method, "Playlist.Add")
                    self.assertEqual(params["playlistid"], 0)
                    self.assertEqual(len(params["item"]), 1)
                    queue.extend(item["songid"] for item in params["item"])
                    result = "OK"
                return json.dumps({"result": result})

            player = module.Playback(execute, lambda _: None, managed=True)
            with self.assertRaises(ValueError):
                player.append_video_queue([{"kind": "movie", "id": 11}], audio=True)
            self.assertEqual(queue, [11])
            self.assertEqual(player.append_video_queue([{"kind": "song", "id": 11}] * 2, audio=True),
                             {"appended": True, "count": 2, "queue": "audio"})
            self.assertEqual(queue, [11, 11, 11])
            player.append_video_queue([{"kind": "song", "id": 12}], audio=True, play_next=True)
            self.assertEqual(queue, [12, 11, 11, 11])

    def test_picture_player_only_starts_and_controls_a_granted_folder(self):
        """Require a real picture acknowledgement before allowing navigation and Stop."""
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            folder = root / "pictures"
            folder.mkdir()
            first = folder / "first.png"
            first.touch()
            calls = []
            active = False

            def execute(raw):
                """Model Kodi's picture player and its independent current item read-back."""
                nonlocal active
                message = json.loads(raw)
                method, params = message["method"], message["params"]
                calls.append((method, params))
                if method == "Player.GetActivePlayers":
                    result = [{"type": "picture", "playerid": 2}] if active else []
                elif method == "Player.GetItem":
                    result = {"item": {"file": str(first)}}
                elif method == "Player.Open":
                    active, result = True, "OK"
                elif method == "Player.Stop":
                    active, result = False, "OK"
                else:
                    self.assertEqual(method, "Player.GoTo")
                    result = "OK"
                return json.dumps({"result": result})

            player = module.Playback(execute, lambda _: None, managed=True)
            with self.assertRaises(ValueError):
                player.start_pictures(str(folder), ())
            self.assertNotIn("Player.Open", [method for method, _ in calls])
            self.assertEqual(player.start_pictures(str(folder), (str(root),))["state"], "starting")
            self.assertEqual(player.status()["state"], "playing")
            player.control("forward")
            self.assertIn(("Player.GoTo", {"playerid": 2, "to": "next"}), calls)
            player.control("stop")
            self.assertEqual(player.status()["state"], "ended")

    def test_play_video_page_uses_reviewed_order_and_restores_on_rejected_open(self):
        """Use Kodi's ordered queue rather than playing a single item and guessing what follows."""
        player = module.Playback(None, None, managed=True)
        rows = [("episode", 7, "/fixture/first"), ("episode", 8, "/fixture/second")]
        previous = [("movie", 3, "/fixture/old")]
        items = [{"kind": "episode", "id": 7}, {"kind": "episode", "id": 8}]
        for reply in ("OK", "refused"):
            with self.subTest(reply=reply), patch.object(player, "resolve_video_queue_items", return_value=rows), \
                    patch.object(player, "video_queue", return_value=previous), \
                    patch.object(player, "replace_video_queue") as replace, \
                    patch.object(player, "rpc", side_effect=lambda method, params=None: reply if method == "Player.Open" else [] ) as rpc, \
                    patch.object(player, "status", return_value={"state": "starting"}):
                player.movie = None
                if reply == "OK":
                    self.assertEqual(player.play_video_page(items), {"state": "starting"})
                    self.assertEqual(player.ordered_video_queue, rows)
                    replace.assert_called_once_with(rows)
                else:
                    with self.assertRaises(ValueError):
                        player.play_video_page(items)
                    self.assertEqual([entry.args[0] for entry in replace.call_args_list], [rows, previous])
                rpc.assert_any_call("Player.Open", {"item": {"playlistid": 1, "position": 0},
                                                     "options": {"shuffled": False, "repeat": "off"}})

    def test_pvr_recordings_use_omega_identities_and_never_call_unsupported_delete(self):
        """Verify Kodi recording list fields and deny deletion before any upstream write."""
        calls = []

        def execute(raw):
            """Give the bridge two real-schema rows, including a deleted item."""
            request = json.loads(raw)
            calls.append(request)
            return json.dumps({"result": {"recordings": [
                {"recordingid": 37, "title": "News", "channel": "Local", "runtime": 120},
                {"recordingid": 38, "title": "Removed", "isdeleted": True},
            ]}})

        self.player.execute = execute
        self.assertEqual(self.player.handle("Isolde.GetRecordings", {})["recordings"], [{
            "id": 37, "title": "News", "channel": "Local", "startTime": "", "endTime": "",
            "duration": 120, "plot": "",
        }])
        self.assertEqual(calls[0]["method"], "PVR.GetRecordings")
        self.assertEqual(calls[0]["params"]["limits"], {"start": 0, "end": 50})
        with self.assertRaisesRegex(ValueError, "deletion is unavailable"):
            self.player.handle("Isolde.DeleteRecording", {"id": 37})
        self.assertEqual(len(calls), 1)

    def test_pvr_timer_dispatch_uses_kodi_omega_schema_and_refuses_false_success(self):
        """Check one-time, series and reminder flags at Kodi's actual RPC boundary."""
        calls = []
        reply = "OK"

        def execute(raw):
            """Record the exact Kodi request and simulate backend refusal."""
            request = json.loads(raw)
            calls.append((request["method"], request["params"]))
            return json.dumps({"result": reply})

        self.player.execute = execute
        for rule, reminder in ((False, False), (True, False), (False, True), (True, True)):
            params = {"broadcastid": 77, "timerrule": rule, "reminder": reminder}
            self.assertEqual(self.player.handle("Isolde.AddTimer", params), {"added": True})
            self.assertEqual(calls[-1], ("PVR.AddTimer", params))
        with self.assertRaises(ValueError):
            self.player.handle("Isolde.AddTimer", {"title": "Legacy", "channel": 1})
        self.assertEqual(len(calls), 4)
        reply = "FAILED"
        with self.assertRaisesRegex(ValueError, "did not confirm"):
            self.player.handle("Isolde.AddTimer", params)

    def test_pvr_timer_listing_keeps_rule_and_reminder_flags(self):
        """Keep Kodi timer capabilities available to the frontend without exposing paths."""
        calls = []

        def execute(raw):
            """Return an Omega timer list without the old placeholder keys."""
            calls.append(json.loads(raw))
            return json.dumps({"result": {"timers": [{
                "timerid": 11, "title": "News", "summary": "Evening bulletin", "channelid": 7,
                "istimerrule": True, "isreminder": False, "isreadonly": False,
            }]}})

        self.player.execute = execute
        timer = self.player.handle("Isolde.GetTimers", {})["timers"][0]
        self.assertEqual(calls[0]["method"], "PVR.GetTimers")
        self.assertEqual(calls[0]["params"]["limits"], {"start": 0, "end": 50})
        self.assertEqual((timer["id"], timer["channelId"], timer["plot"]), (11, 7, "Evening bulletin"))
        self.assertEqual((timer["seriesRule"], timer["reminder"], timer["readOnly"]), (True, False, False))

    def test_service_pumps_callbacks_and_accepts_normalized_remote_sender(self):
        events = []
        monitors = []
        class Monitor:
            def __init__(self): monitors.append(self)
            def abortRequested(self): return False
            def waitForAbort(self, timeout):
                events.append("pump")
                return events.count("pump") == 2
        class Player:
            managed = True
            movie = None
            def __init__(self, *args, **kwargs): pass
            def control(self, action): events.append(action)
        class Bridge:
            def __init__(self, *args): pass
            def start(self): pass
            def poll(self):
                if "pump" not in events: monitors[0].onNotification("isolde", "Other.pause", "")
            def close(self): events.append("closed")
        fake = types.SimpleNamespace(Monitor=Monitor, executeJSONRPC=lambda _: None,
            executebuiltin=lambda _: None, log=lambda *args: None, LOGINFO=1, LOGWARNING=2, LOGERROR=3)
        vfs = types.SimpleNamespace(
            translatePath=lambda path: path,
            File=lambda _: self.fail("Callback test must not request an image"),
        )
        def record_listening(_song):
            """This callback-only fixture never credits a verified audio play."""
            self.fail("The idle service must not record listening")
        modules = {"xbmc": fake, "xbmcvfs": vfs,
                   "bridge": types.SimpleNamespace(LocalBridge=Bridge), "playback": types.SimpleNamespace(Playback=Player),
                   "artwork": types.SimpleNamespace(Artwork=lambda *args: None),
                   "sources": types.SimpleNamespace(Sources=lambda *args: None),
                   "playlists": types.SimpleNamespace(
                       Playlists=lambda *args: types.SimpleNamespace(record_listening=record_listening))}
        with patch.dict(sys.modules, modules):
            runpy.run_path(str(Path(__file__).resolve().parents[1] / "kodi/service.isolde.bridge/service.py"))
        self.assertEqual(events, ["pump", "pause", "pump", "closed"])

    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.path = Path(self.temp.name) / "movie.ogv"
        self.path.write_bytes(b"fixture")
        self.active = False
        self.item = 7
        self.stream_file = ""
        self.kind = "movie"
        self.channel_locked = False
        self.omit_pvr_uniqueid = False
        self.speed = 1
        self.duration = 7200
        self.position = 0
        self.seekable = True
        self.pausable = True
        self.pause_info = None
        self.pause_info_error = False
        self.subtitle_tracks = [
            {"index": 0, "name": "English", "language": "en", "isexternal": False},
            {"index": 2, "name": "French", "language": "fr", "isexternal": True},
        ]
        self.subtitle_id = 0
        self.subtitle_enabled = True
        self.audio_id = 0
        self.shuffled = False
        self.repeat = "off"
        self.view = "normal"
        self.now = 0
        self.calls, self.builtins = [], []
        self.player = module.Playback(self.execute, self.builtins.append, True, lambda: self.now)
        probe = patch.object(self.player, "probe_stream", return_value=None)
        probe.start(); self.addCleanup(probe.stop)

    def execute(self, raw):
        request = json.loads(raw)
        method, params = request["method"], request["params"]
        self.calls.append((method, params))
        result = "OK"
        if method == "Player.GetActivePlayers": result = [{"playerid": 1, "type": "audio" if self.kind == "song" else "video"}] if self.active else []
        elif method == "VideoLibrary.GetMovieDetails": result = {"moviedetails": {"file": str(self.path),"runtime":self.duration}}
        elif method == "VideoLibrary.GetEpisodeDetails": result = {"episodedetails": {"file": str(self.path),"runtime":self.duration}}
        elif method == "VideoLibrary.GetMusicVideoDetails": result = {"musicvideodetails": {"file": str(self.path),"runtime":self.duration}}
        elif method == "AudioLibrary.GetSongDetails": result = {"songdetails": {"file": str(self.path),"duration":self.duration}}
        elif method == "PVR.GetChannelDetails":
            details={"channeltype":"tv","hidden":False,"locked":self.channel_locked}
            for key,value in (("clientid",9),("uniqueid",101)):
                if key in params["properties"] and not (key=="uniqueid" and self.omit_pvr_uniqueid):details[key]=value
            result={"channeldetails":details}
        elif method == "PVR.GetChannelGroups":
            self.assertEqual(params, {"channeltype": "tv", "limits": {"start": 0, "end": 50}})
            result = {"channelgroups": [{"channelgroupid": 8, "label": "Local stations"}]}
        elif method == "PVR.GetChannels":
            self.assertEqual(params, {"channelgroupid": 8, "limits": {"start": 0, "end": 50}})
            result = {"channels": [{"channelid": 9, "label": "Local TV"}]}
        elif method == "Player.GetItem": result = {"item": {"label":"Example movie","type": self.kind, "id": self.item, **({"file":self.stream_file} if "file" in params.get("properties",[]) else {})}}
        elif method == "Player.GetProperties" and params["properties"] == ["isoldechapters"]:
            if not getattr(self, "chapter_fixture", False):
                return json.dumps({"error": {"code": -32602}})
            current = getattr(self, "current_chapter", 1)
            result = {"isoldechapters": [{"index": index, "name": name, "selected": index + 1 == current}
                                         for index, name in enumerate(("Opening", "Credits"))]}
        elif method == "Player.GetProperties":
            values={"speed":self.speed,"canseek":self.seekable,"canchangespeed":True,"live":self.kind=="channel",
                    "shuffled": self.shuffled, "repeat": self.repeat,
                    "playlistid": getattr(self, "playlist_id", -1), "position": getattr(self, "queue_position", 0),
                    "time":{"hours":self.position//3600,"minutes":self.position//60%60,"seconds":self.position%60},
                    "totaltime":{"hours":self.duration//3600,"minutes":self.duration//60%60,"seconds":self.duration%60}}
            values.update({"subtitles":self.subtitle_tracks, "currentsubtitle":next((track for track in self.subtitle_tracks if track["index"]==self.subtitle_id), {}),
                           "subtitleenabled":self.subtitle_enabled,"audiostreams":[{"index":0,"name":"Stereo","language":"en"},{"index":1,"name":"Commentary","language":"fr\x00"}],"currentaudiostream":{"index":self.audio_id}})
            if set(params["properties"])-set(values):return json.dumps({"error":{"code":-32602,"message":"Invalid Player property"}})
            result={key:values[key] for key in params["properties"]}
        elif method == "XBMC.GetInfoBooleans":
            self.assertEqual(params,{"booleans":["Player.PauseEnabled"]})
            if self.pause_info_error:return json.dumps({"error":{"code":-32602,"message":"Capability unavailable"}})
            result={"Player.PauseEnabled":self.pausable} if self.pause_info is None else self.pause_info
        elif method == "Player.SetShuffle":
            self.assertEqual(params, {"playerid": 1, "shuffle": True})
            self.shuffled = params["shuffle"]
        elif method == "Player.SetRepeat":
            self.assertEqual(params, {"playerid": 1, "repeat": "all"})
            self.repeat = params["repeat"]
        elif method == "Player.GoTo" and hasattr(self, "queue_ids"):
            self.assertEqual(params["playerid"], 1)
            self.queue_position = params["to"]
            self.item = self.queue_ids[self.queue_position]
            if getattr(self, 'queue_reopen_gap', False):
                self.active = False
        elif method == "XBMC.GetInfoLabels":
            self.assertEqual(params, {"labels": ["Player.SubtitleDelay"]})
            delay = getattr(self, "subtitle_delay_fixture", 0.0)
            result = {"Player.SubtitleDelay": f"{delay:.3f} s"}
        elif method == "Input.ExecuteAction":
            self.assertIn(params, ({"action": "subtitledelayplus"}, {"action": "subtitledelayminus"}))
            if not getattr(self, "ignore_subtitle_action", False):
                direction = 1 if params["action"] == "subtitledelayplus" else -1
                self.subtitle_delay_fixture = getattr(self, "subtitle_delay_fixture", 0.0) + direction * 0.1
        elif method == "Settings.GetSettingValue":
            if params["setting"] not in self.music_settings_fixture:
                return json.dumps({"error": {"code": -32602}})
            result = {"value": self.music_settings_fixture[params["setting"]]}
        elif method == "Settings.SetSettingValue":
            self.assertIn(params["setting"], self.music_settings_fixture)
            self.assertIs(type(params["value"]), int)
            if not getattr(self, "ignore_music_change", False):
                self.music_settings_fixture[params["setting"]] = params["value"]
            result = True
        elif method == "Player.GetAudioDelay":
            self.assertEqual(params, {})
            result = {"offset": getattr(self, "audio_delay_fixture", 0.0)}
        elif method == "Player.SetAudioDelay":
            self.assertEqual(params, {"playerid": 1, "offset": 0.25})
            self.audio_delay_fixture = params["offset"]
            result = {"offset": self.audio_delay_fixture}
        elif method == "Player.SetSpeed":
            self.assertIs(type(params["speed"]), int)
            self.speed = params["speed"]
            result = {"speed": self.speed}
        elif method == "Player.PlayPause":
            self.assertIs(type(params["play"]), bool)
            self.speed = int(params["play"])
        elif method == "Player.Seek" and "isoldechapter" in params["value"]:
            self.assertTrue(self.chapter_fixture)
            self.assertEqual(params, {"playerid": 1, "value": {"isoldechapter": 2}})
            if not getattr(self, "chapter_seek_ignored", False):
                self.current_chapter = 2
            result = {"time": {"seconds": 15}}
        elif method == "Player.Seek":
            # Kodi 21 rejects the legacy string value. Enforce the real schema
            # at this boundary so a permissive fake cannot hide broken seeks.
            self.assertEqual(set(params),{"playerid","value"})
            self.assertIsInstance(params["value"],dict)
            if "time" in params["value"]:
                self.assertEqual(set(params["value"]),{"time"})
                target=params["value"]["time"]
                self.assertEqual(set(target),{"hours","minutes","seconds","milliseconds"})
                self.position=target["hours"]*3600+target["minutes"]*60+target["seconds"]
            else:
                self.assertEqual(set(params["value"]),{"step"})
                self.assertIn(params["value"]["step"],("smallforward","smallbackward"))
        elif method == "Player.GetViewMode":
            self.assertEqual(params,{});result={"viewmode":self.view}
        elif method == "Player.SetViewMode":
            self.assertEqual(set(params),{"viewmode"});self.view=params["viewmode"]
        elif method == "Player.SetAudioStream":
            self.assertEqual(set(params),{"playerid","stream"});self.audio_id=params["stream"]
        elif method == "Player.SetSubtitle":
            self.assertEqual(set(params),{"playerid","subtitle","enable"})
            self.assertIs(type(params["enable"]),bool)
            self.subtitle_enabled = params["subtitle"] != "off" and params["enable"]
            if type(params["subtitle"]) is int: self.subtitle_id = params["subtitle"]
        elif method == "Player.Stop": self.active = False
        return json.dumps({"result": result})

    def test_reviewed_stream_owns_only_the_exact_opened_url(self):
        url = "https://example.test/live.m3u8"
        for unsafe in ("file:///etc/passwd", "https://user:secret@example.test/a", url+"|Header=x", url+"\n", "plugin://addon/a",url+"?token=secret",url+"?Access%5FToken=secret",url+"?X-Amz-Signature=secret"):
            with self.assertRaises(ValueError): self.player.handle("Isolde.PlayGuideStream", {"url":unsafe})
        self.assertFalse(any(method == "Player.Open" for method, _ in self.calls))
        self.assertEqual(self.player.handle("Isolde.PlayGuideStream", {"url":url})["state"], "starting")
        self.active=True; self.stream_file=url
        self.assertEqual(self.player.status()["state"], "playing")
        self.assertIn(("Player.Open", {"item":{"file":url}}),self.calls)
        self.stream_file="https://example.test/different.m3u8"
        self.assertEqual(self.player.control("stop")["state"], "replaced")
        self.assertFalse(any(method == "Player.Stop" for method, _ in self.calls))

    def test_channel_requests_survive_observers_and_have_stable_sequence(self):
        self.player.handle("Isolde.PlayMovie", {"movieid":7,"resume":False})
        self.active=True;self.player.status()
        self.player.control("channel-next")
        first=self.player.handle("Isolde.PlaybackStatus", {})
        self.assertEqual(first["channelDelta"],1)
        self.assertEqual(self.player.status()["channelRequest"],first["channelRequest"])
        self.assertEqual(self.player.handle("Isolde.PlaybackStatus", {})["channelRequest"],first["channelRequest"])
        self.player.control("channel-previous")
        second=self.player.status()
        self.assertEqual(second["channelDelta"],-1)
        self.assertEqual(second["channelRequest"],first["channelRequest"]+1)

    def test_stream_authentication_failure_is_distinct_and_does_not_open_a_player(self):
        self.player.probe_stream.return_value={"sourceState":"authentication-required","reason":"Authentication required"}
        result=self.player.handle("Isolde.PlayGuideStream",{"url":"https://example.test/auth"})
        self.assertEqual(result["state"],"failed")
        self.assertEqual(result["sourceState"],"authentication-required")
        self.assertEqual(self.player.status()["reason"],"Authentication required")
        self.assertFalse(any(method=="Player.Open" for method,_ in self.calls))

    def test_http_probe_bounds_classification_and_never_reads_a_body(self):
        for code, expected in ((401,"authentication-required"),(403,"authentication-required"),(404,"unavailable"),(503,"connection-failed"),(405,None),(302,None)):
            class Opener:
                def open(inner, request, timeout):
                    self.assertEqual(request.get_method(),"HEAD");self.assertEqual(timeout,2)
                    raise module.HTTPError(request.full_url,code,"fixture",{},None)
            with patch.object(module,"build_opener",return_value=Opener()):
                result=module.Playback.probe_stream(self.player,"https://example.test/live")
            self.assertEqual(result.get("sourceState") if result else None,expected)

    def test_live_tv_uses_configured_channel_identity_and_refuses_locks(self):
        """Only affirmative Kodi visibility and unlock information may authorize tuning."""
        self.kind = "channel"
        for denied in (True, None, 0):
            with self.subTest(locked=denied):
                self.channel_locked = denied
                with self.assertRaises(ValueError):
                    self.player.handle("Isolde.PlayChannel", {"channelid": 7, "resume": False})
                self.assertFalse(any(method == "Player.Open" for method, _ in self.calls))
        self.channel_locked=False
        self.assertEqual(self.player.handle("Isolde.PlayChannel",{"channelid":7,"resume":False})["state"],"starting")
        self.active=True;self.assertEqual(self.player.status()["state"],"playing")
        self.assertIn(("Player.Open",{"item":{"channelid":7},"options":{"resume":False}}),self.calls)
        self.assertEqual(self.player.control("home"),{"state":"ended","home":True,"canPause":False,"canSeek":False,"naturalEnd":False})

    def test_unsupported_live_controls_keep_owned_playback_running(self):
        self.kind = "channel"
        self.player.handle("Isolde.PlayChannel", {"channelid": 7, "resume": False})
        self.active = True
        self.seekable = self.pausable = False
        status = self.player.status()
        self.assertFalse(status["canPause"])
        self.assertFalse(status["canSeek"])
        self.calls.clear()
        for action in ("pause", "forward", "backward"):
            result = self.player.control(action)
            self.assertEqual(result["state"], "playing")
            self.assertTrue(result["controlError"])
            self.assertTrue(self.active)
        self.assertFalse(any(method in ("Player.PlayPause", "Player.Seek", "Player.Stop") for method, _ in self.calls))

    def test_unknown_pause_capability_preserves_playing_and_refuses_pause(self):
        for info,error in (({"Player.PauseEnabled":False},False),({},False),
                           ({"Player.PauseEnabled":"true"},False),({"Player.PauseEnabled":1},False),
                           (False,False),({},True)):
            with self.subTest(info=info,error=error):
                self.pause_info,self.pause_info_error=info,error
                self.player=module.Playback(self.execute,self.builtins.append,True,lambda:self.now)
                self.active=False;self.calls=[]
                self.player.handle("Isolde.PlayMovie",{"movieid":7,"resume":False});self.active=True
                state=self.player.status();self.assertEqual(state["state"],"playing");self.assertIs(state["canPause"],False)
                result=self.player.control("pause");self.assertEqual(result["state"],"playing");self.assertTrue(result["controlError"])
                self.assertFalse(any(method in {"Player.PlayPause","Player.Stop"} for method,_ in self.calls))
                self.assertTrue(self.active)

    def test_pvr_import_tune_revalidates_backend_identity(self):
        self.kind="channel"
        params={"channelid":7,"resume":False,"clientid":9,"uniqueid":102}
        with self.assertRaises(ValueError):self.player.handle("Isolde.PlayChannel",params)
        self.assertFalse(any(method=="Player.Open" for method,_ in self.calls))
        params["uniqueid"]=101
        self.assertEqual(self.player.handle("Isolde.PlayChannel",params)["state"],"starting")
        self.assertIn(("PVR.GetChannelDetails",{"channelid":7,"properties":["channeltype","locked","hidden","clientid","uniqueid"]}),self.calls)
        self.assertIn(("Player.Open",{"item":{"channelid":7},"options":{"resume":False}}),self.calls)
        self.active=True;self.assertEqual(self.player.status()["state"],"playing")
        self.assertEqual(self.player.control("home"),{"state":"ended","home":True,"canPause":False,"canSeek":False,"naturalEnd":False})

    def test_checked_pvr_tune_rejects_missing_requested_identity_without_open(self):
        self.omit_pvr_uniqueid=True
        with self.assertRaises(ValueError):
            self.player.handle("Isolde.PlayChannel",{"channelid":7,"resume":False,"clientid":9,"uniqueid":101})
        self.assertFalse(any(method=="Player.Open" for method,_ in self.calls))

    def test_scheduled_tune_uses_absolute_broadcast_time_and_verifies_seek(self):
        self.kind="episode"
        result=self.player.handle("Isolde.PlayScheduled",{"mediaType":"episode","mediaId":7,"offsetSeconds":4511})
        self.assertEqual(result["state"],"starting")
        self.assertIn(("Player.Open",{"item":{"episodeid":7},"options":{"resume":{"hours":1,"minutes":15,"seconds":11,"milliseconds":0}}}),self.calls)
        self.active=True
        self.assertEqual(self.player.status()["state"],"starting") # player has not applied its seek yet
        self.position=4511
        self.assertEqual(self.player.status()["state"],"playing")
        self.assertIn("ActivateWindow(fullscreenvideo)",self.builtins)

    def test_scheduled_seek_failure_is_not_reported_as_live_playback(self):
        self.player.handle("Isolde.PlayScheduled",{"mediaType":"movie","mediaId":7,"offsetSeconds":800})
        self.active=True;self.seekable=False
        for instant in (0,19.99):
            self.now=instant;self.assertEqual(self.player.status()["state"],"starting");self.assertTrue(self.active)
        self.assertFalse(any(method=="Player.Stop" for method,_ in self.calls))
        self.now=20
        result=self.player.status()
        self.assertEqual(result["state"],"failed");self.assertIn("broadcast position",result["reason"])
        self.assertFalse(self.active)
        self.assertNotIn("ActivateWindow(fullscreenvideo)",self.builtins)

    def test_scheduled_startup_waits_for_seek_capability_and_position(self):
        self.kind="episode";self.seekable=False
        self.player.handle("Isolde.PlayScheduled",{"mediaType":"episode","mediaId":7,"offsetSeconds":800});self.active=True
        self.assertEqual(self.player.status()["state"],"starting");self.now=1
        self.assertEqual(self.player.status()["state"],"starting");self.assertTrue(self.active)
        self.assertNotIn("ActivateWindow(fullscreenvideo)",self.builtins)
        self.seekable=True;self.assertEqual(self.player.status()["state"],"starting") # Capability alone is not successful seek.
        self.position=801;self.assertEqual(self.player.status()["state"],"playing")
        self.assertIn("ActivateWindow(fullscreenvideo)",self.builtins)
        self.assertFalse(any(method=="Player.Stop" for method,_ in self.calls))

    def test_scheduled_position_must_follow_live_clock_not_eventually_reach_initial_offset(self):
        self.player.handle("Isolde.PlayScheduled",{"mediaType":"movie","mediaId":7,"offsetSeconds":5});self.active=True
        self.now=5;self.position=5;self.assertEqual(self.player.status()["state"],"starting")
        self.now=6;self.position=11;self.assertEqual(self.player.status()["state"],"playing")

    def test_restart_at_zero_never_catches_up_to_a_moving_broadcast_position(self):
        self.player.handle("Isolde.PlayScheduled",{"mediaType":"movie","mediaId":7,"offsetSeconds":5});self.active=True
        for instant in (0,1,5,10,19):
            self.now=instant;self.position=instant;self.assertEqual(self.player.status()["state"],"starting");self.assertTrue(self.active)
        self.assertNotIn("ActivateWindow(fullscreenvideo)",self.builtins)
        self.now=self.position=20;self.assertEqual(self.player.status()["state"],"failed");self.assertFalse(self.active)

    def test_scheduled_startup_home_and_replacement_preserve_ownership(self):
        self.seekable=False
        self.player.handle("Isolde.PlayScheduled",{"mediaType":"movie","mediaId":7,"offsetSeconds":800})
        self.player.control("home");self.active=True;self.player.status()
        self.assertFalse(self.active);self.assertTrue(self.player.status()["home"])
        self.player.handle("Isolde.PlayScheduled",{"mediaType":"movie","mediaId":7,"offsetSeconds":800})
        self.active=True;self.item=9;self.now=21
        self.calls=[]
        self.assertEqual(self.player.status()["state"],"replaced")
        self.assertNotIn("Player.Stop",[m for m,_ in self.calls])

    def test_scheduled_offset_and_duration_validation_precedes_player_open(self):
        valid={"mediaType":"movie","mediaId":7,"offsetSeconds":800}
        for invalid in (dict(valid,mediaType="channel"),dict(valid,mediaId=True),dict(valid,mediaId=0),
                        dict(valid,offsetSeconds=-1),dict(valid,offsetSeconds=True),dict(valid,offsetSeconds=86400),
                        dict(valid,file=str(self.path)),dict(valid,offsetSeconds="800")):
            with self.assertRaises(ValueError):self.player.handle("Isolde.PlayScheduled",invalid)
        self.duration=700
        with self.assertRaises(ValueError):self.player.handle("Isolde.PlayScheduled",valid)
        self.assertNotIn("Player.Open",[m for m,_ in self.calls])

    def test_deleted_scheduled_local_media_returns_typed_unavailable_without_open(self):
        for kind in ("movie","episode","musicvideo","song"):
            with self.subTest(kind=kind):
                self.kind=kind;self.path.write_bytes(b"fixture")
                self.player=module.Playback(self.execute,self.builtins.append,True,lambda:self.now)
                params={"mediaType":kind,"mediaId":7,"offsetSeconds":0}
                self.assertEqual(self.player.handle("Isolde.PlayScheduled",params)["state"],"starting")
                self.assertIn("Player.Open",[method for method,_ in self.calls])
                self.path.unlink();self.calls=[]
                self.player=module.Playback(self.execute,self.builtins.append,True,lambda:self.now)
                result=self.player.handle("Isolde.PlayScheduled",params)
                self.assertEqual(result["state"],"failed")
                self.assertIs(result["home"],False)
                self.assertEqual(result["availability"],"unavailable")
                self.assertNotIn(str(self.path),json.dumps(result))
                self.assertNotIn("Player.Open",[method for method,_ in self.calls])
                details=("AudioLibrary.GetSongDetails" if kind=="song" else "VideoLibrary.Get"+{"movie":"Movie","episode":"Episode","musicvideo":"MusicVideo"}[kind]+"Details")
                self.assertIn((details,{kind+"id":7,"properties":["file","duration" if kind=="song" else "runtime"]}),self.calls)
        with self.assertRaises(ValueError):
            self.player.handle("Isolde.PlayMovie",{"movieid":7,"resume":False})

    def test_scheduled_musicvideo_uses_kodi_library_identity(self):
        self.kind="musicvideo"
        self.player.handle("Isolde.PlayScheduled",{"mediaType":"musicvideo","mediaId":7,"offsetSeconds":0})
        self.active=True
        self.assertEqual(self.player.status()["state"],"playing")
        self.assertIn(("VideoLibrary.GetMusicVideoDetails",{"musicvideoid":7,"properties":["file","runtime"]}),self.calls)

    def test_music_video_browse_playback_uses_the_typed_kodi_identity(self):
        """Open a chosen music video through Kodi and preserve its resume choice and ownership."""
        self.kind = "musicvideo"
        self.assertEqual(self.player.handle("Isolde.PlayMusicVideo", {"musicvideoid": 7, "resume": True})["state"],
                         "starting")
        self.assertIn(("Player.Open", {"item": {"musicvideoid": 7}, "options": {"resume": True}}), self.calls)
        self.active = True
        self.assertEqual(self.player.status()["state"], "playing")
        self.item = 99
        self.assertEqual(self.player.status()["state"], "replaced")

    def test_local_song_ownership_and_audio_controls(self):
        self.kind = "song"
        with self.assertRaises(ValueError): self.player.handle("Isolde.PlaySong", {"songid":7,"resume":True})
        self.assertEqual(self.player.handle("Isolde.PlaySong", {"songid":7,"resume":False})["state"], "starting")
        self.active = True
        self.assertEqual(self.player.status()["state"], "playing")
        self.assertIn("ActivateWindow(visualisation)", self.builtins)
        self.assertNotIn("ActivateWindow(fullscreenvideo)", self.builtins)
        self.assertEqual(self.player.control("pause")["state"], "paused")
        self.assertEqual(self.player.control("pause")["state"], "playing")
        self.item = 99
        self.assertEqual(self.player.status()["state"], "replaced")
        self.assertFalse(any(method == "Player.Stop" for method, _ in self.calls))

    def start(self):
        self.assertEqual(self.player.handle("Isolde.PlayMovie", {"movieid": 7, "resume": True})["state"], "starting")
        self.active = True
        self.assertEqual(self.player.status()["state"], "playing")

    def test_owned_timeline_and_absolute_seek(self):
        """Expose real player timestamps and reject seeks after capability or ownership changes."""
        self.player.handle("Isolde.PlayMovie", {"movieid":7,"resume":False})
        self.active=True
        self.position=25
        status=self.player.status()
        self.assertEqual((status["title"],status["position"],status["duration"]),("Example movie",25,7200))
        seek=lambda position: self.player.handle("Isolde.PlaybackControl", {"action":"seek","position":position})
        self.assertEqual(seek(75)["position"],75)
        with self.assertRaises(ValueError): seek(7200)
        self.seekable=False
        with self.assertRaises(ValueError): seek(90)
        self.item=99
        with self.assertRaises(ValueError): seek(90)
        self.assertEqual(sum(method=="Player.Seek" for method,_ in self.calls),1)

    def test_resume_pause_seek_home(self):
        self.start()
        self.assertIn(("Player.Open", {"item": {"movieid": 7}, "options": {"resume": True}}), self.calls)
        self.assertEqual(self.player.control("pause")["state"], "paused")
        self.player.control("forward")
        self.assertIn(("Player.Seek", {"playerid": 1, "value": {"step": "smallforward"}}), self.calls)
        self.player.control("backward")
        self.assertIn(("Player.Seek", {"playerid": 1, "value": {"step": "smallbackward"}}), self.calls)
        # Check that hiding occurs before the command that returns Kodi to its menu.
        def check_hidden_before_stop(raw):
            if json.loads(raw)["method"] == "Player.Stop":
                self.assertEqual(self.builtins[-1], "Minimize")
            return self.execute(raw)
        self.player.execute = check_hidden_before_stop
        result = self.player.control("home")
        self.assertEqual(result, {"state": "ended", "home": True, "canPause": False, "canSeek": False, "naturalEnd": False})
        self.assertEqual(self.builtins, ["ActivateWindow(fullscreenvideo)", "Minimize"])
        self.assertEqual(self.path.read_bytes(), b"fixture")

    def test_load_subtitle_requires_owned_local_video_and_readable_srt(self):
        subtitle = Path(self.temp.name) / "movie.en.srt"
        subtitle.write_text("1\n00:00:01,000 --> 00:00:02,000\nHello\n", encoding="utf-8")
        loaded = []
        self.player.subtitle_loader = loaded.append
        self.player.movie = 7
        self.active = True
        self.kind = "movie"
        self.assertEqual(self.player.handle("Isolde.LoadSubtitle", {"path": str(subtitle)}), {"loaded": True})
        self.assertEqual(loaded, [str(subtitle)])
        self.item = 8
        with self.assertRaises(ValueError):
            self.player.handle("Isolde.LoadSubtitle", {"path": str(subtitle)})
        self.item = 7
        with self.assertRaises(ValueError):
            self.player.handle("Isolde.LoadSubtitle", {"path": "https://example.test/movie.en.srt"})
        with self.assertRaises(ValueError):
            self.player.handle("Isolde.LoadSubtitle", {"path": str(Path(self.temp.name) / "movie.vtt")})
        self.kind = "song"
        self.player.media_type = "song"
        with self.assertRaises(ValueError):
            self.player.handle("Isolde.LoadSubtitle", {"path": str(subtitle)})

    def test_subtitle_track_discovery_and_selection_are_managed_player_scoped(self):
        self.start()
        tracks = self.player.handle("Isolde.GetSubtitleTracks", {})
        self.assertEqual([track["id"] for track in tracks["tracks"]], [0, 2])
        self.assertTrue(tracks["tracks"][0]["selected"])
        self.assertTrue(tracks["tracks"][1]["external"])
        self.subtitle_enabled=False
        selected = self.player.handle("Isolde.SetSubtitleTrack", {"subtitleId": 2})
        self.assertTrue(selected["enabled"])
        self.assertEqual(selected["selectedId"], 2)
        self.assertIn(("Player.SetSubtitle", {"playerid": 1, "subtitle": 2, "enable": True}), self.calls)
        disabled = self.player.handle("Isolde.SetSubtitleTrack", {"subtitleId": "off"})
        self.assertFalse(disabled["enabled"])
        self.item = 8
        with self.assertRaises(ValueError):
            self.player.handle("Isolde.GetSubtitleTracks", {})
        with self.assertRaises(ValueError):
            self.player.handle("Isolde.SetSubtitleTrack", {"subtitleId": 99})
        with self.assertRaises(ValueError):
            self.player.handle("Isolde.SetSubtitleTrack", {"subtitleId": True})

    def test_native_menu_and_options_remain_owned_and_do_not_stop_playback(self):
        self.start()
        first=self.player.control("options")["optionsRequest"]
        self.assertEqual(self.player.status()["optionsRequest"],first)
        self.assertEqual(self.player.control("options")["optionsRequest"],first+1)
        options=self.player.handle("Isolde.GetPlaybackOptions",{})
        self.assertEqual([row["id"] for row in options["audio"]],[0,1])
        self.player.handle("Isolde.SetPlaybackOption",{"kind":"audio","value":1})
        self.assertEqual(self.audio_id,1)
        self.subtitle_enabled=False
        options=self.player.handle("Isolde.SetPlaybackOption",{"kind":"subtitle","value":2})
        self.assertTrue(options["subtitles"][1]["selected"])
        options=self.player.handle("Isolde.SetPlaybackOption",{"kind":"view","value":"zoom"})
        self.assertEqual(options["view"],"zoom")
        for option, native in (("stretch4:3", "stretch4x3"), ("stretch16:9", "stretch16x9")):
            options = self.player.handle("Isolde.SetPlaybackOption", {"kind": "view", "value": option})
            self.assertIn(("Player.SetViewMode", {"viewmode": native}), self.calls)
            self.assertEqual(options["view"], option)
        for kind,value in (("audio",True),("subtitle",99),("view","execute"),("volume",100)):
            with self.assertRaises(ValueError):self.player.handle("Isolde.SetPlaybackOption",dict(kind=kind,value=value))
        self.assertTrue(self.active)
        writes=sum(method.startswith("Player.Set") for method,_ in self.calls)
        self.item=8
        with self.assertRaises(ValueError):self.player.handle("Isolde.SetPlaybackOption",dict(kind="view",value="normal"))
        self.assertEqual(sum(method.startswith("Player.Set") for method,_ in self.calls),writes)
        with self.assertRaises(ValueError):self.player.control("options")

    def test_song_menu_exposes_common_controls_without_video_settings(self):
        self.kind="song"
        self.player.handle("Isolde.PlaySong",{"songid":7,"resume":False});self.active=True
        self.assertEqual(self.player.control("options")["state"],"playing")
        self.assertEqual(self.player.handle("Isolde.GetPlaybackOptions",{})["views"],[])
        with self.assertRaises(ValueError):self.player.handle("Isolde.SetPlaybackOption",dict(kind="view",value="zoom"))
        self.assertEqual(self.player.control("pause")["state"],"paused")

    def test_song_shuffle_and_repeat_use_the_owned_player_and_read_back(self):
        """Verify the controls affect Kodi and cannot change an unrelated player."""
        self.kind = "song"
        self.player.handle("Isolde.PlaySong", {"songid": 7, "resume": False})
        self.active = True
        self.assertTrue(self.player.handle("Isolde.SetPlaybackOption", {"kind": "shuffle", "value": True})["shuffled"])
        self.assertEqual(self.player.handle("Isolde.SetPlaybackOption", {"kind": "repeat", "value": "all"})["repeat"], "all")
        self.item = 8
        with self.assertRaises(ValueError):
            self.player.handle("Isolde.SetPlaybackOption", {"kind": "shuffle", "value": False})
        self.assertEqual(sum(method == "Player.SetShuffle" for method, _ in self.calls), 1)

    def test_video_queue_modes_require_a_confirmed_native_playlist(self):
        """Allow shuffle and repeat for the owned queue, and reject video outside that playlist."""
        self.player.handle("Isolde.PlayMovie", {"movieid": 7, "resume": False})
        self.active = True
        self.assertNotIn("shuffled", self.player.playback_options())
        self.player.ordered_video_queue = [("movie", 7, "/fixture/local.mkv")]
        self.assertNotIn("shuffled", self.player.playback_options())
        with self.assertRaises(ValueError):
            self.player.set_playback_option("shuffle", True)
        self.playlist_id = 1
        self.assertIs(self.player.playback_options()["shuffled"], False)
        with patch.object(self.player, "video_queue", return_value=[]) as queue:
            with self.assertRaises(ValueError):
                self.player.set_playback_option("shuffle", True)
            queue.return_value = self.player.ordered_video_queue
            self.assertIs(self.player.set_playback_option("shuffle", True)["shuffled"], True)
            self.assertEqual(self.player.set_playback_option("repeat", "all")["repeat"], "all")

    def test_shuffled_video_queue_retains_only_the_reviewed_membership(self):
        """Follow the confirmed shuffle without taking control of a replacement queue."""
        self.player.handle("Isolde.PlayMovie", {"movieid": 7, "resume": False})
        self.active = self.shuffled = True
        self.playlist_id = 1
        first = ("movie", 7, "/fixture/first.mkv")
        second = ("movie", 8, "/fixture/second.mkv")
        self.player.ordered_video_queue = [first, second, first]
        self.player.ordered_video_position = 0
        self.item = 8
        self.queue_position = 2
        with patch.object(self.player, "video_queue", return_value=[first, first, second]) as queue:
            self.assertEqual(self.player.status()["queueMediaId"], 8)
            self.item = 7
            self.queue_position = 1
            queue.return_value = [first, first, ("movie", 9, "/fixture/other.mkv")]
            self.assertEqual(self.player.status()["state"], "replaced")

    def test_native_queue_navigation_uses_duplicate_positions_and_checks_live_membership(self):
        """Move within Kodi's existing player and leave a modified queue untouched."""
        self.player.handle("Isolde.PlayMovie", {"movieid": 7, "resume": False})
        self.active = True
        self.playlist_id = 1
        self.queue_ids = [7, 8, 7]
        first = ("movie", 7, "/fixture/first.mkv")
        second = ("movie", 8, "/fixture/second.mkv")
        self.player.ordered_video_queue = [first, second, first]
        self.player.ordered_video_position = 0
        with patch.object(self.player, "video_queue", return_value=[first, second, first]) as queue:
            with self.assertRaises(ValueError):
                self.player.control("queue-previous")
            self.assertEqual(self.player.control("queue-next")["queueMediaId"], 8)
            end = self.player.control("queue-next")
            self.assertEqual(end["queueMediaId"], 7)
            self.assertTrue(end["queuePrevious"])
            self.assertFalse(end["queueNext"])
            self.assertEqual(self.player.control("queue-previous")["queueMediaId"], 8)
            queue.return_value = [second, second, first]
            with self.assertRaises(ValueError):
                self.player.control("queue-previous")
        self.assertEqual([params["to"] for method, params in self.calls if method == "Player.GoTo"], [1, 2, 1])
        self.assertEqual(sum(method == "Player.Open" for method, _ in self.calls), 1)

    def test_previous_from_last_native_slot_survives_kodis_reopen_gap(self):
        """Keep ownership while Kodi temporarily closes the last item to play its predecessor."""
        self.player.handle("Isolde.PlayMovie", {"movieid": 7, "resume": False})
        self.active = True
        self.playlist_id = 1
        self.queue_ids = [7, 8, 7]
        self.queue_position = self.player.ordered_video_position = 2
        first = ("movie", 7, "/fixture/first.mkv")
        second = ("movie", 8, "/fixture/second.mkv")
        self.player.ordered_video_queue = [first, second, first]
        self.queue_reopen_gap = True
        with patch.object(self.player, "video_queue", return_value=[first, second, first]):
            self.assertEqual(self.player.control("queue-previous")["state"], "playing")
            self.assertEqual(self.player.status()["state"], "playing")
            self.assertIsNotNone(self.player.ordered_video_queue)
            self.active = True
            self.item = 7
            changing = self.player.status()
            self.assertEqual(changing["state"], "playing")
            self.assertNotIn("queueNext", changing)
            self.assertIsNotNone(self.player.queue_navigation)
            self.item = 8
            resumed = self.player.status()
            self.assertEqual(resumed["queueMediaId"], 8)
            self.assertTrue(resumed["queueNext"])
            self.assertIsNone(self.player.queue_navigation)
            self.assertEqual(self.player.control("queue-next")["state"], "playing")
            self.assertEqual(self.player.control("stop")["state"], "playing")
            self.assertFalse(any(method == "Player.Stop" for method, _ in self.calls))
            self.active = True
            self.player.status()
            self.assertEqual(self.player.status()["state"], "ended")
            self.assertEqual(sum(method == "Player.Stop" for method, _ in self.calls), 1)

    def test_music_settings_use_real_ids_and_require_readback(self):
        """Exercise native value types, partial availability and refused confirmation."""
        self.kind = "song"
        self.player.handle("Isolde.PlaySong", {"songid": 7, "resume": False})
        self.active = True
        self.music_settings_fixture = {"musicplayer.crossfade": 4}
        self.assertEqual(self.player.get_music_options({}), {"options": {"crossfade": 4}})
        self.music_settings_fixture["musicplayer.replaygaintype"] = 2
        self.assertEqual(self.player.set_music_option({"kind": "replaygain", "value": 1}),
                         {"options": {"crossfade": 4, "replaygain": 1}})
        for kind, value in (("gapless", 1), ("crossfade", True), ("crossfade", 16)):
            with self.assertRaises(ValueError):
                self.player.set_music_option({"kind": kind, "value": value})
        self.ignore_music_change = True
        with self.assertRaisesRegex(ValueError, "did not confirm"):
            self.player.set_music_option({"kind": "crossfade", "value": 7})
        self.item = 8
        with self.assertRaises(ValueError):
            self.player.set_music_option({"kind": "crossfade", "value": 7})
        self.assertEqual(sum(method == "Settings.SetSettingValue" for method, _ in self.calls), 2)

    def test_pvr_channel_groups_use_scoped_kodi_reads(self):
        """Verify the bridge asks Kodi for TV groups and binds channels to the selected group."""
        self.assertEqual(self.player.handle("Isolde.GetPVRGroups", {}),
                         {"groups": [{"id": 8, "name": "Local stations", "type": "tv"}]})
        self.assertEqual(self.player.handle("Isolde.GetGroupMembers", {"id": 8}),
                         {"groupId": 8, "members": [{"id": 9, "title": "Local TV", "type": "channel"}]})
        with self.assertRaises(ValueError):
            self.player.handle("Isolde.GetGroupMembers", {"id": True})

    def test_pvr_membership_requires_managed_identity_and_readback(self):
        """Exercise compare-and-set membership without a GUI or raw write exposure."""
        present = False
        calls = []

        def execute(raw):
            """Represent Kodi's typed membership RPC and refuse stale writes."""
            nonlocal present
            request = json.loads(raw)
            method, params = request["method"], request["params"]
            calls.append(method)
            self.assertEqual((params["groupid"], params["channelid"]), (8, 9))
            if method == "PVR.SetIsoldeGroupMembership":
                if params["expected"] is not present:
                    return json.dumps({"error": {"code": -32100}})
                present = params["present"]
            else:
                self.assertEqual(method, "PVR.GetIsoldeGroupMembership")
            return json.dumps({"result": {"present": present, "canAdd": True, "canRemove": True}})

        self.player.execute = execute
        identity = {"groupid": 8, "channelid": 9}
        edit = {**identity, "expected": False, "present": True}
        self.player.managed = False
        with self.assertRaises(ValueError):
            self.player.handle("Isolde.SetChannelMembership", edit)
        self.assertEqual(calls, [])
        self.player.managed = True
        self.assertFalse(self.player.handle("Isolde.GetChannelMembership", identity)["present"])
        self.assertTrue(self.player.handle("Isolde.SetChannelMembership", edit)["present"])
        with self.assertRaises(ValueError):
            self.player.handle("Isolde.SetChannelMembership", edit)
        self.assertFalse(self.player.handle("Isolde.SetChannelMembership",
                                           {**identity, "expected": True, "present": False})["present"])

    def test_pvr_membership_denial_preserves_kodi_state_and_other_groups(self):
        """Keep protected groups unchanged and isolate a successful edit to its Kodi group."""
        memberships = {1: True, 2: False, 3: False, 4: False}
        editable = {3, 4}

        def execute(raw):
            """Model Kodi's group ownership and reject writes outside the selected group."""
            request = json.loads(raw)
            params = request["params"]
            group_id = params["groupid"]
            self.assertEqual(params["channelid"], 19)
            if request["method"] == "PVR.SetIsoldeGroupMembership":
                if group_id not in editable:
                    return json.dumps({"error": {"code": -32100}})
                self.assertIs(memberships[group_id], params["expected"])
                memberships[group_id] = params["present"]
            else:
                self.assertEqual(request["method"], "PVR.GetIsoldeGroupMembership")
            return json.dumps({"result": {"present": memberships[group_id],
                                          "canAdd": group_id in editable,
                                          "canRemove": group_id in editable}})

        self.player.managed = True
        self.player.execute = execute
        for group_id, present in ((1, True), (2, False)):
            with self.subTest(group_id=group_id):
                identity = {"groupid": group_id, "channelid": 19}
                capability = self.player.handle("Isolde.GetChannelMembership", identity)
                self.assertFalse(capability["canAdd"])
                self.assertFalse(capability["canRemove"])
                with self.assertRaises(ValueError):
                    self.player.handle("Isolde.SetChannelMembership",
                                       {**identity, "expected": present, "present": not present})
                self.assertEqual(self.player.handle("Isolde.GetChannelMembership", identity), capability)

        self.player.handle("Isolde.SetChannelMembership",
                           {"groupid": 3, "channelid": 19, "expected": False, "present": True})
        self.assertEqual(memberships, {1: True, 2: False, 3: True, 4: False})

    def test_pvr_membership_requires_authoritative_read_after_write(self):
        """Do not report a successful edit when Kodi acknowledges but reads back stale state."""
        calls = []

        def execute(raw):
            """Return conflicting write and read results from the same channel and group."""
            request = json.loads(raw)
            method = request["method"]
            calls.append(method)
            return json.dumps({"result": {"present": method == "PVR.SetIsoldeGroupMembership",
                                          "canAdd": True, "canRemove": True}})

        self.player.managed = True
        self.player.execute = execute
        with self.assertRaisesRegex(ValueError, "did not confirm"):
            self.player.handle("Isolde.SetChannelMembership",
                               {"groupid": 3, "channelid": 19, "expected": False, "present": True})
        self.assertEqual(calls, ["PVR.SetIsoldeGroupMembership", "PVR.GetIsoldeGroupMembership"])

    def test_audio_offset_and_speed_use_kodi_types_and_confirmed_values(self):
        """Reject unsupported speed values and display the offset acknowledged by Kodi."""
        self.start()
        self.audio_delay_fixture = -0.125
        options = self.player.handle("Isolde.GetPlaybackOptions", {})
        self.assertEqual(options["audioOffsetMs"], -125)
        self.assertEqual([row["language"] for row in options["audio"]], ["en", "fr"])
        offset = self.player.handle("Isolde.SetPlaybackOption", {"kind": "audiooffset", "value": 250})
        self.assertEqual(offset["audioOffsetMs"], 250)
        speed = self.player.handle("Isolde.SetPlaybackOption", {"kind": "speed", "value": 2})
        self.assertEqual(speed["speed"], 2)
        self.assertEqual(self.player.handle("Isolde.GetPlaybackOptions", {})["speed"], 2)
        with self.assertRaises(ValueError):
            self.player.handle("Isolde.SetPlaybackOption", {"kind": "speed", "value": 1.5})

    def test_subtitle_delay_reads_kodi_label_and_steps_only_the_owned_player(self):
        """Use Kodi native timing and reject unconfirmed or foreign-player changes."""
        self.start()
        self.subtitle_delay_fixture = -0.15
        self.assertEqual(self.player.handle("Isolde.GetPlaybackOptions", {})["subtitleDelayMs"], -150)
        self.assertEqual(self.player.set_playback_option("subtitleoffset", 1)["subtitleDelayMs"], -50)
        self.assertEqual(self.player.set_playback_option("subtitleoffset", -1)["subtitleDelayMs"], -150)
        self.ignore_subtitle_action = True
        with self.assertRaisesRegex(ValueError, "did not confirm"):
            self.player.set_playback_option("subtitleoffset", 1)
        self.item = 8
        with self.assertRaises(ValueError):
            self.player.set_playback_option("subtitleoffset", 1)
        self.assertEqual(sum(method == "Input.ExecuteAction" for method, _ in self.calls), 3)

    def test_chapters_list_and_confirm_exact_kodi_seek(self):
        """Require native inventory, owned playback and observed chapter selection."""
        self.start()
        self.assertEqual(self.player.get_chapters({}), {"available": False, "chapters": []})
        self.chapter_fixture = True
        before = self.player.get_chapters({})
        self.assertEqual(before["chapters"][1], {"index": 1, "name": "Credits", "selected": False})
        self.chapter_seek_ignored = True
        with self.assertRaisesRegex(ValueError, "did not confirm"):
            self.player.seek_chapter({"index": 1})
        self.chapter_seek_ignored = False
        self.assertTrue(self.player.seek_chapter({"index": 1})["chapters"][1]["selected"])
        self.item = 8
        with self.assertRaises(ValueError):
            self.player.seek_chapter({"index": 0})

    def test_episode_resume_restart_and_type_scoped_ownership(self):
        self.kind = "episode"
        self.player.handle("Isolde.PlayEpisode", {"episodeid": 7, "resume": False})
        self.assertIn(("Player.Open", {"item": {"episodeid": 7}, "options": {"resume": False}}), self.calls)
        self.active = True
        self.assertEqual(self.player.status()["state"], "playing")
        self.kind = "movie"  # same numeric ID is a different item
        self.assertEqual(self.player.control("home")["state"], "replaced")
        self.assertNotIn("Player.Stop", [m for m, p in self.calls])
        self.assertEqual(self.path.read_bytes(), b"fixture")

    def test_episode_requires_local_library_id(self):
        for params in ({"episodeid": True, "resume": True}, {"file": str(self.path)}, {"episodeid": 0, "resume": True}):
            with self.assertRaises(ValueError): self.player.handle("Isolde.PlayEpisode", params)
        self.path.unlink()
        with self.assertRaises(ValueError): self.player.handle("Isolde.PlayEpisode", {"episodeid": 7, "resume": True})
        self.assertNotIn("Player.Open", [m for m, p in self.calls])

    def test_natural_end_and_start_timeout(self):
        self.start()
        self.active = False
        self.assertEqual(self.player.status()["state"], "ended")
        self.player.handle("Isolde.PlayMovie", {"movieid": 7, "resume": False})
        self.now = 21
        self.assertEqual(self.player.status()["state"], "failed")

    def stopped(self, event):
        self.player.stopped_notification(event, self.player.generation)

    def test_scheduled_completion_requires_matching_natural_end_event(self):
        self.player.handle("Isolde.PlayScheduled", {"mediaType":"movie", "mediaId":7, "offsetSeconds":0})
        self.active=True;self.assertEqual(self.player.status()["state"],"playing")
        self.stopped({"end":True,"item":{"id":7,"type":"movie"}})
        self.assertFalse(self.player.natural_end) # active/replacement player is never an end authorization
        self.active=False
        self.player.stopped_notification({"end":True,"item":{"id":7,"type":"movie"}}, self.player.generation-1)
        self.assertFalse(self.player.natural_end)
        for event in ({"end":False,"item":{"id":7,"type":"movie"}},
                      {"end":True,"item":{"id":8,"type":"movie"}},
                      {"end":True,"item":{"id":7,"type":"episode"}}, {"end":True}):
            self.stopped(event)
            self.assertFalse(self.player.natural_end)
        self.assertEqual(self.player.status()["state"],"playing") # bounded callback grace
        self.stopped({"end":True,"item":{"id":7,"type":"movie"}})
        result=self.player.status();self.assertEqual(result["state"],"ended");self.assertTrue(result["naturalEnd"])

    def test_scheduled_missing_callback_and_explicit_stop_never_continue(self):
        self.player.handle("Isolde.PlayScheduled", {"mediaType":"movie", "mediaId":7, "offsetSeconds":0})
        self.active=True;self.player.status();self.active=False
        self.assertEqual(self.player.status()["state"],"playing")
        self.now=0.6
        result=self.player.status();self.assertEqual(result["state"],"ended");self.assertFalse(result["naturalEnd"])
        self.player.handle("Isolde.PlayScheduled", {"mediaType":"movie", "mediaId":7, "offsetSeconds":0})
        self.active=True;self.player.status();self.player.control("stop")
        self.stopped({"end":True,"item":{"id":7,"type":"movie"}})
        self.assertFalse(self.player.status()["naturalEnd"])

    def test_home_during_startup_stops_when_player_appears(self):
        self.player.handle("Isolde.PlayMovie", {"movieid": 7, "resume": True})
        self.player.control("home")
        self.assertEqual(self.player.pending_stop, "home")
        self.active = True
        self.player.status()
        self.assertFalse(self.active)
        self.assertEqual(self.player.status(), {"state": "ended", "home": True, "canPause": False, "canSeek": False, "naturalEnd": False})

    def test_transient_unknown_item_during_open_is_not_replacement(self):
        self.player.handle("Isolde.PlayMovie", {"movieid": 7, "resume": True})
        self.active = True
        self.item = -1
        self.assertEqual(self.player.status()["state"], "starting")
        self.item = 7
        self.assertEqual(self.player.status()["state"], "playing")

    def test_replacement_is_not_stopped(self):
        self.start()
        self.item = 8
        self.assertEqual(self.player.control("stop")["state"], "replaced")
        self.assertNotIn("Player.Stop", [m for m, p in self.calls])

    def test_rejects_untrusted_and_unavailable_requests(self):
        for params in ({"movieid": True, "resume": True}, {"movieid": 7, "resume": "true"},
                       {"file": str(self.path)}, {"movieid": -1, "resume": True}):
            with self.assertRaises(ValueError): self.player.handle("Isolde.PlayMovie", params)
        self.path.unlink()
        with self.assertRaises(ValueError): self.player.handle("Isolde.PlayMovie", {"movieid": 7, "resume": True})
        self.assertNotIn("Player.Open", [m for m, p in self.calls])
        self.player.managed = False
        with self.assertRaises(ValueError): self.player.handle("Isolde.PlaybackStatus", {})


if __name__ == "__main__": unittest.main()
