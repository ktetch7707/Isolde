"""Bounded local transport; Kodi API access is injected for unit testing.

One request per connection, JSON terminated by newline. No TCP ports, shell
commands, arbitrary Kodi methods, database access or credentials in QML.
"""
import json
import os
from pathlib import Path
import socket
import stat
import struct
import time

def playlist_name(value):
    return (isinstance(value, str) and 1 <= len(value) <= 128
            and value not in (".", "..") and not any(c in value for c in '/\\:%\x00')
            and not any(ord(c) < 32 for c in value)
            and value.lower().endswith((".xsp", ".m3u", ".m3u8")))

def read_playlist(method, params, execute, library_node=None, playlists=None):
    """Map one Kodi playlist or prevalidated node page to typed library rows."""
    root = "special://profile/playlists/video/"
    def query(directory, start, end, properties):
        reply = json.loads(execute(json.dumps({"jsonrpc":"2.0", "id":1, "method":"Files.GetDirectory",
            "params":{"directory":directory,"media":"video" if properties else "files",
                      "properties":properties,"limits":{"start":start,"end":end}}})))
        result = reply.get("result", {})
        files = result.get("files")
        limits = result.get("limits", {})
        if (not isinstance(files,list) or len(files)>50 or limits.get("start")!=start
            or limits.get("end")!=start+len(files) or type(limits.get("total")) is not int
            or limits["total"]<start+len(files) or (not files and limits["total"]>start)):
            raise ValueError("Invalid Kodi playlist response")
        return files, limits
    if method == "Isolde.GetPlaylists":
        if params: raise ValueError("Playlist catalog accepts no parameters")
        result=[]; start=0
        for _ in range(3):
            files, limits=query(root,start,start+50,[])
            if limits["total"]>128: raise ValueError("Playlist catalog exceeds 128 entries")
            for item in files:
                path=item.get("file", "")
                name=path[len(root):] if isinstance(path,str) and path.startswith(root) else ""
                if playlist_name(name):
                    result.append({"title":str(item.get("label") or name)[:160],"playlistName":name,
                                   "playlistid":len(result)+1})
            start=limits["end"]
            if start>=limits["total"]:break
        return {"playlists":result,"limits":{"start":0,"end":len(result),"total":len(result)}}
    if (set(params)!={"name","kind","start","end"} or (library_node is None and not playlist_name(params.get("name")))
        or params.get("kind") not in ("movies","shows")
        or type(params.get("start")) is not int or type(params.get("end")) is not int
        or not 0<=params["start"]<=10000000 or not 0<params["end"]-params["start"]<=50):
        raise ValueError("Choose a Kodi video playlist and a page of at most 50 items")
    fields=["title","year","plot","runtime","resume","playcount","art","season","episode","showtitle","tvshowid"]
    try:
        files,limits=query(library_node or root+params["name"],params["start"],params["end"],fields)
    except ValueError:
        if library_node is not None:
            return playlists.query_authored_library_node_page(
                params["name"], params["kind"], params["start"], params["end"], execute)
        elif playlists is not None and params["name"].lower().endswith(".xsp"):
            return playlists.query_saved_smart_page(params["name"], params["kind"], params["start"], params["end"], execute)
        else:
            raise
    entries=[]
    for item in files:
        kind=item.get("type")
        if kind not in (("movie",) if params["kind"]=="movies" else ("tvshow","episode")):
            raise ValueError("Playlist must contain library movies or shows/episodes of the selected kind")
        identity=item.get("id")
        if type(identity) is not int or identity<1:raise ValueError("Playlist item has no Kodi library identity")
        entry={key:value for key,value in item.items() if key in fields}
        entry.update({kind+"id":identity,"playlistMediaType":kind})
        entries.append(entry)
    return {params["kind"] if params["kind"]=="movies" else "tvshows":entries,"limits":limits}

MAX_REQUEST = 1500000
MAX_RESPONSE = 4 * 1024 * 1024
LIBRARY_NODE_METHODS = {"Isolde.GetLibraryNodes", "Isolde.GetLibraryNodeItems", "Isolde.CreateLibraryNode"}
LISTENING_METHODS = {"Isolde.GetListeningChart", "Isolde.ConfigureListeningHistory"}
AUDIO_QUEUE_METHODS = {"Isolde.GetAudioQueue", "Isolde.MoveAudioQueue", "Isolde.PlayAudioQueue", "Isolde.PlayListeningChart"}
READ_METHODS = LIBRARY_NODE_METHODS | LISTENING_METHODS | AUDIO_QUEUE_METHODS | {"VideoLibrary.GetMovieSets", "Isolde.GetMusicPlaylists",
    "JSONRPC.Ping", "JSONRPC.Version", "Application.GetProperties",
    "VideoLibrary.GetMovies", "VideoLibrary.GetTVShows", "VideoLibrary.GetSeasons", "VideoLibrary.GetEpisodes",
    "VideoLibrary.GetMovieDetails", "VideoLibrary.GetTVShowDetails", "VideoLibrary.GetEpisodeDetails",
    "AudioLibrary.GetAlbums", "AudioLibrary.GetSongs", "AudioLibrary.GetArtists", "AudioLibrary.GetGenres", "VideoLibrary.GetMusicVideos",
    "PVR.GetChannels", "PVR.GetBroadcasts",
    "Player.GetActivePlayers", "Player.GetProperties", "Player.GetItem",
}
MOVIE_DETAIL_PROPERTIES = {"title", "year", "plot", "runtime", "resume", "playcount", "art", "genre", "tag", "rating", "uniqueid"}
TVSHOW_DETAIL_PROPERTIES = {"title", "year", "plot", "episode", "watchedepisodes", "art", "genre", "tag", "rating", "uniqueid"}
EPISODE_DETAIL_PROPERTIES = {"title", "year", "plot", "runtime", "resume", "playcount", "art", "genre", "tag", "firstaired", "rating", "uniqueid"}
METADATA_WRITE_IDENTITIES = {
    "VideoLibrary.SetMovieDetails": "movieid",
    "VideoLibrary.SetTVShowDetails": "tvshowid",
    "VideoLibrary.SetEpisodeDetails": "episodeid",
}
METADATA_FIELDS_BY_IDENTITY = {
    "movieid": {"title", "plot", "genre", "year", "rating", "playcount"},
    "tvshowid": {"title", "plot", "genre", "rating"},
    "episodeid": {"title", "plot", "rating", "playcount"},
}


def guide_candidates(params, execute):
    """Bounded metadata snapshots for Isolde rules, never a second media scan.

    Show-level studio/genre/tag are joined using supported Kodi detail calls.
    No filesystem walk, playback, path lookup supplied by a caller or writes.
    """
    if (set(params)!={"kind","start","end"} or params.get("kind") not in {"movie","episode","musicvideo","song"}
        or type(params.get("start")) is not int or type(params.get("end")) is not int
        or not 0<=params["start"]<100000 or not 1<=params["end"]-params["start"]<=50):
        raise ValueError("Choose a known media kind and a page of at most 50 items")
    kind=params["kind"]
    fields={
        "movie":["title","runtime","studio","genre","tag","year","rating","playcount","director","cast","file","streamdetails"],
        "episode":["title","runtime","showtitle","season","episode","tvshowid","firstaired","rating","playcount","director","cast","file","streamdetails"],
        "musicvideo":["title","runtime","studio","genre","tag","year","playcount","director","file","streamdetails"],
        "song":["title","duration","genre","year","playcount","file"]}[kind]
    def query(method,arguments):
        reply=json.loads(execute(json.dumps({"jsonrpc":"2.0","id":1,"method":method,"params":arguments})))
        if not isinstance(reply,dict) or "error" in reply or not isinstance(reply.get("result"),dict):
            raise ValueError("Kodi metadata unavailable")
        return reply["result"]
    method={"movie":"VideoLibrary.GetMovies","episode":"VideoLibrary.GetEpisodes","musicvideo":"VideoLibrary.GetMusicVideos","song":"AudioLibrary.GetSongs"}[kind]
    page=query(method,{"properties":fields,"limits":{"start":params["start"],"end":params["end"]},"sort":{"method":"label","order":"ascending"}})
    rows=page.get({"movie":"movies","episode":"episodes","musicvideo":"musicvideos","song":"songs"}[kind]);limits=page.get("limits",{})
    if (not isinstance(rows,list) or len(rows)>50 or not isinstance(limits,dict)
        or type(limits.get("start")) is not int or type(limits.get("end")) is not int
        or limits.get("start")!=params["start"] or limits.get("end")!=params["start"]+len(rows)
        or type(limits.get("total")) is not int or not limits["end"]<=limits["total"]<=100000
        or not rows and limits["total"]>params["start"]):
        raise ValueError("Invalid or oversized Kodi metadata page")
    shows={};items=[];skipped=0
    for raw in rows:
        if not isinstance(raw,dict):raise ValueError("Invalid Kodi metadata item")
        identity=raw.get(kind+"id");duration=raw.get("duration" if kind=="song" else "runtime")
        path=raw.get("file","");title=raw.get("title") or raw.get("label")
        if type(identity) is not int or not 1<=identity<=2147483647:raise ValueError("Missing Kodi media identity")
        if (type(duration) is not int or not 1<=duration<=86400 or not isinstance(path,str) or not os.path.isabs(path)):
            skipped+=1;continue
        if not isinstance(title,str) or not title.strip() or len(title)>512:raise ValueError("Invalid guide title")
        parent={}
        if kind=="episode" and type(raw.get("tvshowid")) is int and raw["tvshowid"]>0:
            show=raw["tvshowid"]
            if show not in shows:
                shows[show]=query("VideoLibrary.GetTVShowDetails",{"tvshowid":show,"properties":["studio","genre","tag","year"]}).get("tvshowdetails",{})
            parent=shows[show]
            if not isinstance(parent,dict):raise ValueError("Invalid parent show metadata")
        item={"mediaType":kind,"mediaId":identity,"title":title,"duration":duration,"source":"kodi","path":path}
        for field in ("showtitle","season","episode","year","rating","playcount","studio","genre","tag","director"):
            value=raw.get(field,parent.get(field))
            if value is not None:item[field]=value
        for field in ("studio","genre","tag"):
            inherited=parent.get(field,[]);own=raw.get(field,[])
            if isinstance(inherited,list) and isinstance(own,list) and (inherited or own):item[field]=list(dict.fromkeys(inherited+own))
        if kind=="episode" and isinstance(raw.get("firstaired"),str) and raw["firstaired"][:4].isdigit():item["year"]=int(raw["firstaired"][:4])
        cast=raw.get("cast",[])
        if not isinstance(cast,list) or len(cast)>128:raise ValueError("Oversized guide cast")
        if cast:item["actor"]=[person["name"] for person in cast if isinstance(person,dict) and isinstance(person.get("name"),str)]
        streams=raw.get("streamdetails",{})
        if isinstance(streams,dict):
            audio=streams.get("audio",[])
            if not isinstance(audio,list) or len(audio)>128:raise ValueError("Oversized guide audio metadata")
            languages=sorted({entry["language"] for entry in audio if isinstance(entry,dict) and isinstance(entry.get("language"),str) and entry["language"]})
            if languages:item["language"]=languages
        if len(json.dumps(item).encode())>16384:raise ValueError("Guide item exceeds its metadata budget")
        items.append(item)
    return {"items":items,"limits":limits,"skipped":skipped}


def ordered_video_query(params, execute, deadline=None):
    """Replay a reviewed library query without sending a partial or stale order to playback."""
    routes = {"VideoLibrary.GetMovies": ("movie", "movies"),
              "VideoLibrary.GetEpisodes": ("episode", "episodes"),
              "VideoLibrary.GetMusicVideos": ("musicvideo", "musicvideos")}
    if set(params) != {"method", "query", "start", "total", "items"}:
        raise ValueError("A reviewed video query is required")
    method, query = params["method"], params["query"]
    start, total, visible = params["start"], params["total"], params["items"]
    if (not isinstance(method, str) or method not in routes or not isinstance(query, dict)
            or type(start) is not int or type(total) is not int or not 0 <= start < total <= 100000
            or not isinstance(visible, list) or not 1 <= len(visible) <= 50
            or not len(visible) < total - start <= 256):
        raise ValueError("The remaining library order exceeds the supported range")
    kind, field = routes[method]

    def capture_order():
        """Require full pages and an unchanged total before accepting any IDs."""
        order = []
        for page_start in range(start, total, 50):
            if deadline is not None and time.monotonic() >= deadline:
                raise ValueError("Reading the remaining library order timed out")
            end = min(page_start + 50, total)
            request = {"jsonrpc": "2.0", "id": 1, "method": method,
                       "params": dict(query, properties=[], limits={"start": page_start, "end": end})}
            reply = dispatch(json.dumps(request).encode(), execute)
            result = reply.get("result", {})
            rows = result.get(field, [])
            if (result.get("limits") != {"start": page_start, "end": end, "total": total}
                    or not isinstance(rows, list) or len(rows) != end - page_start):
                raise ValueError("The library changed while reading the playback order")
            for row in rows:
                ident = row.get(kind + "id") if isinstance(row, dict) else None
                if type(ident) is not int or not 1 <= ident <= 2147483647:
                    raise ValueError("The library returned an invalid playback identity")
                order.append({"kind": kind, "id": ident})
        return order

    order = capture_order()
    if order[:len(visible)] != visible or order != capture_order():
        raise ValueError("Refresh the library before playing its changed order")
    return order


def enable_iptv_client(execute):
    """Enable the installed IPTV client through Kodi and verify its actual state."""
    addon_id = "pvr.iptvsimple"

    def call(method, args):
        """Reject Kodi errors and return only the result from this typed call."""
        reply = json.loads(execute(json.dumps({"jsonrpc": "2.0", "id": 1, "method": method, "params": args})))
        if "result" not in reply:
            raise ValueError("Kodi refused the IPTV client operation")
        return reply["result"]

    def enabled():
        """Confirm Kodi recognizes the installed client and reports its enabled state."""
        result = call("Addons.GetAddonDetails", {"addonid": addon_id, "properties": ["enabled"]})
        addon = result.get("addon", {}) if isinstance(result, dict) else {}
        if addon.get("addonid") != addon_id or type(addon.get("enabled")) is not bool:
            raise ValueError("Kodi did not report the installed IPTV client")
        return addon["enabled"]

    if not enabled():
        if call("Addons.SetAddonEnabled", {"addonid": addon_id, "enabled": True}) != "OK" or not enabled():
            raise ValueError("Kodi did not confirm enabling IPTV Simple")
    return {"addonId": addon_id, "enabled": True}


def dispatch(raw, execute, playback=None, artwork=None, playlists=None, sources=None):
    try:
        request = json.loads(raw)
    except (ValueError, UnicodeDecodeError):
        return {"jsonrpc": "2.0", "id": None, "error": {"code": -32700, "message": "Invalid JSON"}}
    request_id = request.get("id") if isinstance(request, dict) else None
    def error(code, message):
        return {"jsonrpc": "2.0", "id": request_id, "error": {"code": code, "message": message}}
    if not isinstance(request, dict) or request.get("jsonrpc") != "2.0" or type(request_id) is not int:
        return error(-32600, "Invalid request")
    if len(raw) > 32768 and request.get("method") != "Isolde.SetPoster":
        return error(-32600, "Request exceeds the method limit")
    playback_methods = {"Isolde.PlayVideoPage", "Isolde.PlayGuideStream", "Isolde.PlayScheduled", "Isolde.PlayMovie", "Isolde.PlayEpisode", "Isolde.PlayMusicVideo", "Isolde.PlaySong", "Isolde.PlayChannel", "Isolde.PlaybackStatus", "Isolde.PlaybackControl", "Isolde.LoadSubtitle", "Isolde.GetSubtitleTracks", "Isolde.SetSubtitleTrack", "Isolde.GetPlaybackOptions", "Isolde.SetPlaybackOption", "Isolde.GetRecordings", "Isolde.DeleteRecording", "Isolde.GetTimers", "Isolde.AddTimer", "Isolde.DeleteTimer", "Isolde.GetChapters", "Isolde.SeekChapter", "Isolde.GetMusicOptions", "Isolde.SetMusicOption", "Isolde.GetPVRGroups", "Isolde.GetGroupMembers", "Isolde.GetChannelMembership", "Isolde.SetChannelMembership"}
    if not isinstance(request.get("method"), str) or request.get("method") not in READ_METHODS | playback_methods | METADATA_WRITE_IDENTITIES.keys() | {"Isolde.EnableIptvClient", "Isolde.PlayVideoQuery", "Isolde.StartPictures", "Isolde.GetSources", "Isolde.PreviewSource", "Isolde.ApplySource", "Isolde.GuideCandidates", "Isolde.SetPoster", "Isolde.GetArtwork", "Isolde.GetPlaylists", "Isolde.GetPlaylistItems", "Isolde.CreatePlaylist", "Isolde.SaveVideoQueue", "Isolde.RestoreVideoQueue", "Isolde.AppendVideoQueue", "Isolde.DeletePlaylist", "Isolde.RenamePlaylist", "Isolde.ReorderPlaylist", "Isolde.AddPlaylistEntry", "Isolde.RemovePlaylistEntry", "Isolde.SortPlaylist", "Isolde.EditPlaylist", "Isolde.PreviewPlaylistRule", "Isolde.GetPlaylistOrder", "VideoLibrary.Scan", "AudioLibrary.Scan", "VideoLibrary.Clean", "XBMC.GetInfoBooleans", "Isolde.QuitIfIdle"}:
        return error(-32601, "Method is not enabled by the Isolde bridge")
    params = request.get("params", {})
    if not isinstance(params, dict):
        return error(-32602, "Parameters must be an object")
    if request["method"] == "Isolde.EnableIptvClient":
        if params or playback is None or not playback.managed:
            return error(-32602, "A managed Kodi profile is required")
        try:
            return {"jsonrpc": "2.0", "id": request_id, "result": enable_iptv_client(execute)}
        except (ValueError, TypeError, OSError):
            return error(-32000, "Kodi could not confirm enabling IPTV Simple")
    if request["method"] == "Isolde.PlayVideoQuery":
        try:
            if playback is None or not playback.managed:
                raise ValueError("A managed Kodi player is required")
            deadline = time.monotonic() + 20
            order = ordered_video_query(params, execute, deadline)
            return {"jsonrpc": "2.0", "id": request_id,
                    "result": playback.play_video_page(order, maximum=256, deadline=deadline)}
        except (ValueError, OSError):
            return error(-32000, "Kodi could not confirm this library order. Refresh the view and retry.")
    if request["method"] == "Isolde.StartPictures":
        try:
            if sources is None or playback is None or set(params) != {"directory"}:
                raise ValueError("A granted picture folder is required")
            return {"jsonrpc": "2.0", "id": request_id,
                    "result": playback.start_pictures(params["directory"], sources.roots)}
        except (OSError, ValueError):
            return error(-32000, "Kodi could not start this slideshow. Check the granted folder and retry.")
    if request["method"] in {"Isolde.GetSources","Isolde.PreviewSource","Isolde.ApplySource"}:
        try:
            if sources is None:raise ValueError("Managed source support unavailable")
            return {"jsonrpc":"2.0","id":request_id,"result":sources.handle(request["method"],params)}
        except Exception:
            return error(-32000,"Source operation unavailable. Stop playback/scanning, check the managed Kodi installation, refresh and retry. An unfinished source transaction must recover before another edit.")
    if request["method"]=="Isolde.GuideCandidates":
        try:
            return {"jsonrpc":"2.0","id":request_id,"result":guide_candidates(params,execute)}
        except Exception:
            return error(-32000,"Guide media preview unavailable. Check local Kodi metadata, duration and library size; no channel was saved.")
    if request["method"] == "Isolde.AppendVideoQueue":
        try:
            audio = params.get("queue") == "audio"
            next_track = params.get("next", False)
            if (playback is None or set(params) - {"items", "queue", "next"}
                    or params.get("queue", "video") not in ("video", "audio")
                    or type(next_track) is not bool or ("next" in params and not audio)):
                raise ValueError("Managed Kodi queue required")
            result = (playback.append_video_queue(params["items"], audio=True, play_next=True)
                      if next_track else playback.append_video_queue(params["items"], audio=True)
                      if audio else playback.append_video_queue(params["items"]))
            return {"jsonrpc": "2.0", "id": request_id, "result": result}
        except Exception:
            return error(-32000, "Kodi could not confirm the queue change. Review the current queue before retrying.")
    if request["method"] == "Isolde.GetMusicPlaylists":
        try:
            return {"jsonrpc": "2.0", "id": request_id, "result": playlists.audio_catalog(params)}
        except Exception:
            return error(-32000, "Music playlists are unavailable. Refresh and retry.")
    if request["method"] in LISTENING_METHODS:
        try:
            if request["method"] == "Isolde.GetListeningChart":
                result = playlists.listening_chart(params, execute)
            else:
                result = playlists.configure_listening_history(params)
                if playback is not None:
                    playback.listening_sample = None
            return {"jsonrpc": "2.0", "id": request_id, "result": result}
        except Exception:
            return error(-32000, "Listening history is unavailable. Refresh and retry.")
    if request["method"] in AUDIO_QUEUE_METHODS:
        try:
            handler = {"Isolde.GetAudioQueue": playback.audio_queue_page,
                       "Isolde.MoveAudioQueue": playback.move_audio_queue,
                       "Isolde.PlayAudioQueue": playback.play_audio_queue,
                       "Isolde.PlayListeningChart": playback.play_listening_chart}[request["method"]]
            return {"jsonrpc": "2.0", "id": request_id, "result": handler(params)}
        except Exception:
            return error(-32000, "Could not confirm the audio queue operation. Refresh the queue and retry.")
    if request["method"] in ("Isolde.SaveVideoQueue", "Isolde.RestoreVideoQueue"):
        try:
            saving = request["method"] == "Isolde.SaveVideoQueue"
            valid_keys = ({"name"}, {"name", "queue"}) if saving else ({"name"}, {"name", "play"})
            if (playlists is None or playback is None or not playback.managed or set(params) not in valid_keys
                    or params.get("queue", "video") not in ("video", "audio")
                    or type(params.get("play", False)) is not bool):
                raise ValueError("Managed Kodi queue required")
            if request["method"] == "Isolde.SaveVideoQueue":
                audio = params.get("queue") == "audio"
                read = (lambda: playback.library_queue(True)) if audio else playback.video_queue
                rows = read()
                if rows != read():
                    raise ValueError("Kodi queue changed during capture")
                result = playlists.save_video_queue(params["name"], rows, audio)
            else:
                audio, rows = playlists.read_saved_queue(params["name"])
                result = playback.restore_library_queue(rows, audio, play=params.get("play", False))
                if audio:
                    result["queue"] = "audio"
                    if params.get("play", False):
                        playback.watch_audio_playlist_start(playlists, params["name"], result["state"])
            return {"jsonrpc": "2.0", "id": request_id, "result": result}
        except Exception:
            return error(-32000, "Kodi could not confirm the queue operation. Review the current queue before retrying.")
    if request["method"]=="Isolde.CreatePlaylist":
        try:
            if playlists is None:raise ValueError("Managed playlists unavailable")
            return {"jsonrpc":"2.0","id":request_id,"result":playlists.create(params)}
        except Exception:
            return error(-32000,"Could not save this Kodi playlist. Check the name, view and profile storage; previous playlists are unchanged.")
    if request["method"] in ("Isolde.SortPlaylist","Isolde.EditPlaylist","Isolde.PreviewPlaylistRule","Isolde.GetPlaylistOrder"):
        try:
            if playlists is None:raise ValueError("Managed playlists unavailable")
            method=request["method"]
            result=(playlists.sort(params) if method=="Isolde.SortPlaylist" else playlists.edit(params) if method=="Isolde.EditPlaylist"
                    else playlists.preview(params,execute) if method=="Isolde.PreviewPlaylistRule" else playlists.members(params))
            return {"jsonrpc":"2.0","id":request_id,"result":result}
        except Exception:
            return error(-32000,"Playlist operation failed. Reload the playlist, check the supported rule/order and storage, then retry. No change was confirmed.")
    if request["method"]=="Isolde.DeletePlaylist":
        try:
            if playlists is None:raise ValueError("Managed playlists unavailable")
            return {"jsonrpc":"2.0","id":request_id,"result":playlists.delete(params)}
        except Exception:
            return error(-32000,"Could not delete this Kodi playlist. Previous playlists are unchanged.")
    if request["method"]=="Isolde.RenamePlaylist":
        try:
            if playlists is None:raise ValueError("Managed playlists unavailable")
            return {"jsonrpc":"2.0","id":request_id,"result":playlists.rename(params)}
        except Exception:
            return error(-32000,"Could not rename this Kodi playlist. Previous playlists are unchanged.")
    if request["method"] in ("Isolde.ReorderPlaylist", "Isolde.AddPlaylistEntry", "Isolde.RemovePlaylistEntry"):
        try:
            if playlists is None:raise ValueError("Managed playlists unavailable")
            method = request["method"]
            result = (playlists.addPlaylistEntry(params, execute) if method == "Isolde.AddPlaylistEntry"
                      else playlists.removePlaylistEntry(params) if method == "Isolde.RemovePlaylistEntry"
                      else playlists.reorderPlaylist(params))
            return {"jsonrpc":"2.0","id":request_id,"result":result}
        except Exception:
            return error(-32000,"Could not update this Kodi playlist. Reload it before retrying.")
    if request["method"] in LIBRARY_NODE_METHODS:
        try:
            if playlists is None:
                raise ValueError("Kodi library nodes are unavailable")
            if request["method"] == "Isolde.CreateLibraryNode":
                if set(params) != {"draft"}:
                    raise ValueError("A library node rule draft is required")
                result = playlists.create_library_node(params["draft"])
                return {"jsonrpc": "2.0", "id": request_id, "result": result}
            nodes = playlists.library_filter_nodes()
            if (request["method"] == "Isolde.GetLibraryNodes" and set(params) == {"start", "end"}
                    and type(params["start"]) is int and type(params["end"]) is int
                    and 0 <= params["start"] <= len(nodes) and 0 < params["end"] - params["start"] <= 50):
                start, end = params["start"], min(params["end"], len(nodes))
                result = {"nodes": [dict(row, nodeid=start + index + 1) for index, row in enumerate(nodes[start:end])],
                          "limits": {"start": start, "end": end, "total": len(nodes)}}
            elif request["method"] == "Isolde.GetLibraryNodeItems" and any(
                    row["nodeName"] == params.get("name") and row["kind"] == params.get("kind") for row in nodes):
                result = read_playlist(request["method"], params, execute,
                                       library_node="library://video/" + params["name"], playlists=playlists)
            else:
                raise ValueError("Choose a known Kodi library filter node")
            return {"jsonrpc": "2.0", "id": request_id, "result": result}
        except Exception:
            return error(-32000, "Kodi filter node unavailable. Refresh the library nodes and retry.")
    if request["method"] in ("Isolde.GetPlaylists", "Isolde.GetPlaylistItems"):
        try:
            return {"jsonrpc":"2.0","id":request_id,"result":read_playlist(request["method"],params,execute,playlists=playlists)}
        except Exception:
            return error(-32000,"Kodi playlist unavailable. Choose a video library playlist of the selected kind, with at most 128 saved playlists; refresh to retry.")
    if request["method"] in ("Isolde.GetArtwork", "Isolde.SetPoster"):
        try:
            if artwork is None:
                raise ValueError("Artwork unavailable")
            return {"jsonrpc": "2.0", "id": request_id, "result": artwork.set_poster(params) if request["method"] == "Isolde.SetPoster" else artwork.get(params)}
        except Exception:
            return error(-32000, "Local Kodi artwork unavailable")
    if request["method"] in ("VideoLibrary.GetMovieDetails", "VideoLibrary.GetTVShowDetails", "VideoLibrary.GetEpisodeDetails"):
        identity = "movieid" if request["method"] == "VideoLibrary.GetMovieDetails" else ("tvshowid" if request["method"] == "VideoLibrary.GetTVShowDetails" else "episodeid")
        allowed_properties = MOVIE_DETAIL_PROPERTIES if identity == "movieid" else (TVSHOW_DETAIL_PROPERTIES if identity == "tvshowid" else EPISODE_DETAIL_PROPERTIES)
        if (set(params) != {identity, "properties"} or type(params.get(identity)) is not int or params[identity] < 1
            or not isinstance(params.get("properties"), list) or not params["properties"]
            or len(params["properties"]) > len(allowed_properties)
            or any(not isinstance(value, str) or value not in allowed_properties for value in params["properties"])):
            return error(-32602, "Library details require a valid ID and supported properties")
    if request["method"] in METADATA_WRITE_IDENTITIES:
        identity = METADATA_WRITE_IDENTITIES[request["method"]]
        if (set(params) != {identity, "details"} or type(params.get(identity)) is not int
            or params[identity] < 1 or not isinstance(params.get("details"), dict)):
            return error(-32602, "Library metadata edit requires a valid ID and details object")
        for field, value in params["details"].items():
            if field not in METADATA_FIELDS_BY_IDENTITY[identity]:
                return error(-32602, "Unsupported metadata field")
            if field == "playcount" and (identity == "tvshowid" or type(value) is not int or value not in (0, 1)):
                return error(-32602, "Playcount must be 0 or 1")
            if field != "playcount" and (not isinstance(value, str) or not value or len(value) > 1024):
                return error(-32602, "Metadata field must be a non-empty string up to 1024 characters")
        details = dict(params["details"])
        if not details:
            return error(-32602, "At least one metadata field is required")
        if "genre" in details:
            details["genre"] = [details["genre"]]
        try:
            if "year" in details:
                details["year"] = int(details["year"])
                if not 0 <= details["year"] <= 9999:
                    raise ValueError("invalid year")
            if "rating" in details:
                details["rating"] = float(details["rating"])
                if not 0 <= details["rating"] <= 10:
                    raise ValueError("invalid rating")
        except ValueError:
            return error(-32602, "Invalid metadata year or rating")
        # Translate Isolde's bounded edit object into Kodi's top-level RPC fields.
        try:
            reply = json.loads(execute(json.dumps({"jsonrpc": "2.0", "id": request_id,
                                                  "method": request["method"],
                                                  "params": {identity: params[identity], **details}})))
        except Exception:
            return error(-32603, "Kodi could not process the edit")
        if reply.get("result") != "OK":
            return error(-32000, "Kodi did not confirm the edit")
        if identity == "tvshowid":
            try:
                check = json.loads(execute(json.dumps({
                    "jsonrpc": "2.0", "id": request_id, "method": "VideoLibrary.GetTVShowDetails",
                    "params": {"tvshowid": params[identity], "properties": list(details)},
                })))
                observed = check["result"]["tvshowdetails"]
                if not isinstance(observed, dict) or any(observed.get(key) != value for key, value in details.items()):
                    raise ValueError("Kodi retained a different value")
            except Exception:
                return error(-32000, "Kodi could not confirm the saved show metadata")
        return {"jsonrpc": "2.0", "id": request_id, "result": {"ok": True}}
    if request["method"] == "Player.GetItem":
        if (set(params) != {"playerid", "properties"} or type(params.get("playerid")) is not int
            or params["playerid"] not in (0, 1) or not isinstance(params.get("properties"), list) or params["properties"]):
            return error(-32602, "Player identity requires an audio/video player and no extra properties")
    if request["method"] in playback_methods:
        try:
            if playback is None:
                raise ValueError("Managed playback unavailable")
            return {"jsonrpc": "2.0", "id": request_id, "result": playback.handle(request["method"], params)}
        except Exception:
            return error(-32000, "Playback unavailable or rejected; check local media access and player state")
    if request["method"] == "Isolde.QuitIfIdle":
        if params:
            return error(-32602, "Quit accepts no parameters")
        try:
            def query(method, parameters):
                reply = json.loads(execute(json.dumps({"jsonrpc": "2.0", "id": request_id,
                                                      "method": method, "params": parameters})))
                if "error" in reply:
                    raise ValueError("Unavailable")
                return reply["result"]
            players = query("Player.GetActivePlayers", {})
            scans = query("XBMC.GetInfoBooleans", {"booleans": ["Library.IsScanningVideo", "Library.IsScanningMusic"]})
            if not isinstance(players, list) or not isinstance(scans, dict):
                raise ValueError("Invalid status")
            if any(type(scans.get(key)) is not bool for key in ("Library.IsScanningVideo", "Library.IsScanningMusic")):
                raise ValueError("Invalid status")
            if players or any(scans.values()):
                return error(-32000, "Stop playback and wait for library scans before switching modes")
            return {"jsonrpc": "2.0", "id": request_id, "result": query("Application.Quit", {})}
        except Exception:
            return error(-32603, "Cannot confirm Kodi is idle; mode was not changed")
    if request["method"] == "PVR.GetChannels":
        if set(params) - {"channelgroupid", "properties", "limits"} or params.get("channelgroupid") != "alltv":
            return error(-32602, "Choose the configured Kodi TV channel group")
        fields = params.get("properties", [])
        allowed = {"channelnumber", "broadcastnow", "broadcastnext", "locked", "hidden", "clientid", "uniqueid"}
        if not isinstance(fields, list) or len(fields) > len(allowed) or any(not isinstance(field, str) or field not in allowed for field in fields):
            return error(-32602, "Unsupported TV guide fields")
        limits = params.get("limits", {"start":0,"end":50})
        if (not isinstance(limits, dict) or set(limits) != {"start","end"} or type(limits["start"]) is not int
            or type(limits["end"]) is not int or not 0 <= limits["start"] <= 10000000 or not 0 < limits["end"]-limits["start"] <= 50):
            return error(-32602, "TV guide requests require pages of 1 to 50 channels")
        params = dict(params, limits=limits)
    elif request["method"] == "PVR.GetBroadcasts":
        allowed={"title","starttime","endtime"}
        fields=params.get("properties",[]); limits=params.get("limits",{"start":0,"end":50})
        if (set(params)-{"channelid","properties","limits"} or type(params.get("channelid")) is not int or not 1<=params["channelid"]<=2147483647
                or not isinstance(fields,list) or len(fields)>len(allowed) or any(not isinstance(f,str) or f not in allowed for f in fields)
                or not isinstance(limits,dict) or set(limits)!={"start","end"} or type(limits["start"]) is not int or type(limits["end"]) is not int
                or not 0<=limits["start"]<=100000 or not 0<limits["end"]-limits["start"]<=50):
            return error(-32602,"Choose a configured PVR channel and pages of at most 50 broadcast listings")
        params=dict(params,limits=limits)
    elif request["method"] == "VideoLibrary.GetMovieSets":
        fields, limits, sort = params.get("properties", []), params.get("limits"), params.get("sort", {})
        if (set(params) - {"properties", "limits", "sort"}
                or not isinstance(fields, list) or len(fields) > 2 or any(field not in ("title", "plot") for field in fields)
                or not isinstance(limits, dict) or set(limits) != {"start", "end"}
                or type(limits["start"]) is not int or type(limits["end"]) is not int
                or not 0 <= limits["start"] <= 100000 or not 1 <= limits["end"] - limits["start"] <= 50
                or not isinstance(sort, dict) or set(sort) - {"method", "order", "ignorearticle"}
                or sort.get("method", "title") not in ("title", "label")
                or sort.get("order", "ascending") not in ("ascending", "descending")
                or type(sort.get("ignorearticle", False)) is not bool):
            return error(-32602, "Choose a bounded Kodi movie set page")
    elif request["method"] in ("AudioLibrary.GetAlbums", "AudioLibrary.GetSongs", "AudioLibrary.GetArtists",
                               "AudioLibrary.GetGenres", "VideoLibrary.GetMusicVideos"):
        allowed = {
            "AudioLibrary.GetAlbums": {"title", "artist", "year", "art"},
            "AudioLibrary.GetSongs": {"title", "artist", "album", "albumid", "track", "duration", "art"},
            "AudioLibrary.GetArtists": set(),
            "AudioLibrary.GetGenres": set(),
            "VideoLibrary.GetMusicVideos": {"title", "year", "plot", "runtime", "playcount", "art", "uniqueid"},
        }[request["method"]]
        if set(params) - {"properties", "limits", "sort", "filter"}:
            return error(-32602, "Unsupported music query")
        fields = params.get("properties", [])
        if not isinstance(fields, list) or len(fields) > len(allowed) or any(not isinstance(field, str) or field not in allowed for field in fields):
            return error(-32602, "Unsupported music fields")
        rule = params.get("filter")
        if "filter" in params:
            if request["method"] != "AudioLibrary.GetSongs" or not isinstance(rule, dict) or len(rule) != 1:
                return error(-32602, "Choose one Kodi album, artist or genre")
            key, value = next(iter(rule.items()))
            if key not in {"albumid", "artistid", "genreid"} or type(value) is not int or not 1 <= value <= 2147483647:
                return error(-32602, "Choose a valid Kodi music identity")
        limits = params.get("limits", {"start": 0, "end": 50})
        if (not isinstance(limits, dict) or set(limits) != {"start", "end"}
            or type(limits["start"]) is not int or type(limits["end"]) is not int
            or not 0 <= limits["start"] <= 10000000 or not 0 < limits["end"]-limits["start"] <= 50):
            return error(-32602, "Music requests require pages of 1 to 50 items")
        order = params.get("sort", {})
        supported_sorts = {
            "AudioLibrary.GetArtists": ("label",),
            "AudioLibrary.GetGenres": ("label",),
            "AudioLibrary.GetSongs": ("title", "track"),
        }.get(request["method"], ("title",))
        if not isinstance(order, dict) or set(order) - {"method", "order", "ignorearticle"} or order.get("method", supported_sorts[0]) not in supported_sorts or order.get("order", "ascending") != "ascending" or ("ignorearticle" in order and type(order["ignorearticle"]) is not bool):
            return error(-32602, "Unsupported music order")
        params = dict(params, limits=limits)
    elif request["method"] in ("VideoLibrary.Scan","AudioLibrary.Scan"):
        if params:
            return error(-32602, "Scan uses only this profile's configured sources")
        if request["method"] == "AudioLibrary.Scan":
            try:
                if sources is None:raise ValueError("Managed music sources unavailable")
                return {"jsonrpc":"2.0","id":request_id,"result":sources.handle('Isolde.ScanMusic',{})}
            except Exception:
                return error(-32000,"Music scan unavailable. Check configured folders, stop playback and retry.")
        params = {"showdialogs": False}
    elif request["method"] == "VideoLibrary.Clean":
        if params:
            return error(-32602, "Clean uses only this profile's configured sources")
        params = {"showdialogs": False}
    elif request["method"] == "XBMC.GetInfoBooleans":
        if params not in ({"booleans": ["Library.IsScanningVideo"]},{"booleans": ["Library.IsScanningMusic"]}):
            return error(-32602, "Only video scan status is available")
    elif request["method"].startswith("VideoLibrary.") and request["method"] not in (
    "VideoLibrary.GetMovieDetails", "VideoLibrary.GetTVShowDetails", "VideoLibrary.GetEpisodeDetails",
        "VideoLibrary.SetMovieDetails", "VideoLibrary.SetEpisodeDetails"):
        params = dict(params)
        for key in ("tvshowid", "season"):
            if key in params and (type(params[key]) is not int or params[key] < (0 if key == "season" else 1)):
                return error(-32602, "Invalid show or season identity")
        if request["method"] == "VideoLibrary.GetSeasons" and "tvshowid" not in params:
            return error(-32602, "A show is required for seasons")
        native_filter = params.get("filter")
        movie_set = (request["method"] == "VideoLibrary.GetMovies" and isinstance(native_filter, dict)
                     and set(native_filter) == {"setid"})
        if movie_set and (type(native_filter["setid"]) is not int or not 1 <= native_filter["setid"] <= 2147483647):
            return error(-32602, "Choose a valid Kodi movie set")
        if "filter" in params and not movie_set:
            rule = params["filter"]
            if not isinstance(rule, dict) or set(rule) != {"field", "operator", "value"}:
                return error(-32602, "Only local title, tag, genre, progress and viewing-date filters are supported")
            valid = ((rule["field"], rule["operator"]) in (("title", "contains"), ("tag", "is"), ("genre", "is"), ("inprogress", "true"), ("lastplayed", "after")))
            if not valid or not isinstance(rule["value"], str) or len(rule["value"]) > 160:
                return error(-32602, "Invalid local library filter")
            if rule["field"] == "lastplayed":
                import datetime
                try:
                    if datetime.date.fromisoformat(rule["value"]).isoformat() != rule["value"]:
                        raise ValueError("Noncanonical date")
                except ValueError:
                    return error(-32602, "Viewing history requires an ISO calendar date")
            if request["method"] == "VideoLibrary.GetSeasons" or (request["method"] == "VideoLibrary.GetTVShows" and rule["field"] != "title"):
                return error(-32602, "This filter is not supported for this view")
        # Combine only typed private browse fields with the already validated Kodi rule.
        watched_only = params.pop("watchedOnly", False)
        unwatched_only = params.pop("unwatchedOnly", False)
        facets = params.pop("facetfilters", {})
        if movie_set and (watched_only or unwatched_only or facets):
            return error(-32602, "Movie set identity cannot be combined with another filter")
        if (type(watched_only) is not bool or type(unwatched_only) is not bool or (watched_only and unwatched_only)
                or ((watched_only or unwatched_only) and request["method"] not in
                    ("VideoLibrary.GetMovies", "VideoLibrary.GetEpisodes"))):
            return error(-32602, "Watched filter is not supported for this view")
        if (unwatched_only and request["method"] == "VideoLibrary.GetEpisodes"
                and ("tvshowid" not in params or "season" not in params)):
            return error(-32602, "Next unwatched episode requires a show and season")
        if not isinstance(facets, dict) or (facets and request["method"] != "VideoLibrary.GetMovies"):
            return error(-32602, "Facets are not supported for this view")
        rules = [params["filter"]] if "filter" in params else []
        if watched_only:
            rules.append({"field": "playcount", "operator": "greaterthan", "value": "0"})
        if unwatched_only:
            rules.append({"field": "playcount", "operator": "is", "value": "0"})
        for field, value in facets.items():
            if (field not in {"genre", "actor", "director", "studio", "year"}
                    or not isinstance(value, str) or not value.strip() or len(value) > 160
                    or (field == "year" and (not value.isascii() or not value.isdecimal() or len(value) != 4))):
                return error(-32602, "Invalid movie facet")
            rules.append({"field": field, "operator": "is", "value": value})
        if rules:
            params["filter"] = rules[0] if len(rules) == 1 else {"and": rules}
        limits = params.get("limits", {"start": 0, "end": 50})
        if (not isinstance(limits, dict) or type(limits.get("start", 0)) is not int
            or type(limits.get("end")) is not int or limits.get("start", 0) < 0
            or not 0 < limits["end"] - limits.get("start", 0) <= 100):
            return error(-32602, "Library requests must use pages of 1 to 100 items")
        params["limits"] = limits
    try:
        return json.loads(execute(json.dumps({"jsonrpc": "2.0", "id": request_id,
                                            "method": request["method"], "params": params})))
    except Exception:
        # Do not leak Kodi paths, addon details, or exception contents.
        return error(-32603, "Kodi could not process the request")


class LocalBridge:
    def __init__(self, directory, execute, playback=None, artwork=None, playlists=None, sources=None):
        self.directory = Path(directory)
        self.execute = execute
        self.playback = playback
        self.artwork = artwork
        self.playlists = playlists
        self.sources = sources
        self.listener = None
        self.socket_path = self.directory / "rpc.sock"
        self.identity = None

    def start(self):
        # Socket resides inside the already isolated Kodi home, with a short
        # filename so Linux's UNIX socket pathname limit is not exceeded.
        if self.directory.is_symlink():
            raise RuntimeError("Bridge directory must not be a symlink")
        self.directory.mkdir(mode=0o700, parents=True, exist_ok=True)
        if self.directory.stat().st_uid != os.getuid():
            raise RuntimeError("Bridge directory has a different owner")
        os.chmod(self.directory, 0o700)
        if self.socket_path.exists() or self.socket_path.is_symlink():
            existing = self.socket_path.lstat()
            if not stat.S_ISSOCK(existing.st_mode) or existing.st_uid != os.getuid():
                raise RuntimeError("Refusing to replace an unrelated bridge path")
            with socket.socket(socket.AF_UNIX) as probe:
                try:
                    probe.connect(str(self.socket_path))
                except ConnectionRefusedError:
                    self.socket_path.unlink()
                else:
                    raise RuntimeError("A bridge is already running")
        self.listener = socket.socket(socket.AF_UNIX)
        self.listener.bind(str(self.socket_path))
        os.chmod(self.socket_path, 0o600)
        self.identity = self.socket_path.stat().st_ino
        self.listener.listen(4)
        self.listener.settimeout(0.25)

    def poll(self):
        try:
            client, _ = self.listener.accept()
        except socket.timeout:
            return
        with client:
            client.settimeout(1)
            _, uid, _ = struct.unpack("3i", client.getsockopt(socket.SOL_SOCKET, socket.SO_PEERCRED, 12))
            if uid != os.getuid():
                return
            try:
                raw = b""
                while b"\n" not in raw and len(raw) <= MAX_REQUEST:
                    part = client.recv(min(4096, MAX_REQUEST + 1 - len(raw)))
                    if not part:
                        return
                    raw += part
                if len(raw) > MAX_REQUEST or not raw.endswith(b"\n"):
                    return
                response = json.dumps(dispatch(raw, self.execute, self.playback, self.artwork, self.playlists, self.sources)).encode() + b"\n"
                if len(response) <= MAX_RESPONSE:
                    client.sendall(response)
            except (OSError, ValueError):
                pass

    def close(self):
        if self.listener:
            self.listener.close()
        if self.identity and self.socket_path.exists() and self.socket_path.lstat().st_ino == self.identity:
            self.socket_path.unlink()
