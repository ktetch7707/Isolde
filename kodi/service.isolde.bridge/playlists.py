"""Kodi-owned smart playlists created from validated Isolde library views."""
import os
import base64
import json
import stat
import fcntl
import hashlib
import re
import shutil
import tempfile
import time
from pathlib import Path
import uuid
import xml.etree.ElementTree as ET

def playlist_name(value):
    return (isinstance(value,str) and 1<=len(value)<=128 and value not in ('.','..')
            and not any(c in value for c in '/\\:%') and not any(ord(c)<32 for c in value)
            and value.lower().endswith(('.xsp','.m3u','.m3u8')))

MAX_PLAYLIST=1024*1024
LISTENING_HISTORY = '.isolde-listening-history.json'
LISTENING_LIMIT = 32768
SECONDS_PER_DAY = 86400
JOURNAL='.isolde-playlist-recovery.json'
SMART_FIELDS={
    'year': ('is','greaterthan','lessthan'), 'title': ('contains','is','startswith'),
    'genre': ('is','isnot'), 'tag': ('is','isnot'), 'playcount': ('is','greaterthan','lessthan'),
    'inprogress': ('true','false'), 'lastplayed': ('after','before'),
    'playlist': ('is',),
}
SMART_SORTS=('title','year','dateadded','lastplayed')


def smart_definition(draft):
    """Compile metadata and bounded saved-playlist references in Kodi's XML format."""
    if not isinstance(draft,dict) or set(draft)!={'title','kind','match','rules','sort','direction'}:
        raise ValueError('Invalid smart playlist draft')
    title,kind,match,rules,sort,direction=(draft[k] for k in ('title','kind','match','rules','sort','direction'))
    if (not isinstance(title,str) or not 1<=len(title.strip())<=80 or any(ord(c)<32 for c in title)
        or kind not in ('movies','shows') or match not in ('all','one') or sort not in SMART_SORTS
        or direction not in ('ascending','descending') or not isinstance(rules,list) or len(rules)>16):
        raise ValueError('Choose a name and up to 16 supported rules')
    root=ET.Element('smartplaylist',{'type':'movies' if kind=='movies' else 'tvshows'})
    ET.SubElement(root,'name').text=title.strip()
    ET.SubElement(root,'match').text=match
    for rule in rules:
        if not isinstance(rule,dict) or set(rule)!={'field','operator','value'}:
            raise ValueError('Invalid smart playlist rule')
        field,operator,value=(rule[k] for k in ('field','operator','value'))
        if (not isinstance(field,str) or operator not in SMART_FIELDS.get(field,()) or not isinstance(value,str)
            or len(value.strip())>160 or field!='inprogress' and not value.strip() or any(ord(c)<32 for c in value)):
            raise ValueError('Invalid rule field, operator or value')
        if field in ('year','playcount') and (not value.isascii() or not value.isdecimal() or len(value)>4
            or field=='year' and not 1800<=int(value)<=2200):
            raise ValueError('Enter a valid whole number for the rule')
        node=ET.SubElement(root,'rule',{'field':field,'operator':operator})
        if field=='lastplayed' and not re.fullmatch(r'\d{4}-\d{2}-\d{2}',value):
            raise ValueError('Use YYYY-MM-DD for dates')
        if field=='playlist' and (not playlist_name(value) or not value.lower().endswith('.xsp') or value != value.strip()):
            raise ValueError('Choose a saved Kodi smart playlist by filename')
        if field!='inprogress':ET.SubElement(node,'value').text=value.strip()
    ET.SubElement(root,'order',{'direction':direction}).text=sort
    return root


class Playlists:
    def __init__(self, profile, managed=False, default_node_root=None):
        self.profile = Path(profile).absolute()
        self.managed = managed
        self.default_node_root = Path(default_node_root) if default_node_root is not None else None
        if managed:
            directory=self._playlist_dir();os.close(directory)

    def _profile_dir(self):
        """Open the active profile without resolving symbolic links in any path component."""
        directory=os.open("/",os.O_RDONLY|os.O_DIRECTORY|os.O_NOFOLLOW)
        try:
            for part in self.profile.parts[1:]:
                if part in (".",".."):raise ValueError("Invalid profile path")
                child=os.open(part,os.O_RDONLY|os.O_DIRECTORY|os.O_NOFOLLOW,dir_fd=directory)
                os.close(directory);directory=child
            return directory
        except Exception:
            os.close(directory)
            raise

    def _playlist_dir(self):
        """Open the managed playlist directory with its existing mutation lock and recovery."""
        directory=self._profile_dir()
        try:
            for part in ("playlists","video"):
                try:
                    os.mkdir(part,mode=0o700,dir_fd=directory);os.fsync(directory)
                except FileExistsError:pass
                child=os.open(part,os.O_RDONLY|os.O_DIRECTORY|os.O_NOFOLLOW,dir_fd=directory)
                os.close(directory);directory=child
            fcntl.flock(directory,fcntl.LOCK_EX)
            self._recover(directory)
            return directory
        except Exception:
            os.close(directory)
            raise

    def library_filter_nodes(self):
        """Inventory profile-owned Kodi filter nodes while skipping executable or external folder routes."""
        if not self.managed:
            raise ValueError('Managed Kodi library nodes are unavailable')
        directory = self._profile_dir()
        try:
            for component in ('library', 'video'):
                try: child = os.open(component, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=directory)
                except FileNotFoundError: return []
                os.close(directory)
                directory = child
            rows = []
            self._scan_library_filters(directory, (), (), rows, [256])
            return sorted(rows, key=lambda row: (row['title'].casefold(), row['nodeName']))
        finally: os.close(directory)

    def create_library_node(self, draft):
        """Publish one Kodi filter node and preserve the packaged catalog on first use."""
        if not self.managed:
            raise ValueError('Managed Kodi library nodes are unavailable')
        definition = smart_definition(draft)
        if any(rule.get('field') == 'playlist' for rule in definition.findall('rule')):
            raise ValueError('Use metadata rules for a library node')
        root = ET.Element('node', {'type': 'filter', 'order': '900'})
        ET.SubElement(root, 'content').text = definition.get('type')
        ET.SubElement(root, 'label').text = definition.findtext('name')
        for child in definition:
            if child.tag != 'name':
                root.append(child)
        data = ET.tostring(root, encoding='utf-8', xml_declaration=True)
        filename = f'Isolde-{uuid.uuid4()}.xml'
        profile = self._profile_dir()
        try:
            try:
                os.mkdir('library', mode=0o700, dir_fd=profile)
                os.fsync(profile)
            except FileExistsError:
                pass
            library = os.open('library', os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=profile)
            try:
                fcntl.flock(library, fcntl.LOCK_EX)
                try: video = os.open('video', os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=library)
                except FileNotFoundError:
                    self._publish_first_video_node(library, filename, data)
                else:
                    try:
                        self._scan_library_filters(video, (), (), [], [255])
                        self._publish_library_node(video, filename, data)
                    finally: os.close(video)
            finally: os.close(library)
        finally: os.close(profile)
        return {'saved': True, 'nodeName': filename}

    def _publish_first_video_node(self, library, filename, data):
        """Keep Kodi defaults available when a profile gains its own video node tree."""
        defaults = self.default_node_root
        if defaults is None or defaults.resolve(strict=True) != defaults or not defaults.is_dir():
            raise ValueError('Kodi default video library nodes are unavailable')
        parent = Path(f'/proc/self/fd/{library}')
        with tempfile.TemporaryDirectory(prefix='.isolde-library-', dir=parent) as scratch:
            staged = Path(scratch) / 'video'
            self._copy_default_library_nodes(defaults, staged, [255], depth=0)
            descriptor = os.open(staged, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
            try: self._publish_library_node(descriptor, filename, data)
            finally: os.close(descriptor)
            os.rename(staged, 'video', dst_dir_fd=library)
            try: os.fsync(library)
            except OSError:
                os.rename('video', staged, src_dir_fd=library)
                raise

    def _copy_default_library_nodes(self, source, destination, budget, depth):
        """Copy only bounded native packaged XML before activating a new Kodi node root."""
        if depth > 8:
            raise ValueError('Kodi default library node tree is too deep')
        destination.mkdir(mode=0o700)
        with os.scandir(source) as entries:
            for entry in entries:
                budget[0] -= 1
                if budget[0] < 0 or entry.is_symlink():
                    raise ValueError('Unsafe or overlarge Kodi default node tree')
                target = destination / entry.name
                if entry.is_dir(follow_symlinks=False):
                    self._copy_default_library_nodes(Path(entry.path), target, budget, depth + 1)
                else:
                    if not entry.is_file(follow_symlinks=False) or not entry.name.lower().endswith('.xml') or entry.stat().st_size > 64 * 1024:
                        raise ValueError('Unsupported Kodi default library node file')
                    shutil.copyfile(entry.path, target)
                    with target.open('rb') as copied:
                        os.fsync(copied.fileno())
        descriptor = os.open(destination, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW)
        try: os.fsync(descriptor)
        finally: os.close(descriptor)

    def _publish_library_node(self, directory, filename, data):
        """Commit the complete XML with a no-overwrite hard link in the Kodi directory."""
        with os.scandir(directory) as entries:
            if sum(1 for _ in entries) >= 256:
                raise ValueError('Kodi library node folder is full')
        temporary = f'.isolde-node-{uuid.uuid4()}'
        published = False
        descriptor = os.open(temporary, os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW, 0o600, dir_fd=directory)
        try:
            with os.fdopen(descriptor, 'wb') as output:
                output.write(data)
                output.flush()
                os.fsync(output.fileno())
            os.link(temporary, filename, src_dir_fd=directory, dst_dir_fd=directory, follow_symlinks=False)
            published = True
            os.fsync(directory)
        except Exception:
            if published: os.unlink(filename, dir_fd=directory)
            raise
        finally: os.unlink(temporary, dir_fd=directory)

    def _scan_library_filters(self, directory, folders, labels, rows, budget):
        """Follow bounded real subfolders and retain fully qualified local filter identities."""
        if len(folders) > 3:
            return
        if folders:
            index = self._read_library_node(directory, 'index.xml')
            if index is None or index.get('visible'):
                return
            labels = (*labels, index.findtext('label', '').strip()[:60] or folders[-1])
        with os.scandir(directory) as entries:
            for entry in entries:
                budget[0] -= 1
                if budget[0] < 0:
                    raise ValueError('Kodi library node tree exceeds 256 entries')
                name = entry.name
                if re.fullmatch(r'[\w-][\w .-]{0,63}', name) and entry.is_dir(follow_symlinks=False):
                    try: child = os.open(name, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=directory)
                    except OSError: continue
                    try: self._scan_library_filters(child, (*folders, name), labels, rows, budget)
                    finally: os.close(child)
                    continue
                if not re.fullmatch(r'[\w-][\w .-]{0,119}\.xml', name) or name == 'index.xml':
                    continue
                node = self._read_library_node(directory, name)
                if node is None or node.get('type') != 'filter' or node.get('visible'):
                    continue
                kind = {'movies': 'movies', 'tvshows': 'shows', 'episodes': 'shows'}.get(node.findtext('content'))
                if (not kind or any(child.tag not in ('content', 'label', 'icon', 'match', 'rule', 'order', 'limit') for child in node) or
                        any(rule.get('field') not in SMART_FIELDS.keys() - {'playlist'} for rule in node.findall('rule'))):
                    continue
                title = node.findtext('label', '').strip()[:160] or Path(name).stem
                rows.append({'nodeName': '/'.join((*folders, name)), 'kind': kind,
                             'title': title, 'section': ' / '.join(labels)[:160]})

    def _read_library_node(self, directory, name):
        """Parse an owned Kodi node without following link aliases or XML entities."""
        try:
            raw = self._read(directory, name, 64 * 1024)
            if b'<!DOCTYPE' in raw.upper() or b'<!ENTITY' in raw.upper():
                return None
            node = ET.fromstring(raw)
            return node if node.tag == 'node' else None
        except (OSError, ValueError, ET.ParseError):
            return None

    def _read(self,directory,name,limit=MAX_PLAYLIST):
        fd=os.open(name,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK,dir_fd=directory)
        try:
            info=os.fstat(fd)
            if not stat.S_ISREG(info.st_mode) or info.st_uid!=os.getuid() or info.st_size>limit:
                raise ValueError('Playlist must be an owned regular file within the supported size limit')
            with os.fdopen(os.dup(fd),'rb') as source:raw=source.read(limit+1)
            if len(raw)>limit:raise ValueError('Playlist exceeds the supported size limit')
            return raw
        finally:os.close(fd)

    def _write(self,directory,name,data):
        temporary='.isolde-write-'+str(uuid.uuid4())
        try:
            fd=os.open(temporary,os.O_WRONLY|os.O_CREAT|os.O_EXCL|os.O_NOFOLLOW,0o600,dir_fd=directory)
            with os.fdopen(fd,'wb') as output:
                output.write(data);output.flush();os.fsync(output.fileno())
            os.rename(temporary,name,src_dir_fd=directory,dst_dir_fd=directory)
        finally:
            try:os.unlink(temporary,dir_fd=directory)
            except FileNotFoundError:pass

    def _recover(self,directory):
        try:raw=self._read(directory,JOURNAL,4*MAX_PLAYLIST)
        except FileNotFoundError:return
        record=json.loads(raw)
        if not isinstance(record,dict) or record.get('version')!=1 or set(record)!={'version','previous'}:
            raise ValueError('Invalid playlist recovery record')
        previous=record['previous']
        if not isinstance(previous,dict) or not 1<=len(previous)<=2 or any(not playlist_name(n) for n in previous):
            raise ValueError('Invalid playlist recovery identities')
        decoded={}
        for name,value in previous.items():
            decoded[name]=None if value is None else base64.b64decode(value,validate=True)
            if decoded[name] is not None and len(decoded[name])>MAX_PLAYLIST:raise ValueError('Invalid playlist recovery size')
        for name,value in decoded.items():
            if value is None:
                try:os.unlink(name,dir_fd=directory)
                except FileNotFoundError:pass
            else:self._write(directory,name,value)
        os.fsync(directory);os.unlink(JOURNAL,dir_fd=directory);os.fsync(directory)

    def _change(self,directory,changes):
        previous={}
        for name in changes:
            try:previous[name]=base64.b64encode(self._read(directory,name)).decode('ascii')
            except FileNotFoundError:previous[name]=None
        receipt=json.dumps({'version':1,'previous':previous}).encode()
        self._write(directory,JOURNAL,receipt)
        os.fsync(directory)
        try:
            for name,value in changes.items():
                if value is None:os.unlink(name,dir_fd=directory)
                else:self._write(directory,name,value)
            os.fsync(directory)
            os.unlink(JOURNAL,dir_fd=directory)
            os.fsync(directory)
        except BaseException:
            try:os.stat(JOURNAL,dir_fd=directory,follow_symlinks=False)
            except FileNotFoundError:self._write(directory,JOURNAL,receipt)
            self._recover(directory)
            raise

    def create(self, params):
        if self.managed and set(params)=={'draft'}:
            root=smart_definition(params['draft'])
            return self._publish_new(root,params['draft']['kind'])
        if not self.managed or set(params) != {"name", "kind", "view", "value"}:
            raise ValueError("Managed Kodi playlist creation required")
        name, kind, view, value = (params[key] for key in ("name", "kind", "view", "value"))
        if (not isinstance(name,str) or not 1<=len(name.strip())<=80 or any(ord(c)<32 for c in name)
            or kind not in ("movies","shows") or view not in ("all","recent","continue","watched","search","tag","genre")
            or not isinstance(value,str) or len(value)>160 or any(ord(c)<32 for c in value)
            or (view in ("search","tag","genre") and not value.strip())):
            raise ValueError("Choose a supported library view and playlist name")
        root=ET.Element("smartplaylist",{"type":"movies" if kind=="movies" else "tvshows"})
        ET.SubElement(root,"name").text=name.strip()
        ET.SubElement(root,"match").text="all"
        if view in ("search","tag","genre"):
            rule=ET.SubElement(root,"rule",{"field":"title" if view=="search" else view,"operator":"contains" if view=="search" else "is"})
            ET.SubElement(rule,"value").text=value.strip()
        elif view=="continue":ET.SubElement(root,"rule",{"field":"inprogress","operator":"true"})
        elif view=="watched":
            rule=ET.SubElement(root,"rule",{"field":"lastplayed","operator":"after"})
            ET.SubElement(rule,"value").text="1970-01-01"
        ET.SubElement(root,"order",{"direction":"descending" if view in ("recent","continue","watched") else "ascending"}).text="dateadded" if view=="recent" else "lastplayed" if view in ("continue","watched") else "title"
        return self._publish_new(root,kind)

    def _publish_new(self,root,kind):
        """Publish a new definition without replacing a Kodi playlist or breaking shelf identities."""
        data=ET.tostring(root,encoding="utf-8",xml_declaration=True)
        filename = self._publish_file(data, ".xsp", definition=root)
        return {"saved": True, "name": root.findtext("name"), "playlistName": filename, "kind": kind}

    def _publish_file(self, data, suffix, definition=None):
        """Publish a complete library-owned playlist without overwriting an existing name."""
        if len(data) > MAX_PLAYLIST:
            raise ValueError("Playlist exceeds the supported size limit")
        filename = "Isolde-" + str(uuid.uuid4()) + suffix
        temporary=".isolde-playlist-"+str(uuid.uuid4())
        # Walk from / with openat/O_NOFOLLOW. Subsequent operations use the
        # directory descriptor, so replacing a pathname cannot redirect writes.
        directory=self._playlist_dir()
        published=False
        temporary_created=False
        try:
            if definition is not None:
                self._require_unambiguous_title(directory, definition.findtext('name', ''))
                self._validated_filter(directory, definition)
            with os.scandir(directory) as entries:
                if sum(playlist_name(entry.name) for entry in entries)>=128:raise ValueError("At most 128 saved video playlists")
            descriptor=os.open(temporary,os.O_WRONLY|os.O_CREAT|os.O_EXCL|os.O_NOFOLLOW,0o600,dir_fd=directory)
            temporary_created=True
            with os.fdopen(descriptor,"wb") as output:
                output.write(data);output.flush();os.fsync(output.fileno())
            # Hard-link publication refuses collisions without overwriting an
            # existing Kodi playlist, then fsyncs its owning directory.
            os.link(temporary,filename,src_dir_fd=directory,dst_dir_fd=directory,follow_symlinks=False);published=True
            os.fsync(directory)
        except Exception:
            if published:os.unlink(filename,dir_fd=directory)
            raise
        finally:
            try:
                if temporary_created:os.unlink(temporary,dir_fd=directory)
            except FileNotFoundError:pass
            finally:os.close(directory)
        return filename

    def save_video_queue(self, name, rows, audio=False):
        """Write a playable Kodi M3U with private typed identity comments for exact reopen."""
        if (not self.managed or not isinstance(name, str) or not 1 <= len(name.strip()) <= 80
                or not name.isprintable() or not 1 <= len(rows) <= 256):
            raise ValueError("Choose a name for a supported Kodi queue")
        records = ["#EXTM3U", "#PLAYLIST:" + name.strip()]
        if audio:
            records.append("#ISOLDE-QUEUE:audio")
        for kind, ident, path in rows:
            records.extend((f"#ISOLDE-ID:{kind}:{ident}", path))
        filename = self._publish_file(("\n".join(records) + "\n").encode("utf-8"), ".m3u8")
        return {"saved": True, "playlistName": filename, "name": name.strip()}

    def read_video_queue(self, filename):
        """Recover identities from files created by the managed queue saver."""
        audio, rows = self.read_saved_queue(filename)
        if audio:
            raise ValueError("Choose a saved video queue")
        return rows

    def read_saved_queue(self, filename):
        """Read the queue kind and bounded typed identities from the same archived file."""
        if not self.managed or not playlist_name(filename) or not filename.lower().endswith(".m3u8"):
            raise ValueError("Choose a saved Isolde video queue")
        directory = self._playlist_dir()
        try:
            raw = self._read(directory, filename)
        finally:
            os.close(directory)
        return self._saved_queue_rows(raw)

    def _saved_queue_rows(self, raw):
        """Read both formats through the same typed queue validation."""
        _, records, _ = self._members(raw)
        audio = b"#ISOLDE-QUEUE:audio" in raw.splitlines()
        kinds = "song" if audio else "movie|episode|musicvideo"
        rows = []
        for record in records:
            lines = record.splitlines()
            identities = [line for line in lines[:-1] if line.startswith("#ISOLDE-ID:")]
            if len(identities) != 1:
                raise ValueError("Playlist does not have confirmed Kodi identities")
            match = re.fullmatch(rf"#ISOLDE-ID:({kinds}):([1-9][0-9]{{0,9}})", identities[0])
            if not match or int(match[2]) > 2147483647:
                raise ValueError("Unsupported saved queue identity")
            rows.append((match[1], int(match[2]), lines[-1]))
        if not 1 <= len(rows) <= 256:
            raise ValueError("Saved queue is empty or exceeds the supported size")
        return audio, rows

    def _audio_recency(self, directory):
        """Keep listening metadata separate from the Kodi playlist's edit timestamp."""
        try:
            values = json.loads(self._read(directory, '.isolde-audio-recency.json', 64 * 1024))
        except FileNotFoundError:
            return {}
        if not isinstance(values, dict) or len(values) > 256:
            raise ValueError('Invalid music playlist history')
        return {name: value for name, value in values.items()
                if playlist_name(name) and type(value) is int and 0 < value <= 4102444800000}

    def _listening_history(self, directory, now):
        """Read the opt-in status and retain only valid events in the supported chart window."""
        try:
            data = json.loads(self._read(directory, LISTENING_HISTORY, MAX_PLAYLIST))
        except FileNotFoundError:
            return False, []
        if (not isinstance(data, dict) or set(data) != {'enabled', 'events'}
                or type(data['enabled']) is not bool or not isinstance(data['events'], list)
                or len(data['events']) > LISTENING_LIMIT):
            raise ValueError('Invalid listening history')
        events = [row for row in data['events'] if isinstance(row, list) and len(row) == 2
                  and all(type(value) is int for value in row)
                  and now - 90 * SECONDS_PER_DAY <= row[0] <= now and 0 < row[1] <= 2147483647]
        return data['enabled'], events

    def _save_listening_history(self, directory, enabled, events):
        """Publish this profile's history and preference in one atomic replacement."""
        self._write(directory, LISTENING_HISTORY, json.dumps(
            dict(enabled=enabled, events=events[-LISTENING_LIMIT:]), separators=(',', ':')).encode())
        os.fsync(directory)

    def configure_listening_history(self, params):
        """Apply an explicit enable/disable preference or clear the active profile's events."""
        if (not self.managed or set(params) not in ({'enabled'}, {'clear'})
                or ('enabled' in params and type(params['enabled']) is not bool)
                or ('clear' in params and params['clear'] is not True)):
            raise ValueError('Choose a listening history setting')
        directory = self._playlist_dir()
        try:
            enabled, events = self._listening_history(directory, int(time.time()))
            enabled = params.get('enabled', enabled)
            self._save_listening_history(directory, enabled, [] if params.get('clear') else events)
        finally:
            os.close(directory)
        return {'enabled': enabled}

    def record_listening(self, song, timestamp=None):
        """Record one qualified local song play only after the active profile opts in."""
        if not self.managed or type(song) is not int or not 0 < song <= 2147483647:
            return
        now = int(time.time())
        timestamp = now if timestamp is None else timestamp
        if type(timestamp) is not int or not now - 90 * SECONDS_PER_DAY <= timestamp <= now:
            raise ValueError('Listening event is outside the supported window')
        directory = self._playlist_dir()
        try:
            enabled, events = self._listening_history(directory, now)
            if enabled:
                events.append([timestamp, song])
                self._save_listening_history(directory, enabled, events)
        finally:
            os.close(directory)
        return enabled

    def listening_chart(self, params, execute):
        """Rank dated plays, then hydrate at most one chart page through Kodi's song identities."""
        if (not self.managed or set(params) != {'days', 'start', 'end'}
                or any(type(value) is not int for value in params.values())
                or not 1 <= params['days'] <= 90 or not 0 <= params['start'] <= LISTENING_LIMIT
                or not 1 <= params['end'] - params['start'] <= 50):
            raise ValueError('Choose a 1–90 day window and a bounded page')
        now = int(time.time())
        directory = self._playlist_dir()
        try:
            enabled, events = self._listening_history(directory, now)
        finally:
            os.close(directory)
        counts = {}
        for timestamp, song in events:
            if timestamp >= now - params['days'] * SECONDS_PER_DAY:
                count, latest = counts.get(song, (0, 0))
                counts[song] = (count + 1, max(timestamp, latest))
        ranked = sorted(counts, key=lambda song: (-counts[song][0], -counts[song][1], song))
        rows = []
        for rank, song in enumerate(ranked[params['start']:params['end']], params['start'] + 1):
            reply = json.loads(execute(json.dumps({
                'jsonrpc': '2.0', 'id': 1, 'method': 'AudioLibrary.GetSongDetails',
                'params': {'songid': song, 'properties': ['title', 'album', 'artist', 'duration', 'art']},
            })))
            row = reply.get('result', {}).get('songdetails', {})
            if not isinstance(row, dict) or row.get('songid') != song:
                row = {'songid': song, 'title': 'Unavailable song', 'unavailable': True}
            rows.append(dict(row, chartPlays=counts[song][0], chartRank=rank))
        return dict(listeningchart=rows, listeningEnabled=enabled,
                    limits=dict(start=params['start'], end=params['start'] + len(rows), total=len(ranked)))

    def record_audio_playlist_start(self, name):
        """Persist the last confirmed start for a playable profile-owned audio playlist."""
        if not self.managed or not playlist_name(name):
            return
        directory = self._playlist_dir()
        try:
            if not self._saved_queue_rows(self._read(directory, name))[0]:
                return
            recent = self._audio_recency(directory)
            recent[name] = time.time_ns() // 1000000
            latest = dict(sorted(recent.items(), key=lambda row: row[1], reverse=True)[:256])
            self._write(directory, '.isolde-audio-recency.json', json.dumps(latest).encode())
            os.fsync(directory)
        finally:
            os.close(directory)

    def audio_catalog(self, params):
        """Expose bounded pages of playable audio playlists while leaving video browsing unchanged."""
        if (not self.managed or set(params) != {'start', 'end', 'sort'}
                or type(params['start']) is not int or type(params['end']) is not int
                or not 0 <= params['start'] <= 256 or not 1 <= params['end'] - params['start'] <= 50
                or params['sort'] not in ('name', 'recent')):
            raise ValueError('Choose a music playlist order and a bounded page')
        directory = self._playlist_dir()
        try:
            recent = self._audio_recency(directory)
            names = [name for name in os.listdir(directory)
                     if playlist_name(name) and name.lower().endswith('.m3u8')]
            if len(names) > 256:
                raise ValueError('Too many playlists in this profile')
            rows = []
            for name in names:
                try:
                    raw = self._read(directory, name)
                    if b'#ISOLDE-QUEUE:audio' not in raw.splitlines():
                        continue
                    audio, tracks = self._saved_queue_rows(raw)
                    if not audio:
                        continue
                    header, _, _ = self._members(raw)
                except (OSError, ValueError):
                    continue
                title = next((line.partition(':')[2].strip() for line in header if line.startswith('#PLAYLIST:')), name)
                rows.append(dict(title=title[:160], playlistName=name, trackCount=len(tracks),
                                 lastListened=recent.get(name, 0)))
        finally:
            os.close(directory)
        rows.sort(key=lambda row: (-row['lastListened'] if params['sort'] == 'recent' else 0,
                                   row['title'].casefold(), row['playlistName']))
        start, end = params['start'], min(params['end'], len(rows))
        return dict(musicplaylists=[dict(row, playlistid=index + 1)
                                    for index, row in enumerate(rows[start:end], start)],
                    limits=dict(start=start, end=max(start, end), total=len(rows)))

    def _xml(self,raw):
        if b'<!DOCTYPE' in raw.upper() or b'<!ENTITY' in raw.upper():raise ValueError('Playlist entities are unsupported')
        root=ET.fromstring(raw)
        if root.tag!='smartplaylist' or root.get('type') not in ('movies','tvshows','episodes'):
            raise ValueError('Choose a supported Kodi video smart playlist')
        return root

    def delete(self, params):
        if not self.managed or set(params)!={'name'} or not playlist_name(params.get('name')):
            raise ValueError('Managed Kodi playlist deletion required')
        directory=self._playlist_dir()
        try:
            self._read(directory,params['name'])
            if params['name'].lower().endswith('.xsp'):
                self._require_unreferenced(directory, params['name'])
            self._change(directory,{params['name']:None})
        finally:os.close(directory)
        return {'deleted':True,'name':params['name']}

    def rename(self, params):
        if not self.managed or set(params) not in ({'name','newName'}, {'name','title'}):
            raise ValueError('Managed Kodi playlist rename required')
        if 'title' in params:
            return self.rename_title(params['name'], params['title'])
        name,new_name=params['name'],params['newName']
        if not playlist_name(name) or not playlist_name(new_name) or Path(name).suffix.lower()!=Path(new_name).suffix.lower():
            raise ValueError('Keep the playlist type and choose a valid new name')
        directory=self._playlist_dir()
        try:
            raw=self._read(directory,name)
            if name!=new_name:
                try:os.stat(new_name,dir_fd=directory,follow_symlinks=False)
                except FileNotFoundError:pass
                else:raise ValueError('A playlist with the new name already exists')
                if name.lower().endswith('.xsp'):
                    self._require_unreferenced(directory, name)
                    root=self._xml(raw);label=root.find('name')
                    if label is None:label=ET.SubElement(root,'name')
                    label.text=Path(new_name).stem
                    self._require_unambiguous_title(directory, label.text, name)
                    raw=ET.tostring(root,encoding='utf-8',xml_declaration=True)
                self._change(directory,{new_name:raw,name:None})
        finally:os.close(directory)
        return {'renamed':True,'name':name,'newName':new_name}

    def rename_title(self, name, title):
        """Change the displayed title while retaining the playlist's saved identity."""
        if (not self.managed or not playlist_name(name) or not name.lower().endswith(('.xsp', '.m3u8')) or not isinstance(title, str)
                or not 1 <= len(title.strip()) <= 80 or any(ord(char) < 32 for char in title)):
            raise ValueError('Choose a managed playlist and a title of 1–80 characters')
        directory = self._playlist_dir()
        try:
            raw = self._read(directory, name)
            if name.lower().endswith('.m3u8'):
                if not self._saved_queue_rows(raw)[0]:
                    raise ValueError('Choose a saved music playlist')
                header, records, pending = self._members(raw)
                header = [line for line in header if not line.startswith('#PLAYLIST:')]
                header.append('#PLAYLIST:' + title.strip() + '\n')
                self._change(directory, {name: ''.join(header + records + pending).encode('utf-8')})
                return {'renamed': True, 'name': name, 'newName': title.strip()}
            root = self._xml(raw)
            label = root.find('name')
            if label is None:
                label = ET.SubElement(root, 'name')
            if (label.text or '').casefold() != title.strip().casefold():
                self._require_unreferenced(directory, name, include_filename=False)
                self._require_unambiguous_title(directory, title.strip(), name)
            label.text = title.strip()
            self._change(directory, {name: ET.tostring(root, encoding='utf-8', xml_declaration=True)})
        finally:
            os.close(directory)
        return {'renamed': True, 'name': name, 'newName': label.text}

    def sort(self,params):
        if not self.managed or set(params)!={'name','sort','direction'} or not playlist_name(params.get('name')):
            raise ValueError('Managed Kodi smart-playlist sort required')
        if params['sort'] not in ('title','year','dateadded','lastplayed','episode') or params['direction'] not in ('ascending','descending'):
            raise ValueError('Choose a supported smart-playlist order')
        directory=self._playlist_dir()
        try:
            root=self._xml(self._read(directory,params['name']))
            if params['sort']=='episode' and root.get('type')!='episodes':raise ValueError('Episode order requires an episode playlist')
            for order in list(root.findall('order')):root.remove(order)
            ET.SubElement(root,'order',{'direction':params['direction']}).text=params['sort']
            self._change(directory,{params['name']:ET.tostring(root,encoding='utf-8',xml_declaration=True)})
        finally:os.close(directory)
        return {'reordered':True,'name':params['name']}

    def _draft(self,root,view,value):
        if (view not in ('all','search','tag','genre','continue','watched','recent') or not isinstance(value,str)
            or len(value)>160 or any(ord(c)<32 for c in value) or view in ('search','tag','genre') and not value.strip()):
            raise ValueError('Choose a supported bounded playlist rule')
        for child in list(root):
            if child.tag not in ('name',):root.remove(child)
        ET.SubElement(root,'match').text='all'
        if view in ('search','tag','genre'):
            rule=ET.SubElement(root,'rule',{'field':'title' if view=='search' else view,'operator':'contains' if view=='search' else 'is'})
            ET.SubElement(rule,'value').text=value.strip()
        elif view=='continue':ET.SubElement(root,'rule',{'field':'inprogress','operator':'true'})
        elif view=='watched':
            rule=ET.SubElement(root,'rule',{'field':'lastplayed','operator':'after'});ET.SubElement(rule,'value').text='1970-01-01'
        ET.SubElement(root,'order',{'direction':'descending' if view in ('recent','continue','watched') else 'ascending'}).text='dateadded' if view=='recent' else 'lastplayed' if view in ('continue','watched') else 'title'
        return root

    def preview(self,params,execute):
        if self.managed and set(params)=={'name','load'} and params['load'] is True:
            return self.load_smart(params['name'])
        if self.managed and set(params)=={'draft'}:
            root = smart_definition(params['draft'])
            directory = self._playlist_dir()
            try: predicate = self._validated_filter(directory, root)
            finally: os.close(directory)
            return self._preview_query(root,execute,'',predicate)
        if not self.managed or set(params)!={'name','view','value'} or not playlist_name(params.get('name')):raise ValueError('Choose a playlist rule')
        directory=self._playlist_dir()
        try:
            raw=self._read(directory,params['name'])
            root=self._xml(raw)
            self._editable_smart(root, params['name'], allow_episodes=True)
            root=self._draft(root,params['view'],params['value'])
            predicate = self._validated_filter(directory, root, (params['name'],))
        finally:os.close(directory)
        return self._preview_query(root,execute,hashlib.sha256(raw).hexdigest(),predicate)

    def _validated_filter(self, directory, root, lineage=()):
        """Resolve same-kind local Kodi references and keep each referenced AND/OR group intact."""
        budget = [64]
        documents = None

        def expand(node, ancestors):
            """Bound recursion and refuse changed, cyclic, or ambiguous referenced playlists."""
            nonlocal documents
            rules = []
            for rule in node.findall('rule'):
                budget[0] -= 1
                if budget[0] < 0:
                    raise ValueError('Nested smart playlists exceed 64 combined rules')
                field, value = rule.get('field'), rule.findtext('value', '')
                if field != 'playlist':
                    rules.append({'field': field, 'operator': rule.get('operator'), 'value': value})
                    continue
                if len(ancestors) >= 4 or value in ancestors:
                    raise ValueError('Nested smart playlist is cyclic or too deep')
                if documents is None:
                    documents = self._reference_documents(directory)
                if (value not in documents or root.findtext('name', '').casefold() == value.casefold() or
                        any(name != value and document.findtext('name', '').casefold() == value.casefold()
                            for name, document in documents.items())):
                    raise ValueError('Referenced smart playlist is unavailable or has an ambiguous name')
                child = documents[value]
                self._editable_smart(child, value, allow_episodes=True)
                if child.get('type') != root.get('type'):
                    raise ValueError('Referenced smart playlist must use the same Kodi media type')
                nested = expand(child, (*ancestors, value))
                if nested is None:
                    raise ValueError('Choose a referenced smart playlist with matching rules')
                rules.append(nested)
            if not rules:
                return None
            return rules[0] if len(rules) == 1 else {'and' if node.findtext('match', 'all') == 'all' else 'or': rules}

        return expand(root, lineage)

    def _reference_documents(self, directory):
        """Read bounded profile-local documents for Kodi's title and filename resolution."""
        with os.scandir(directory) as entries:
            names = [entry.name for entry in entries if playlist_name(entry.name) and entry.name.lower().endswith('.xsp')]
        if len(names) > 128:
            raise ValueError('Smart playlist catalog exceeds 128 entries')
        documents = {}
        for name in names:
            raw = self._read(directory, name)
            if b'<!DOCTYPE' in raw.upper() or b'<!ENTITY' in raw.upper():
                raise ValueError('Playlist entities are unsupported')
            try: document = ET.fromstring(raw)
            except ET.ParseError: continue
            if document.tag == 'smartplaylist':
                documents[name] = document
        return documents

    def _require_unreferenced(self, directory, name, include_filename=True):
        """Reject changes that would break a Kodi filename or display-name dependency."""
        documents = self._reference_documents(directory)
        target = documents.get(name)
        if target is None:
            return
        keys = {target.findtext('name', '').casefold()} - {''}
        if include_filename:
            keys.add(name.casefold())
        for dependent, document in documents.items():
            if dependent != name and any(rule.get('field') == 'playlist' and
                    any((value.text or '').casefold() in keys for value in rule.findall('value'))
                    for rule in document.findall('rule')):
                raise ValueError('Another Kodi smart playlist uses this playlist')

    @staticmethod
    def _require_unambiguous_title(directory, title, own_filename=''):
        """Keep a display title from taking precedence over another playlist's Kodi filename."""
        if not playlist_name(title) or not title.lower().endswith('.xsp'):
            return
        with os.scandir(directory) as entries:
            if any(entry.name != own_filename and entry.name.casefold() == title.casefold() for entry in entries):
                raise ValueError('Choose a title that does not match another Kodi smart playlist filename')

    def _preview_query(self,root,execute,revision,predicate):
        """Read at most one page from Kodi using the same rules that will be saved."""
        kind = root.get('type')
        items, limits = self._query_smart_page(root, execute, predicate, ['title'], 0, 50)
        media={'movies':'movie','tvshows':'tvshow','episodes':'episode'}[kind];rows=[]
        for item in items:
            identity=item.get(media+'id');title=item.get('title',item.get('label'))
            if type(identity) is not int or identity<1 or not isinstance(title,str) or not 1<=len(title)<=160:raise ValueError('Invalid preview member')
            rows.append({'title':title,'mediaType':media,'mediaId':identity})
        return {'items':rows,'total':limits['total'],'revision':revision}

    @staticmethod
    def _query_smart_page(root, execute, predicate, fields, start, end):
        """Ask Kodi for one typed result page with the stored rule ordering."""
        kind = root.get('type')
        method = {'movies':'GetMovies', 'tvshows':'GetTVShows', 'episodes':'GetEpisodes'}[kind]
        order = root.find('order')
        query = {'properties': fields, 'limits': {'start': start, 'end': end}, 'sort': {
            'method': root.findtext('order', 'title'), 'order': order.get('direction', 'ascending') if order is not None else 'ascending'}}
        if predicate is not None:
            query['filter'] = predicate
        reply = json.loads(execute(json.dumps({'jsonrpc':'2.0', 'id':1, 'method':'VideoLibrary.' + method, 'params':query})))
        result = reply.get('result', {})
        items, limits = result.get(kind), result.get('limits', {})
        if (not isinstance(items, list) or len(items) > end - start or limits.get('start') != start or
                limits.get('end') != start + len(items) or type(limits.get('total')) is not int or
                not start + len(items) <= limits['total'] <= 10000000):
            raise ValueError('Invalid Kodi smart playlist page')
        return items, limits

    def query_saved_smart_page(self, name, kind, start, end, execute):
        """Reopen supported profile-local rules through Kodi when its directory cache has no page."""
        if not self.managed or not playlist_name(name) or not name.lower().endswith('.xsp'):
            raise ValueError('Choose a managed Kodi smart playlist')
        directory = self._playlist_dir()
        try:
            root = self._xml(self._read(directory, name))
            self._editable_smart(root, name, allow_episodes=True)
            predicate = self._validated_filter(directory, root, (name,))
        finally: os.close(directory)
        return self._read_typed_smart_page(root, predicate, kind, start, end, execute)

    def query_authored_library_node_page(self, name, kind, start, end, execute):
        """Use Kodi's typed library query when its directory cannot open an Isolde-authored filter."""
        if not self.managed or not re.fullmatch(r'Isolde-[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}\.xml', name):
            raise ValueError('Choose an authored Kodi library filter')
        directory = self._profile_dir()
        try:
            for component in ('library', 'video'):
                child = os.open(component, os.O_RDONLY | os.O_DIRECTORY | os.O_NOFOLLOW, dir_fd=directory)
                os.close(directory)
                directory = child
            node = self._read_library_node(directory, name)
        finally:
            os.close(directory)
        if (node is None or node.attrib != {'type': 'filter', 'order': '900'} or
                [child.tag for child in node][:2] != ['content', 'label'] or any(
                    child.tag not in ('match', 'rule', 'order') for child in list(node)[2:]) or any(
                    child.get('field') == 'playlist' for child in node.findall('rule'))):
            raise ValueError('This Kodi library filter requires native directory support')
        root = ET.Element('smartplaylist', {'type': node.findtext('content', '')})
        ET.SubElement(root, 'name').text = node.findtext('label')
        root.extend(list(node)[2:])
        self._editable_smart(root, name)
        predicate = self._validated_filter(None, root)
        return self._read_typed_smart_page(root, predicate, kind, start, end, execute)

    @staticmethod
    def _read_typed_smart_page(root, predicate, kind, start, end, execute):
        """Keep authored nodes and playlists on the same validated Kodi result contract."""
        content = root.get('type')
        if content not in (('movies',) if kind == 'movies' else ('tvshows', 'episodes')):
            raise ValueError('Saved Kodi playlist media kind does not match the requested view')
        media = {'movies':'movie', 'tvshows':'tvshow', 'episodes':'episode'}[content]
        fields = ['title', 'plot', 'art'] + {
            'movies': ['year', 'runtime', 'resume', 'playcount'],
            'tvshows': ['year', 'episode', 'watchedepisodes'],
            'episodes': ['season', 'episode', 'showtitle', 'tvshowid', 'runtime', 'resume', 'playcount'],
        }[content]
        items, limits = Playlists._query_smart_page(root, execute, predicate, fields, start, end)
        rows = []
        for item in items:
            identifier = item.get(media + 'id')
            if type(identifier) is not int or identifier < 1:
                raise ValueError('Kodi playlist member has no typed identity')
            rows.append({**{key: item[key] for key in fields if key in item},
                         media + 'id': identifier, 'playlistMediaType': media})
        return {'movies' if kind == 'movies' else 'tvshows': rows, 'limits': limits}

    def load_smart(self,name):
        """Round-trip the supported subset and refuse definitions whose restrictions cannot be preserved."""
        if not playlist_name(name) or not name.lower().endswith('.xsp'):
            raise ValueError('Choose a smart playlist')
        directory=self._playlist_dir()
        try:
            raw = self._read(directory,name)
            root = self._xml(raw)
            try:
                draft = self._editable_smart(root, name)
                self._validated_filter(directory, root, (name,))
                return {'draft': draft, 'revision': hashlib.sha256(raw).hexdigest()}
            except (ValueError, OSError, ET.ParseError):
                return {'inspection': self._inspect_smart(root, name)}
        finally:os.close(directory)

    @staticmethod
    def _inspect_smart(root, name):
        """Describe imported rule and option fields without supplying a writable revision."""
        rows = []
        for node in root:
            if node.tag == 'name':
                continue
            if len(rows) == 16:
                rows.append('Additional Kodi rules or options are present.')
                break
            label = ' '.join((node.get('field', 'rule'), node.get('operator', ''))) if node.tag == 'rule' else node.tag
            values = [part.strip() for part in node.itertext() if part.strip()]
            detail = ', '.join(values[:4])
            if len(values) > 4:
                detail += ', …'
            rows.append(f'{label.strip()} · {detail}'[:240] if detail else label.strip()[:240])
        return {'title': (root.findtext('name') or Path(name).stem)[:160], 'rows': rows}

    def _editable_smart(self, root, name, allow_episodes=False):
        """Reject imported constructs the rule editor would discard when it replaces a definition."""
        kinds = ('movies', 'tvshows', 'episodes') if allow_episodes else ('movies', 'tvshows')
        if set(root.attrib) != {'type'} or root.get('type') not in kinds or any(
                node.tag not in ('name', 'match', 'rule', 'order') for node in root):
            raise ValueError('This playlist uses options outside the editor')
        if any(len(root.findall(tag))>1 for tag in ('name','match','order')):
            raise ValueError('Ambiguous playlist definition')
        order=root.find('order')
        for tag in ('name', 'match', 'order'):
            node = root.find(tag)
            allowed_attributes = {'direction'} if tag == 'order' else set()
            if node is not None and (len(node) or set(node.attrib) - allowed_attributes):
                raise ValueError('This playlist uses options outside the editor')
        rules=[]
        for node in root.findall('rule'):
            if set(node.attrib)!={'field','operator'}:
                raise ValueError('This playlist uses unsupported rules')
            if node.get('field')=='inprogress' and not len(node):
                rules.append(dict(node.attrib,value=''));continue
            if len(node)!=1 or node[0].tag!='value' or len(node[0]) or node[0].attrib:
                raise ValueError('This playlist uses unsupported rules')
            rules.append(dict(node.attrib,value=node[0].text or ''))
        draft={'title':root.findtext('name') or Path(name).stem,'kind':'shows' if root.get('type')=='tvshows' else 'movies',
               'match':root.findtext('match') or 'all','rules':rules,'sort':order.text if order is not None else 'title',
               'direction':order.get('direction','ascending') if order is not None else 'ascending'}
        smart_definition(draft)
        return draft

    def edit(self,params):
        if self.managed and set(params)=={'name','draft','revision'} and playlist_name(params['name']) and params['name'].lower().endswith('.xsp'):
            root=smart_definition(params['draft'])
            directory=self._playlist_dir()
            try:
                raw=self._read(directory,params['name'])
                saved = self._xml(raw)
                if hashlib.sha256(raw).hexdigest()!=params['revision'] or saved.get('type')!=root.get('type'):
                    raise ValueError('Playlist changed; reload the draft')
                self._editable_smart(saved, params['name'])
                self._validated_filter(directory, saved, (params['name'],))
                self._validated_filter(directory, root, (params['name'],))
                if saved.findtext('name', '').casefold() != root.findtext('name', '').casefold():
                    self._require_unreferenced(directory, params['name'], include_filename=False)
                    self._require_unambiguous_title(directory, root.findtext('name', ''), params['name'])
                self._change(directory,{params['name']:ET.tostring(root,encoding='utf-8',xml_declaration=True)})
            finally:os.close(directory)
            return {'edited':True,'name':params['name']}
        if not self.managed or set(params)!={'name','view','value','revision'} or not playlist_name(params.get('name')):
            raise ValueError('Managed Kodi playlist rule edit required')
        directory=self._playlist_dir()
        try:
            raw=self._read(directory,params['name'])
            if hashlib.sha256(raw).hexdigest()!=params['revision']:raise ValueError('Playlist changed; preview the rule again')
            root=self._xml(raw)
            self._editable_smart(root, params['name'], allow_episodes=True)
            root=self._draft(root,params['view'],params['value'])
            self._validated_filter(directory, root, (params['name'],))
            self._change(directory,{params['name']:ET.tostring(root,encoding='utf-8',xml_declaration=True)})
        finally:os.close(directory)
        return {'edited':True,'name':params['name']}

    def _members(self,raw):
        text=raw.decode('utf-8');records=[];pending=[];header=[]
        for line in text.splitlines(keepends=True):
            if line.strip() and not line.startswith('#'):
                records.append(''.join(pending)+line);pending=[]
            elif not records and not pending and (line.startswith(('#EXTM3U','#PLAYLIST:')) or line.strip() == '#ISOLDE-QUEUE:audio'):header.append(line)
            else:pending.append(line)
        if not 1<=len(records)<=256:raise ValueError('Choose a playlist of 1–256 members')
        return header,records,pending

    def members(self,params):
        if not self.managed or set(params)!={'name'} or not playlist_name(params.get('name')) or not params['name'].lower().endswith(('.m3u','.m3u8')):
            raise ValueError('Choose a member playlist')
        directory=self._playlist_dir()
        try:raw=self._read(directory,params['name'])
        finally:os.close(directory)
        _,records,_=self._members(raw);rows=[]
        for index,record in enumerate(records):
            lines=record.splitlines();label=next((line.partition(',')[2] for line in lines if line.startswith('#EXTINF:') and ',' in line),'')
            if not label and any(line.startswith('#ISOLDE-ID:song:') for line in lines[:-1]):
                label=Path(lines[-1]).stem
            if not label:label='Member '+str(index+1)
            rows.append({'index':index,'title':label[:160]})
        return {'members':rows,'revision':hashlib.sha256(raw).hexdigest()}

    def reorderPlaylist(self, params):
        if not self.managed or set(params)!={'name','order','revision'} or not playlist_name(params.get('name')):
            raise ValueError('Managed Kodi member-playlist reorder required')
        order=params['order']
        if not isinstance(order,list) or not 1<=len(order)<=256 or any(type(i) is not int for i in order):
            raise ValueError('Choose a complete order of at most 256 members')
        directory=self._playlist_dir()
        try:
            name=params['name']
            if not name.lower().endswith(('.m3u','.m3u8')):raise ValueError('Use smart-playlist sort for rule-based playlists')
            raw=self._read(directory,name)
            if hashlib.sha256(raw).hexdigest()!=params['revision']:raise ValueError('Playlist changed; reload its members before editing')
            header,records,pending=self._members(raw)
            if len(records)>256 or len(order)!=len(records) or set(order)!=set(range(len(records))):
                raise ValueError('Order must include every playlist member exactly once')
            # Keep EXTINF and other per-member metadata attached to their member.
            data=(''.join(header)+''.join(records[i].rstrip('\r\n')+'\n' for i in order)+''.join(pending)).encode('utf-8')
            self._change(directory,{name:data})
        finally:os.close(directory)
        return {'reordered':True,'name':params['name'],'count':len(records)}

    def addPlaylistEntry(self, params, execute):
        """Resolve a real Kodi library file before appending an M3U member."""
        if not self.managed or set(params)!={'name','mediaType','mediaId','revision'} or not playlist_name(params.get('name')):
            raise ValueError('Managed Kodi playlist entry addition required')
        if not params['name'].lower().endswith(('.m3u','.m3u8')):
            raise ValueError('Use smart-playlist sort for rule-based playlists')
        if params['mediaType'] not in ('movie','episode','song') or type(params['mediaId']) is not int or params['mediaId'] < 1:
            raise ValueError('Choose a valid media type and ID')
        kind = params['mediaType']
        method = {'movie': 'VideoLibrary.GetMovieDetails', 'episode': 'VideoLibrary.GetEpisodeDetails',
                  'song': 'AudioLibrary.GetSongDetails'}[kind]
        reply = json.loads(execute(json.dumps({'jsonrpc':'2.0', 'id':1, 'method':method,
            'params':{kind+'id':params['mediaId'], 'properties':['file','title']}})))
        details = reply.get('result', {}).get(kind+'details', {})
        path, title = details.get('file'), details.get('title') or details.get('label')
        if (details.get(kind+'id') != params['mediaId'] or not isinstance(path, str) or not path.startswith('/')
                or len(path) > 4096 or any(ord(char)<32 for char in path)
                or not isinstance(title, str) or not title or any(ord(char)<32 for char in title)):
            raise ValueError('This item has no supported local Kodi playlist file')
        directory=self._playlist_dir()
        try:
            name=params['name']
            raw=self._read(directory,name)
            if hashlib.sha256(raw).hexdigest()!=params['revision']:raise ValueError('Playlist changed; reload its members before editing')
            header,records,pending=self._members(raw)
            if len(records)>=256:raise ValueError('Playlist is full')
            audio = '#ISOLDE-QUEUE:audio' in [line.strip() for line in header]
            if audio and kind != 'song':
                raise ValueError('Choose a song for this music playlist')
            identity = f"#ISOLDE-ID:song:{params['mediaId']}\n" if audio else ''
            entry='#EXTINF:-1,'+title[:160]+'\n'+identity+path+'\n'
            data=(''.join(header)+''.join(records)+entry+''.join(pending)).encode('utf-8')
            self._change(directory,{name:data})
        finally:os.close(directory)
        return {'added':True,'name':params['name']}

    def removePlaylistEntry(self, params):
        if not self.managed or set(params)!={'name','index','revision'} or not playlist_name(params.get('name')):
            raise ValueError('Managed Kodi playlist entry removal required')
        if not params['name'].lower().endswith(('.m3u','.m3u8')):
            raise ValueError('Use smart-playlist sort for rule-based playlists')
        if type(params['index']) is not int or params['index'] < 0:
            raise ValueError('Choose a valid member index')
        directory=self._playlist_dir()
        try:
            name=params['name']
            raw=self._read(directory,name)
            if hashlib.sha256(raw).hexdigest()!=params['revision']:raise ValueError('Playlist changed; reload its members before editing')
            header,records,pending=self._members(raw)
            if params['index']>=len(records):raise ValueError('Member index out of range')
            del records[params['index']]
            data=(''.join(header)+''.join(records)+''.join(pending)).encode('utf-8')
            self._change(directory,{name:data})
        finally:os.close(directory)
        return {'removed':True,'name':params['name']}
