#!/usr/bin/env python3
"""User-requested, persistent VM demo art, scraped and cached by Kodi itself."""
import argparse
import base64
import ctypes
import ctypes.util
import hashlib
import json
import io
import os
import re
from pathlib import Path
import runpy
import socket
import struct
import tempfile
import time
from xml.sax.saxutils import escape

PROFILE = '8bdf6077-4613-4b52-9b20-d1ec7931dfcf'
MOVIES = [('The Matrix',603),('Inception',27205),('Interstellar',157336),
          ('The Lord of the Rings: The Fellowship of the Ring',120),
          ('Spirited Away',129),('Gladiator',98),('Star Wars',11),('Toy Story',862)]
SHOWS = [('Once Upon a Time',39272),('Glee',1417)]
YEARS={603:1999,27205:2010,157336:2014,120:2001,129:2001,98:2000,11:1977,862:1995,39272:2011,1417:2009}

KODI_SCRIPT = r'''
import json,time
from pathlib import Path
import xbmc,xbmcaddon,xbmcgui,xbmcvfs
root=Path(xbmcvfs.translatePath('special://profile'))
result={'ok':False,'stage':'scope'}
def rpc(method,params=None):
    value=json.loads(xbmc.executeJSONRPC(json.dumps({'jsonrpc':'2.0','id':1,'method':method,'params':params or {}})))
    if 'error' in value:raise RuntimeError(method+': '+str(value['error']))
    return value['result']
def wait(predicate,message,seconds=100):
    deadline=time.monotonic()+seconds
    while time.monotonic()<deadline:
        value=predicate()
        if value:return value
        xbmc.sleep(500)
    raise RuntimeError(message)
def listing(kind):
    method,field=('GetMovies','movies') if kind=='movie' else ('GetTVShows','tvshows')
    return rpc('VideoLibrary.'+method,{'properties':['title','file','art','uniqueid','plot','year'],'limits':{'start':0,'end':50}}).get(field,[])
def matched(entry):
    observed=listing(entry['kind'])
    result['observed']=observed
    for item in observed:
        if item['file']!=entry['before']['file']:continue
        method,field=('GetMovieDetails','moviedetails') if entry['kind']=='movie' else ('GetTVShowDetails','tvshowdetails')
        key='movieid' if entry['kind']=='movie' else 'tvshowid'
        try:item=rpc('VideoLibrary.'+method,{key:item[key],'properties':['title','file','art','uniqueid','plot']})[field]
        except RuntimeError as error:
            if 'Invalid params' in str(error):return None
            raise
        identity=str((item.get('uniqueid') or {}).get('tmdb',''))
        if identity and identity!=str(entry['tmdb']):raise RuntimeError('Kodi resolved a different title')
        if item['title']==entry['title'] and any(any(host in item.get('art',{}).get(role,'') for host in ('image.tmdb.org','assets.fanart.tv')) for role in ('poster','fanart','landscape')):return item
    return None
def restore_state(entry,item):
    key='movieid' if entry['kind']=='movie' else 'tvshowid'
    values={key:item[key],'plot':item.get('plot','')}
    if entry['kind']=='movie':
        values.update({k:entry['before'][k] for k in ('playcount','resume','lastplayed','dateadded')})
        values['tag']=['Studio Demo Clip']
    rpc('VideoLibrary.SetMovieDetails' if entry['kind']=='movie' else 'VideoLibrary.SetTVShowDetails',values)
try:
    if json.loads((root/'studio-demo-scope.json').read_text())!={'profile':PLAN['profile'],'media':PLAN['media']}:raise RuntimeError('Not the scoped demo Kodi profile')
    for addon_id in ('metadata.themoviedb.org.python','metadata.tvshows.themoviedb.org.python'):
        addon=xbmcaddon.Addon(addon_id)
        if addon_id=='metadata.themoviedb.org.python':
            wait(lambda:xbmcaddon.Addon(addon_id).getSetting('fetch_posters') in ('true','false'),'Kodi movie artwork defaults unavailable',45)
            addon=xbmcaddon.Addon(addon_id)
        for setting in ('fetch_posters','fanart','landscape','keyart'):
            if addon.getSetting(setting) in ('true','false'):addon.setSettingBool(setting,True)
        if addon.getSetting('language'):addon.setSettingString('language','en-US')
    result['stage']='import source settings'
    xbmc.executebuiltin('ActivateWindow(mediasettings)');xbmc.sleep(700)
    for _ in range(4):
        if 'Expert' in xbmc.getInfoLabel('Control.GetLabel(20)'):break
        xbmc.executebuiltin('Action(settingslevelchange)');xbmc.sleep(300)
    xbmc.executebuiltin('ActivateWindow(home)');xbmc.sleep(300)
    xbmc.executebuiltin('ActivateWindow(mediasettings,videolibrary.import)');xbmc.sleep(500)
    for control in range(30,3000):
        if xbmc.getInfoLabel('Control.GetLabel(%s)'%control).strip().lower()=='import library':
            xbmc.executebuiltin('SetFocus(%s)'%control);xbmc.sleep(250);break
    xbmc.executebuiltin('Action(select)');xbmc.sleep(700)
    dialog=xbmcgui.getCurrentWindowDialogId()
    xbmc.executebuiltin('SetFocus(450)');xbmc.executebuiltin('Action(down)');xbmc.executebuiltin('Action(select)');xbmc.sleep(500)
    if PLAN['import'] not in xbmc.getInfoLabel('Control.GetLabel(412)'):raise RuntimeError('Unexpected source import directory')
    xbmc.executebuiltin('SendClick(%s,413)'%dialog);xbmc.sleep(1800)
    result['items']=[]
    for entry in PLAN['entries']:
        result['stage']='scrape '+entry['title']
        (root/'studio-demo-art-progress.json').write_text(json.dumps(result))
        key='movieid' if entry['kind']=='movie' else 'tvshowid'
        rpc('VideoLibrary.SetMovieDetails' if entry['kind']=='movie' else 'VideoLibrary.SetTVShowDetails',{key:entry['before'][key],'art':{name:None for name in entry['before']['art'] if name!='icon'}})
        params={key:entry['before'][key],'ignorenfo':False,'title':entry['title']}
        if entry['kind']=='tvshow':params['refreshepisodes']=False
        rpc('VideoLibrary.RefreshMovie' if entry['kind']=='movie' else 'VideoLibrary.RefreshTVShow',params)
        item=wait(lambda:matched(entry),'Kodi scraper did not resolve '+entry['title'])
        restore_state(entry,item)
        if entry['kind']=='tvshow':
            episodes=rpc('VideoLibrary.GetEpisodes',{'tvshowid':item['tvshowid'],'properties':['file','art','episode'],'limits':{'start':0,'end':50}}).get('episodes',[])
            for episode in episodes:
                original=next(e for e in entry['episodes'] if e['file']==episode['file'])
                rpc('VideoLibrary.SetEpisodeDetails',{'episodeid':episode['episodeid'],'art':{name:None for name in episode['art'] if name!='icon'}})
                rpc('VideoLibrary.RefreshEpisode',{'episodeid':episode['episodeid'],'ignorenfo':False})
                def refreshed_episode():
                    records=rpc('VideoLibrary.GetEpisodes',{'tvshowid':item['tvshowid'],'properties':['file','art','plot'],'limits':{'start':0,'end':50}}).get('episodes',[])
                    info=next((e for e in records if e['file']==original['file']),None)
                    if not info:return None
                    return info if any(any(host in v for host in ('image.tmdb.org','assets.fanart.tv')) for v in info.get('art',{}).values()) else None
                info=wait(refreshed_episode,'Episode art unavailable')
                rpc('VideoLibrary.SetEpisodeDetails',dict(episodeid=info['episodeid'],playcount=original['playcount'],resume=original['resume'],lastplayed=original['lastplayed']))
        result['items'].append({'title':item['title'],'tmdb':entry['tmdb'],'kind':entry['kind'],'art':item['art']})
    result.update(ok=True,stage='complete')
    xbmc.executebuiltin('ActivateWindow(home)');xbmc.executebuiltin('Minimize')
except Exception as error:
    result['error']=str(error)
    xbmc.log('Isolde demo art: '+str(error),xbmc.LOGERROR)
    rollback_errors=[]
    for entry in PLAN['entries']:
        try:
            original=entry['before'];item=wait(lambda:next((i for i in listing(entry['kind']) if i['file']==original['file']),None),'Refresh did not finish before recovery',15)
            key='movieid' if entry['kind']=='movie' else 'tvshowid'
            values={key:item[key],**{k:original[k] for k in ('title','plot','art')}}
            if entry['kind']=='movie':values.update({k:original[k] for k in ('year','playcount','resume','lastplayed','dateadded')})
            rpc('VideoLibrary.SetMovieDetails' if entry['kind']=='movie' else 'VideoLibrary.SetTVShowDetails',values)
            if entry['kind']=='tvshow':
                current=rpc('VideoLibrary.GetEpisodes',{'tvshowid':item[key],'properties':['file'],'limits':{'start':0,'end':50}}).get('episodes',[])
                for old in entry['episodes']:
                    episode=next(e for e in current if e['file']==old['file'])
                    rpc('VideoLibrary.SetEpisodeDetails',dict(episodeid=episode['episodeid'],**{k:old[k] for k in ('playcount','resume','lastplayed')}))
        except Exception as rollback_error:rollback_errors.append(str(rollback_error))
    result.update(metadataRestored=not rollback_errors,rollbackErrors=rollback_errors)
finally:
    (root/'studio-demo-art-result.json').write_text(json.dumps(result,indent=2))
'''

RESTORE_SCRIPT = r'''
import json
from pathlib import Path
import xbmc,xbmcvfs
root=Path(xbmcvfs.translatePath('special://profile'))
result={'ok':False,'stage':'restore saved demo history'}
def rpc(method,params):
    reply=json.loads(xbmc.executeJSONRPC(json.dumps({'jsonrpc':'2.0','id':1,'method':method,'params':params})))
    if 'error' in reply:raise RuntimeError(method+': '+str(reply['error']))
    return reply['result']
try:
    if json.loads((root/'studio-demo-scope.json').read_text())!={'profile':PLAN['profile'],'media':PLAN['media']}:raise RuntimeError('Scope mismatch')
    for entry in PLAN['entries']:
        kind=entry['kind'];field='movies' if kind=='movie' else 'tvshows';key='movieid' if kind=='movie' else 'tvshowid'
        rows=rpc('VideoLibrary.GetMovies' if kind=='movie' else 'VideoLibrary.GetTVShows',{'properties':['file'],'limits':{'start':0,'end':50}})[field]
        item=next(i for i in rows if i['file']==entry['before']['file'])
        if kind=='movie':rpc('VideoLibrary.SetMovieDetails',{key:item[key],**{k:entry['before'][k] for k in ('playcount','resume','lastplayed','dateadded')}})
        else:
            rows=rpc('VideoLibrary.GetEpisodes',{'tvshowid':item[key],'properties':['file'],'limits':{'start':0,'end':50}})['episodes']
            for old in entry['episodes']:
                item=next(i for i in rows if i['file']==old['file'])
                rpc('VideoLibrary.SetEpisodeDetails',{'episodeid':item['episodeid'],**{k:old[k] for k in ('playcount','resume','lastplayed')}})
    result.update(ok=True,stage='history restored')
except Exception as error:result['error']=str(error)
finally:(root/'studio-demo-art-result.json').write_text(json.dumps(result,indent=2))
'''
def checked(path, root):
    """Keep fixture reads and writes inside the canonical demo directory."""
    if path.resolve()!=path or not path.is_relative_to(root) or path.is_symlink():raise RuntimeError('Unsafe demo path: '+str(path))
    return path

DEMO_ALBUMS = (
    ('Blue Hour', 'Juniper Radio', '#223857', '#82bbd2', 'First Light', 'City Windows'),
    ('Soft Signals', 'Marin Coast', '#582949', '#ec92a1', 'Long Distance', 'Receiver'),
    ('Sunday Static', 'Paper Planes', '#4e3820', '#e9b96f', 'Dial Tone', 'Sunday Drive'),
    ('After the Rain', 'Field Notes', '#244638', '#a8d4a4', 'Pavement', 'New Leaves'),
    ('High Tides', 'Low Lantern', '#193f64', '#79cfbe', 'Outbound', 'Harbor Bell'),
    ('Window Seat', 'Night Orchard', '#342359', '#c9a1e6', 'Passing Lights', 'Home Again'),
)
DEMO_GAMES = (
    ('Orbit Runner', '#5b4386'), ('Canyon Rally', '#884c37'), ('Puzzle Garden', '#386252'),
    ('Pixel Pinball', '#794761'), ('Moonbase Tactics', '#3a598a'), ('Pocket Kart', '#655426'),
)


def demo_cover(index, title, artist, dark, light):
    """Draw distinguishable square covers for offline album browsing."""
    from PIL import Image, ImageDraw, ImageFont
    image = Image.new('RGB', (480, 480), dark)
    draw = ImageDraw.Draw(image)
    for ring in range(6):
        center = 240 + ((index % 3) - 1) * 58
        radius = 28 + 23 * ring
        draw.ellipse((center-radius, 175-radius, center+radius, 175+radius), outline=light, width=3)
    draw.rectangle((0, 326, 480, 480), fill=dark)
    font = '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'
    draw.text((26, 348), title, font=ImageFont.truetype(font, 38), fill='white')
    draw.text((28, 402), artist, font=ImageFont.truetype(font, 22), fill=light)
    output = io.BytesIO()
    image.save(output, format='JPEG', quality=90)
    return output.getvalue()


def tag_demo_track(data, fields, cover):
    """Embed Vorbis comments and front cover so Kodi can index each synthetic track."""
    if not data.startswith(b'fLaC') or len(data) > 4 * 1024 * 1024:
        raise RuntimeError('Unexpected generated FLAC')
    offset = 4
    blocks = []
    for _ in range(32):
        kind = data[offset]
        length = int.from_bytes(data[offset+1:offset+4], 'big')
        offset += 4
        block = data[offset:offset+length]
        if len(block) != length:
            raise RuntimeError('Truncated generated FLAC')
        offset += length
        if kind & 127 not in (4, 6):
            blocks.append((kind & 127, block))
        if kind & 128:
            break
    else:
        raise RuntimeError('Unexpected FLAC metadata count')
    vendor = b'Isolde Studio Demo'
    comments = [f'{key}={value}'.encode() for key, value in fields.items()]
    blocks.append((4, struct.pack('<I', len(vendor)) + vendor + struct.pack('<I', len(comments)) +
                   b''.join(struct.pack('<I', len(comment)) + comment for comment in comments)))
    mime = b'image/jpeg'
    blocks.append((6, struct.pack('>II', 3, len(mime)) + mime +
                   struct.pack('>IIIIII', 0, 480, 480, 24, 0, len(cover)) + cover))
    return b'fLaC' + b''.join(
        bytes([kind | (128 if index == len(blocks)-1 else 0)]) + len(block).to_bytes(3, 'big') + block
        for index, (kind, block) in enumerate(blocks)) + data[offset:]


def install_demo_music(media, directory, run, rpc, atomic):
    """Index playable samples through Isolde's managed Kodi music source."""
    music = checked(media/'Demo Music', media)
    music.mkdir(exist_ok=True)
    for index, (album, artist, dark, light, first, second) in enumerate(DEMO_ALBUMS):
        folder = checked(music/album, media)
        folder.mkdir(exist_ok=True)
        cover_file = checked(folder/'folder.jpg', media)
        cover = demo_cover(index, album, artist, dark, light)
        if not cover_file.exists():
            atomic(cover_file, cover)
        for track, title in enumerate((first, second), 1):
            song = checked(folder/f'{track:02} {title}.flac', media)
            if song.exists():
                continue
            with tempfile.TemporaryDirectory(prefix='audio-', dir=folder) as temporary:
                raw = Path(temporary)/'track.flac'
                run('gst-launch-1.0', '-q', 'audiotestsrc', 'wave=sine', 'volume=0.08',
                    f'freq={196+index*20+track*26}', 'num-buffers=188', 'samplesperbuffer=1024',
                    '!', 'audio/x-raw,rate=16000,channels=1', '!', 'audioconvert',
                    '!', 'flacenc', '!', 'filesink', 'location='+str(raw))
                atomic(song, tag_demo_track(raw.read_bytes(), {
                    'TITLE': title, 'ARTIST': artist, 'ALBUMARTIST': artist, 'ALBUM': album,
                    'TRACKNUMBER': track, 'DATE': 2024 + index % 3, 'GENRE': 'Studio Demo',
                }, cover))
    sources = rpc(directory, 'Isolde.GetSources')['sources']
    if not any(row['category']=='music' and row['path'].rstrip('/')==str(music) for row in sources):
        source = dict(name='Studio Demo Music',path=str(music)+'/',category='music',content='music',
                      scraper='',recursive=True,folderNames=False,noUpdate=False,exclude=False,remove=False)
        draft = rpc(directory, 'Isolde.PreviewSource', {'source': source})
        if not rpc(directory, 'Isolde.ApplySource', {'source': source, 'revision': draft['revision']})['applied']:
            raise RuntimeError('Kodi did not save the demo music source')
    rpc(directory, 'AudioLibrary.Scan')
    limits = {'start': 0, 'end': 50}
    expected_albums = {row[0] for row in DEMO_ALBUMS}
    expected_tracks = {(row[0], title) for row in DEMO_ALBUMS for title in row[-2:]}
    deadline = time.monotonic() + 90
    while time.monotonic() < deadline:
        albums = rpc(directory, 'AudioLibrary.GetAlbums', {'properties': ['title','artist','art'],
                                                            'limits': limits}).get('albums', [])
        songs = rpc(directory, 'AudioLibrary.GetSongs', {'properties': ['title','album','duration'],
                                                          'limits': limits}).get('songs', [])
        demos = [entry for entry in albums if entry['title'] in expected_albums and entry.get('art')]
        tracks = [entry for entry in songs if (entry['album'], entry['title']) in expected_tracks and entry['duration'] > 0]
        if {entry['title'] for entry in demos} == expected_albums and {
            (entry['album'], entry['title']) for entry in tracks
        } == expected_tracks:
            return {'albums': demos, 'tracks': tracks}
        time.sleep(1)
    print(json.dumps({'albums': albums, 'songs': songs}, ensure_ascii=False), flush=True)
    raise RuntimeError('Kodi scan did not report every demo album, cover and track')


def demo_games_layout(document):
    """Add a labelled carousel above the existing Games components in this profile."""
    root = document.get('layout', document)
    page = next(row['layout'] for row in root['pages'] if row['id'] == 'library-games')
    components = page['components']
    existing = next((row for row in components if row['id'] == 'studio-demo-games'), None)
    if existing is not None:
        changed = False
        for index, (name, color) in enumerate(DEMO_GAMES):
            for row in components:
                if row['id'] != f'studio-demo-game-{index}' or row.get('parentId') != existing['id'] or row.get('name') != name:
                    continue
                if 'categoryId' in row and row['categoryId'] == existing.get('categoryId'):
                    del row['categoryId']
                    changed = True
                if row.get('presentation') == dict(variant='source', icon='gamepad', surfaceColor=color,
                                                     iconColor='#FFF4FA', labelColor='#FFF4FA', labelPosition='below'):
                    row['presentation'] = demo_game_card_style(color)
                    changed = True
        return changed
    original = next(row for row in components if row['id'] == 'game-apps' and row['family'] == 'app-bar')
    composition = page['composition']
    grid = composition['grid']
    if grid['mode'] != 'screen' or any(row['id'].startswith('studio-demo-game-') for row in components):
        raise RuntimeError('Unexpected Games page layout')
    if any(row.get('placement', {}).get('y', 0) + row.get('placement', {}).get('height', 0) > 10
           for row in components if not row.get('parentId')):
        raise RuntimeError('Games page has too many rows to add a demo shelf')
    for row in components:
        if not row.get('parentId') and 'placement' in row:
            row['placement']['y'] += 2
    composition['verticalScrolling'] = True
    shelf = {key: value for key, value in original.items() if key not in ('appCollection', 'actions')}
    shelf.update(id='studio-demo-games', name='Demo games', family='carousel',
                 placement=dict(x=0, y=0, width=grid['columns'], height=2),
                 presentation={**original['presentation'], 'subtitle': 'Sample titles', 'variant': 'source',
                               'layout': {**original['presentation']['layout'], 'visibleColumns': len(DEMO_GAMES)}})
    components.insert(0, shelf)
    for index, (name, color) in enumerate(DEMO_GAMES):
        components.append(dict(id=f'studio-demo-game-{index}', name=name, kind='widget', schemaVersion=1,
                               componentType='button', widgetType='button',
                               parentId=shelf['id'], placement=dict(x=index, y=0, width=1, height=1),
                               source=dict(kind='button', provider='shell', schemaVersion=1),
                               presentation=demo_game_card_style(color)))
    return True


def demo_game_card_style(color):
    """Keep the glyph legible on the cover and its caption legible on the light shelf."""
    return dict(variant='source', icon='gamepad', iconSize=44, surfaceColor=color,
                iconColor='#FFF4FA', labelColor='#40344E', labelPosition='below')


def install_demo_playlists(source, userdata, media, directory, songs, rpc):
    """Seed real playable audio playlists from the demo tracks already indexed by Kodi."""
    playlists = runpy.run_path(str(source/'kodi/service.isolde.bridge/playlists.py'))['Playlists'](userdata, managed=True)
    catalog = rpc(directory, 'Isolde.GetMusicPlaylists', {'start': 0, 'end': 50, 'sort': 'name'})
    existing = {row['title'] for row in catalog['musicplaylists']}
    files = {(album, title): media/'Demo Music'/album/f'{number:02} {title}.flac'
             for album, _, _, _, first, second in DEMO_ALBUMS
             for number, title in enumerate((first, second), start=1)}
    titles = ('Evening Rotation', 'Weekend Radio', 'Quiet Mornings')
    for index, title in enumerate(titles):
        if title in existing:
            continue
        rows = []
        for song in songs[index::len(titles)]:
            identity = song['songid']
            path = checked(files[(song['album'], song['title'])], media)
            if not path.is_file():
                raise RuntimeError('A demo playlist track is missing from its granted source')
            rows.append(('song', identity, str(path)))
        playlists.save_video_queue(title, rows, audio=True)
    catalog = rpc(directory, 'Isolde.GetMusicPlaylists', {'start': 0, 'end': 50, 'sort': 'name'})
    if not set(titles).issubset({row['title'] for row in catalog['musicplaylists']}):
        raise RuntimeError('Kodi did not report all demo music playlists')
    return list(titles)


def install_demo_chart(source, userdata, media, directory, songs, rpc, atomic):
    """Put a dated, synthetic chart in Studio Demo while leaving real profiles opt-in."""
    playlists = runpy.run_path(str(source/'kodi/service.isolde.bridge/playlists.py'))['Playlists'](userdata, managed=True)
    marker = checked(media/'listening-chart-seeded.json', media)
    seeded = not marker.exists()
    if seeded:
        now = int(time.time())
        dates = ((1, 2, 3, 4, 5), (1, 5, 6, 7), (2, 4, 6), (2, 6), (4,), (31, 32, 33, 34, 35, 36))
        descriptor = playlists._playlist_dir()
        try:
            _, events = playlists._listening_history(descriptor, now)
            events.extend([now - day * 86400, song['songid']] for song, days in zip(songs, dates) for day in days)
            playlists._save_listening_history(descriptor, True, events)
        finally:
            os.close(descriptor)
        atomic(marker, b'{"version":1}')
    chart = rpc(directory, 'Isolde.GetListeningChart', {'days': 30, 'start': 0, 'end': 50})
    if seeded:
        extended = rpc(directory, 'Isolde.GetListeningChart', {'days': 90, 'start': 0, 'end': 50})
        outside = songs[5]['songid']
        recent_ids = {row['songid'] for row in chart['listeningchart']}
        if (not chart['listeningEnabled'] or len(recent_ids) < 5 or outside in recent_ids
                or not any(row['songid'] == outside and row['chartPlays'] == 6 for row in extended['listeningchart'])):
            raise RuntimeError('The installed chart did not respect the seeded listening windows')
    return chart['listeningchart']


def read_demo_audio_queue(directory, songs, rpc):
    """Provide a few playable queue entries while preserving the user's existing queue."""
    def queue_call(method, params):
        """Retry refused connections before a queue request is sent."""
        for attempt in range(12):
            try:
                return rpc(directory, method, params)
            except (BlockingIOError, ConnectionRefusedError):
                if attempt == 11:
                    raise
                time.sleep(.25)

    request = {'start': 0, 'end': 50}
    queue = queue_call('Isolde.GetAudioQueue', request)
    if not queue['audioqueue']:
        items = [{'kind': 'song', 'id': song['songid']} for song in songs[:4]]
        result = queue_call('Isolde.AppendVideoQueue', {'items': items, 'queue': 'audio'})
        queue = queue_call('Isolde.GetAudioQueue', request)
        if not result.get('appended') or [row['songid'] for row in queue['audioqueue']] != [item['id'] for item in items]:
            raise RuntimeError('The native demo queue did not retain the sample track order')
        original = [row['songid'] for row in queue['audioqueue']]
        queue_call('Isolde.MoveAudioQueue', {'index': 1, 'direction': 1, 'revision': queue['queueRevision']})
        moved = queue_call('Isolde.GetAudioQueue', request)
        try:
            if [row['songid'] for row in moved['audioqueue']] != [original[0], original[2], original[1], original[3]]:
                raise RuntimeError('The installed audio queue did not reflect the native move')
        finally:
            queue_call('Isolde.MoveAudioQueue', {'index': 2, 'direction': -1, 'revision': moved['queueRevision']})
        queue = queue_call('Isolde.GetAudioQueue', request)
        if [row['songid'] for row in queue['audioqueue']] != original:
            raise RuntimeError('The demo queue did not return to its original order')
    return queue['audioqueue']


def live_audio_queue(directory, rpc):
    """Read a coherent native audio queue so visual restarts preserve its order."""
    rows, revision = [], None
    for start in range(0, 256, 50):
        for attempt in range(12):
            try:
                page = rpc(directory, 'Isolde.GetAudioQueue', {'start': start, 'end': start + 50})
                break
            except (BlockingIOError, ConnectionRefusedError, socket.timeout):
                if attempt == 11:
                    raise
                time.sleep(.25)
        if revision is not None and page['queueRevision'] != revision:
            raise RuntimeError('The native audio queue changed while preparing visual inspection')
        revision = page['queueRevision']
        rows.extend(page['audioqueue'])
        if len(rows) == page['limits']['total']:
            return [row['songid'] for row in rows]
    raise RuntimeError('The demo queue exceeded the supported length')


def reconnect_demo_queue(directory, identities, rpc):
    """Repopulate a queue emptied by a service restart without overwriting another live queue."""
    current = live_audio_queue(directory, rpc)
    if current == identities:
        return
    if current:
        raise RuntimeError('The restarted player already has a different queue')
    for start in range(0, len(identities), 50):
        items = [{'kind': 'song', 'id': song} for song in identities[start:start + 50]]
        # A refused connection has not sent the append, so a bounded retry cannot duplicate songs.
        for attempt in range(12):
            try:
                result = rpc(directory, 'Isolde.AppendVideoQueue', {'items': items, 'queue': 'audio'})
                break
            except (BlockingIOError, ConnectionRefusedError):
                if attempt == 11:
                    raise
                time.sleep(.25)
        if not result.get('appended'):
            raise RuntimeError('The restarted player did not accept the prior queue')
    if live_audio_queue(directory, rpc) != identities:
        raise RuntimeError('The prior queue order could not be restored after inspection')


def install_demo_games(config, media, release, run, atomic):
    """Persist the sample shelf in the active or saved Pastel layout and leave Isolde running."""
    profile = checked(config/'profiles'/PROFILE, config)
    active_path = checked(profile/'home-layout.json', profile)
    active = json.loads(active_path.read_text()) if active_path.exists() else {}
    pastel_active = active.get('activeSkinId') == 'builtin-pastel'
    destination = active_path if pastel_active else checked(profile/'skins/builtin-pastel.json', profile)
    original = destination.read_bytes() if destination.exists() else None
    preset = json.loads((release/'bin/config/skins/pastel.json').read_bytes())
    document = json.loads(original) if original is not None else preset['layout']
    root = document.get('layout', document)
    page = next(row for row in root['pages'] if row['id'] == 'library-games')
    # Apply the same exact-match starter upgrades before adding this profile's sample shelf.
    if any(update['pageId'] == page['id'] and update['previousLayout'] == page['layout']
           for update in preset.get('pageLayoutUpdates', [])):
        page['layout'] = next(row['layout'] for row in preset['layout']['pages'] if row['id'] == page['id'])
    if demo_games_layout(document):
        backup = checked(media/'pastel-before-demo-games.json', media)
        if original is not None and not backup.exists():
            atomic(backup, original)
        run('systemctl', '--user', 'stop', 'isolde.service')
        try:
            if (destination.read_bytes() if destination.exists() else None) != original:
                raise RuntimeError('Pastel settings changed during demo setup')
            atomic(destination, json.dumps(document, ensure_ascii=False, indent=2).encode())
        finally:
            run('systemctl', '--user', 'start', 'isolde.service')
    time.sleep(3)
    if run('systemctl', '--user', 'is-active', 'isolde.service').strip() != 'active':
        raise RuntimeError('Isolde service did not start after adding the demo shelf')
    return {'activePastel': pastel_active, 'layout': str(destination), 'games': [row[0] for row in DEMO_GAMES]}


def wait_for_demo_bridge(directory, rpc):
    """Wait for the exact Studio Demo bridge after its playback owner restarts."""
    deadline = time.monotonic() + 45
    while time.monotonic() < deadline:
        try:
            if rpc(directory, 'JSONRPC.Ping') == 'pong':
                return
        except (FileNotFoundError, BlockingIOError, ConnectionRefusedError, socket.timeout):
            pass
        time.sleep(1)
    raise RuntimeError('The Studio Demo Kodi bridge did not start')


def inspect_installed_music(source, release, receipt, layout, directory, run, key, rpc):
    """Use the installed binary and actual demo profile through the X11 visual-review path."""
    import subprocess
    env = dict(os.environ, QT_QPA_PLATFORM='xcb')
    for line in run('systemctl', '--user', 'show-environment').splitlines():
        name, _, value = line.partition('=')
        if name in ('DISPLAY', 'XAUTHORITY', 'XDG_RUNTIME_DIR', 'DBUS_SESSION_BUS_ADDRESS'):
            env[name] = value
    executable = release/'bin/isolde'
    baseline = layout.read_bytes()
    identities = live_audio_queue(directory, rpc)
    capture = runpy.run_path(str(source/'tools/home-components-acceptance.py'))['capture_x11_window']
    run('systemctl', '--user', 'stop', 'isolde.service')
    process = None
    try:
        with (receipt.parent/'music-x11-preview.log').open('w') as log:
            process = subprocess.Popen([str(executable)], env=env, stdout=log, stderr=log)
            window = None
            deadline = time.monotonic() + 20
            while process.poll() is None and not window and time.monotonic() < deadline:
                rows = [row.split(maxsplit=4) for row in run('wmctrl', '-lp', env=env).splitlines()]
                window = next((row[0] for row in rows if len(row) >= 3 and row[2] == str(process.pid)), None)
                if not window:
                    time.sleep(.25)
            if not window:
                raise RuntimeError('The installed X11 inspection window did not open')
            wait_for_demo_bridge(directory, rpc)
            reconnect_demo_queue(directory, identities, rpc)
            run('wmctrl', '-i', '-a', window, env=env)
            def send(name, count=1):
                """Send remote-equivalent input only to the inspection process."""
                for _ in range(count):
                    key(window, name, env)
                    time.sleep(.12)
            time.sleep(2)
            send('Home'); send('Up', 20); send('Down', 2); send('Left', 8); send('Right', 3); send('Return')
            time.sleep(3)
            x11 = ctypes.CDLL(ctypes.util.find_library('X11'))
            x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
            x11.XOpenDisplay.restype = ctypes.c_void_p
            x11.XCloseDisplay.argtypes = [ctypes.c_void_p]
            display = x11.XOpenDisplay(env['DISPLAY'].encode())
            if not display:
                raise RuntimeError('The X11 display is unavailable')
            try:
                capture(x11, display, int(window, 16), receipt.parent/'studio-test-music-overview.png')
                send('Menu')
                time.sleep(.4)
                capture(x11, display, int(window, 16), receipt.parent/'studio-test-music-menu.png')
                send('Escape', 2)
                send('Down', 3)
                time.sleep(1)
                capture(x11, display, int(window, 16), receipt.parent/'studio-test-music-library.png')
                send('Right')
                capture(x11, display, int(window, 16), receipt.parent/'studio-test-music-up-next-focus.png')
                send('Return')
                playing = []
                deadline = time.monotonic() + 10
                while time.monotonic() < deadline:
                    try:
                        status = rpc(directory, 'Isolde.PlaybackStatus', {})
                    except (BlockingIOError, ConnectionRefusedError, socket.timeout):
                        time.sleep(.25)
                        continue
                    if status.get('state') == 'playing' and status.get('queueMediaId') == identities[0]:
                        playing.append(status)
                        if status.get('position', 0) >= 1:
                            break
                    time.sleep(.25)
                if not playing or playing[-1].get('position', 0) < 1:
                    raise RuntimeError('Remote Confirm from Up Next did not play the expected song')
                (receipt.parent/'studio-test-music-playback.json').write_text(json.dumps(playing[-1], indent=2))
                rpc(directory, 'Isolde.PlaybackControl', {'action': 'stop'})
                time.sleep(3)
                send('Down', len(identities) + 1)
                capture(x11, display, int(window, 16), receipt.parent/'studio-test-music-playlists-focus.png')
                send('Home'); send('Up', 20); send('Down', 2); send('Left', 8); send('Right', 4); send('Return')
                time.sleep(2)
                capture(x11, display, int(window, 16), receipt.parent/'studio-test-games-overview.png')
                send('Up'); send('Left', 8); send('Return')
                time.sleep(.5)
                capture(x11, display, int(window, 16), receipt.parent/'studio-test-games-options.png')
            finally:
                x11.XCloseDisplay(display)
    finally:
        try:
            if process is not None and process.poll() is None:
                process.terminate()
                try:
                    process.wait(timeout=10)
                except subprocess.TimeoutExpired:
                    process.kill()
                    process.wait(timeout=5)
        finally:
            run('systemctl', '--user', 'start', 'isolde.service')
            wait_for_demo_bridge(directory, rpc)
            reconnect_demo_queue(directory, identities, rpc)
    if layout.read_bytes() != baseline or run('systemctl', '--user', 'is-active', 'isolde.service').strip() != 'active':
        raise RuntimeError('Visual inspection did not preserve the active demo layout and service')

def main():
    """Apply the requested fixture to the existing Studio Demo guest profile."""
    parser=argparse.ArgumentParser();parser.add_argument('--source',type=Path,required=True);parser.add_argument('--receipt',type=Path,required=True)
    parser.add_argument('--music-games', action='store_true')
    parser.add_argument('--inspect-music', action='store_true')
    parser.add_argument('--release', type=Path)
    args=parser.parse_args()
    if os.name!='posix' or socket.gethostname()!='isolde-test' or Path.home()!=Path('/home/isolde-dev'):raise RuntimeError('Isolde-Test guest only')
    compile(KODI_SCRIPT,'studio-demo-art.py','exec')
    helper=runpy.run_path(str(args.source/'tools/seed-studio-demo.py'))
    run,rpc,atomic,key=(helper[n] for n in ('run','rpc','atomic','key'))
    import subprocess
    service=subprocess.run(['systemctl','--user','show','isolde.service','--property=ActiveState,SubState,Result,ExecMainStatus,NRestarts'],capture_output=True,text=True,timeout=10)
    journal=subprocess.run(['journalctl','--user','-u','isolde.service','-n','45','--no-pager','-o','cat'],capture_output=True,text=True,timeout=10)
    atomic(args.receipt.parent/'demo-art-service.json',json.dumps({'service':service.stdout,'journal':journal.stdout},indent=2).encode())
    if 'ActiveState=failed' in service.stdout:
        if 'Result=start-limit-hit' not in service.stdout:raise RuntimeError('Service failed; diagnostic collected before further changes')
        run('systemctl','--user','reset-failed','isolde.service')
        run('systemctl','--user','start','isolde.service')
        time.sleep(5)
    home=Path.home();config=home/'.config/Isolde'
    profiles=json.loads((config/'profiles.json').read_text())
    if profiles['active']!=PROFILE or not any(p['id']==PROFILE and p['name']=='Studio Demo' for p in profiles['profiles']):raise RuntimeError('Select the existing Studio Demo profile first')
    media=checked(home/'Videos/Isolde-Studio-Demo'/PROFILE,home)
    userdata=checked(home/'.local/share/Isolde/native-profiles'/PROFILE/'kodi/home/.kodi/userdata',home)
    manifest=json.loads((media/'manifest.json').read_text())
    if manifest['status']!='ready' or manifest['profile']!=PROFILE:raise RuntimeError('Completed Studio Demo required')
    directory=checked(userdata/'isolde', userdata)
    if args.music_games:
        current = home/'.local/share/isolde-appliance/current'
        if args.release is None or current.resolve() != args.release:
            raise RuntimeError('The verified release must be currently installed')
        wait_for_demo_bridge(directory, rpc)
        evidence = install_demo_music(media, directory, run, rpc, atomic)
        print(json.dumps({'indexedAlbums': len(evidence['albums']), 'indexedTracks': len(evidence['tracks'])}), flush=True)
        evidence['musicPlaylists'] = install_demo_playlists(args.source, userdata, media, directory, evidence['tracks'], rpc)
        evidence['topSongs'] = install_demo_chart(args.source, userdata, media, directory, evidence['tracks'], rpc, atomic)
        evidence.update(install_demo_games(config, media, args.release, run, atomic))
        # Adding the Games shelf can restart Kodi, whose audio queue is process-local.
        wait_for_demo_bridge(directory, rpc)
        evidence['audioQueue'] = read_demo_audio_queue(directory, evidence['tracks'], rpc)
        if args.inspect_music:
            if not evidence['activePastel']:
                raise RuntimeError('Visual inspection requires the active Pastel skin')
            document = json.loads(Path(evidence['layout']).read_text())
            snapshot = args.release/'bin/config/skins/pastel.json'
            starter = json.loads(snapshot.read_text())['layout']
            layout_notes = {
                'header': {key: document.get(key) for key in ('activeSkinId', 'schemaVersion', 'homePageId')},
                'topKeys': list(document),
                'rootComponentIds': [item['id'] for item in document.get('components', [])],
                'pageLayouts': {page['id']: page['layout'] for page in document.get('pages', [])
                                if page['id'] in ('library-games', 'library-music')},
                'starterIds': [item['id'] for item in starter['components']],
            }
            atomic(args.receipt.parent/'demo-music-layout-readback.json', json.dumps(layout_notes, indent=2).encode())
            inspect_installed_music(args.source, args.release, args.receipt, Path(evidence['layout']), directory, run, key, rpc)
        atomic(args.receipt, json.dumps(evidence, ensure_ascii=False, indent=2).encode())
        print(json.dumps({'activePastel': evidence['activePastel'], 'games': evidence['games']}), flush=True)
        return
    restore_only=bool(manifest.get('realArtwork'))
    properties=['title','file','art','uniqueid','plot','year','playcount','resume','lastplayed','dateadded']
    movies=rpc(directory,'VideoLibrary.GetMovies',{'properties':properties,'limits':{'start':0,'end':50}}).get('movies',[])
    shows=rpc(directory,'VideoLibrary.GetTVShows',{'properties':['title','file','art','uniqueid','plot','year'],'limits':{'start':0,'end':50}}).get('tvshows',[])
    if len(movies)!=8 or len(shows)!=2:
        atomic(args.receipt.parent/'demo-art-library-recovery.json',json.dumps({'movies':movies,'shows':shows},indent=2).encode())
        backup=media/'real-art-before.json'
        if not backup.exists() or len(movies)>8 or len(shows)!=2:raise RuntimeError('Unexpected demo library size; recovery diagnostic saved')
        previous=json.loads(backup.read_text())
        if previous['profile']!=PROFILE or previous['media']!=str(media):raise RuntimeError('Recovery scope mismatch')
        for entry in previous['entries']:
            if entry['kind']!='movie' or any(m['file']==entry['before']['file'] for m in movies):continue
            folder=checked(Path(entry['folder']),media)
            rpc(directory,'VideoLibrary.Scan')
            deadline=time.monotonic()+100
            while time.monotonic()<deadline:
                time.sleep(1)
                movies=rpc(directory,'VideoLibrary.GetMovies',{'properties':properties,'limits':{'start':0,'end':50}}).get('movies',[])
                if any(m['file']==entry['before']['file'] for m in movies):break
            else:raise RuntimeError('Kodi could not re-index interrupted demo refresh')
        if len(movies)!=8:raise RuntimeError('Demo movie recovery incomplete')
    baseline={str(p):hashlib.sha256(p.read_bytes()).hexdigest() for p in [config/'profiles.json',*config.rglob('home-layout.json')]}
    release=(home/'.local/share/isolde-appliance/current').resolve()
    imported=checked(media/'art-import',media);imported.mkdir(exist_ok=True)
    plan={'profile':PROFILE,'media':str(media),'import':str(imported),'entries':[]}
    expected=json.loads((media/'expected.json').read_text())
    for old,(title,tmdb) in zip(expected,MOVIES):
        original=next(m for m in movies if m['file']==old['file']);file=checked(Path(original['file']),media)
        plan['entries'].append(dict(kind='movie',title=title,tmdb=tmdb,before=original,folder=str(file.parent),nfo=str(file.with_suffix('.nfo'))))
    for original,(title,tmdb) in zip(sorted(shows,key=lambda s:s['file']),SHOWS):
        folder=checked(Path(original['file']).parent if Path(original['file']).is_file() else Path(original['file']),media)
        episodes=rpc(directory,'VideoLibrary.GetEpisodes',{'tvshowid':original['tvshowid'],'properties':['file','playcount','resume','lastplayed'],'limits':{'start':0,'end':50}}).get('episodes',[])
        if len(episodes)!=3 or any(not checked(Path(e['file']),media).is_file() for e in episodes):raise RuntimeError('Demo episode scope differs')
        plan['entries'].append(dict(kind='tvshow',title=title,tmdb=tmdb,before=original,folder=str(folder),nfo=str(folder/'tvshow.nfo'),episodes=episodes))
    backup=media/'real-art-before.json'
    if backup.exists():
        previous=json.loads(backup.read_text())
        for entry in previous['entries']:
            current=next(i for i in (movies if entry['kind']=='movie' else shows) if i['file']==entry['before']['file'])
            keys=()
            differences={k:{'before':entry['before'][k],'current':current[k]} for k in keys if current[k]!=entry['before'][k]}
            if current['title'] not in (entry['before']['title'],entry['title']) or current['year'] not in (entry['before']['year'],YEARS[entry['tmdb']]):differences['identity']='Unexpected demo metadata'
            for name,value in current['art'].items():
                if value!=entry['before']['art'].get(name) and not value.startswith('image://video@') and not any(host in value for host in ('image.tmdb.org','assets.fanart.tv')):differences['art.'+name]=value
            if differences:
                atomic(args.receipt.parent/'demo-art-state-difference.json',json.dumps({'file':current['file'],'differences':differences},indent=2).encode())
                raise RuntimeError('Previous demo state differs; collected exact fields for recovery')
        for entry in plan['entries']:
            saved=next(e for e in previous['entries'] if e['before']['file']==entry['before']['file'])
            if entry['kind']=='movie':
                entry['before'].update({k:saved['before'][k] for k in ('playcount','resume','lastplayed','dateadded')})
            else:entry['episodes']=saved['episodes']
        atomic(media/('real-art-attempt-'+str(time.time_ns())+'.json'),json.dumps(plan,indent=2).encode())
    else:atomic(backup,json.dumps(plan,indent=2).encode())
    xml=[]
    for entry in plan['entries']:
        nfo=checked(Path(entry['nfo']),media)
        identity=('https://www.themoviedb.org/'+('movie/' if entry['kind']=='movie' else 'tv/')+str(entry['tmdb'])+'\n').encode()
        if nfo.exists():
            if nfo.read_bytes()!=identity:raise RuntimeError('Preserve existing NFO instead of overwriting')
        else:atomic(nfo,identity)
        for name in ('poster.png','landscape.png'):
            old=checked(Path(entry['folder'])/name,media)
            if old.exists() and not restore_only:old.rename(old.with_name(name+'.original-placeholder'))
        content='movies' if entry['kind']=='movie' else 'tvshows'
        addon='metadata.themoviedb.org.python' if entry['kind']=='movie' else 'metadata.tvshows.themoviedb.org.python'
        xml.append('<path><url>'+escape(entry['folder']+'/')+'</url><scanrecursive>0</scanrecursive><usefoldernames>true</usefoldernames><content>'+content+'</content><scraperpath>'+addon+'</scraperpath></path>')
    atomic(imported/'videodb.xml',('<videodb><version>1</version><paths>'+''.join(xml)+'</paths></videodb>').encode())
    sources=userdata/'mediasources.xml';sources_before=sources.read_bytes()
    result_file=userdata/'studio-demo-art-result.json'
    if result_file.exists():
        if json.loads(result_file.read_text()).get('ok') and not restore_only:raise RuntimeError('Demo art already completed; refusing to reset it')
        result_file.rename(result_file.with_name('studio-demo-art-failed-'+str(time.time_ns())+'.json'))
    atomic(media/'real-art-mediasources-before.xml',sources_before)
    run('systemctl','--user','stop','isolde.service')
    try:
        atomic(sources,('<mediasources><network><location id="0">'+escape(str(imported))+'/</location></network></mediasources>').encode())
        atomic(userdata/'studio-demo-art.py',('PLAN='+repr(plan)+'\n'+(RESTORE_SCRIPT if restore_only else KODI_SCRIPT)).encode())
        atomic(userdata/'keymaps/studio-demo-art.xml',b'<keymap><global><keyboard><f8>RunScript(special://profile/studio-demo-art.py)</f8></keyboard></global></keymap>')
    finally:run('systemctl','--user','start','isolde.service')
    def wait(predicate,seconds=45):
        deadline=time.monotonic()+seconds
        while time.monotonic()<deadline:
            try:
                value=predicate()
                if value:return value
            except (FileNotFoundError,ConnectionRefusedError,socket.timeout):pass
            time.sleep(.5)
        raise RuntimeError('Demo Kodi operation timed out')
    wait(lambda:rpc(directory,'JSONRPC.Ping')=='pong');time.sleep(4)
    env=dict(os.environ)
    for line in run('systemctl','--user','show-environment').splitlines():
        k,_,v=line.partition('=')
        if k in ('DISPLAY','XAUTHORITY','XDG_RUNTIME_DIR','DBUS_SESSION_BUS_ADDRESS'):env[k]=v
    window=next(line.split()[0] for line in run('wmctrl','-lx',env=env).splitlines() if 'kodi' in line.lower())
    run('wmctrl','-i','-a',window,env=env);key(window,'F8',env)
    last=''
    try:
        deadline=time.monotonic()+780
        while not result_file.exists():
            progress=userdata/'studio-demo-art-progress.json'
            if progress.exists():
                stage=json.loads(progress.read_text()).get('stage','')
                if stage!=last:print('KODI '+stage,flush=True);last=stage
            if time.monotonic()>deadline:raise RuntimeError('Kodi scraper timed out; retained original fixture backup')
            time.sleep(1)
        result=json.loads(result_file.read_text());atomic(args.receipt,json.dumps(result,indent=2).encode())
        if not result.get('ok'):raise RuntimeError(str(result))
        checks=[]
        for kind,method,field,idkey in [('movie','GetMovies','movies','movieid'),('tvshow','GetTVShows','tvshows','tvshowid')]:
            records=rpc(directory,'VideoLibrary.'+method,{'properties':['title','art','uniqueid'],'limits':{'start':0,'end':50}})[field]
            for record in records:
                image=rpc(directory,'Isolde.GetArtwork',{'kind':kind,'id':record[idkey]});raw=base64.b64decode(image.get('data',''),validate=True)
                if len(raw)<10000:raise RuntimeError('Real Kodi artwork unavailable: '+record['label'])
                from PIL import Image
                import io
                output=io.BytesIO();Image.open(io.BytesIO(raw)).save(output,format='PNG')
                target=args.receipt.parent/('studio-test-demo-art-'+kind+'-'+str(record[idkey])+'.png');atomic(target,output.getvalue())
                checks.append(dict(title=record['label'],kind=kind,bytes=len(raw),sha256=hashlib.sha256(raw).hexdigest()))
        result.update(bridgeArtwork=checks,profile=PROFILE,release=str(release))
        current=rpc(directory,'VideoLibrary.GetMovies',{'properties':['file','title','art'],'limits':{'start':0,'end':50}})['movies']
        for old in expected:
            item=next(m for m in current if m['file']==old['file']);old.update(title=item['title'],art=item['art'].get('fanart',''),poster=item['art'].get('poster',''))
        atomic(media/'expected.json',json.dumps(expected,indent=2).encode())
        manifest['movies']=current
        manifest['shows']=rpc(directory,'VideoLibrary.GetTVShows',{'properties':['title','episode','watchedepisodes'],'limits':{'start':0,'end':50}})['tvshows']
        manifest.update(realArtwork=True,artworkProvider='Kodi TMDB scraper',artworkReceipt=str(args.receipt))
        atomic(media/'manifest.json',json.dumps(manifest,indent=2).encode())
        for path,checksum in baseline.items():
            if hashlib.sha256(Path(path).read_bytes()).hexdigest()!=checksum:raise RuntimeError('A profile layout changed during demo art setup')
        if (home/'.local/share/isolde-appliance/current').resolve()!=release:raise RuntimeError('Installed release changed')
        result.update(layoutsUnchanged=True,syntheticMedia=True);atomic(args.receipt,json.dumps(result,indent=2).encode())
        print('READY: Kodi scraped real metadata/art for eight demo movies and two shows',flush=True)
    finally:
        if not result_file.exists() or not json.loads(result_file.read_text()).get('ok'):
            for entry in plan['entries']:
                for name in ('poster.png','landscape.png'):
                    original=checked(Path(entry['folder'])/name,media);saved=original.with_name(name+'.original-placeholder')
                    if saved.exists() and not original.exists():saved.rename(original)
        atomic(sources,sources_before)
        run('systemctl','--user','restart','isolde.service')
    wait(lambda:rpc(directory,'JSONRPC.Ping')=='pong')
    if result.get('ok'):
        atomic(args.receipt.parent/'demo-art-history-after.json',json.dumps(rpc(directory,'VideoLibrary.GetMovies',{'properties':properties,'limits':{'start':0,'end':50}}),indent=2).encode())
        current=rpc(directory,'VideoLibrary.GetMovies',{'properties':properties,'limits':{'start':0,'end':50}})['movies']
        original=json.loads(backup.read_text())
        for entry in original['entries']:
            if entry['kind']=='movie':
                item=next(m for m in current if m['file']==entry['before']['file'])
                for field in ('playcount','resume','lastplayed','dateadded'):
                    if item[field]!=entry['before'][field]:raise RuntimeError('Saved movie history differs: '+entry['title']+' '+field)
            else:
                show=next(s for s in manifest['shows'] if s['title']==entry['title'])
                episodes=rpc(directory,'VideoLibrary.GetEpisodes',{'tvshowid':show['tvshowid'],'properties':['file','playcount','resume','lastplayed','art'],'limits':{'start':0,'end':50}})['episodes']
                if len(episodes)!=3:raise RuntimeError('Episode count changed')
                for old in entry['episodes']:
                    item=next(e for e in episodes if e['file']==old['file'])
                    for field in ('playcount','resume','lastplayed'):
                        if item[field]!=old[field]:raise RuntimeError('Saved episode history differs: '+field)
                    if not item['art']:raise RuntimeError('Episode art missing after restart')
        result['watchHistoryUnchanged']=True
        result['continueWatchingCount']=sum(m['resume']['position']>0 for m in current)
        result['restartVerified']=True
        atomic(args.receipt,json.dumps(result,indent=2).encode())

if __name__=='__main__':main()
