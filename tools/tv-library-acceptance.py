#!/usr/bin/env python3
"""Opt-in real-Kodi TV acceptance. NEW synthetic profile/media only.

Kodi imports the test library through its native media-settings dialog. No
database edits, user media writes, network control listener or profile copies.
The normal Isolde service is restored even if an assertion fails.
"""
import argparse
import base64
import ctypes
import ctypes.util
import fcntl
import hashlib
import json
import os
from pathlib import Path
import socket
import sqlite3
from datetime import datetime, timedelta, timezone
import signal
import importlib.util
from urllib.parse import unquote
import sys
import struct
import subprocess
import xml.etree.ElementTree as ET
import tempfile
import time
import uuid
import zlib
import re
import runpy
from xml.sax.saxutils import escape
acceptance_executable = None


def config_file(name):
    """Resolve production config from frozen source or the verified installed release."""
    source = Path(__file__).resolve().parents[1] / "config" / name
    if source.is_file():
        return source
    if acceptance_executable is None:
        return source
    return Path(acceptance_executable).resolve().parent / "config" / name


def remote_text(*args, **kwargs):
    """Load the shared keyboard helper only for journeys that actually type text."""
    from guide_features import remote_text as enter_text
    return enter_text(*args, **kwargs)


def run(*args, **kwargs):
    try:
        return subprocess.run(args, check=True, text=True, capture_output=True, **kwargs).stdout
    except subprocess.CalledProcessError as failure:
        print('Fixture command stderr: '+(failure.stderr or '')[-4096:],file=sys.stderr,flush=True)
        raise


def rpc(directory, method, params=None):
    fd = os.open(directory, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
    try:
        with socket.socket(socket.AF_UNIX) as client:
            client.settimeout(5); client.connect(f"/proc/self/fd/{fd}/rpc.sock")
            client.sendall((json.dumps({"jsonrpc": "2.0", "id": 1, "method": method, "params": params or {}}) + "\n").encode())
            raw = b""
            while not raw.endswith(b"\n"):
                part = client.recv(65536)
                if not part or len(raw) + len(part) > 4194304: raise RuntimeError("Invalid bridge response")
                raw += part
            reply = json.loads(raw)
            if "error" in reply: raise RuntimeError(reply["error"])
            return reply["result"]
    finally:
        os.close(fd)


def verify_protected_pvr_groups(directory, channel_id, wait):
    """Exercise native write refusal against the all-channels and IPTV provider groups."""
    provider_name = "Isolde fixture provider"

    def fixture_groups():
        """Wait for both Kodi's aggregate group and the provider's first lineup."""
        groups = rpc(directory, "Isolde.GetPVRGroups")["groups"]
        providers = [group for group in groups if group["name"] == provider_name]
        aggregates = [group for group in groups if group["name"] != provider_name]
        return (providers[0], aggregates[0]) if len(providers) == len(aggregates) == 1 else None

    provider, all_channels = wait(fixture_groups, "Provider and all-channels groups ready", seconds=30)
    observed = {}
    for label, group in (("provider", provider), ("allChannels", all_channels)):
        identity = {"groupid": group["id"], "channelid": channel_id}
        before = rpc(directory, "Isolde.GetChannelMembership", identity)
        assert before["present"] is True and not before["canAdd"] and not before["canRemove"], before
        try:
            rpc(directory, "Isolde.SetChannelMembership", {**identity, "expected": True, "present": False})
        except RuntimeError as error:
            # A connection error or an unsupported method does not prove a refusal.
            detail = error.args[0] if error.args else None
            assert isinstance(detail, dict) and detail.get("code") == -32000, error
        else:
            raise AssertionError(f"Kodi allowed removal from the protected {label} group")
        after = rpc(directory, "Isolde.GetChannelMembership", identity)
        assert after == before, (before, after)
        observed[label] = after
    return observed


def settings_category_index(route):
    """Use the packaged category order so navigation does not enter a neighboring Settings section."""
    defaults = config_file("studio-defaults.json")
    categories = json.loads(defaults.read_text(encoding="utf-8"))["settingsNavigation"]["categories"]
    matches = [index for index, category in enumerate(categories) if category.get("route") == route]
    if len(matches) != 1:
        raise RuntimeError(f"Expected one Settings category for {route}")
    return matches[0]


def tag_fixture_flac(path, title, track=None):
    """Tag a generated song so Kodi can index its identity and optional sort position."""
    data=path.read_bytes()
    if not data.startswith(b'fLaC') or len(data)>4*1024*1024:
        raise RuntimeError('Invalid generated FLAC fixture')
    offset=4;blocks=[]
    while True:
        header=data[offset:offset+4]
        if len(header)!=4:raise RuntimeError('Truncated FLAC metadata')
        length=int.from_bytes(header[1:],'big');offset+=4
        payload=data[offset:offset+length];offset+=length
        if len(payload)!=length:raise RuntimeError('Truncated FLAC metadata block')
        if header[0]&127!=4:blocks.append((header[0]&127,payload))
        if header[0]&128:break
        if len(blocks)>32:raise RuntimeError('Unbounded FLAC metadata')
    vendor=b'Isolde acceptance fixture'
    comments=[('TITLE='+title).encode(),b'ARTIST=Isolde Fixture Artist',b'ALBUM=Isolde Fixture Album']
    if track is not None:
        comments.append(f'TRACKNUMBER={track}'.encode())
    payload=struct.pack('<I',len(vendor))+vendor+struct.pack('<I',len(comments))
    for comment in comments:payload+=struct.pack('<I',len(comment))+comment
    blocks.append((4,payload))
    tagged=b'fLaC'+b''.join(bytes([kind|(128 if index==len(blocks)-1 else 0)])+len(value).to_bytes(3,'big')+value
        for index,(kind,value) in enumerate(blocks))+data[offset:]
    path.write_bytes(tagged)
    # Fail before starting the application if any required embedded field is absent.
    if any(comment not in tagged for comment in comments):raise RuntimeError('Missing fixture tags')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable", type=Path)
    parser.add_argument("--inspect", action="store_true")
    parser.add_argument("--local-search", action="store_true", help="Real Kodi local search under kernel Internet-socket denial")
    parser.add_argument("--pages", action="store_true", help="Create and customize a page through Settings, then exercise its widget against real Kodi")
    parser.add_argument("--playlists", action="store_true", help="Verify saved video playlists against real Kodi in a new synthetic profile")
    parser.add_argument("--playlist-playback", action="store_true", help="Verify playback controls and shelf placement with a preexisting Kodi playlist")
    parser.add_argument("--playlist-shelf", action="store_true", help="Place an existing Kodi playlist on Home")
    parser.add_argument("--history", action="store_true", help="Verify actual Kodi playback updates independent production Recently viewed carousels")
    parser.add_argument("--episode-return", action="store_true", help="Verify the exact episode origin after real Kodi playback")
    parser.add_argument("--movie-art", action="store_true", help="Scrape a named synthetic movie using Kodi's TMDB provider; no supplied metadata/art")
    parser.add_argument("--audio-display", action="store_true", help="Verify the installed playback track, audio delay, speed and picture controls")
    parser.add_argument("--kodi-import", action="store_true", help="Verify installed import, rollback, and Desktop return")
    parser.add_argument("--music-transport", action="store_true", help="Verify Kodi audio queue order and diagnose transport with two private FLAC fixtures")
    parser.add_argument("--guide", action="store_true", help="Configure an isolated real IPTV Simple channel, then import and tune it through the Guide")
    parser.add_argument("--guide-surfaces", action="store_true", help="Also create two local channels through the UI and review compact/overlay/full return")
    parser.add_argument("--guide-lifecycle", action="store_true", help="Extend the real Guide journey with natural transitions, D-pad surfing and actual deleted-file repair")
    parser.add_argument("--guide-features", action="store_true", help="Extend the real Guide journey with native feeds, artwork, portability, templates and calendar controls")
    args = parser.parse_args()
    global acceptance_executable
    acceptance_executable = args.executable
    if args.audio_display:args.movie_art=True
    if args.episode_return:args.history=True
    if args.playlist_playback or args.playlist_shelf:args.playlists=True
    if args.guide_lifecycle:args.guide=args.guide_surfaces=True
    if args.guide_features:args.guide=args.guide_surfaces=True
    if args.guide_surfaces and not args.guide:parser.error("--guide-surfaces requires --guide")
    lock = open("/tmp/isolde-home-components-acceptance.lock", "a"); fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
    profile = str(uuid.uuid4())
    evidence = Path(tempfile.mkdtemp(prefix="isolde-tv-acceptance-"))
    print("Fixture evidence: " + str(evidence) + " - profile " + profile, flush=True)
    media = Path.home() / "Videos/Isolde-Acceptance" / ("Isolde-tv-test-" + profile)
    data = Path(os.environ.get("XDG_DATA_HOME", str(Path.home() / ".local/share")))
    userdata = data / "Isolde/native-profiles" / profile / "kodi/home/.kodi/userdata"
    if media.exists() or userdata.exists(): raise RuntimeError("Fixture must be new")
    media.mkdir(parents=True); userdata.mkdir(parents=True, mode=0o700)
    if args.movie_art or args.music_transport:
        (userdata/'advancedsettings.xml').write_text('<advancedsettings><loglevel hide="true">1</loglevel></advancedsettings>')
    if args.playlists:
        playlists=userdata/"playlists/video";playlists.mkdir(parents=True)
        (playlists/"Fixture episodes.xsp").write_text('<smartplaylist type="episodes"><name>Fixture episodes</name><match>all</match><rule field="tvshow" operator="is"><value>Isolde Television Fixture</value></rule><order direction="ascending">episode</order></smartplaylist>')
    show = media / "Isolde Television Fixture"; show.mkdir()
    clip = show / "Fixture S01E01.ogv"
    if args.movie_art:
        # Two real silent audio tracks exercise selection without making a
        # physical-output claim; twenty minutes permits default Kodi resume.
        command=['gst-launch-1.0','-q','oggmux','name=mux','!','filesink','location='+str(clip),
            'videotestsrc','num-buffers=6000','!','video/x-raw,width=320,height=180,framerate=5/1','!','theoraenc','!','queue','!','mux.']
        for language in ('en', 'fr'):
            command+=['audiotestsrc','wave=silence','num-buffers=9375','samplesperbuffer=1024','!',
                      'audio/x-raw,rate=8000,channels=1','!','taginject',f'tags=language-code={language}',
                      '!','vorbisenc','!','queue','!','mux.']
        run(*command)
    else:
        run("gst-launch-1.0", "-q", "videotestsrc", f"num-buffers={5400 if args.history else 600 if args.pages else 1800}", "!", "video/x-raw,width=320,height=180,framerate=15/1",
            "!", "theoraenc", "!", "oggmux", "!", "filesink", "location=" + str(clip))
    def chunk(name, content):
        return struct.pack(">I", len(content)) + name + content + struct.pack(">I", zlib.crc32(name + content))
    poster = show / "poster.png"
    poster.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 240, 360, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress((b"\x00" + b"\x55\x43\x99" * 240) * 360)) + chunk(b"IEND", b""))
    episodes = []
    fixture_episodes=[(0,1)]+[(1,n) for n in range(1,56)] if args.local_search else [(0,1),(1,1),(1,2)]
    for season, number in fixture_episodes:
        file = show / f"Fixture S{season:02}E{number:02}.ogv"
        if file != clip: os.link(clip,file) if args.local_search else file.write_bytes(clip.read_bytes())
        episodes.append(f"<episodedetails><title>Fixture {season}x{number}</title><showtitle>Isolde Television Fixture</showtitle>"
            f"<season>{season}</season><episode>{number}</episode><runtime>2</runtime><plot>Synthetic TV acceptance, no audio.</plot>"
            f"<filenameandpath>{escape(str(file))}</filenameandpath><path>{escape(str(show))}/</path><file>{file.name}</file>"
            f"<art><thumb>{escape(str(poster))}</thumb></art>"
            + ("<resume><position>20</position><total>120</total></resume>" if season == 1 and number == 2 else "") + "</episodedetails>")
    if args.pages or args.playlists or args.local_search or args.history or args.guide:
        (show/'tvshow.nfo').write_text('<tvshow><title>Isolde Television Fixture</title><plot>Local synthetic television acceptance.</plot>'
                                     + ('<studio>Cartoon Network</studio>' if args.guide else '') + '</tvshow>')
        for (season, number), episode in zip(fixture_episodes, episodes):
            (show/f'Fixture S{season:02}E{number:02}.nfo').write_text(episode)
    if args.playlists:
        member_file=playlists/'Member order.m3u8'
        member_paths=[show/f'Fixture S{season:02}E{number:02}.ogv' for season,number in fixture_episodes]
        for path in member_paths:
            path.with_suffix('.en.srt').write_text('1\n00:00:01,000 --> 00:01:50,000\nIsolde subtitle fixture\n')
        member_records=[f'#EXTINF:120,Fixture member {i+1}\n{path}\n' for i,path in enumerate(member_paths)]
        member_file.write_text('#EXTM3U\n'+''.join(member_records))
        collision_file=playlists/'1.xsp'
        collision_file.write_text('<smartplaylist type="tvshows"><name>Collision fixture</name><match>all</match><order direction="ascending">title</order></smartplaylist>')
        collision_bytes=collision_file.read_bytes()
    imported = media / "import"; imported.mkdir()
    (imported / "videodb.xml").write_text("<videodb><version>1</version><tvshow><title>Isolde Television Fixture</title>"
        f"<plot>Local synthetic television acceptance.</plot><path>{escape(str(show))}/</path><basepath>{escape(str(show))}/</basepath>"
        f"<art><poster>{escape(str(poster))}</poster></art>" + "".join(episodes) + "</tvshow><paths/></videodb>")
    exported_art = imported / "tvshows/Isolde_Television_Fixture"
    exported_art.mkdir(parents=True)
    if args.guide:
        # Native Kodi XML import, not database writes. Supply both the declared
        # local movie and Kodi's export-art companion path (Omega ImportFromXML).
        guide_movie_source=media/'guide-movies';guide_movie_source.mkdir()
        movie=guide_movie_source/'Fixture Movie.ogv';os.link(clip,movie)
        movie.with_suffix('.nfo').write_text('<movie><title>Fixture Movie</title><year>2026</year>'
                                           '<studio>Cartoon Network</studio><runtime>2</runtime></movie>')
        guide_movies=imported/'movies';guide_movies.mkdir();os.link(clip,guide_movies/'Fixture_Movie_2026.avi')
        document=(imported/'videodb.xml').read_text().replace('<tvshow><title>','<tvshow><studio>Cartoon Network</studio><title>',1)
        document=document.replace('<paths/>',f'<movie><title>Fixture Movie</title><year>2026</year><studio>Cartoon Network</studio><runtime>2</runtime><filenameandpath>{escape(str(movie))}</filenameandpath><path>{escape(str(media))}/</path><file>{movie.name}</file><basepath>{escape(str(media))}/</basepath><art><poster>{escape(str(poster))}</poster></art></movie><paths/>')
        (imported/'videodb.xml').write_text(document)
    if args.guide or args.history:
        # Kodi's native import resolves exported episode entries to these
        # export-relative filenames. Supply actual fixture media there rather
        # than relying on an ignored filenameandpath override in the XML.
        for season, number in fixture_episodes:
            os.link(clip,exported_art/f"s{season:02}e{number:02}.avi")
        if args.history:
            assert all((exported_art/f"s{season:02}e{number:02}.avi").is_file() for season,number in ((0,1),(1,1),(1,2)))
            print('History export-relative media fixture validated',flush=True)
    (exported_art / "poster.png").write_bytes(poster.read_bytes())
    (exported_art.parent / "Isolde_Television_Fixture-poster.png").write_bytes(poster.read_bytes())
    (userdata / "keymaps").mkdir()
    (userdata / "keymaps/tv-fixture.xml").write_text("<keymap><global><keyboard><f9>RunScript(special://profile/tv-fixture-import.py)</f9></keyboard></global></keymap>")
    (userdata / "mediasources.xml").write_text('<mediasources><network><location id="0">' + escape(str(imported)) + '/</location></network></mediasources>')
    (userdata / "tv-fixture-import.py").write_text('''import json, time, xbmc, xbmcgui
xbmc.executebuiltin("ActivateWindow(mediasettings)")
xbmc.sleep(700)
for _ in range(4):
    win = xbmcgui.Window(xbmcgui.getCurrentWindowId())
    if "Expert" in xbmc.getInfoLabel("Control.GetLabel(20)"): break
    xbmc.executebuiltin("Action(settingslevelchange)")
    xbmc.sleep(300)
xbmc.executebuiltin("ActivateWindow(home)")
xbmc.sleep(300)
xbmc.executebuiltin("ActivateWindow(mediasettings,videolibrary.import)")
deadline=time.monotonic()+12
control=None
while time.monotonic()<deadline:
    control=next((index for index in range(30,3000) if xbmc.getInfoLabel("Control.GetLabel(%s)" % index).strip().lower()=="import library"),None)
    if control is not None:break
    xbmc.sleep(200)
if control is None:raise RuntimeError("Fixture bootstrap Import library control did not become ready")
xbmc.executebuiltin("SetFocus(%s)" % control)
xbmc.sleep(300)
xbmc.executebuiltin("Action(select)")
deadline=time.monotonic()+12
dialog=0
while time.monotonic()<deadline:
    dialog=xbmcgui.getCurrentWindowDialogId()
    if dialog>0:break
    xbmc.sleep(200)
if dialog<=0:raise RuntimeError("Fixture bootstrap import browser did not open")
browser = xbmcgui.Window(dialog)
xbmc.executebuiltin("SetFocus(450)")
xbmc.executebuiltin("Action(down)")
xbmc.executebuiltin("Action(select)")
xbmc.sleep(500)
selected = xbmc.getInfoLabel("Control.GetLabel(412)")
xbmc.log("ISOLDE fixture import directory: " + selected, xbmc.LOGINFO)
if ''' + repr(str(imported)) + ''' in selected:
    xbmc.executebuiltin("SendClick(%s,413)" % dialog)
    xbmc.sleep(1800)
    response = json.loads(xbmc.executeJSONRPC(json.dumps({"jsonrpc":"2.0", "id":1, "method":"VideoLibrary.GetTVShows"})))
    for show in response.get("result", {}).get("tvshows", []):
        if show.get("label") == "Isolde Television Fixture":
            xbmc.executeJSONRPC(json.dumps({"jsonrpc":"2.0", "id":2, "method":"VideoLibrary.SetTVShowDetails",
                "params":{"tvshowid":show["tvshowid"], "art":{"poster":''' + repr(str(poster)) + '''}}}))
''')
    if args.movie_art or args.music_transport:
        music = media / "music";music.mkdir()
        for number in (1, 2):
            song=music/f'Fixture song {number}.flac'
            # Use standard embedded Vorbis comments through the existing media
            # stack, avoiding format-dependent RIFF INFO interpretation.
            run('gst-launch-1.0','-q','audiotestsrc','wave=silence','num-buffers=469','samplesperbuffer=1024',
                '!','audio/x-raw,rate=8000,channels=1','!','audioconvert','!',
                'flacenc','!','filesink','location='+str(song))
            tag_fixture_flac(song, f'Fixture song {number}', number if args.music_transport else None)
    if args.movie_art:
        # Fresh source setup is performed by Isolde below, never a Kodi import dialog.
        movies = media / "movies"
        folder = movies / "Big Buck Bunny (2008)"; folder.mkdir(parents=True)
        movie_file = folder / "Big Buck Bunny (2008).ogv"
        os.link(clip, movie_file)
        # Kodi can update its bundled provider after first launch. Initialize
        # the updated provider BEFORE importing source settings, otherwise the
        # source keeps the old provider's incomplete artwork configuration.
        provider_setup = '''import xbmc, xbmcaddon, time
deadline=time.monotonic()+45
while True:
    try:
        provider=xbmcaddon.Addon("metadata.themoviedb.org.python")
        if provider.getSetting("fetch_posters") in ("true","false"): break
    except RuntimeError:
        pass  # Kodi registers bundled providers asynchronously on a fresh profile.
    if time.monotonic()>deadline: raise RuntimeError("TMDB provider artwork settings unavailable")
    xbmc.sleep(500)
for setting in ("fetch_posters","fanart","landscape","keyart"):
    if not provider.setSettingBool(setting,True): raise RuntimeError("Cannot configure TMDB "+setting)
provider.setSettingString("language","en-US")
provider.setSettingString("searchlanguage","en-US")
'''
        # Only provider default initialization remains a synthetic fixture setup.
        # It does not add sources, import a database, scan or open Kodi settings.
        (userdata / "tv-fixture-import.py").write_text(provider_setup)
        manifest=Path('/opt/isolde-managed-kodi/manifest.json')
        if not manifest.is_file() or json.loads(manifest.read_text()).get('feature')!='isolde-sources-v1':
            raise RuntimeError('Configure kodi-managed before fresh source acceptance')
    if args.guide:
        if not Path("/usr/share/kodi/addons/pvr.iptvsimple/addon.xml").is_file():
            raise RuntimeError("Run the bounded Configure guide action before this PVR acceptance case")
        playlist=media/"fixture.m3u";epg=media/"fixture.xml"
        group_attribute = ' group-title="Isolde fixture provider"' if args.guide_features else ''
        playlist.write_text('#EXTM3U\n#EXTINF:-1 tvg-id="isolde-pvr-test" tvg-chno="901"'+group_attribute+',Isolde PVR Test\n'+str(clip)+'\n')
        anchor=datetime.now(timezone.utc).replace(minute=0,second=0,microsecond=0)-timedelta(days=1)
        programs=[]
        for i in range(72):
            start=anchor+timedelta(hours=i);end=start+timedelta(hours=1)
            programs.append('<programme channel="isolde-pvr-test" start="'+start.strftime('%Y%m%d%H%M%S +0000')+'" stop="'+end.strftime('%Y%m%d%H%M%S +0000')+'"><title>Isolde PVR Test Pattern '+str(i)+'</title></programme>')
        epg.write_text('<?xml version="1.0" encoding="UTF-8"?><tv><channel id="isolde-pvr-test"><display-name>Isolde PVR Test</display-name></channel>'+''.join(programs)+'</tv>')
        addon=userdata/'addon_data/pvr.iptvsimple';addon.mkdir(parents=True)
        settings={'kodi_addon_instance_name':'Isolde PVR test','kodi_addon_instance_enabled':'true','m3uPathType':'0','m3uPath':str(playlist),'epgPathType':'0','epgPath':str(epg),'m3uCache':'false','epgCache':'false','startNum':'901','epgTimeShift':'0','epgTSOverride':'false'}
        (addon/'instance-settings-1.xml').write_text('<settings version="2">'+''.join('<setting id="'+key+'">'+escape(value)+'</setting>' for key,value in settings.items())+'</settings>')
    hashes = {str(p): hashlib.sha256(p.read_bytes()).hexdigest() for p in media.rglob("*") if p.is_file()}
    config = evidence / "config/Isolde"; config.mkdir(parents=True)
    (config / "profiles.json").write_text(json.dumps({"active": profile, "profiles": [{"id": profile, "name": "TV acceptance"}]}))
    (config / "device-setup.json").write_text('{"version":1,"step":6,"complete":true}')
    if args.playlists:
        layout=config/'profiles'/profile/'home-layout.json'
        layout.parent.mkdir(parents=True)
        layout.write_text(json.dumps(dict(schemaVersion=2,rootPage=dict(name='Home',visible=True,position=0),
            categories=[],components=[],composition=dict(schemaVersion=1,enabled=True,showClock=False,
                grid=dict(columns=8,rows=6,mode='screen'),headerControls=['settings','edit']))))
        if args.playlist_playback:
            # Model a profile where the guest's already-installed Kodi app is enabled.
            (layout.parent/'installed-apps.json').write_text(json.dumps(
                dict(schemaVersion=1,installed=['kodi'],packageStates={'kodi':'installed'},failureReasons={})))
    if args.movie_art or args.kodi_import:
        managed_art=config/'profiles'/profile/'artwork';managed_art.mkdir(parents=True)
        managed_poster=managed_art/(hashlib.sha256(poster.read_bytes()).hexdigest()+'.png')
        managed_poster.write_bytes(poster.read_bytes())
    if args.movie_art or args.kodi_import or args.music_transport:
        # Use ordinary launcher components so these journeys exercise the current Home schema.
        layout=config/'profiles'/profile/'home-layout.json'
        # The managed poster fixture may already have created this private profile directory.
        layout.parent.mkdir(parents=True, exist_ok=True)
        app_ids=['movies','desktop-mode'] if args.movie_art or args.kodi_import else ['movies']
        components=[dict(schemaVersion=1,componentType='launcher',kind='app',id=app_id,appId=app_id,
            size='standard',categoryId='apps',source=dict(schemaVersion=1)) for app_id in app_ids]
        layout.write_text(json.dumps(dict(schemaVersion=2,rootPage=dict(name='Home',visible=True,position=0),
            categories=[dict(id='apps',name='Apps')],components=components,
            composition=dict(schemaVersion=1,enabled=False,headerControls=['settings']))))
    if args.history:
        import copy
        defaults=json.loads(config_file('studio-defaults.json').read_text())
        items=[]
        for identity,y,height,count,capacity in [('history-wide',0,3,5,3),('history-single',3,2,1,1)]:
            item=copy.deepcopy(defaults['componentPresets']['recently-viewed'])
            item.update(schemaVersion=1,id=identity,name=identity,placement=dict(x=0,y=y,width=8,height=height),
                source=dict(schemaVersion=1,provider='kodi',kind='recently-viewed',libraryKind='history',libraryView='watched',libraryValue=''))
            item['presentation'].update(libraryLimit=count,libraryColumns=capacity,libraryChrome=False)
            items.append(item)
        document=dict(schemaVersion=2,rootPage=dict(name='Home',visible=True,position=0),categories=[],components=items,
            composition=dict(schemaVersion=1,enabled=True,grid=dict(columns=8,rows=6,mode='screen'),headerControls=['settings'],showClock=False,navigation=[dict(id='home',name='Home')],initialTab='home'))
        history_layout=config/'profiles'/profile/'home-layout.json';history_layout.parent.mkdir(parents=True)
        history_layout.write_text(json.dumps(document));history_bytes=history_layout.read_bytes()
    if args.guide:
        guide_profile=config/'profiles'/profile;guide_profile.mkdir(parents=True)
        guide_entry=dict(schemaVersion=1,componentType='launcher',kind='action',id='guide-entry',
            name='TV Guide',symbol='TV',size='standard',categoryId='apps',
            actions=[dict(schemaVersion=1,type='open-guide')],source=dict(schemaVersion=1,provider='isolde',kind='guide'))
        guide_home=dict(schemaVersion=2,categories=[dict(id='apps',name='Apps')],components=[guide_entry])
        if args.guide_surfaces:
            defaults=json.loads(config_file('studio-defaults.json').read_text())
            widget=defaults['componentPresets']['tv-guide']
            widget.update(schemaVersion=1,id='guide-widget',categoryId='apps',
                          placement={'x':0,'y':1,'width':6,'height':4},
                          source=dict(schemaVersion=1,provider='kodi',kind='guide',
                                      libraryKind='channels',libraryView='all',libraryValue=''))
            widget['presentation']['libraryLimit']=3
            guide_entry['placement']={'x':0,'y':0,'width':2,'height':1}
            guide_home['components'].append(widget)
            grid=dict(defaults['defaultGrid']);grid.update(columns=8,rows=6,mode='screen')
            guide_home['composition']={'schemaVersion':1,'enabled':True,'showClock':False,'grid':grid}
        (guide_profile/'home-layout.json').write_text(json.dumps(guide_home))
    (config / "MediaAccess.conf").write_text(f"[profiles]\n{profile}\\kodi\\folders={str(movies)+', '+str(music) if args.movie_art else media}\n")
    unknown = evidence / "config/Unknown Organization"; unknown.mkdir()
    (unknown / "Isolde.conf").write_text("[sources]\nautomaticSourcesEnabled=false\n")
    env = dict(os.environ)
    for line in run("systemctl", "--user", "show-environment").splitlines():
        key, _, value = line.partition("=")
        if key in {"DISPLAY", "XAUTHORITY", "XDG_RUNTIME_DIR", "DBUS_SESSION_BUS_ADDRESS"}: env[key] = value
    env.update(XDG_CONFIG_HOME=str(evidence / "config"), XDG_CACHE_HOME=str(evidence / "cache"), QT_QPA_PLATFORM="xcb")
    if args.playlists:
        # Preserve the platform's receipt of button events in case pointer parity fails.
        env['QT_LOGGING_RULES'] = (env.get('QT_LOGGING_RULES', '')+'\nqt.qpa.input.events.debug=true').strip()
    os.environ.update({k: env[k] for k in ("DISPLAY", "XAUTHORITY") if k in env})
    x11 = ctypes.CDLL(ctypes.util.find_library("X11"))
    x11.XOpenDisplay.argtypes = [ctypes.c_char_p]; x11.XOpenDisplay.restype = ctypes.c_void_p
    x11.XStringToKeysym.argtypes = [ctypes.c_char_p]; x11.XStringToKeysym.restype = ctypes.c_ulong
    x11.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]; x11.XKeysymToKeycode.restype = ctypes.c_uint
    x11.XFlush.argtypes = [ctypes.c_void_p]; x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
    x11.XSetInputFocus.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_ulong]
    x11.XGetInputFocus.argtypes = [ctypes.c_void_p, ctypes.POINTER(ctypes.c_ulong), ctypes.POINTER(ctypes.c_int)]
    x11.XDefaultRootWindow.argtypes = [ctypes.c_void_p]
    x11.XDefaultRootWindow.restype = ctypes.c_ulong
    x11.XTranslateCoordinates.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_ulong,
        ctypes.c_int, ctypes.c_int, ctypes.POINTER(ctypes.c_int), ctypes.POINTER(ctypes.c_int),
        ctypes.POINTER(ctypes.c_ulong)]
    class KeyEvent(ctypes.Structure):
        _fields_ = [("type", ctypes.c_int), ("serial", ctypes.c_ulong), ("send_event", ctypes.c_int), ("display", ctypes.c_void_p),
                    ("window", ctypes.c_ulong), ("root", ctypes.c_ulong), ("subwindow", ctypes.c_ulong), ("time", ctypes.c_ulong),
                    ("x", ctypes.c_int), ("y", ctypes.c_int), ("x_root", ctypes.c_int), ("y_root", ctypes.c_int),
                    ("state", ctypes.c_uint), ("keycode", ctypes.c_uint), ("same_screen", ctypes.c_int)]
    class Event(ctypes.Union): _fields_ = [("key", KeyEvent), ("padding", ctypes.c_long * 24)]
    x11.XSendEvent.argtypes = [ctypes.c_void_p, ctypes.c_ulong, ctypes.c_int, ctypes.c_long, ctypes.POINTER(Event)]
    display = x11.XOpenDisplay(env["DISPLAY"].encode())
    if not display: raise RuntimeError("No X11 display")
    errors = []
    error_type = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p)
    error_handler = error_type(lambda _display, _event: errors.append(True) or 0)
    x11.XSetErrorHandler.argtypes = [error_type]; x11.XSetErrorHandler(error_handler)
    x11.XSync.argtypes = [ctypes.c_void_p, ctypes.c_int]
    def interrupted(*_): raise KeyboardInterrupt()
    signal.signal(signal.SIGTERM, interrupted)
    def key(window, name, delay=0.6, modifiers=0):
        if window == "kodi":
            window = next(r[0] for r in windows() if "Kodi" in r[-1])
        code = x11.XKeysymToKeycode(display, x11.XStringToKeysym(name.encode()))
        for kind, mask in ((2, 1), (3, 2)):
            event = Event(); event.key = KeyEvent(type=kind, send_event=1, display=display, window=int(window, 16), keycode=code, state=modifiers, same_screen=1)
            x11.XSendEvent(display, int(window, 16), 1, mask, ctypes.byref(event))
        x11.XSync(display, 0)
        if errors: errors.clear(); raise RuntimeError("Test window changed during input; retry acceptance")
        time.sleep(delay)
    def focused_remote_key(window, name):
        """Send a compositor-level key only after this owned window actually gains focus."""
        def has_focus():
            active=run('xprop','-root','_NET_ACTIVE_WINDOW',env=env,timeout=5).strip().split()[-1]
            return int(active,16)==int(window,16)
        wait(has_focus,'Remote focus reached the owned fixture window',seconds=6)
        xtst=ctypes.CDLL(ctypes.util.find_library('Xtst') or 'libXtst.so.6')
        xtst.XTestFakeKeyEvent.argtypes=[ctypes.c_void_p,ctypes.c_uint,ctypes.c_int,ctypes.c_ulong]
        code=x11.XKeysymToKeycode(display,x11.XStringToKeysym(name.encode()))
        if not code or not xtst.XTestFakeKeyEvent(display,code,1,0) or not xtst.XTestFakeKeyEvent(display,code,0,0):
            raise RuntimeError('Could not deliver remote key '+name)
        x11.XSync(display,0)
        time.sleep(.4)
    def wait(predicate, label, seconds=35):
        deadline = time.monotonic() + seconds
        while time.monotonic() < deadline:
            try:
                value = predicate()
                if value: print(label, flush=True); return value
            except (OSError, RuntimeError, KeyError, ValueError): pass
            if process.poll() is not None: raise RuntimeError("Shell exited; " + str(evidence))
            time.sleep(0.2)
        raise RuntimeError(label + " timed out; " + str(evidence))
    def windows():
        result = subprocess.run(["wmctrl", "-lp"], env=env, text=True, capture_output=True, timeout=5)
        # XWayland may exist before the compositor publishes its client list.
        # Retain diagnostics and let the existing bounded ready-wait observe it.
        if result.returncode:
            (evidence/"window-discovery.json").write_text(json.dumps({"exit":result.returncode,"error":result.stderr[:2048]}))
            return []
        return [line.split(None, 4) for line in result.stdout.splitlines() if len(line.split(None, 4)) >= 5]
    acknowledged_guide_phases = []
    def guide_capture(phase):
        """Wait for the runner to capture the fixture's current rendered state."""
        print(phase.upper()+"_READY "+str(evidence),flush=True)
        wait(lambda:(evidence/(phase+"-captured")).exists(),phase+" reviewed input/capture acknowledged",seconds=110)
        acknowledged_guide_phases.append(phase)
    active = subprocess.run(["systemctl", "--user", "is-active", "--quiet", "isolde.service"]).returncode == 0
    process = None
    soak_ready = False
    try:
        if active: run("systemctl", "--user", "stop", "isolde.service")
        with (evidence / "shell.log").open("w") as log:
            command=[str(args.executable.resolve())] + ([] if args.pages else ["--windowed"]) + ["--launch-app=shows"]
            offline=None
            if args.local_search:
                spec=importlib.util.spec_from_file_location('local_search_offline',Path(__file__).with_name('guide-soak-acceptance.py'))
                offline=importlib.util.module_from_spec(spec);spec.loader.exec_module(offline)
                probe=offline.SOCKET_PROBE.replace("'--windowed'","'--windowed','--launch-app=shows'")
                command=[sys.executable,'-c',probe,str(evidence),str(args.executable.resolve())]
            process = subprocess.Popen(command, env=env, stdout=log, stderr=log,preexec_fn=offline.install_socket_filter if offline else None)
            shell = wait(lambda: next((r[0] for r in windows() if r[2] == str(process.pid)), None), "Shell ready")
            kodi = wait(lambda: next((r[0] for r in windows() if "Kodi" in r[-1]), None), "Kodi ready")
            directory = userdata / "isolde"
            wait(lambda: rpc(directory, "JSONRPC.Version"), "Private bridge ready")
            if args.movie_art:
                startup_log=userdata.parent/'temp/kodi.log'
                if startup_log.is_file():
                    print('NATIVE_STARTUP_TRACE\n'+'\n'.join(line for line in startup_log.read_text(errors='replace').splitlines() if 'ISOLDE native' in line)[-16000:],flush=True)
            time.sleep(6)  # Finish startup-window replacement and managed minimization.
            kodi = next(r[0] for r in windows() if "Kodi" in r[-1])
            if not (args.pages or args.movie_art or args.playlists or args.local_search or args.music_transport or args.kodi_import):
                run("wmctrl", "-i", "-a", kodi, env=env)
                x11.XSetInputFocus(display, int(kodi, 16), 2, 0); x11.XSync(display, 0)
            time.sleep(1)
            if args.kodi_import:
                run('wmctrl','-i','-a',shell,env=env)
                def import_capture(phase):
                    run('wmctrl','-i','-a',shell,env=env)
                    if phase in ('importapplied','importrollback','exportsaved','exportmalformed','exportrestored'):
                        def native_backend_hidden():
                            """Wait for Isolde's managed Kodi restart to finish hiding its X11 window."""
                            kodi_windows = [row[0] for row in windows() if row[-1] == 'Kodi']
                            return bool(kodi_windows) and all(
                                '_NET_WM_STATE_HIDDEN' in run('xprop','-id',identity,'_NET_WM_STATE',env=env,timeout=5)
                                for identity in kodi_windows)

                        wait(native_backend_hidden, 'Managed Kodi returned to the background', seconds=15)
                    run('wmctrl','-i','-a',shell,env=env)
                    wait(lambda:int(run('xprop','-root','_NET_ACTIVE_WINDOW',env=env,timeout=5).split()[-1],16)==int(shell,16),
                         'Isolde import window has focus',seconds=5)
                    guide_capture(phase)
                def source_press(name,count=1):
                    for _ in range(count):
                        key(shell,name,.08)
                    time.sleep(.3)
                # Exercise the installed importer against the guest's existing
                # desktop Kodi, read-only at the source. All writes remain in
                # this disposable Isolde profile and its verified snapshots.
                import_helper=Path(args.executable).resolve().parent.parent/'share/isolde/kodi-import.py'
                import_spec=importlib.util.spec_from_file_location('installed_import_inventory',import_helper)
                import_support=importlib.util.module_from_spec(import_spec);import_spec.loader.exec_module(import_support)
                desktop=Path.home()/'.kodi'
                desktop_before=import_support.inventory(desktop)
                source=dict(name='Prior source',path=str(media)+'/',category='video',content='',
                    scraper='',recursive=True,folderNames=False,noUpdate=False,exclude=False,remove=False)
                draft=rpc(directory,'Isolde.PreviewSource',{'source':source})
                assert rpc(directory,'Isolde.ApplySource',{'source':source,'revision':draft['revision']})['applied']
                prior_sources=(userdata/'sources.xml').read_bytes()
                receipt=config/'kodi-import-backups'/profile/'receipt.json'
                source_press('Home');source_press('Up',20);source_press('Left',10);source_press('Return')
                source_press('Up',20);source_press('Down',settings_category_index('media'));source_press('Return')
                source_press('Up',30);source_press('Down',8);source_press('Return')
                import_capture('importentry')
                source_press('Down',2);source_press('Return');time.sleep(2)
                wait(lambda:rpc(directory,'JSONRPC.Version'),'Kodi returned after read-only preview',seconds=20)
                source_press('Down',8);import_capture('importpreview')
                assert not receipt.exists(),'Preview created an import snapshot or changed profile state'
                source_press('Up',30);source_press('Return')
                wait(lambda:rpc(directory,'JSONRPC.Version'),'Kodi returned after read-only scan',seconds=20)
                time.sleep(2)
                run('wmctrl','-i','-a',shell,env=env)
                source_press('Up',16);source_press('Down')
                import_capture('importbackupselected')
                source_press('Return')
                try:
                    deadline=time.monotonic()+90
                    while not receipt.is_file() and time.monotonic()<deadline:
                        # The managed Kodi shutdown is asynchronous. A later
                        # Backup confirmation is an explicit retry, never an auto-start.
                        time.sleep(2)
                        source_press('Up',30);source_press('Down')
                        source_press('Return')
                    assert receipt.is_file(),'Installed importer created a verified snapshot'
                except (AssertionError,RuntimeError):
                    import_capture('importbackupfailed')
                    raise
                snapshot=json.loads(receipt.read_text())
                assert snapshot['profile']==profile and snapshot['sourceEntries']==desktop_before and not snapshot['imported']
                source_press('Down',2);source_press('Return');import_capture('importready')
                assert json.loads(receipt.read_text())['imported'] is False,'First Confirm imported before explicit consent'
                source_press('Return')
                wait(lambda:json.loads(receipt.read_text()).get('imported') is True,'Installed import confirmed',seconds=90)
                assert import_support.inventory(desktop)==desktop_before,'Import changed desktop Kodi'
                wait(lambda:rpc(directory,'JSONRPC.Version'),'Imported Kodi restarted',seconds=20)
                run('wmctrl','-i','-a',shell,env=env)
                import_capture('importapplied')
                source_press('Up',20);source_press('Down',4);source_press('Return')
                assert json.loads(receipt.read_text())['imported'] is True,'Rollback applied before confirmation'
                source_press('Return')
                wait(lambda:json.loads(receipt.read_text()).get('imported') is False,'Installed rollback confirmed',seconds=90)
                wait(lambda:(userdata/'sources.xml').read_bytes()==prior_sources,'Rollback restored the original private sources')
                assert import_support.inventory(desktop)==desktop_before,'Rollback changed desktop Kodi'
                wait(lambda:rpc(directory,'JSONRPC.Version'),'Restored Kodi restarted',seconds=20)
                import_capture('importrollback')
                # Reopen the import confirmation explicitly because a backend restart can reset row focus.
                source_press('Up',20);source_press('Down',3);source_press('Return');source_press('Escape')
                assert json.loads(receipt.read_text())['imported'] is False,'Cancelled import confirmation changed profile state'
                def published_exports():
                    """List only exports published inside the disposable profile's import directory."""
                    return {path for path in receipt.parent.glob("export-*") if path.is_dir() and not path.is_symlink()}

                existing_exports = published_exports()
                source_press('Up',30);source_press('Down',7);source_press('Return')
                import_capture('exportconfirm')
                assert published_exports() == existing_exports, "First Confirm published a Kodi export"
                source_press('Escape')
                assert published_exports() == existing_exports, "Cancelling export published a Kodi export"
                source_press('Return');source_press('Return')
                exported = wait(lambda: published_exports() - existing_exports, "Installed Settings published a Kodi export")
                assert len(exported) == 1
                exported_sources = next(iter(exported)) / 'userdata/sources.xml'
                assert exported_sources.read_bytes() == prior_sources
                wait(lambda:rpc(directory,'JSONRPC.Version'),'Kodi returned after exporting settings',seconds=20)
                assert (userdata/'sources.xml').read_bytes() == prior_sources, "Export rewrote the managed profile"
                assert import_support.inventory(desktop) == desktop_before, "Export rewrote desktop Kodi"
                import_capture('exportsaved')
                removal = dict(source, remove=True)
                draft = rpc(directory, 'Isolde.PreviewSource', {'source': removal})
                assert rpc(directory, 'Isolde.ApplySource', {'source': removal, 'revision': draft['revision']})['applied']
                changed_sources = (userdata/'sources.xml').read_bytes()
                assert changed_sources != prior_sources
                old_receipt = receipt.read_bytes()
                source_press('Down')
                def request_export_preview(marker):
                    """Wait for Isolde's asynchronously completed preview before observing or canceling it."""
                    shell_log=evidence/'shell.log'
                    previous=shell_log.read_text(errors='replace').count(marker)
                    run('wmctrl','-i','-a',shell,env=env)
                    source_press('Up',20);source_press('Down',8)
                    source_press('Return')
                    wait(lambda:shell_log.read_text(errors='replace').count(marker)>previous,
                         'Isolde completed the export preview',seconds=30)

                exported_sources.write_bytes(b'<sources><video>')
                try:
                    request_export_preview('ISOLDE_KODI_EXPORT_PREVIEW_REFUSED')
                    wait(lambda: rpc(directory, 'JSONRPC.Version'), 'Kodi returned after malformed export refusal', seconds=30)
                    import_capture('exportmalformed')
                    assert receipt.read_bytes() == old_receipt and (userdata/'sources.xml').read_bytes() == changed_sources
                finally:
                    exported_sources.write_bytes(prior_sources)
                request_export_preview('ISOLDE_KODI_EXPORT_PREVIEW_READY');import_capture('exportrestorepreview')
                assert receipt.read_bytes() == old_receipt and (userdata/'sources.xml').read_bytes() == changed_sources
                source_press('Escape')
                wait(lambda:rpc(directory,'JSONRPC.Version'),'Kodi returned after canceling export restore',seconds=30)
                assert receipt.read_bytes() == old_receipt and (userdata/'sources.xml').read_bytes() == changed_sources
                request_export_preview('ISOLDE_KODI_EXPORT_PREVIEW_READY');import_capture('exportrestoreconfirm');source_press('Return')
                wait(lambda:json.loads(receipt.read_text()).get('imported') is True,'Installed export restore confirmed',seconds=90)
                wait(lambda:rpc(directory,'JSONRPC.Version'),'Kodi restarted after restoring export',seconds=30)
                assert (userdata/'sources.xml').read_bytes() == prior_sources
                assert import_support.inventory(desktop) == desktop_before
                import_capture('exportrestored')
                source_press('Up',20);source_press('Down',4);source_press('Return');source_press('Return')
                wait(lambda:json.loads(receipt.read_text()).get('imported') is False,'Round-trip rollback confirmed',seconds=90)
                wait(lambda:rpc(directory,'JSONRPC.Version'),'Kodi returned after round-trip rollback',seconds=30)
                assert (userdata/'sources.xml').read_bytes() == changed_sources
                (evidence/'import-workflow.json').write_text(json.dumps(dict(profile=profile,sourceUnchanged=True,previewNoWrite=True,confirmationRequired=True,importAndRollback=True,cancelNoWrite=True,exportConfirmed=True,exportCancelNoWrite=True,exportRoundTrip=True,malformedExportRejected=True,sourceEntries=len(desktop_before)),indent=2))
                desktop_label=json.loads(config_file('studio-defaults.json').read_text())['desktop']['returnLabel']
                def return_window():
                    return next((row[0] for row in windows() if row[2]==str(process.pid) and row[-1]==desktop_label),None)
                source_press('Home');source_press('Up',20);source_press('Down');source_press('Right');source_press('Return')
                desktop_return=wait(return_window,'Desktop mode shows its owned return control',seconds=45)
                guide_capture('kodidesktop')
                key(desktop_return,'Home')
                wait(lambda:not return_window(),'Desktop Home returns to Isolde')
                guide_capture('kodidesktopreturned')
                key(shell,'Return')
                desktop_return=wait(return_window,'Confirm reopens the exact Desktop origin')
                key(desktop_return,'Home')
                wait(lambda:not return_window(),'Repeat Desktop return completed')
                for path,digest in hashes.items():
                    assert hashlib.sha256(Path(path).read_bytes()).hexdigest()==digest, path
                (evidence/'result.json').write_text(json.dumps(dict(passed=True,freshProfile=True,
                    normalProfileUsed=False,importRollback=True,desktopExactReturn=True,
                    exportConfirmed=True,exportCancelNoWrite=True,exportRoundTrip=True,malformedExportRejected=True,mediaUnchanged=True)))
                return

            def capture_queue_archive(title, audio=False):
                """Read the profile-local archive produced from Kodi's current native queue."""
                queue_kind = {'queue': 'audio'} if audio else {}
                saved = rpc(directory, 'Isolde.SaveVideoQueue', {'name': title, **queue_kind})
                assert saved['saved'] is True
                filename = saved['playlistName']
                assert filename == Path(filename).name and filename.endswith('.m3u8')
                lines = (userdata / 'playlists' / 'video' / filename).read_text().splitlines()
                return filename, [line for line in lines if line.startswith('#ISOLDE-ID:')]

            def verify_queue_archive(kind, ids, audio=False):
                """Compare Kodi's saved identity sequence before and after replacing the live queue."""
                queue_kind = {'queue': 'audio'} if audio else {}
                reviewed = [{'kind': kind, 'id': ids[index]} for index in (1, 0, 1)]
                assert rpc(directory, 'Isolde.AppendVideoQueue', {'items': reviewed, **queue_kind}) == {
                    'appended': True, 'count': 3, **queue_kind}
                filename, expected = capture_queue_archive('Ordered queue fixture', audio)
                assert expected == [f"#ISOLDE-ID:{kind}:{row['id']}" for row in reviewed], expected
                assert rpc(directory, 'Isolde.AppendVideoQueue', {'items': [reviewed[1]], **queue_kind})['appended']
                assert rpc(directory, 'Isolde.RestoreVideoQueue', {'name': filename}) == {
                    'restored': True, 'count': 3, **queue_kind}
                _, restored = capture_queue_archive('Restored queue fixture', audio)
                assert restored == expected, restored
                assert rpc(directory, 'Isolde.AppendVideoQueue', {'items': [reviewed[1]], **queue_kind}) == {
                    'appended': True, 'count': 1, **queue_kind}
                _, changed = capture_queue_archive('Changed live queue fixture', audio)
                assert changed == expected + [expected[1]], changed
                return {'name': filename, 'requested': expected, 'restored': restored,
                        'ids': [row['id'] for row in reviewed]}

            def playing_queue_position(receipt, player_id, position):
                """Match both the native slot and typed identity because a title may repeat."""
                item = rpc(directory, 'Player.GetItem', {'playerid': player_id, 'properties': []})['item']
                properties = rpc(directory, 'Player.GetProperties', {
                    'playerid': player_id, 'properties': ['playlistid', 'position']})
                return properties == {'playlistid': player_id, 'position': position} and item.get('id') == receipt['ids'][position]

            def assert_playing_archived_queue(receipt, player_id):
                """Require the archive to be Kodi's playing queue, including duplicate positions."""
                assert playing_queue_position(receipt, player_id, 0), receipt
                _, playing = capture_queue_archive('Playing queue fixture', audio=player_id == 0)
                assert playing == receipt['requested'], playing

            if args.music_transport:
                source=dict(name='Transport fixture',path=str(music)+'/',category='music',content='music',
                    scraper='',recursive=True,folderNames=False,noUpdate=False,exclude=False,remove=False)
                draft=rpc(directory,'Isolde.PreviewSource',{'source':source})
                assert rpc(directory,'Isolde.ApplySource',{'source':source,'revision':draft['revision']})['applied']
                assert rpc(directory,'AudioLibrary.Scan')=='OK'
                def indexed_songs():
                    """Wait for Kodi to index both fixture tracks before comparing queue order."""
                    rows = rpc(directory, 'AudioLibrary.GetSongs', {'properties': ['title', 'track']}).get('songs', [])
                    return sorted(rows, key=lambda row: row['track']) if len(rows) == 2 else None
                songs = wait(indexed_songs, 'Kodi indexed both diagnostic songs', seconds=60)
                assert [row['track'] for row in songs] == [1, 2], songs
                queue_receipt = dict(audioQueueOrderPreserved=True,
                                     **verify_queue_archive('song', [row['songid'] for row in songs], audio=True))
                (evidence / 'audio-queue-result.json').write_text(json.dumps(queue_receipt, indent=2))
                print('KODI_AUDIO_QUEUE_VERIFIED ' + json.dumps(queue_receipt), flush=True)
                run('wmctrl','-i','-a',shell,env=env)
                key(shell,'Home')
                for _ in range(20):key(shell,'Up',.06)
                key(shell,'Down');key(shell,'Return')
                for _ in range(20):key(shell,'Up',.06)
                # Select Music from the Movies toolbar. The rightmost action is Movie sets.
                for _ in range(20):key(shell,'Left',.06)
                for _ in range(9):key(shell,'Right',.06)
                key(shell,'Return')
                for _ in range(20):key(shell,'Up',.06)
                key(shell,'Down');key(shell,'Return')  # Open the indexed album.
                for _ in range(20):key(shell,'Up',.06)
                for _ in range(20):key(shell,'Left',.06)
                for _ in range(2):key(shell,'Right',.15)
                key(shell,'Return')  # Music toolbar's Playlists action.
                catalog = rpc(directory, 'Isolde.GetPlaylists')['playlists']
                archive_index = next(index for index, row in enumerate(catalog)
                                     if row['playlistName'] == queue_receipt['name'])
                for _ in range(archive_index + 4):key(shell,'Down',.1)
                key(shell,'Return')
                for _ in range(4):key(shell,'Down',.1)
                key(shell,'Return')  # Review the saved queue replacement.
                for _ in range(2):key(shell,'Down',.15)
                guide_capture('audioqueuereview')
                key(shell,'Return')  # Restore queue and play.
                def state():return rpc(directory,'Isolde.PlaybackStatus')['state']
                wait(lambda:state()=='playing','Isolde started the restored audio queue')
                assert_playing_archived_queue(queue_receipt, 0)
                options = rpc(directory, 'Isolde.GetPlaybackOptions')
                for kind, field, original, changed in (
                        ('shuffle', 'shuffled', options['shuffled'], not options['shuffled']),
                        ('repeat', 'repeat', options['repeat'], 'all' if options['repeat'] != 'all' else 'off')):
                    try:
                        assert rpc(directory, 'Isolde.SetPlaybackOption', {'kind': kind, 'value': changed})[field] == changed
                        assert rpc(directory, 'Isolde.GetPlaybackOptions')[field] == changed
                    finally:
                        assert rpc(directory, 'Isolde.SetPlaybackOption', {'kind': kind, 'value': original})[field] == original
                print('KODI_MUSIC_SHUFFLE_REPEAT_VERIFIED', flush=True)
                key('kodi','Menu')
                controls=wait(lambda:next((row[0] for row in windows() if row[2]==str(process.pid)
                    and row[-1]=='Isolde playback controls'),None),'Owned controls visible')
                guide_capture('musictransport')
                audio_queue_navigation_confirmed = False
                if rpc(directory, 'Isolde.PlaybackStatus').get('queueNext') is True:
                    for position, steps, phase in (
                            (1, 4, 'audioqueuenextone'), (2, 5, 'audioqueuenexttwo'),
                            (1, 0, 'audioqueuepreviousone'), (0, 0, 'audioqueuepreviouszero')):
                        run('wmctrl', '-i', '-a', controls, env=env, timeout=5)
                        for _ in range(14):key(controls, 'Up', .05)
                        for _ in range(steps):key(controls, 'Down', .12)
                        guide_capture(phase)
                        key(controls, 'Return')
                        wait(lambda: playing_queue_position(queue_receipt, 0, position),
                             f'Kodi selected native audio queue position {position}')
                    audio_queue_navigation_confirmed = True
                    for _ in range(14):key(controls, 'Up', .05)  # Position zero has Pause as its first action.
                focus=ctypes.c_ulong()
                revert=ctypes.c_int()
                x11.XGetInputFocus(display,ctypes.byref(focus),ctypes.byref(revert))
                print(f'MUSIC_X11_FOCUS controls={controls} focus={focus.value:#x}',flush=True)
                key(controls,'Return',1)
                directed=state()
                focused_remote_key(controls,'Return')
                focused=state()
                if focused=='paused':
                    rpc(directory,'Isolde.PlaybackControl',{'action':'pause'})
                bridge=rpc(directory,'Isolde.PlaybackControl',{'action':'pause'})
                print('MUSIC_TRANSPORT_PROBE '+json.dumps(dict(directed=directed,focused=focused,bridge=bridge)),flush=True)
                # The music transport places shuffle and repeat immediately after Pause.
                key(controls, 'Down')
                for value in (not options['shuffled'], options['shuffled']):
                    key(controls, 'Return')
                    wait(lambda:rpc(directory, 'Isolde.GetPlaybackOptions').get('shuffled') is value,
                         f'Remote shuffle confirmed {value}')
                key(controls, 'Down')
                repeat_modes = ('off', 'one', 'all')
                repeat_start = repeat_modes.index(options['repeat'])
                for offset in (1, 2, 3):
                    value = repeat_modes[(repeat_start + offset) % len(repeat_modes)]
                    key(controls, 'Return')
                    wait(lambda:rpc(directory, 'Isolde.GetPlaybackOptions').get('repeat') == value,
                         f'Remote repeat confirmed {value}')
                rpc(directory,'Isolde.PlaybackControl',{'action':'stop'})
                wait(lambda:state()=='ended','Bridge stopped the diagnostic song')
                (evidence/'result.json').write_text(json.dumps(dict(passed=True,diagnosticOnly=True,audioQueueOrderPreserved=True,
                    restoredAudioQueuePlayed=True, remoteNativeAudioQueueNavigationConfirmed=audio_queue_navigation_confirmed,
                    phases=acknowledged_guide_phases,
                    remoteShuffleRepeatConfirmed=True,directed=directed,focused=focused,bridge=bridge,stopped=True)))
                return
            if args.guide or args.playlists or args.history or args.local_search:
                # Dismiss optional add-on prompts while Kodi is idle, before native playback keys are asserted.
                run('wmctrl','-i','-a',kodi,env=env,timeout=5)
                key(kodi,'Escape')
                key(kodi,'Escape')
                run('wmctrl','-i','-a',shell,env=env,timeout=5)
            if args.guide:
                guide_capture('guidestartup')
                # Provision only the private fixture through its profile-scoped Kodi bridge.
                response = rpc(directory, 'Isolde.EnableIptvClient')
                assert response == {'addonId': 'pvr.iptvsimple', 'enabled': True}, response
                print('Kodi confirmed fixture IPTV client enabled', flush=True)
                if args.guide_surfaces:
                    # Index both fixture types through Kodi before authoring the local channel.
                    for folder, content in ((show, 'tvshows'), (guide_movie_source, 'movies')):
                        wait(lambda: any(row['id']=='metadata.local' and row['content']==content
                                         for row in rpc(directory,'Isolde.GetSources')['scrapers']),
                             'Kodi local '+content+' metadata provider ready')
                        source = dict(name='Guide '+content, path=str(folder)+'/', category='video', content=content,
                                      scraper='metadata.local', recursive=True, folderNames=content=='tvshows',
                                      noUpdate=False, exclude=False, remove=False)
                        draft = rpc(directory,'Isolde.PreviewSource',{'source':source})
                        assert rpc(directory,'Isolde.ApplySource',{'source':source,'revision':draft['revision']})['applied']
                    assert rpc(directory,'VideoLibrary.Scan') == 'OK'
                    limits = {'start': 0, 'end': 50}
                    wait(lambda: len(rpc(directory,'VideoLibrary.GetEpisodes',{'limits':limits}).get('episodes',[]))==3,
                         'Kodi indexed the three Guide episodes', seconds=60)
                    wait(lambda: len(rpc(directory,'VideoLibrary.GetMovies',{'limits':limits}).get('movies',[]))==1,
                         'Kodi indexed the Guide movie', seconds=60)
            elif args.pages or args.playlists or args.local_search or args.history:
                if args.playlist_shelf:
                    run('wmctrl','-i','-a',shell,env=env)
                    guide_capture('kodiemptylibrary')
                wait(lambda:any(row['id']=='metadata.local' and row['content']=='tvshows'
                    for row in rpc(directory,'Isolde.GetSources')['scrapers']),'Kodi local TV metadata provider ready')
                source=dict(name='Television fixture',path=str(media)+'/',category='video',content='tvshows',
                    scraper='metadata.local',recursive=True,folderNames=False,noUpdate=False,exclude=False,remove=False)
                draft=rpc(directory,'Isolde.PreviewSource',{'source':source})
                assert rpc(directory,'Isolde.ApplySource',{'source':source,'revision':draft['revision']})['applied']
                assert rpc(directory,'VideoLibrary.Scan')=='OK'
            elif not args.movie_art:
                key("kodi", "Escape"); key("kodi", "Escape")  # Dismiss first-run dialogs in this new test home.
                key("kodi", "F9")
            else:
                key("kodi","F9")  # Fixture provider defaults only; never a library/source operation.
                run("wmctrl","-i","-a",shell,env=env)
                initial=rpc(directory,'Isolde.GetSources')
                initial_sources=initial['sources']
                assert not any(row['editable'] for row in initial_sources),'Fresh fixture already has a configured granted-folder source'
                initial_source_bytes=(userdata/'sources.xml').read_bytes() if (userdata/'sources.xml').exists() else None
                def source_press(name,count=1):
                    for _ in range(count):key(shell,name,.08)
                    time.sleep(.3)
                source_press('Home');source_press('Up',20);source_press('Left',10);source_press('Return')
                source_press('Up',20);source_press('Down',settings_category_index('media'));source_press('Return')
                source_press('Down',12);source_press('Return');guide_capture('mediacapabilities')
                source_press('Return');time.sleep(1)  # Capability guide's named Source setup action.
                guide_capture('sourceempty')
                choices=[row for row in initial['scrapers'] if row['content']=='movies']
                provider_index=next(i for i,row in enumerate(choices) if row['id']=='metadata.themoviedb.org.python')
                default_index=next((i for i,row in enumerate(choices) if row['id']=='metadata.local'),0)
                def source_draft():
                    source_press('Up',30);source_press('Down',2);source_press('Return');source_press('Return')
                    source_press('Down',2)
                    source_press('Return',(provider_index-default_index)%len(choices))
                    source_press('Down',5);source_press('Return');time.sleep(.7)
                source_draft();guide_capture('sourcepreview')
                assert rpc(directory,'Isolde.GetSources')['sources']==initial_sources,'Preview saved a source'
                source_press('Escape');source_press('Escape')
                assert rpc(directory,'Isolde.GetSources')['sources']==initial_sources,'Cancelled draft saved a source'
                assert ((userdata/'sources.xml').read_bytes() if (userdata/'sources.xml').exists() else None)==initial_source_bytes,'Preview/cancel rewrote Kodi source configuration'
                source_draft();source_press('Down',30);source_press('Return');source_press('Return')
                def saved_source():
                    rows=rpc(directory,'Isolde.GetSources')['sources']
                    return rows if len(rows)==len(initial_sources)+1 else None
                saved=wait(saved_source,'Source saved through Isolde preview and confirmation')
                target_source=next(row for row in saved if row['path']==str(movies)+'/')
                assert target_source['content']=='movies' and target_source['scraper']=='metadata.themoviedb.org.python',saved
                assert target_source['recursive'] is True
                guide_capture('sourcesaved')
                source_press('Down',2);source_press('Return');source_press('Down');source_press('Return')
                source_press('Down');source_press('Return',3);source_press('Down',2);source_press('Return')
                source_press('Down',30);source_press('Return');source_press('Return')
                def saved_music():
                    rows=rpc(directory,'Isolde.GetSources')['sources']
                    return rows if any(row['path']==str(music)+'/' and row['category']=='music' for row in rows) else None
                saved=wait(saved_music,'Music source saved through the same remote setup workflow')
                guide_capture('musicsource')
                # Exercise real Kodi transaction/recovery against a denied
                # sources.xml publication, solely in this disposable profile.
                source_bytes=(userdata/'sources.xml').read_bytes()
                source_index=saved.index(target_source)
                # Refresh, folder access, Add, and Clean precede the configured source rows.
                source_rows_start = 4
                source_press('Up',20);source_press('Down',source_rows_start+source_index);source_press('Return')
                source_press('Down',5);source_press('Return');source_press('Down',2);source_press('Return')
                source_press('Down',30);source_press('Return')
                original_mode=userdata.stat().st_mode&0o777
                try:
                    userdata.chmod(0o500);source_press('Return')
                    def recovery_retained():
                        request=json.loads((directory/'source-request.json').read_text())
                        reply=json.loads((directory/'source-reply.json').read_text())
                        return (directory/'source-journal.json').exists() and request.get('operation')=='restore' and reply.get('token')==request.get('token') and reply.get('ok') is False
                    wait(recovery_retained,'Native source write failure retained its recovery journal')
                    time.sleep(.6);guide_capture('sourcefailed')
                    assert (userdata/'sources.xml').read_bytes()==source_bytes,'Failed source save changed source XML'
                finally:userdata.chmod(original_mode)
                source_press('Escape');source_press('Escape');source_press('Up',20);source_press('Return')
                wait(lambda:not (directory/'source-journal.json').exists(),'Isolde Refresh recovered the interrupted native source transaction')
                assert (userdata/'sources.xml').read_bytes()==source_bytes,'Recovery did not restore exact source XML'
                recovered=rpc(directory,'Isolde.GetSources')['sources']
                (evidence/'source-recovery-inventory.json').write_text(json.dumps(dict(before=saved,after=recovered),indent=2))
                canonical=lambda rows:sorted(json.dumps(row,sort_keys=True) for row in rows)
                print('SOURCE_RECOVERY_INVENTORY '+json.dumps(dict(before=saved,after=recovered),sort_keys=True),flush=True)
                assert canonical(recovered)==canonical(saved),('Recovery changed scanner/provider settings',saved,recovered)
                saved=recovered;source_index=saved.index(target_source)
                guide_capture('sourcerecovered')
                source_press('Escape');source_press('Up',30);source_press('Down',2);source_press('Return')
                (evidence/'source-setup.json').write_text(json.dumps(dict(fresh=True,previewNoWrite=True,cancelNoWrite=True,remoteConfirmedSave=True,nativeWriteFailureRecovery=True,nativeSources=saved,kodiMenusRequired=False),indent=2))
            if args.guide:
                source_channels=wait(lambda:rpc(directory,'PVR.GetChannels',{'channelgroupid':'alltv','properties':['channelnumber','locked','hidden','clientid','uniqueid'],'limits':{'start':0,'end':50}}).get('channels'),'Real IPTV Simple channel ready',seconds=60)
                assert len(source_channels)==1 and source_channels[0]['label']=='Isolde PVR Test',source_channels
                source_channel=source_channels[0]
                if args.guide_features:
                    protected_groups = verify_protected_pvr_groups(directory, source_channel["channelid"], wait)
                    (evidence/'protected-pvr-groups.json').write_text(json.dumps(protected_groups, indent=2))
                source_epg=wait(lambda:rpc(directory,'PVR.GetBroadcasts',{'channelid':source_channel['channelid'],'properties':['title','starttime','endtime'],'limits':{'start':0,'end':50}}).get('broadcasts'),'Real XMLTV source listings ready',seconds=60)
                (evidence/'pvr-source.json').write_text(json.dumps({'channel':source_channel,'broadcasts':source_epg},indent=2))
                database=guide_profile/'guide.sqlite'
                def imported_channels():
                    if not database.exists():return []
                    with sqlite3.connect('file:'+str(database)+'?mode=ro',uri=True) as db:
                        return [json.loads(row[0]) for row in db.execute('SELECT definition FROM channels')]
                run('wmctrl','-i','-a',shell,env=env);guide_capture('guideorigin');guide_capture('guidehome');guide_capture('guideempty')
                assert imported_channels()==[],"Source preview wrote before confirmation"
                guide_capture('guidesource')
                wait(lambda:len(imported_channels())==1,'Guide source import committed')
                cached=imported_channels()[0];assert cached['owner']=='kodi-pvr' and cached['source']['channelId']==source_channel['channelid']
                expected_title='Isolde PVR Test Pattern '+str(int((datetime.now(timezone.utc)-anchor).total_seconds()//3600))
                with sqlite3.connect('file:'+str(database)+'?mode=ro',uri=True) as db:
                    current=db.execute('SELECT title FROM slots WHERE start_utc<=? AND end_utc>?',(int(time.time()),int(time.time()))).fetchone()
                assert current and current[0]==expected_title,(current,expected_title)
                guide_capture('guidepvr')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='playing','Guide tuned actual Kodi PVR channel')
                time.sleep(3);guide_capture('guidevideo')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='ended','PVR stop returned from owned playback')
                def shell_active():
                    active_window=run('xprop','-root','_NET_ACTIVE_WINDOW',env=env,timeout=5).strip().split()[-1]
                    return int(active_window,16)==int(shell,16)
                wait(shell_active,'Automatic native playback focus returned to shell',seconds=8)
                guide_capture('guidereturn')
                assert imported_channels()==[cached]
                surface_phases=[]
                if args.guide_surfaces:
                    # Every write below is performed through the reviewed remote UI.
                    # SQLite is opened read-only solely to verify committed results.
                    guide_capture('guidelocaldraft')
                    assert len(imported_channels())==1,'Opening a local draft saved a channel'
                    guide_capture('guidelocalpreview')
                    assert len(imported_channels())==1,'Preview saved a local channel before reviewed confirmation'
                    time.sleep(2)  # Let the bounded three-item fixture preview finish before reviewing Save.
                    guide_capture('guidelocalreview')
                    wait(lambda:len(imported_channels())==2,'Local channel committed through Preview and Save')
                    local=next(c for c in imported_channels() if c.get('owner')!='kodi-pvr')
                    with sqlite3.connect('file:'+str(database)+'?mode=ro',uri=True) as db:
                        candidates=json.loads(db.execute('SELECT candidates FROM channels WHERE id=?',(local['id'],)).fetchone()[0])
                        initial_slots=db.execute('SELECT id,media_type,media_id,title,start_utc,end_utc,status FROM slots WHERE channel=? ORDER BY start_utc LIMIT 50',(local['id'],)).fetchall()
                        slot_count=db.execute('SELECT COUNT(*) FROM slots WHERE channel=?',(local['id'],)).fetchone()[0]
                    assert candidates and initial_slots and slot_count>=len(initial_slots)
                    local_creation={'definition':local,'candidateCount':len(candidates),'candidates':[{k:item[k] for k in ('mediaType','mediaId','title','duration') if k in item} for item in candidates[:50]],'slotCount':slot_count,'initialSlots':initial_slots}
                    (evidence/'guide-surfaces-cache.json').write_text(json.dumps({'localCreation':local_creation},indent=2))
                    time.sleep(5)  # Require a real nonzero scheduled seek, not a restart-at-zero claim.
                    guide_capture('guidelocalcreated')
                    last_local_status=None
                    def local_playing():
                        nonlocal last_local_status
                        value=rpc(directory,'Isolde.PlaybackStatus')
                        status={k:value[k] for k in ('state','reason','home','canPause','canSeek') if k in value}
                        if status!=last_local_status:
                            (evidence/'guide-surfaces-cache.json').write_text(json.dumps({'localCreation':local_creation,'localStatus':status},indent=2));last_local_status=status
                        if value.get('state') in ('failed','replaced'):
                            raise AssertionError('Local scheduled playback '+value['state']+': '+str(value.get('reason','No playback reason supplied')))
                        return value if value.get('state')=='playing' else None
                    local_state=wait(local_playing,'Local channel began managed scheduled playback')
                    assert local_state.get('canPause') is True,'Local fixture requires known pause/OSD capability before reviewed Stop'
                    players=rpc(directory,'Player.GetActivePlayers');assert len(players)==1 and players[0].get('type')=='video',players
                    player=players[0]['playerid'];assert type(player) is int and player==1
                    item=rpc(directory,'Player.GetItem',{'playerid':player,'properties':[]})['item']
                    observed_at=time.time();position=rpc(directory,'Player.GetProperties',{'playerid':player,'properties':['time']})['time']
                    actual_seconds=position['hours']*3600+position['minutes']*60+position['seconds']+position.get('milliseconds',0)/1000
                    with sqlite3.connect('file:'+str(database)+'?mode=ro',uri=True) as db:
                        current=db.execute('SELECT id,media_type,media_id,start_utc,end_utc FROM slots WHERE channel=? AND start_utc<=? AND end_utc>?',(local['id'],int(observed_at),int(observed_at))).fetchone()
                    local_playback={'observedItem':{k:item.get(k) for k in ('id','type')},'actualPositionSeconds':actual_seconds,'observedAtUtc':observed_at,'savedSlot':current,'expectedOffsetSeconds':observed_at-current[3] if current else None,'toleranceSeconds':3}
                    (evidence/'guide-surfaces-cache.json').write_text(json.dumps({'localCreation':local_creation,'localPlayback':local_playback},indent=2))
                    assert current and item.get('type')==current[1] and item.get('id')==current[2],(current,item)
                    expected_seconds=observed_at-current[3];assert expected_seconds>=5 and abs(actual_seconds-expected_seconds)<=3,(actual_seconds,expected_seconds)
                    local_playback.update(slotId=current[0],mediaType=current[1],mediaId=current[2],startUtc=current[3],endUtc=current[4],canPause=True)
                    guide_capture('guidelocalvideo')
                    guide_capture('guidelocalosd')
                    def local_ended():
                        nonlocal last_local_status
                        value=rpc(directory,'Isolde.PlaybackStatus')
                        status={k:value[k] for k in ('state','reason','home','canPause','canSeek') if k in value}
                        if status!=last_local_status:
                            (evidence/'guide-surfaces-cache.json').write_text(json.dumps({'localCreation':local_creation,'localPlayback':local_playback,'localStatus':status},indent=2));last_local_status=status
                        if value.get('state') in ('failed','replaced'):
                            raise AssertionError('Local stop acknowledgement '+value['state']+': '+str(value.get('reason','No playback reason supplied')))
                        return value.get('state')=='ended'
                    wait(local_ended,'Local scheduled playback stopped')
                    wait(shell_active,'Automatic local playback focus returned to shell',seconds=8)
                    guide_capture('guidelocalreturn')
                    guide_capture('guideduplicatedraft')
                    wait(lambda:len(imported_channels())==3,'Reviewed duplicate local channel committed')
                    lineup=imported_channels();native=[c for c in lineup if c.get('owner')!='kodi-pvr']
                    assert len(native)==2 and len({c['id'] for c in lineup})==3 and len({c['number'] for c in lineup})==3,lineup
                    assert native[0]['rule']==native[1]['rule'] and native[0]['sequence']==native[1]['sequence']
                    assert next(c for c in lineup if c.get('owner')=='kodi-pvr')==cached
                    def cached_slots():
                        with sqlite3.connect('file:'+str(database)+'?mode=ro',uri=True) as db:
                            return list(db.execute('SELECT id,channel,media_type,media_id,title,start_utc,end_utc,status FROM slots ORDER BY channel,start_utc'))
                    committed_slots=cached_slots()
                    guide_capture('guidelineup')
                    guide_capture('guidewidgetentry')
                    wall=int(time.time());current_rows=[]
                    with sqlite3.connect('file:'+str(database)+'?mode=ro',uri=True) as db:
                        for channel in lineup:
                            current=db.execute('SELECT title,start_utc,end_utc FROM slots WHERE channel=? AND start_utc<=? AND end_utc>?',(channel['id'],wall,wall)).fetchone()
                            assert current,(channel,wall)
                            progress=(wall-current[1])/(current[2]-current[1]);assert 0<=progress<1
                            current_rows.append({'id':channel['id'],'number':channel['number'],'name':channel['name'],'source':'Kodi PVR' if channel.get('owner')=='kodi-pvr' else 'Local','title':current[0],'startUtc':current[1],'endUtc':current[2],'progress':progress})
                    (evidence/'guide-surfaces-cache.json').write_text(json.dumps({'atUtc':wall,'rows':current_rows,'widgetId':'guide-widget','pvrChannelId':cached['id'],'localCreatedId':local['id'],'localCreation':local_creation,'localPlayback':local_playback},indent=2))
                    for phase in ('guidecompact','guideoverlay','guideexpanded','guideoverlayreturn','guidecompactreturn'):guide_capture(phase)
                    assert imported_channels()==lineup,'Browsing surfaces changed saved channel definitions'
                    assert cached_slots()==committed_slots,'Browsing surfaces regenerated or changed committed slots'
                    soak_ready=True
                    surface_phases=['guidelocaldraft','guidelocalpreview','guidelocalreview','guidelocalcreated','guidelocalvideo','guidelocalosd','guidelocalreturn','guideduplicatedraft','guidelineup','guidewidgetentry','guidecompact','guideoverlay','guideexpanded','guideoverlayreturn','guidecompactreturn']
                lifecycle={}
                features={}
                if args.guide_lifecycle:
                    from guide_lifecycle import exercise,PHASES
                    lifecycle=exercise(evidence,media,database,directory,local,native,rpc,guide_capture,wait,shell_active)
                    surface_phases+=PHASES
                    soak_ready=True
                if args.guide_features:
                    from guide_features import exercise,PHASES
                    features=exercise(evidence,media,database,directory,local,poster,rpc,guide_capture,wait,shell_active,lambda name:key(shell,name,delay=0.06))
                    surface_phases+=PHASES
                    soak_ready=True
                for path,digest in hashes.items():assert hashlib.sha256(Path(path).read_bytes()).hexdigest()==digest,path
                result={'passed':True,'freshProfile':True,'normalProfileUsed':False,'pvrAddon':'pvr.iptvsimple','sourceChannels':len(source_channels),'sourceListings':len(source_epg),'remoteImport':True,'actualPvrPlayback':True,'returned':True,'automaticNativeReturn':True,'mediaUnchanged':True,'syntheticSource':True,'providerSubscriptionVerified':False,'captures':['guidestartup','guideorigin','guidehome','guideempty','guidesource','guidepvr','guidevideo','guidereturn']+surface_phases,'visualReview':'pending','profile':profile}
                if args.guide_surfaces:result.update(nativeChannelsCreated=2,cachedChannelCount=3,surfaceJourneyInputAcknowledged=True,committedSlotsUnchanged=True,sourceCachePreserved=True,actualLocalElapsedSeek=True,automaticLocalReturn=True)
                if args.guide_lifecycle:
                    timings=[int(value) for value in re.findall(r'T11_GUIDE_FIRST_PAINT_MS (\d+) CHANNELS 3\b',(evidence/'shell.log').read_text(errors='replace'))]
                    assert timings and max(timings)<=1000,('Populated cached Guide first paint exceeded one second',timings)
                    result.update({key:lifecycle[key] for key in ('continuousTransition','remoteSurf','actualDeletedFile','targetedRepair','unaffectedSlotsPreserved')})
                    result['cachedFirstPaintMs']=timings
                if args.guide_features:
                    result.update(features, protectedPvrGroupWritesDenied=True)
                (evidence/'result.json').write_text(json.dumps(result,indent=2))
                return
            if args.movie_art:
                query = {"properties":["title","year","file","art","uniqueid"],"limits":{"start":0,"end":50}}
                movie_rows = wait(lambda: rpc(directory,"VideoLibrary.GetMovies",query).get("movies"),
                              "Kodi TMDB matched named synthetic movie", seconds=150)
                assert len(movie_rows)==1 and movie_rows[0]["title"]=="Big Buck Bunny" and movie_rows[0]["year"]==2008
                movie=movie_rows[0]
                assert movie["file"]==str(movie_file) and str(movie.get("uniqueid",{}).get("tmdb"))=="10378"
                assert any(host in value for value in movie["art"].values()
                           for host in ("image.tmdb.org", "assets.fanart.tv")), movie
                def artwork():
                    result=rpc(directory,"Isolde.GetArtwork",{"kind":"movie","id":movie["movieid"]})
                    return result if result.get("data") else None
                art=wait(artwork,"Real Kodi artwork delivered through Isolde bridge",seconds=60)
                raw=base64.b64decode(art["data"],validate=True)
                assert len(raw)>4096 and art.get("mime") in {"image/jpeg","image/png"}
                from PIL import Image
                import io
                image=Image.open(io.BytesIO(raw)); image.verify()
                (evidence/"movie-artwork.jpg").write_bytes(raw)
                # Open Movies using only the remote-operated Home card.
                run("wmctrl","-i","-a",shell,env=env)
                def open_movie_card():
                    source_press('Home');source_press('Up',20);source_press('Down');source_press('Return');time.sleep(1)
                    source_press('Up',20);source_press('Down')
                open_movie_card();time.sleep(2)
                print("MOVIEART_READY "+str(evidence),flush=True)
                wait(lambda:(evidence/"movieart-captured").exists(),"Movie artwork frame captured",seconds=110)
                def poster_capture(phase):
                    print(phase.upper()+"_READY "+str(evidence),flush=True)
                    wait(lambda:(evidence/(phase+"-captured")).exists(),phase+" captured",seconds=110)
                def title_art():
                    values=rpc(directory,"VideoLibrary.GetMovieDetails",{"movieid":movie['movieid'],"properties":["art"]})['moviedetails']['art']
                    return {name:unquote(value[8:-1]) if value.startswith('image://') and value.endswith('/') else value for name,value in values.items()}
                original_art=title_art()
                key(shell,'Menu');key(shell,'Left');time.sleep(.5);poster_capture('movieposterpreview')
                assert title_art()==original_art,'Poster preview wrote Kodi metadata'
                key(shell,'Return');key(shell,'Escape');key(shell,'Escape')
                assert title_art()==original_art,'Cancelled poster confirmation wrote Kodi metadata'
                key(shell,'Left');key(shell,'Return');key(shell,'Return')
                changed=wait(lambda: (value if (value:=title_art()).get('poster','').split('/')[-1].startswith('isolde-') else None),'Remote poster apply acknowledged by Kodi')
                reported_path=Path(changed['poster'])
                assert reported_path.parent in {userdata/'Thumbnails',Path.home()/'.kodi/userdata/Thumbnails'},reported_path
                assert re.fullmatch(r'isolde-[0-9a-f]{64}\.png',reported_path.name),reported_path
                applied_path=userdata/'Thumbnails'/reported_path.name
                assert not applied_path.is_symlink() and applied_path.is_file(),applied_path
                applied=Image.open(applied_path)
                assert applied.size==(240,360) and applied.convert('RGB').getpixel((0,0))==(85,67,153)
                assert all(changed.get(name)==value for name,value in original_art.items() if name!='poster'),'Poster edit changed unrelated title art'
                time.sleep(.5);key(shell,'Escape');key(shell,'Escape');poster_capture('movieposterapplied')
                key(shell,'Return')
                playback_trace=[]
                def fresh_movie_playing():
                    status=rpc(directory,'Isolde.PlaybackStatus')
                    if not playback_trace or status!=playback_trace[-1]:
                        playback_trace.append(status)
                        players=rpc(directory,'Player.GetActivePlayers')
                        actual=[rpc(directory,'Player.GetItem',{'playerid':row['playerid'],'properties':[]}) for row in players]
                        print('FRESH_PLAYBACK_STATE '+json.dumps(dict(status=status,players=players,items=actual)),flush=True)
                        print('FRESH_PLAYBACK_WINDOWS '+json.dumps(windows()),flush=True)
                        print(run('xprop','-root','_NET_ACTIVE_WINDOW',env=env),flush=True)
                    return status.get('state')=='playing'
                wait(fresh_movie_playing,'Fresh Isolde source played its real local movie without Kodi menus')
                poster_capture('moviefreshplaying')
                key('kodi','Return')
                controls=wait(lambda:next((row[0] for row in windows() if row[2]==str(process.pid) and row[-1]=='Isolde playback controls'),None),'Native OK opened the Isolde playback overlay')
                poster_capture('moviefreshcontrols')
                # Audio sits immediately to the right of Picture size.
                for _ in range(12):key(controls,'Up',.08)
                key(controls,'Down',.08)
                key(controls,'Return');key(controls,'Down');key(controls,'Return')
                wait(lambda:any(row['id']==1 and row['selected'] for row in rpc(directory,'Isolde.GetPlaybackOptions')['audio']),'Remote audio selection changed the real Kodi audio stream')
                poster_capture('moviefreshaudio');key(controls,'Escape')
                def open_video_control(position):
                    """Move from the start of the owned overlay to a video control by remote input."""
                    for _ in range(15):key(controls,'Up',.04)
                    for _ in range(position):key(controls,'Down',.08)
                    key(controls,'Return')

                # Check the two language tags supplied for the playback picker.
                tracks=rpc(directory,'Isolde.GetPlaybackOptions')['audio']
                languages={row['language'].rstrip('\x00').lower() for row in tracks}
                assert len(tracks)==2 and languages & {'en','eng'} and languages & {'fr','fre','fra'},tracks
                offset=rpc(directory,'Isolde.GetPlaybackOptions')['audioOffsetMs']
                open_video_control(3);key(controls,'Down');key(controls,'Return')
                wait(lambda:rpc(directory,'Isolde.GetPlaybackOptions')['audioOffsetMs']==offset+250,'Remote audio offset changed on the Kodi player')
                poster_capture('movieaudiooffset');key(controls,'Up');key(controls,'Return')
                wait(lambda:rpc(directory,'Isolde.GetPlaybackOptions')['audioOffsetMs']==offset,'Remote audio offset restored')
                key(controls,'Escape')
                open_video_control(4);key(controls,'Down');key(controls,'Return')
                wait(lambda:rpc(directory,'Player.GetProperties',{'playerid':1,'properties':['speed']})['speed']==2,'Remote speed changed to 2× in Kodi')
                poster_capture('moviespeed')
                for _ in range(4):key(controls,'Up',.08)
                key(controls,'Return')
                wait(lambda:rpc(directory,'Player.GetProperties',{'playerid':1,'properties':['speed']})['speed']==1,'Remote speed restored to 1×')
                key(controls,'Escape');open_video_control(0)
                for position, view in enumerate(('normal','zoom','stretch4:3')):
                    if position:key(controls,'Down')
                    key(controls,'Return')
                    wait(lambda:rpc(directory,'Isolde.GetPlaybackOptions').get('view')==view,'Remote picture size '+view)
                    if position:poster_capture('moviezoom' if view=='zoom' else 'movieaspect')
                key(controls,'Up');key(controls,'Up');key(controls,'Return')
                wait(lambda:rpc(directory,'Isolde.GetPlaybackOptions').get('view')=='normal','Remote picture size restored')
                key(controls,'Escape')
                if args.audio_display:
                    for _ in range(15):key(controls,'Down',.04)
                    key(controls,'Return')
                    wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='ended','Remote Stop returned from the audio and picture menu')
                    for path,digest in hashes.items():assert hashlib.sha256(Path(path).read_bytes()).hexdigest()==digest, path
                    (evidence/'result.json').write_text(json.dumps(dict(passed=True,freshProfile=True,normalProfileUsed=False,
                        realAudioTrackSelection=True,realAudioLanguageAndOffset=True,realSpeedAspectZoom=True,mediaUnchanged=True),indent=2))
                    return
                def player_seconds():
                    """Read Kodi directly so a preview alone cannot satisfy the seek assertion."""
                    value=rpc(directory,'Player.GetProperties',{'playerid':1,'properties':['time']})['time']
                    return value.get('hours',0)*3600+value.get('minutes',0)*60+value.get('seconds',0)
                for _ in range(15):key(controls,'Up',.04)
                key(controls,'Down');key(controls,'Down')
                key(controls,'Return')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='paused','Overlay paused the movie')
                before_preview=player_seconds()
                key(controls,'Right');key(controls,'Escape')
                assert player_seconds()==before_preview,'Canceling the preview moved Kodi playback'
                for _ in range(20):key(controls,'Right',.08)
                poster_capture('moviefreshseekpreview')
                assert player_seconds()==before_preview,'Previewing moved Kodi playback before confirmation'
                key(controls,'Return')
                position=wait(lambda:(seconds if (seconds:=player_seconds())>180 else None),'Remote seek passed Kodi default resume threshold')
                key(controls,'Return')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='playing','Overlay resumed the movie')
                key(controls,'Escape');key('kodi','Escape')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='ended','Fresh movie stopped through managed Back')
                def stored_resume():
                    value=rpc(directory,'VideoLibrary.GetMovieDetails',{'movieid':movie['movieid'],'properties':['resume']})['moviedetails']['resume']
                    return value if value.get('position',0)>180 else None
                resume=wait(stored_resume,'Kodi persisted actual movie resume progress')
                run('wmctrl','-i','-a',shell,env=env);poster_capture('moviefreshreturned')
                # The preference changes in Settings; a library launch must
                # remain direct even while discovery would show viewing choices.
                source_press('Home');source_press('Up',20);source_press('Left',10);source_press('Return')
                source_press('Up',20);source_press('Down',settings_category_index('media'));source_press('Return')
                source_press('Up',20);source_press('Down',10);source_press('Return');time.sleep(1)
                source_press('Down',source_rows_start+source_index);source_press('Return')
                source_press('Down',5);source_press('Return');source_press('Down',2);source_press('Return')
                source_press('Down',30);source_press('Return');source_press('Return')
                wait(lambda:any(row['path']==str(movies)+'/' and row['noUpdate'] for row in rpc(directory,'Isolde.GetSources')['sources']),'Remote scanner edit applied to the populated library')
                assert stored_resume()==resume,'Editing source settings changed existing Kodi progress'
                poster_capture('sourceprogresspreserved')
                source_press('Escape');source_press('Up');source_press('Return')
                poster_capture('localplaybackon')
                # A fresh profile reads the packaged On default without writing
                # Kodi.conf. Persist Off/On through the product before injecting
                # a failure into an existing settings file.
                source_press('Return');source_press('Return')
                preference_file=config/'Kodi.conf'
                wait(lambda:preference_file.is_file(),'Playback preference persisted through Isolde')
                preference_before=preference_file.read_bytes()
                directory_mode=config.stat().st_mode & 0o777;preference_mode=preference_file.stat().st_mode & 0o777
                try:
                    preference_file.chmod(0o400);config.chmod(0o500)
                    source_press('Return');poster_capture('localplaybackfailed')
                    assert preference_file.read_bytes()==preference_before,'Failed preference save changed persisted settings'
                finally:
                    config.chmod(directory_mode);preference_file.chmod(preference_mode)
                source_press('Return');poster_capture('localplaybackoff')
                preference=(config/'Kodi.conf').read_text()
                assert 'alwaysPlayLocally=false' in preference,'Remote preference toggle was not persisted'
                open_movie_card();key(shell,'Return')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='playing','Preference OFF kept library playback direct')
                wait(lambda:player_seconds()>=resume['position']-3,'Kodi resumed from its stored position')
                poster_capture('movieresumed')
                key('kodi','Home')
                wait(lambda:(value if (value:=rpc(directory,'Isolde.PlaybackStatus')).get('state')=='ended' and value.get('home') is True else None),'Native Home stopped playback and returned to Isolde')
                run('wmctrl','-i','-a',shell,env=env);poster_capture('moviefreshhome')
                open_movie_card();source_press('Up',20);source_press('Right',20);source_press('Return')
                # Music toolbar opens albums; scan stays a separate deliberate
                # action in Media Settings, using Kodi's own tag reader.
                source_press('Home');source_press('Up',20);source_press('Left',10);source_press('Return')
                source_press('Up',20);source_press('Down',settings_category_index('media'));source_press('Return')
                # Settings preserves the Playback Preferences subpage visited
                # above. Back returns to its exact Media menu origin before
                # selecting the scan action; Up/Down do not leave that subpage.
                source_press('Escape')
                source_press('Up',30);source_press('Down',11)
                poster_capture('musicscanselected')
                source_press('Return');time.sleep(1)
                poster_capture('musicscanrequested')
                songs=wait(lambda:rpc(directory,'AudioLibrary.GetSongs',{'properties':['title','album','artist']}).get('songs'),'Kodi indexed real tagged music',seconds=60)
                assert len(songs)==2 and all(row.get('album')=='Isolde Fixture Album' for row in songs),songs
                open_movie_card();source_press('Up',20);source_press('Right',20);source_press('Return');time.sleep(1)
                # The library-node rail remains last in the view order. Move back
                # to Music from that stable end instead of relying on a page-local index.
                source_press('Left',3);source_press('Return');time.sleep(1)
                poster_capture('musicalbums');source_press('Up',20);source_press('Down');source_press('Return');time.sleep(1)
                poster_capture('musicsongs');source_press('Up',20);source_press('Down');source_press('Return')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='playing','Remote song playback')
                original_song=rpc(directory,'Player.GetItem',{'playerid':0,'properties':[]})['item']['id']
                key('kodi','Menu');controls=wait(lambda:next((row[0] for row in windows() if row[2]==str(process.pid) and row[-1]=='Isolde playback controls'),None),'Music controls owned by Isolde')
                poster_capture('musiccontrols')
                music_pause_failure = None
                try:
                    key(controls,'Return',1)
                    wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='paused','Music transport pause',seconds=12)
                    key(controls,'Return',1)
                    wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='playing','Music transport resume',seconds=12)
                except (RuntimeError, TimeoutError) as error:
                    music_pause_failure = error
                    print('MUSIC_TRANSPORT_FAILURE '+str(error)+' '+json.dumps(rpc(directory,'Isolde.PlaybackStatus')),flush=True)
                for _ in range(8):
                    key(controls,'Down',.16)
                key(controls,'Return')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='ended','Music stopped and returned')
                run('wmctrl','-i','-a',shell,env=env);poster_capture('musicreturned')
                source_press('Return')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='playing','Confirm reopens the exact music origin')
                item=rpc(directory,'Player.GetItem',{'playerid':0,'properties':[]})['item']
                assert item['id']==original_song
                key('kodi','Escape')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='ended','Reopened song stopped')
                run('wmctrl','-i','-a',shell,env=env)
                for path,digest in hashes.items(): assert hashlib.sha256(Path(path).read_bytes()).hexdigest()==digest, path
                if music_pause_failure is not None:
                    raise RuntimeError('Music pause or resume failed') from music_pause_failure
                (evidence/"result.json").write_text(json.dumps({"passed":True,"profile":profile,"freshProfile":True,
                    "normalProfileUsed":False,"scrapedByKodi":True,"metadataSupplied":False,"playbackVerified":True,
                    "movie":movie,"artworkBytes":len(raw),"artworkSha256":hashlib.sha256(raw).hexdigest(),
                    "artworkMime":art["mime"],"media_unchanged":True,"remotePosterPreviewNoWrite":True,
                    "remotePosterCancelNoWrite":True,"remotePosterApplied":True,"unrelatedTitleArtPreserved":True,
                    "freshSourceSetupThroughIsolde":True,"sourcePreviewCancelNoWrite":True,"nativeSourceWriteFailureRecovery":True,"capabilityGuideRemoteRoute":True,"kodiMenusRequired":False,
                    "freshPlaybackReturnThroughIsolde":True,"actualKodiResumeSavedAndRestored":True,"preferenceOffLibraryDirect":True,"remoteHomeMoviesRoute":True,"realAudioTrackSelection":True,"realAudioLanguageAndOffset":True,"realSpeedAspectZoom":True,"sourceEditPreservesProgress":True,"remoteMusicSourceBrowsePlayback":True,"seekPosition":position,"storedResume":resume,
                    "preferenceWriteFailureRetained":True,
                    "captures":["mediacapabilities","sourceempty","sourcepreview","sourcesaved","sourcefailed","sourcerecovered","movieart","movieposterpreview","movieposterapplied","moviefreshplaying","moviefreshcontrols","moviefreshaudio","moviefreshseekpreview","moviefreshreturned","sourceprogresspreserved","localplaybackon","localplaybackfailed","localplaybackoff","movieresumed","moviefreshhome","musicsource","musicalbums","musicsongs","musiccontrols","musicreturned"]},indent=2))
                return
            shows = wait(lambda: rpc(directory, "VideoLibrary.GetTVShows", {"properties": ["title"]}).get("tvshows"), "Kodi populated the TV fixture")
            show_id = next(s["tvshowid"] for s in shows if s["title"] == "Isolde Television Fixture")
            def fixture_seasons():
                """Wait for both seasons because Kodi publishes the show before scanning all descendants."""
                rows = rpc(directory, "VideoLibrary.GetSeasons", {"tvshowid": show_id, "properties": ["season"]}).get("seasons", [])
                return rows if {row['season'] for row in rows} == {0, 1} else None

            seasons = wait(fixture_seasons, 'Kodi populated Specials and Season 1', seconds=60)
            if args.local_search:
                def complete_search_import():
                    imported=[]
                    for start in (0,50):
                        imported+=rpc(directory,'VideoLibrary.GetEpisodes',{'tvshowid':show_id,'properties':['season','episode','resume'],'limits':{'start':start,'end':start+50}}).get('episodes',[])
                    return imported if len(imported)==56 else None
                eps=wait(complete_search_import,'Kodi scanned all 56 search fixture episodes',seconds=60)
            else:
                def fixture_episodes_ready():
                    """Require the complete three-episode fixture before sending remote input."""
                    rows=rpc(directory, "VideoLibrary.GetEpisodes", {"tvshowid": show_id,
                        "properties": ["season", "episode", "resume"], "limits":{"start":0,"end":50}}).get("episodes", [])
                    return rows if len(rows)==3 else None

                eps=wait(fixture_episodes_ready,'Kodi populated all three fixture episodes',seconds=60)
            assert len(eps) == (56 if args.local_search else 3)
            if args.local_search:
                network=json.loads((evidence/'network-denial.json').read_text())
                assert network['socketErrnos']==[101,101] and network['unixSocketAvailable'] is True
                assert network['pid']==process.pid
                phases=[];inputs=[]
                def press(name):inputs.append(name);key(shell,name,.08)
                def capture(phase):phases.append(phase);guide_capture(phase)
                run('wmctrl','-i','-a',shell,env=env)
                press('Home');time.sleep(2);capture('localsearchorigin')
                press('s');capture('localsearchentry');press('Return')
                remote_text(press,'fixture');time.sleep(3);capture('localsearchresults')
                for _ in range(60):press('Down')
                capture('localsearchmore');press('Return');time.sleep(2);capture('localsearchnext')
                # The busy result clamps selection to the Previous Episodes row.
                press('Return');time.sleep(2);capture('localsearchprevious')
                for _ in range(60):press('Down')
                press('Return');time.sleep(2);press('Down');press('Return')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='playing','Search result starts real Kodi playback')
                capture('localsearchplaying');key('kodi','Escape')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='ended','Search playback ends')
                time.sleep(2);run('wmctrl','-i','-a',shell,env=env);capture('localsearchplayreturn')
                press('Escape');capture('localsearchreturned')
                for path,digest in hashes.items():assert hashlib.sha256(Path(path).read_bytes()).hexdigest()==digest
                (evidence/'result.json').write_text(json.dumps(dict(passed=True,journey='local-search',freshProfile=True,normalProfileUsed=False,realKodi=True,shows=shows,episodes=eps,network=network,captures=phases,actualInputActions=len(inputs),inputTrace=inputs,mediaUnchanged=True,visualReview='pending'),indent=2))
                print('Evidence: '+str(evidence),flush=True);return
            if args.history:
                phases=[]
                def history_capture(phase):
                    phases.append(phase);print(phase.upper()+"_READY "+str(evidence),flush=True)
                    wait(lambda:(evidence/(phase+"-captured")).exists(),phase+" captured",seconds=110)
                def press(name,count=1):
                    for _ in range(count):key(shell,name,.06)
                    time.sleep(.4)
                def viewed():
                    return rpc(directory,'VideoLibrary.GetEpisodes',{'properties':['title','lastplayed'],
                        'filter':{'field':'lastplayed','operator':'after','value':'1970-01-01'},
                        'sort':{'method':'lastplayed','order':'descending'},'limits':{'start':0,'end':50}}).get('episodes',[])
                def playing_episode_id():
                    """Read the active Kodi episode ID to catch a return to the wrong row."""
                    if rpc(directory,'Isolde.PlaybackStatus').get('state')!='playing':
                        return None
                    item=rpc(directory,'Player.GetItem',{'playerid':1,'properties':[]}).get('item',{})
                    return item.get('id') if item.get('type')=='episode' else None
                assert not viewed(),'Fresh imported fixtures must not masquerade as viewed media'
                run('wmctrl','-i','-a',shell,env=env)
                history_capture('historylibrary')
                # Use the ordinary Isolde library, not a history/date setter.
                press('Up');press('Left',30);press('Right',8);press('Return');time.sleep(1)
                press('Down');press('Return');time.sleep(1);press('Return');time.sleep(1);press('Return')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='playing','Initial real episode playback')
                origin_episode=wait(playing_episode_id,'Kodi reports the episode opened from the themed hierarchy')
                time.sleep(3);history_capture('historyplaying')
                key('kodi','Escape');wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='ended','Actual episode stop')
                watched=wait(viewed,'Kodi-owned lastplayed updated after actual playback')
                assert len(watched)==1 and watched[0].get('lastplayed') and watched[0]['episodeid']==origin_episode
                time.sleep(2);run('wmctrl','-i','-a',shell,env=env);history_capture('episodelibraryreturn')
                press('Return')
                wait(lambda:playing_episode_id()==origin_episode,'Exact episode origin reopens without navigation')
                key('kodi','Escape');wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='ended','Repeated episode playback return')
                if args.episode_return:
                    for path,digest in hashes.items():assert hashlib.sha256(Path(path).read_bytes()).hexdigest()==digest,path
                    (evidence/'result.json').write_text(json.dumps(dict(passed=True,freshProfile=True,normalProfileUsed=False,
                        realKodiPlayback=True,exactEpisodeReturn=True,mediaUnchanged=True,captures=phases),indent=2))
                    return
                # Prepare a known watched episode at the Kodi boundary so this
                # test can isolate the first-unwatched navigation from the editor.
                time.sleep(2);run('wmctrl','-i','-a',shell,env=env)
                def episode_details(episode_id, *properties):
                    """Query the actual Kodi episode, independent of the focused Isolde row."""
                    return rpc(directory,'VideoLibrary.GetEpisodeDetails',{'episodeid':episode_id,
                        'properties':list(properties)})['episodedetails']

                assert rpc(directory,'VideoLibrary.SetEpisodeDetails',{'episodeid':origin_episode,'details':{'playcount':1}})['ok']
                wait(lambda:episode_details(origin_episode,'playcount')['playcount']>0,'Kodi confirmed the watched fixture')
                press('Escape');press('Menu');press('Down');press('Return');history_capture('firstunwatchedseason')
                press('Return');press('Menu');press('Down',2);press('Return');history_capture('firstunwatchedepisode')
                press('Return')
                episode=wait(playing_episode_id,'Installed first-unwatched episode starts playback')
                expected_first=next(row['episodeid'] for row in eps if row['season']==1 and row['episode']==1)
                assert episode==expected_first and episode!=origin_episode
                key('kodi','Escape');wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='ended','Unwatched playback returned')
                time.sleep(2);run('wmctrl','-i','-a',shell,env=env)
                resume_fixture=next(row['episodeid'] for row in eps if row['season']==1 and row['episode']==2)
                if episode_details(resume_fixture,'resume')['resume']['position'] <= 0:
                    # Produce resume state through Kodi playback when the local
                    # NFO scanner omitted the optional saved-position field.
                    rpc(directory,'Isolde.PlayEpisode',{'episodeid':resume_fixture,'resume':False})
                    wait(lambda:playing_episode_id()==resume_fixture,'Playing the resume fixture through Kodi')
                    rpc(directory,'Isolde.PlaybackControl',{'action':'seek','position':205})
                    wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('position',0)>=200,'Kodi playback passed the resume-save threshold')
                    rpc(directory,'Isolde.PlaybackControl',{'action':'stop'})
                    wait(lambda:episode_details(resume_fixture,'resume')['resume']['position']>=200,'Kodi saved the generated progress')
                    time.sleep(2);run('wmctrl','-i','-a',shell,env=env)
                press('Escape');press('Escape');press('Up');press('Left',30);press('Right',2);press('Return')
                history_capture('historyrecentlyadded')
                press('Escape');press('Up');press('Left',30);press('Right',3);press('Return')
                history_capture('historyinprogress')
                saved_position=episode_details(resume_fixture,'resume')['resume']['position']
                assert saved_position>0,'Kodi has no in-progress fixture'
                press('Return');time.sleep(2)
                if rpc(directory,'Isolde.PlaybackStatus').get('state') not in ('starting','playing'):
                    press('Return')  # The optional resume dialog defaults to Resume.
                wait(lambda:playing_episode_id()==resume_fixture,'Continue Watching reopens the real in-progress episode')
                position=rpc(directory,'Player.GetProperties',{'playerid':1,'properties':['time']})['time']
                seconds=position['hours']*3600+position['minutes']*60+position['seconds']
                assert abs(seconds-saved_position)<=5,(seconds,saved_position)
                history_capture('historyresumed')
                key('kodi','Escape');wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='ended','Continue Watching returned')
                time.sleep(2);run('wmctrl','-i','-a',shell,env=env);press('Home');press('Up',12);press('Down',2)
                history_capture('historyupdated')
                press('Menu');history_capture('historyfocused');press('Escape')
                key(shell,'Return',0)
                def history_playback_handoff():
                    """Reject a native focus handoff while the History playback is still opening."""
                    foreground = int(run('xprop','-root','_NET_ACTIVE_WINDOW',env=env,timeout=5).split()[-1],16)
                    state = rpc(directory,'Isolde.PlaybackStatus').get('state')
                    if state != 'playing':
                        assert foreground == int(shell,16), 'Kodi took focus before History playback was ready'
                        return False
                    return any(int(row[0],16)==foreground and 'Kodi' in row[-1] for row in windows())
                wait(history_playback_handoff,'Production History presents the ready Kodi episode')
                history_episode=wait(playing_episode_id,'History card resolves to a Kodi episode')
                history_capture('historyreplaying')
                native_video=next(row[0] for row in windows() if row[-1]=='Kodi')
                options_before=rpc(directory,'Isolde.PlaybackStatus').get('optionsRequest',0)
                key(native_video,'Return')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('optionsRequest',0)!=options_before,
                     'Kodi forwards OK to Isolde from History playback',seconds=8)
                controls=wait(lambda:next((row[0] for row in windows() if row[2]==str(process.pid)
                    and row[-1]=='Isolde playback controls'),None),'History opens Isolde playback controls')
                history_capture('historycontrols')
                key(controls,'Return')
                try:
                    wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='paused','History overlay pauses video',seconds=8)
                except RuntimeError:
                    print('History pause state: '+json.dumps(rpc(directory,'Isolde.PlaybackStatus')),flush=True)
                    raise
                key(controls,'Return')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='playing','History overlay resumes video')
                key(controls,'Escape')
                native_video=next(row[0] for row in windows() if row[-1]=='Kodi')
                key(native_video,'Escape')
                wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='ended','History playback return')
                wait(lambda:int(run('xprop','-root','_NET_ACTIVE_WINDOW',env=env,timeout=5).split()[-1],16)==int(shell,16),
                     'History returns focus to Isolde without a test-forced handoff')
                history_capture('historyreturned')
                press('Return');wait(lambda:playing_episode_id()==history_episode,'Exact history origin reopens without navigation')
                key('kodi','Escape');wait(lambda:rpc(directory,'Isolde.PlaybackStatus').get('state')=='ended','Repeated history playback return')
                time.sleep(2);run('wmctrl','-i','-a',shell,env=env);history_capture('historyrepeatreturn')
                assert history_layout.read_bytes()==history_bytes,'Playback/history must not rewrite the saved layout'
                for path,digest in hashes.items():assert hashlib.sha256(Path(path).read_bytes()).hexdigest()==digest
                (evidence/'result.json').write_text(json.dumps(dict(passed=True,journey='history',freshProfile=True,normalProfileUsed=False,
                    realKodiPlayback=True,kodiOwnedLastplayed=True,historyCardPlayback=True,backgroundHistoryStart=True,exactHistoryReturn=True,
                    exactEpisodeReturn=True,historyControlsPauseResume=True,historyOkOpensControls=True,
                    unassistedHistoryReturn=True,
                    firstUnwatchedSeasonAndEpisode=True, kodiInProgressFixture=True,
                    independentInstances=[dict(count=5,capacity=3),dict(count=1,capacity=1)],layoutUnchanged=True,mediaUnchanged=True,
                    watched=watched,captures=phases),indent=2))
                print('Evidence: '+str(evidence),flush=True);return
            if args.playlists:
                video_queue_modes_confirmed = False
                video_queue_navigation_confirmed = False
                native_library_node_confirmed = False
                native_library_node_authored = False
                playlist_phases = []
                if not args.playlist_playback and not args.playlist_shelf:
                    imported_rule_file = playlists / 'Imported rules.xsp'
                    imported_rule_bytes = (b'<smartplaylist type="tvshows"><name>Imported rules</name>'
                                           b'<rule field="playlist" operator="is"><value>Children</value></rule>'
                                           b'<limit>12</limit></smartplaylist>')
                    imported_rule_file.write_bytes(imported_rule_bytes)
                    nested_child = playlists / 'Nested child.xsp'
                    nested_child.write_text('<smartplaylist type="tvshows"><name>Nested child</name><match>one</match>'
                        '<rule field="title" operator="is"><value>Isolde Television Fixture</value></rule>'
                        '<rule field="title" operator="is"><value>Absent fixture</value></rule></smartplaylist>')
                    node_folder = userdata / 'library/video/Acceptance'
                    node_folder.mkdir(parents=True, exist_ok=True)
                    (node_folder / 'index.xml').write_text('<node><label>Acceptance</label></node>')
                    (node_folder / 'Fixture.xml').write_text('<node type="filter"><label>Fixture node</label>'
                        '<content>tvshows</content><match>all</match><rule field="title" operator="is">'
                        '<value>Isolde Television Fixture</value></rule></node>')
                    try:
                        node_catalog = rpc(directory, 'Isolde.GetLibraryNodes', {'start': 0, 'end': 50})
                    except RuntimeError as error:
                        if not error.args or not isinstance(error.args[0], dict) or error.args[0].get('code') != -32601:
                            raise
                    else:
                        node = next(row for row in node_catalog['nodes'] if row['nodeName'] == 'Acceptance/Fixture.xml')
                        assert node['section'] == 'Acceptance' and node['kind'] == 'shows', node
                        node_page = rpc(directory, 'Isolde.GetLibraryNodeItems', {
                            'name': node['nodeName'], 'kind': node['kind'], 'start': 0, 'end': 50})
                        assert [item['tvshowid'] for item in node_page['tvshows']] == [show_id], node_page
                        native_library_node_confirmed = True
                if args.playlist_playback:
                    receipt = verify_queue_archive('episode', [row['episodeid'] for row in eps])
                    print('KODI_VIDEO_QUEUE_VERIFIED ' + json.dumps(receipt), flush=True)
                playlist_window_reviews = {
                    'playlistreadonly', 'playlistnestedpicker', 'playlistnestedpreview', 'playlistmembers',
                    'playlistpointerdraft', 'playliststalefailed', 'playlistdelete', 'playlistaddmember',
                    'playlistshelf', 'librarynodecatalog', 'librarynoderesults', 'librarynodereturned',
                    'librarynodedraft', 'librarynodepreview', 'librarynodesaved',
                }
                capture_playlist_window = None

                def playlist_capture(phase):
                    """Keep framebuffer proof and an owned-window frame for playlist UI review."""
                    nonlocal capture_playlist_window
                    if not args.playlist_playback and not args.playlist_shelf and phase in playlist_window_reviews:
                        if capture_playlist_window is None:
                            capture_playlist_window = runpy.run_path(str(Path(__file__).with_name(
                                'home-components-acceptance.py')))['capture_x11_window']
                        assert any(row[0] == shell and row[2] == str(process.pid) for row in windows())
                        capture_playlist_window(x11, display, int(shell, 16), evidence / f'window-{phase}.png')
                    print(phase.upper()+"_READY "+str(evidence),flush=True)
                    wait(lambda:(evidence/(phase+"-captured")).exists(),phase+" captured",seconds=110)
                    playlist_phases.append(phase)
                def press(name,count=1):
                    for _ in range(count):key(shell,name,0.05)
                    time.sleep(.3)
                run("wmctrl","-i","-a",shell,env=env)
                press("Up");press("Left",20);press("Right",8);press("Return");time.sleep(1)
                if native_library_node_confirmed:
                    # Exercise new node readback early from the seeded library before playlist management.
                    press('Up',20);press('Right',20);press('Return')  # Library nodes is the last library toolbar action.
                    press('Down');playlist_capture('librarynodecatalog');press('Return')
                    playlist_capture('librarynoderesults');press('Escape');playlist_capture('librarynodereturned')
                    press('Up',20);press('Left',20);press('Right');press('Return')  # Use the indexed TV Shows library.
                    def library_node_snapshot():
                        """Record the current node identities and bytes to detect writes during preview."""
                        rows = rpc(directory, 'Isolde.GetLibraryNodes', {'start': 0, 'end': 50})['nodes']
                        return {row['nodeName']: hashlib.sha256(
                            (userdata / 'library/video' / row['nodeName']).read_bytes()).hexdigest()
                            for row in rows}

                    nodes_before = library_node_snapshot()
                    press('Up',20);press('Right',20);press('Left');press('Return')
                    playlist_capture('librarynodedraft')
                    press('Down',3);press('Return');press('Return');press('Down');press('Return')
                    press('Down',2);press('Return');remote_text(press,'fixture')
                    press('Escape');press('Down',7);press('Return');playlist_capture('librarynodepreview');press('Escape')
                    assert library_node_snapshot() == nodes_before, 'Opening or previewing changed saved Kodi nodes'
                    press('Down',8);press('Return')

                    def authored_node():
                        """Find the exact new Kodi profile node after remote Save."""
                        rows = rpc(directory, 'Isolde.GetLibraryNodes', {'start': 0, 'end': 50})['nodes']
                        return next((row for row in rows if row['nodeName'] not in nodes_before
                                     and row['title'] == 'New library node' and row['kind'] == 'shows'), None)

                    saved_node = wait(authored_node, 'Kodi listed the node authored through Isolde')
                    draft_path = userdata / 'library/video' / saved_node['nodeName']
                    node_definition = ET.fromstring(draft_path.read_bytes())
                    node_rule = node_definition.find('rule')
                    assert node_rule.attrib == {'field': 'title', 'operator': 'contains'}
                    assert node_rule.findtext('value') == 'fixture'
                    try:
                        authored_page = rpc(directory, 'Isolde.GetLibraryNodeItems', {
                            'name': saved_node['nodeName'], 'kind': 'shows', 'start': 0, 'end': 50})
                    except RuntimeError:
                        print('Kodi could not open this saved fixture node: ' + ET.tostring(
                            node_definition, encoding='unicode'), flush=True)
                        raise
                    assert [item['tvshowid'] for item in authored_page['tvshows']] == [show_id], authored_page
                    saved_rows = rpc(directory, 'Isolde.GetLibraryNodes', {'start': 0, 'end': 50})['nodes']
                    saved_index = next(index for index, row in enumerate(saved_rows)
                                       if row['nodeName'] == saved_node['nodeName'])
                    press('Up',20);press('Down',saved_index+1);press('Return')
                    playlist_capture('librarynodesaved')
                    native_library_node_authored = True
                    press('Up',20);press('Left',20);press('Right');press('Return')  # Restore the TV Shows toolbar for playlist work.
                press("Up");press("Left",20);press("Right",6);press("Return")
                if not args.playlist_shelf:
                    def manage_playlist(name):
                        """Open the named Kodi playlist after the four library actions."""
                        current=rpc(directory,'Isolde.GetPlaylists')['playlists']
                        index=next(i for i,row in enumerate(current) if row['playlistName']==name)
                        press('Up',30);press('Down',index+4);press('Return');time.sleep(.5)
                        assert rpc(directory,'Isolde.PlaybackStatus')['state'] not in ('starting','playing','paused'), 'Playlist management unexpectedly started playback'
                    if args.playlist_playback:
                        press("Escape");press("Right");press("Return")
                        manage_playlist(receipt['name'])
                        press('Down', 4);press('Return')  # Review the saved queue replacement.
                        press('Down', 2);playlist_capture('videoqueuereview')
                        press('Return')  # Restore queue and play.
                        wait(lambda:rpc(directory, 'Isolde.PlaybackStatus')['state'] == 'playing',
                             'Isolde started the restored video queue')
                        assert_playing_archived_queue(receipt, 1)
                        queue_options = rpc(directory, 'Isolde.GetPlaybackOptions')
                        if 'shuffled' in queue_options and 'repeat' in queue_options:
                            assert queue_options['shuffled'] is False and queue_options['repeat'] == 'off', queue_options
                            wait(lambda: rpc(directory, 'Isolde.PlaybackStatus').get('position', 0) > 0,
                                 'Restored video timeline advances before remote input')
                            request_before = rpc(directory, 'Isolde.PlaybackStatus').get('optionsRequest', 0)
                            key('kodi', 'Return')
                            wait(lambda: rpc(directory, 'Isolde.PlaybackStatus').get('optionsRequest', 0) != request_before,
                                 'Restored video received the remote OK action', seconds=10)
                            queue_controls = wait(lambda: next((row[0] for row in windows()
                                if row[2] == str(process.pid) and row[-1] == 'Isolde playback controls'), None),
                                'Themed controls opened for restored video queue')
                            playlist_capture('videoqueuecontrols')
                            if rpc(directory, 'Isolde.PlaybackStatus').get('queueNext') is True:
                                for position, steps, phase in (
                                        (1, 9, 'videoqueuenextone'), (2, 10, 'videoqueuenexttwo'),
                                        (1, 2, 'videoqueuepreviousone'), (0, 2, 'videoqueuepreviouszero')):
                                    for _ in range(16):key(queue_controls, 'Up', .05)
                                    for _ in range(steps):key(queue_controls, 'Down', .12)
                                    playlist_capture(phase)
                                    key(queue_controls, 'Return')
                                    wait(lambda: playing_queue_position(receipt, 1, position),
                                         f'Kodi selected native video queue position {position}')
                                video_queue_navigation_confirmed = True
                            # The queue modes sit between Chapters and Next in the video transport.
                            for _ in range(16):key(queue_controls, 'Up', .05)
                            for _ in range(7):key(queue_controls, 'Down', .15)
                            playlist_capture('videoqueueshuffle')
                            for shuffled in (True, False):
                                key(queue_controls, 'Return')
                                wait(lambda: rpc(directory, 'Isolde.GetPlaybackOptions').get('shuffled') is shuffled,
                                     f'Kodi confirmed video shuffle {shuffled}')
                            key(queue_controls, 'Down')
                            playlist_capture('videoqueuerepeat')
                            for repeat in ('one', 'all', 'off'):
                                key(queue_controls, 'Return')
                                wait(lambda: rpc(directory, 'Isolde.GetPlaybackOptions').get('repeat') == repeat,
                                     f'Kodi confirmed video repeat {repeat}')
                            video_queue_modes_confirmed = True
                            key(queue_controls, 'Escape')
                        rpc(directory, 'Isolde.PlaybackControl', {'action': 'stop'})
                        wait(lambda:rpc(directory, 'Isolde.PlaybackStatus')['state'] == 'ended',
                             'Kodi stopped the restored video queue')
                        wait(lambda: int(run('xprop', '-root', '_NET_ACTIVE_WINDOW', env=env, timeout=5)
                                         .strip().split()[-1], 16) == int(shell, 16),
                             'Restored video playback returned focus to Isolde')
                        playlist_capture('videoqueuereturned')
                        press('Escape')  # Return to the catalog for the remaining playlist journey.
                    else:
                        playlist_capture("playlistname")
                        press("Escape")
                        assert not list((userdata/"playlists/video").glob("Isolde-*.xsp")),"Cancel must not create a playlist"
                        press("Return")
                        remote_text(press,"1")  # Production keyboard layout, including its actual Done action.
                        created=wait(lambda:list((userdata/"playlists/video").glob("Isolde-*.xsp")),"Playlist saved from Isolde UI")
                        assert len(created)==1
                        definition=ET.fromstring(created[0].read_bytes())
                        assert definition.attrib["type"]=="tvshows" and definition.findtext("name")=="1"
                        playlist_capture("playlistsaved")
                        press("Escape");press("Right");press("Return");time.sleep(1)
                        playlist_capture("playlistcatalog")
                        catalog=rpc(directory,"Isolde.GetPlaylists")["playlists"]
                        assert any(p["playlistName"]=="Fixture episodes.xsp" for p in catalog)
                        read_only = rpc(directory, 'Isolde.PreviewPlaylistRule', {'name': imported_rule_file.name, 'load': True})
                        assert read_only == {'inspection': {'title': 'Imported rules',
                            'rows': ['playlist is · Children', 'limit · 12']}}, read_only
                        manage_playlist(imported_rule_file.name)
                        press('Down', 4);press('Return');playlist_capture('playlistreadonly')
                        press('Down');press('Return');press('Escape');press('Escape')
                        assert imported_rule_file.read_bytes() == imported_rule_bytes
                        nested_draft = {'title': 'nested', 'kind': 'shows', 'match': 'all',
                            'sort': 'title', 'direction': 'ascending', 'rules': [
                            {'field': 'playlist', 'operator': 'is', 'value': nested_child.name},
                            {'field': 'title', 'operator': 'contains', 'value': 'fixture'}]}
                        before_preview = {path.name: path.read_bytes() for path in playlists.glob('*.xsp')}
                        press('Up',30);press('Return')  # New smart playlist from the Kodi catalog.
                        press('Return');remote_text(press,nested_draft['title'])
                        press('Down',3);press('Return');press('Return');press('Down',7);press('Return')
                        press('Down',2);press('Return')  # Select a saved smart playlist as a rule value.
                        references = [row['playlistName'] for row in rpc(directory, 'Isolde.GetPlaylists')['playlists']
                                      if row['playlistName'].lower().endswith('.xsp')]
                        press('Down',references.index(nested_child.name)+1);playlist_capture('playlistnestedpicker')
                        press('Return');press('Escape')
                        press('Down',3);press('Return');press('Return');press('Down');press('Return')
                        press('Down',2);press('Return');remote_text(press,'fixture');press('Escape')
                        press('Down',8);press('Return');playlist_capture('playlistnestedpreview')
                        assert {path.name: path.read_bytes() for path in playlists.glob('*.xsp')} == before_preview
                        press('Escape');press('Down',9);press('Return')
                        authored = wait(lambda: [path for path in playlists.glob('Isolde-*.xsp')
                                                 if path.name not in before_preview], 'Remote saved the nested playlist')
                        assert len(authored) == 1, authored
                        nested = authored[0].name
                        saved_nested = rpc(directory, 'Isolde.PreviewPlaylistRule', {'name': nested, 'load': True})
                        assert saved_nested['draft'] == nested_draft, saved_nested
                        wait(lambda: any(row['playlistName'] == nested for row in
                            rpc(directory, 'Isolde.GetPlaylists')['playlists']), 'Kodi catalog indexed the newly saved nested playlist')
                        reopened = wait(lambda: rpc(directory, 'Isolde.GetPlaylistItems', {
                            'name': nested, 'kind': 'shows', 'start': 0, 'end': 50})['tvshows'],
                            'Kodi opened the newly saved nested playlist')
                        assert [item['tvshowid'] for item in reopened] == [show_id], reopened
                        assert rpc(directory, 'Isolde.DeletePlaylist', {'name': nested})['deleted'] is True
                        press('Up',30);press('Down',2);press('Return')  # The next controls use the refreshed catalog order.
                        manage_playlist(created[0].name)
                        saved_items=rpc(directory,"Isolde.GetPlaylistItems",{"name":created[0].name,"kind":"shows","start":0,"end":50})["tvshows"]
                        assert {i["tvshowid"] for i in saved_items}=={show_id}
                        result=rpc(directory,"Isolde.GetPlaylistItems",{"name":"Fixture episodes.xsp","kind":"shows","start":0,"end":50})
                        items=result["tvshows"]
                        assert len(items)==3 and {i["episodeid"] for i in items}=={i["episodeid"] for i in eps}
                        assert all(i["playlistMediaType"]=="episode" and "file" not in i for i in items)
                        original_playlist=created[0].read_bytes()
                        press('Down');press('Return');press('Return');press('Escape')
                        assert created[0].read_bytes()==original_playlist,'Rename cancellation changed the definition'
                        press('Down');press('Return');press('Return');remote_text(press,'renamed.xsp')
                        renamed=playlists/'renamed.xsp'
                        wait(lambda:renamed.exists() and not created[0].exists(),'Remote rename committed without losing the original')
                        assert ET.fromstring(renamed.read_bytes()).findtext('name')=='renamed'
                        manage_playlist(renamed.name);press('Down');press('Return');press('Return')
                        remote_text(press,collision_file.name)
                        time.sleep(2);playlist_capture('playlistcollision')
                        assert renamed.exists() and collision_file.read_bytes()==collision_bytes,'Collision destroyed a playlist'
                        manage_playlist(renamed.name);press('Down',4);press('Return');time.sleep(.5);press('Escape')
                        rename_bytes=renamed.read_bytes()
                        assert b'<rule' not in rename_bytes,'Cancelled rule draft changed the saved definition'
                        # Draft a title rule and check the real read-only preview before saving.
                        press('Return');time.sleep(.5)
                        press('Down',3);press('Return');press('Return');press('Down');press('Return')
                        press('Down',2);press('Return')
                        remote_text(press,'fixture')
                        press('Escape');press('Down',7);press('Return');time.sleep(2);playlist_capture('playlistrules')
                        assert renamed.read_bytes()==rename_bytes,'Preview wrote the playlist'
                        press('Escape');press('Down',8);press('Return')
                        wait(lambda:ET.fromstring(renamed.read_bytes()).findtext('rule/value')=='fixture','Reviewed rule replacement committed')
                        manage_playlist(renamed.name);press('Down',2);press('Return');press('Down',2);press('Return');press('Down',3);press('Return');press('Down')
                        sort_bytes=renamed.read_bytes();playlist_capture('playlistorder')
                        assert renamed.read_bytes()==sort_bytes,'Order preview wrote the playlist'
                        press('Return')
                        wait(lambda:(order:=ET.fromstring(renamed.read_bytes()).find('order')) is not None and order.text=='dateadded' and order.get('direction')=='descending','Smart playlist order saved remotely')
                        manage_playlist(member_file.name);press('Down',2);press('Return');time.sleep(1)
                        member_before=member_file.read_bytes()
                        press('Down',2);press('Return');press('Down',2);playlist_capture('playlistmembers')
                        assert member_file.read_bytes()==member_before,'Moving a member wrote before Save'
                        press('Escape');press('Escape')
                        assert member_file.read_bytes()==member_before,'Member move cancellation changed the saved order'
                        press('Down',2);press('Return');time.sleep(1);press('Down',2);press('Return');press('Down',2);press('Return');press('Return')
                        expected_members=('#EXTM3U\n'+member_records[1]+member_records[2]+member_records[0]).encode()
                        wait(lambda:member_file.read_bytes()==expected_members,'Complete D-pad member order saved with matching metadata')
                        # Move the final entry back to the top by remote so the
                        # pointer journey starts with identical saved bytes.
                        manage_playlist(member_file.name);press('Down',2);press('Return');time.sleep(1)
                        press('Down',4);press('Return');press('Up',2);press('Return');press('Return')
                        wait(lambda:member_file.read_bytes()==member_before,'Remote returned the test playlist to its initial order')
                        manage_playlist(member_file.name);press('Down',2);press('Return');time.sleep(1)
                        def click_member_row(y):
                            """Exercise Qt's pointer path through X11 on the active fixture window."""
                            assert any(row[0]==shell and row[2]==str(process.pid) for row in windows())
                            run('wmctrl','-i','-a',shell,env=env,timeout=5)
                            wait(lambda: int(run('xprop','-root','_NET_ACTIVE_WINDOW',env=env,timeout=5)
                                            .strip().split()[-1],16)==int(shell,16),
                                 'Playlist fixture owns pointer input',seconds=6)
                            geometry=next(line.split() for line in run('wmctrl','-lG',env=env,timeout=5).splitlines()
                                          if int(line.split()[0],16)==int(shell,16))
                            width,height=map(int,geometry[4:6])
                            assert 0<=175<width and 0<=y<height
                            x,y_root=ctypes.c_int(),ctypes.c_int()
                            child=ctypes.c_ulong()
                            assert x11.XTranslateCoordinates(display,int(shell,16),x11.XDefaultRootWindow(display),
                                    175,y,ctypes.byref(x),ctypes.byref(y_root),ctypes.byref(child))
                            print(f'Playlist pointer target {shell} at root {x.value},{y_root.value}',flush=True)
                            # Direct both native button events to the verified Qt client.
                            # XWayland keyboard activation does not grant XTest pointer focus.
                            for event_type,mask,button_state in ((4,4,0),(5,8,256)):
                                event = Event()
                                event.key = KeyEvent(type=event_type,send_event=1,display=display,
                                                     window=int(shell,16),root=x11.XDefaultRootWindow(display),
                                                     subwindow=0,x=175,y=y,x_root=x.value,y_root=y_root.value,
                                                     state=button_state,keycode=1,same_screen=1)
                                assert x11.XSendEvent(display,int(shell,16),0,mask,ctypes.byref(event))
                                x11.XSync(display,0)
                                if errors:
                                    errors.clear()
                                    raise RuntimeError('Playlist window changed during pointer input')
                                time.sleep(.08)
                            time.sleep(.35)

                        playlist_capture('playlistpointerbefore')
                        click_member_row(270);click_member_row(400)
                        playlist_capture('playlistpointerdraft')
                        assert member_file.read_bytes()==member_before,'Pointer placement wrote without Save'
                        click_member_row(140)
                        wait(lambda:member_file.read_bytes()==expected_members,'Pointer and remote produced identical playlist bytes')
                        manage_playlist(member_file.name);press('Down',2);press('Return');time.sleep(1)
                        press('Down',2);press('Return');press('Down');press('Return')
                        stale_bytes=expected_members+b'# Updated by an independent editor\n'
                        member_file.write_bytes(stale_bytes)
                        press('Return');time.sleep(2);playlist_capture('playliststalefailed')
                        assert member_file.read_bytes()==stale_bytes,'Stale Save overwrote independently updated playlist bytes'
                        member_file.write_bytes(expected_members)
                        press('Return');time.sleep(1)  # Explicitly reload after reviewing the stale draft.
                        press('Down',2);press('Menu');playlist_capture('playlistremovecancel');press('Escape')
                        assert member_file.read_bytes()==expected_members,'Cancelled removal deleted a playlist member'
                        press('Menu');press('Down');press('Return')
                        remaining_members=('#EXTM3U\n'+member_records[2]+member_records[0]).encode()
                        wait(lambda:member_file.read_bytes()==remaining_members,'Remote removed the reviewed member without touching media')
                        manage_playlist(renamed.name);press('Down',3);press('Return');press('Escape')
                        assert renamed.exists(),'Delete cancellation removed the definition'
                        manage_playlist(renamed.name);press('Down',3);press('Return');playlist_capture('playlistdelete');press('Return')
                        wait(lambda:not renamed.exists(),'Confirmed playlist deletion removed only its definition')
                        assert collision_file.read_bytes()==collision_bytes and member_file.read_bytes()==remaining_members
                        title_file=playlists/'Fixture episodes.xsp'
                        original_rules=[ET.tostring(rule) for rule in ET.fromstring(title_file.read_bytes()).findall('rule')]
                        manage_playlist(title_file.name);press('Down',5);press('Return');remote_text(press,'same shelf')
                        wait(lambda:ET.fromstring(title_file.read_bytes()).findtext('name')=='same shelf','Displayed title changed in place')
                        assert [ET.tostring(rule) for rule in ET.fromstring(title_file.read_bytes()).findall('rule')]==original_rules
                    # Open the real episode playlist through the existing management UI.
                    manage_playlist('Fixture episodes.xsp');press("Return");time.sleep(2)
                    playlist_capture("playlistlibrary")
                    if not args.playlist_playback:
                        press('Down');press('Menu');press('Menu');playlist_capture('playlistaddmember')
                        member_catalog=[row for row in rpc(directory,'Isolde.GetPlaylists')['playlists']
                                        if row['playlistName'].lower().endswith(('.m3u','.m3u8'))]
                        focus=next(i for i,row in enumerate(member_catalog) if row['playlistName']==member_file.name)
                        press('Down',focus);press('Return')
                        def playable_appended_member():
                            """Compare the appended path with Kodi's identified episode, never a numeric placeholder."""
                            content=member_file.read_bytes()
                            if not content.startswith(remaining_members) or content==remaining_members:
                                return False
                            path=Path(content.decode().splitlines()[-1])
                            return path in member_paths and path.is_file()

                        wait(playable_appended_member,'Remote appended a playable Kodi episode file')
                        press('Escape');press('Up')
                    press("Down");press("Return")
                    def playlist_video_presented():
                        """Wait for Kodi to advance the video before interacting with its fullscreen keymap."""
                        state = rpc(directory, 'Isolde.PlaybackStatus')
                        return state.get('state') == 'playing' and state.get('canSeek') is True and state.get('position', 0) >= 4
                    wait(playlist_video_presented, 'Real playlist video timeline is advancing')
                    playlist_capture("playlistplaying")
                    def controls_window():
                        return next((row[0] for row in windows() if row[2]==str(process.pid) and row[-1]=='Isolde playback controls'),None)
                    native_video = next(row[0] for row in windows() if row[-1] == 'Kodi')
                    request_before = rpc(directory, 'Isolde.PlaybackStatus').get('optionsRequest', 0)
                    key(native_video, 'Return')
                    wait(lambda:rpc(directory, 'Isolde.PlaybackStatus').get('optionsRequest', 0) != request_before,
                         'Kodi published the playlist OK action through the private bridge', seconds=10)
                    controls=wait(controls_window,'Native OK opened the owned Isolde playback controls')
                    key(controls,'Return')
                    wait(lambda:rpc(directory,"Isolde.PlaybackStatus").get("state")=="paused","Real playlist episode paused")
                    playlist_capture("playlistpaused")
                    if args.playlist_playback:
                        def paused_timeline():
                            """Read Kodi's authoritative clock while playback cannot drift."""
                            current = rpc(directory, "Isolde.PlaybackStatus")
                            if current.get("state") != "paused" or current.get("canSeek") is not True:
                                return None
                            position, duration = current.get("position"), current.get("duration")
                            return current if type(position) is int and type(duration) is int else None

                        paused = wait(paused_timeline, "Paused Kodi video exposes a seekable duration")
                        position = paused["position"]
                        assert position + 10 < paused["duration"], paused
                        key(controls, "Right")
                        playlist_capture("playlistseekpreview")
                        assert paused_timeline()["position"] == position, "Seek preview changed Kodi's clock"
                        key(controls, "Escape")
                        playlist_capture("playlistseekcancel")
                        assert paused_timeline()["position"] == position, "Cancelling seek changed Kodi's clock"
                        assert controls_window(), "Back from seek preview closed the playback controls"
                        key(controls, "Right")
                        key(controls, "Return")
                        wait(lambda: (current := paused_timeline()) and abs(current["position"] - (position + 10)) <= 1,
                             "Remote Confirm applied the previewed seek in Kodi")
                        playlist_capture("playlistseekcommitted")
                    before_item=rpc(directory,'Player.GetItem',{'playerid':1,'properties':[]})['item']
                    playlist_capture('playlistcontrols')
                    for _ in range(12):key(controls,'Down',.08)
                    key(controls,'Up',.08)
                    key(controls,'Return')
                    playlist_capture('playlistinfo')
                    if args.playlist_playback:
                        info = paused_timeline()
                        assert info and isinstance(info.get("title"), str) and info["title"], (
                            "Kodi did not supply a title and paused timeline for Information", info)
                        key(controls, 'Right')
                        playlist_capture("playlistinfopreview")
                        assert paused_timeline()["position"] == info["position"], "Information preview moved Kodi's clock"
                        key(controls, 'Escape')
                        playlist_capture("playlistinfocancel")
                        assert paused_timeline()["position"] == info["position"], "Information cancellation moved Kodi's clock"
                    key(controls,'Escape')
                    # Reach the edge even when queue modes and both adjacent actions are present.
                    for _ in range(20):key(controls,'Up',.08)
                    key(controls,'Return');key(controls,'Down');key(controls,'Return')
                    wait(lambda:rpc(directory,'Isolde.GetPlaybackOptions').get('view')=='zoom','Remote picture-size choice applied by Kodi')
                    playlist_capture('playlistpicture')
                    if rpc(directory,'Isolde.GetPlaybackOptions').get('subtitleEnabled') is True:
                        rpc(directory,'Isolde.SetPlaybackOption',{'kind':'subtitle','value':'off'})
                    wait(lambda:rpc(directory,'Isolde.GetPlaybackOptions').get('subtitleEnabled') is False,
                         'Fixture starts the subtitle check with subtitles off', seconds=12)
                    key(controls,'Escape')
                    for _ in range(20):key(controls,'Down',.08)
                    for _ in range(2):key(controls,'Up',.08)
                    key(controls,'Return')
                    wait(lambda:rpc(directory,'Isolde.GetPlaybackOptions')['subtitles'],'Kodi discovered the local subtitle fixture')
                    key(controls,'Down');key(controls,'Return')
                    wait(lambda:rpc(directory,'Isolde.GetPlaybackOptions')['subtitleEnabled'],'Remote enabled the local subtitle')
                    key(controls,'Up');key(controls,'Return')
                    wait(lambda:rpc(directory,'Isolde.GetPlaybackOptions').get('subtitleEnabled') is False,
                         'Remote disabled the local subtitle', seconds=12)
                    assert rpc(directory,'Player.GetItem',{'playerid':1,'properties':[]})['item']['id'] == before_item['id']
                    key(controls,'Escape')
                    for _ in range(20):key(controls,'Down',.08)
                    for _ in range(3):key(controls,'Up',.08)
                    key(controls,'Return')
                    def current_episode():
                        if not playlist_video_presented():return None
                        return rpc(directory,'Player.GetItem',{'playerid':1,'properties':[]}).get('item')
                    wait(lambda:(item if (item:=current_episode()) and item.get('id')!=before_item['id'] else None),'Remote Next opened another actual playlist episode')
                    playlist_capture('playlistnext')
                    key('kodi','Menu');controls=wait(controls_window,'Playback controls reopened on next episode')
                    key(controls,'Up',.08)
                    key(controls,'Return')
                    wait(lambda:(item if (item:=current_episode()) and item.get('id')==before_item['id'] else None),'Remote Previous restored the original actual episode')
                    key('kodi','Menu');controls=wait(controls_window,'Playback controls reopened on original episode')
                    key(controls,'Escape');time.sleep(.5)
                    active_window=run('xprop','-root','_NET_ACTIVE_WINDOW',env=env,timeout=5).strip().split()[-1]
                    assert int(active_window,16)==int(next(row[0] for row in windows() if 'Kodi' in row[-1]),16),'Closing controls did not restore native playback focus'
                    # Kodi logs rejected input during the OSD closing animation.
                    # Let that animation settle before the managed Back -> Stop key.
                    time.sleep(3)
                    key("kodi","Escape")
                    wait(lambda:rpc(directory,"Isolde.PlaybackStatus").get("state")=="ended","Real playlist episode stopped")
                    run("wmctrl","-i","-a",shell,env=env);time.sleep(1)
                    playlist_capture("playlistreturned")
                    if args.playlist_playback:
                        # Open the full Kodi interface through Settings with the default Isolde frontend.
                        press('Home');press('Up',20);press('Left',20);press('Return')
                        press('Up',20)
                        # Right moves from a category to its rows and opens a row.
                        press('Right');press('Right')
                        playlist_capture('playlistsettingsdirectional')
                        press('Escape');press('Escape')
                        # Enter Skins with Right, then preview a different skin without using it.
                        press('Down',2);press('Right');press('Down',2);press('Return')
                        playlist_capture('playlistskinhomepreview')
                        press('Down',2)
                        playlist_capture('playlistskinsaverpreview')
                        press('Escape');press('Escape')
                        press('Up',20)
                        press('Down', settings_category_index('media'))
                        playlist_capture('playlistsettingspreview')
                        press('Right')
                        press('Down',5);press('Return')
                        def interactive_kodi():
                            """Distinguish the foreground native app from a minimized library window."""
                            active=run('xprop','-root','_NET_ACTIVE_WINDOW',env=env,timeout=5).strip().split()[-1]
                            return next((row[0] for row in windows() if 'Kodi' in row[-1] and int(active,16)==int(row[0],16)),None)
                        native_window=wait(interactive_kodi,'Kodi opened directly from Isolde mode',seconds=45)
                        playlist_capture('playlistnativekodi')
                        run('wmctrl','-i','-c',native_window,env=env,timeout=5)
                        wait(lambda:all(row[0]!=native_window for row in windows()),'Native Kodi window closed',seconds=30)
                        def returned_library():
                            """Require the managed bridge to answer again after native Kodi releases the home."""
                            try:return rpc(directory,'Isolde.PlaybackStatus').get('state')=='idle'
                            except (OSError,RuntimeError,ValueError):return False
                        wait(returned_library,'Isolde library resumed after native Kodi exit',seconds=45)
                        for path,digest in hashes.items():
                            assert hashlib.sha256(Path(path).read_bytes()).hexdigest()==digest
                        (evidence/"result.json").write_text(json.dumps(dict(passed=True, realKodi=True,
                            remotePictureSize=True, remoteSubtitles=True, realNextPrevious=True,
                            controlsCloseRestoresVideoFocus=True, directKodiOpenAndReturn=True,
                            remoteSeekPreviewCancelCommit=True, playbackInformationKeepsKodiPaused=True,
                            restoredVideoQueuePlayed=True, videoQueueOrderPreserved=True, restoredVideoQueueFocusReturned=True,
                            remoteVideoQueueModesConfirmed=video_queue_modes_confirmed,
                            remoteNativeQueueNavigationConfirmed=video_queue_navigation_confirmed,
                            phases=playlist_phases,
                            mediaUnchanged=True)))
                        return
                from importlib.machinery import SourceFileLoader
                studio_path=Path(__file__).with_name('home-components-acceptance.py')
                studio_spec=importlib.util.spec_from_loader('playlist_studio',SourceFileLoader('playlist_studio',str(studio_path)))
                studio=importlib.util.module_from_spec(studio_spec);studio_spec.loader.exec_module(studio)
                layout=config/'profiles'/profile/'home-layout.json'
                press('Home');press('Up',20);press('Right');press('Return')
                studio.studio_page_menu(layout,press,'add');studio.studio_catalog_family(press,'library')
                press('Down',30);press('Return')  # Last packaged media choice: Shows Â· Kodi playlist.
                playlist_capture('playlistpicker')
                catalog=rpc(directory,'Isolde.GetPlaylists')['playlists']
                index=next(i for i,row in enumerate(catalog) if row['playlistName']=='Fixture episodes.xsp')
                press('Down',index+1);press('Return');playlist_capture('playlistshelfplacement');press('Return')
                studio.studio_page_menu(layout,press,'apply');press('Return')
                def saved_playlist_shelf():
                    if not layout.is_file():return False
                    document=json.loads(layout.read_text())
                    return any(item.get('presentation',{}).get('libraryView')=='playlist' and
                        item.get('presentation',{}).get('libraryValue')=='Fixture episodes.xsp'
                        for item in document.get('components',[])+document.get('items',[]))
                wait(saved_playlist_shelf,'Studio saved the real Kodi playlist shelf')
                press('Escape',3);press('Home');playlist_capture('playlistshelf')
                for path,digest in hashes.items():assert hashlib.sha256(Path(path).read_bytes()).hexdigest()==digest
                if args.playlist_shelf:
                    (evidence/"result.json").write_text(json.dumps(dict(passed=True,savedPlaylistShelf=True,mediaUnchanged=True)))
                    return
                (evidence/"result.json").write_text(json.dumps({"passed":True,"profile":profile,"real_kodi_saved_playlist":True,"playlist_creation_ui_verified":True,"playlist_cancel_no_write":True,"rename_collision_preserved":True,"remote_rule_preview_confirm":True,"importedRulesReadOnlyAndPreserved":True,"nestedRulesPreviewAndReopen":True,"nativeLibraryNodeReadback":native_library_node_confirmed,"nativeLibraryNodeAuthored":native_library_node_authored,"phases":playlist_phases,"smart_sort_saved":True,"member_reorder_remote_cancel_commit":True,"member_pointer_parity":True,"member_stale_save_preserved":True,"member_add_remove":True,"stableShelfIdentity":True,"delete_cancel_confirm":True,"episodes":len(items),"play_pause_stop":True,"media_unchanged":True,"normal_profile_used":False,"picker_ui_verified":True,"nativeMenuOwnedIsoldeControls":True,"remotePictureSize":True,"remoteSubtitleEnabled":True,"remoteSubtitleOff":True,"realNextPrevious":True,"controlsCloseRestoresVideoFocus":True},indent=2))
                print("Evidence: "+str(evidence),flush=True);return
            art = wait(lambda: (a if (a := rpc(directory, "Isolde.GetArtwork", {"kind": "tvshow", "id": show_id})).get("data") else None), "Kodi local artwork ready")
            artwork = base64.b64decode(art["data"])
            assert artwork and art["mime"] in {"image/png", "image/jpeg"}
            (evidence / ("artwork.png" if art["mime"] == "image/png" else "artwork.jpg")).write_bytes(artwork)
            print("Real Kodi seasons, episodes and local artwork passed", flush=True)
            run("wmctrl", "-i", "-a", shell, env=env)
            if args.pages:
                started=time.monotonic();input_trace=[];capture_trace=[]
                layout=config/"profiles"/profile/"home-layout.json"
                defaults=json.loads(config_file("default-home-layout.json").read_text())
                from importlib.machinery import SourceFileLoader
                studio_path=Path(__file__).with_name('home-components-acceptance.py')
                studio_spec=importlib.util.spec_from_loader('pages_studio',SourceFileLoader('pages_studio',str(studio_path)))
                studio=importlib.util.module_from_spec(studio_spec);studio_spec.loader.exec_module(studio)
                def press(name,count=1):
                    for _ in range(count):
                        input_trace.append({"target":"shell","name":name,"elapsedSeconds":time.monotonic()-started});key(shell,name,0.07)
                    time.sleep(0.4)
                def captured(phase):
                    print(phase.upper()+"_READY "+str(evidence),flush=True)
                    wait(lambda:(evidence/(phase+"-captured")).exists(),phase+" captured",seconds=150)
                    capture_trace.append({"phase":phase,"actions":len(input_trace),"elapsedSeconds":time.monotonic()-started})
                def menu(action,extra=0):
                    document=json.loads(layout.read_text()) if layout.exists() else defaults
                    if action=="root":
                        press("Up",30);press("Down",2);press("Return")
                    else:
                        studio.studio_page_menu(layout,press,action,extra)
                def apply(extra=0):
                    menu("apply",extra);press("Return")
                def enter_editor():
                    run("wmctrl","-i","-a",shell,env=env)
                    x11.XSetInputFocus(display,int(shell,16),2,0);x11.XSync(display,0)
                    x11.XGetInputFocus.argtypes=[ctypes.c_void_p,ctypes.POINTER(ctypes.c_ulong),ctypes.POINTER(ctypes.c_int)]
                    def focused():
                        target=ctypes.c_ulong();mode=ctypes.c_int()
                        x11.XGetInputFocus(display,ctypes.byref(target),ctypes.byref(mode))
                        return target.value==int(shell,16)
                    wait(focused,"Studio page journey owns shell focus")
                    document=json.loads(layout.read_text()) if layout.exists() else defaults
                    controls=document.get("composition",{}).get("headerControls",["settings","edit"])
                    if "edit" not in controls:
                        raise RuntimeError("The page fixture requires the Edit Home header control")
                    press("Home");press("Up",30);press("Left",len(controls))
                    press("Right",controls.index("edit"));press("Return")
                def leave_editor():
                    press("Escape",3);press("Home")
                def page_navigation(index,extra=0):
                    menu("appearance",extra);press("Down",2);press("Return")
                    press("Down",2);press("Return");press("Up",30);press("Down",index);press("Return")
                    press("Escape",2)
                enter_editor();press("Return")  # Open page starters from New page.
                press("Return")  # Blank page is the first starter and receives a suggested name.
                captured("blank")
                assert not layout.exists(),"Blank page creation must stay private until Apply"
                menu("add",1);press("Down");press("Return")  # Two-column catalog: Media shelf.
                press("Down",6);press("Return");captured("shelfplacement");press("Return")  # Shows Â· All, accept placement.
                captured("blankcomponents")
                page_navigation(0,1);apply(1)
                document=wait(lambda:json.loads(layout.read_text()),"Studio blank page and real Shows shelf applied")
                assert len(document["pages"])==1
                page_id=document["pages"][0]["id"]
                page=document["pages"][0]["layout"]
                assert any(i.get("source",{}).get("libraryKind")=="shows" or i.get("presentation",{}).get("libraryKind")=="shows" for i in page["components"])
                assert page["composition"].get("pageNavigation","none") in {"left","top","none"}
                menu("root");press("Return")  # Root Home page context â†’ Edit page.
                menu("appearance");press("Down",3);press("Return");press("Down",2);press("Return")
                press("Down");press("Return");press("Escape",2);apply()
                wait(lambda:json.loads(layout.read_text())["composition"].get("moviePage")==page_id,"Named page selected as Movies destination")
                leave_editor();key(shell,"m",modifiers=4);time.sleep(2);captured("page")
                for _ in range(5):
                    if rpc(directory,"Isolde.PlaybackStatus").get("state")=="playing":break
                    press("Return");time.sleep(.7)
                wait(lambda:rpc(directory,"Isolde.PlaybackStatus").get("state")=="playing","Page widget real Kodi episode playback passed")
                captured("playing")
                input_trace.append({"target":"kodi","name":"Return","elapsedSeconds":time.monotonic()-started});key("kodi","Return")
                wait(lambda:rpc(directory,"Isolde.PlaybackStatus").get("state")=="paused","Page widget pause passed")
                input_trace.append({"target":"kodi","name":"Escape","elapsedSeconds":time.monotonic()-started});key("kodi","Escape")
                wait(lambda:rpc(directory,"Isolde.PlaybackStatus").get("state")=="ended","Page widget stop and return passed")
                time.sleep(1.2)
                captured("playbackreturn")
                for mode,index in [("top",1),("none",2)]:
                    enter_editor();press("Up",30);press("Down");press("Down",2);press("Return");press("Return")
                    page_navigation(index);apply()
                    wait(lambda:json.loads(layout.read_text())["pages"][0]["layout"]["composition"]["pageNavigation"]==mode,"Studio page navigation "+mode+" applied")
                    leave_editor();key(shell,"m",modifiers=4);time.sleep(1);captured("top" if mode=="top" else "standalone")
                captured("direct")
                enter_editor();press("Up",30);press("Down");press("Down",7);press("Return");press("Down",4);press("Return")
                press("Right");press("Return");press("Down",20);press("Return")
                saved=list((config/"profiles"/profile/"skins").glob("user-*.json"))
                assert len(saved)==1 and json.loads(saved[0].read_text())["layout"]["pages"][0]["id"]==page_id
                for path,digest in hashes.items():assert hashlib.sha256(Path(path).read_bytes()).hexdigest()==digest
                (evidence/"attempt-config.json").write_bytes(layout.read_bytes())
                (evidence/"result.json").write_text(json.dumps({"passed":True,"profile":profile,"page_id":page_id,"settings_only_creation_and_customization":True,"home_tab":False,"home_tab_note":"Native route/tab contracts supplement this installed direct-destination journey; no Home tab is injected or claimed.","direct_launcher_destination":True,"navigation_modes":["left","top","none"],"real_kodi_episode_play_pause_stop_return":True,"skin_includes_pages":True,"media_unchanged":True,"normal_profile_used":False,"visual_review_required":True,"executable":str(args.executable.resolve()),"inputTrace":input_trace,"captureTrace":capture_trace,"actualInputActions":len(input_trace),"journeyElapsedSeconds":time.monotonic()-started},indent=2))
                print("Evidence: "+str(evidence),flush=True)
                return
            # Refresh initially empty Shows using its toolbar's Refresh button.
            key(shell, "Up")
            for _ in range(5): key(shell, "Right")
            key(shell, "Return"); time.sleep(1)
            key(shell, "Down"); key(shell, "Return"); time.sleep(1)  # Show Ã¢â€ â€™ seasons.
            key(shell, "Return"); time.sleep(1)  # Specials Ã¢â€ â€™ episode.
            key(shell, "Return")
            wait(lambda: rpc(directory, "Isolde.PlaybackStatus").get("state") == "playing", "Remote episode playback passed")
            key("kodi", "Return")
            wait(lambda: rpc(directory, "Isolde.PlaybackStatus").get("state") == "paused", "Remote episode pause passed")
            key("kodi", "Escape")
            wait(lambda: rpc(directory, "Isolde.PlaybackStatus").get("state") == "ended", "Remote episode stop and return passed")
            key(shell, "Escape"); key(shell, "Escape")  # Episode Ã¢â€ â€™ seasons Ã¢â€ â€™ shows.
            for p, digest in hashes.items(): assert hashlib.sha256(Path(p).read_bytes()).hexdigest() == digest
            (evidence / "result.json").write_text(json.dumps({"passed": True, "profile": profile, "shows": len(shows), "seasons": len(seasons), "episodes": len(eps), "media_unchanged": True}, indent=2))
            print("Evidence: " + str(evidence), flush=True)
    except Exception:
        shell_log=evidence/'shell.log'
        if shell_log.is_file():print('SHELL_FAILURE_DIAGNOSTICS\n'+shell_log.read_text(errors='replace')[-4000:],flush=True)
        if (args.pages or args.movie_art or args.playlists or args.kodi_import) and args.inspect and process and process.poll() is None:
            print("FAILED_READY "+str(evidence),flush=True)
            deadline=time.monotonic()+30
            while not (evidence/"failed-captured").exists() and time.monotonic()<deadline:
                time.sleep(.2)
        if args.movie_art:
            try:
                (evidence/"movie-diagnostic.json").write_text(json.dumps(rpc(userdata/"isolde","VideoLibrary.GetMovies",
                    {"properties":["title","year","file","art","uniqueid"],"limits":{"start":0,"end":50}}),indent=2))
            except (OSError,RuntimeError): pass
        kodi_log = userdata.parent / "temp/kodi.log"
        if kodi_log.exists():
            log_text=kodi_log.read_text(errors="replace")
            print(log_text[-6000:], flush=True)
            if args.movie_art:
                print('KODI_PLAYBACK_DIAGNOSTICS\n'+'\n'.join(line for line in log_text.splitlines() if any(token in line for token in ('ISOLDE native','ISOLDE application','OnPlayBack','OnAV','OnMessage','CurrentFile','TMSG_','CApplication::Play','VideoLibrary.GetMovie','Player.GetItem'))) [-24000:],flush=True)
        if args.inspect: print("Inspect: " + str(evidence), flush=True); time.sleep(20)
        raise
    finally:
        if process and process.poll() is None:
            process.terminate()
            try: process.wait(timeout=12)
            except subprocess.TimeoutExpired: process.kill(); process.wait()
        if soak_ready:
            from guide_lifecycle import prepare_soak
            deadline=time.monotonic()+12
            while time.monotonic()<deadline:
                try:rpc(userdata/'isolde','JSONRPC.Version')
                except (OSError,RuntimeError):break
                time.sleep(0.2)
            else:raise RuntimeError('Private Kodi bridge remained active; twelve-hour-off fixture was not prepared')
            prepare_soak(evidence,database,profile,media,args.executable.resolve())
        x11.XCloseDisplay(display)
        if active: run("systemctl", "--user", "start", "isolde.service")


if __name__ == "__main__": main()
