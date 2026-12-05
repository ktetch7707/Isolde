import importlib.util
import ast
import hashlib
import json
import os
from pathlib import Path
import socket
import tempfile
import threading
import unittest
from unittest.mock import patch
import xml.etree.ElementTree as ET

spec = importlib.util.spec_from_file_location("bridge", Path(__file__).resolve().parents[1] / "kodi/service.isolde.bridge/bridge.py")
bridge = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bridge)


class BridgeTests(unittest.TestCase):
    def test_unavailable_smart_playlist_uses_only_the_validated_saved_query(self):
        """Keep a failed Kodi directory read scoped to a known local XSP and its original page."""
        from types import SimpleNamespace
        calls = []

        def reopen(name, kind, start, end, execute):
            """Record the original typed query without resolving a path in the dispatcher."""
            calls.append((name, kind, start, end))
            return {'movies': [], 'limits': {'start': start, 'end': start, 'total': start}}

        store = SimpleNamespace(query_saved_smart_page=reopen)
        execute = lambda _: json.dumps({'error': {'code': -32602}})
        params = {'name': 'Saved.xsp', 'kind': 'movies', 'start': 50, 'end': 100}
        self.assertIn('result', bridge.dispatch(self.request('Isolde.GetPlaylistItems', params), execute, playlists=store))
        self.assertEqual(calls, [('Saved.xsp', 'movies', 50, 100)])
        for name in ('../Saved.xsp', 'Saved.m3u8'):
            self.assertIn('error', bridge.dispatch(self.request('Isolde.GetPlaylistItems', dict(params, name=name)),
                                                   execute, playlists=store))
        self.assertEqual(len(calls), 1)

    def test_custom_node_bridge_requires_a_profile_catalog_identity(self):
        """Allow bounded Kodi reads for listed filter nodes without accepting a route or arbitrary URL."""
        from types import SimpleNamespace
        node = {"nodeName": "Drama/Local.xml", "kind": "shows", "title": "Local shows", "section": "Drama"}
        store = SimpleNamespace(library_filter_nodes=lambda: [node])
        calls = []

        def execute(raw):
            """Expose one typed show from the real Kodi directory request shape."""
            request = json.loads(raw)
            calls.append(request)
            self.assertEqual(request['method'], 'Files.GetDirectory')
            self.assertEqual(request['params']['directory'], 'library://video/Drama/Local.xml')
            return json.dumps({'result': {'files': [{'id': 9, 'type': 'tvshow', 'title': 'Local show'}],
                'limits': {'start': 0, 'end': 1, 'total': 1}}})

        catalog = bridge.dispatch(self.request('Isolde.GetLibraryNodes', {'start': 0, 'end': 50}), execute, playlists=store)
        self.assertEqual(catalog['result']['nodes'], [dict(node, nodeid=1)])
        params = {'name': 'Drama/Local.xml', 'kind': 'shows', 'start': 0, 'end': 50}
        for changes in ({'name': '../Local.xml'}, {'name': 'library://video/Local.xml'}, {'kind': 'movies'}, {'end': 51}):
            result = bridge.dispatch(self.request('Isolde.GetLibraryNodeItems', dict(params, **changes)), execute, playlists=store)
            self.assertIn('error', result)
        self.assertFalse(calls)
        result = bridge.dispatch(self.request('Isolde.GetLibraryNodeItems', params), execute, playlists=store)
        self.assertEqual(result['result']['tvshows'], [{'tvshowid': 9, 'playlistMediaType': 'tvshow', 'title': 'Local show'}])

    def test_new_library_node_falls_back_to_its_typed_kodi_query(self):
        """Keep the original catalog identity, kind and page when Kodi's directory is unavailable."""
        from types import SimpleNamespace
        name = 'Isolde-created.xml'
        calls = []

        def fallback(identity, kind, start, end, executor):
            """Record the validated node and supply a typed Kodi page."""
            self.assertIs(executor, execute)
            calls.append((identity, kind, start, end))
            return {'tvshows': [{'tvshowid': 3}], 'limits': {'start': 50, 'end': 51, 'total': 51}}

        def execute(raw):
            """Simulate the rejected directory read observed in the installed Kodi replay."""
            calls.append(json.loads(raw)['params'])
            return json.dumps({'error': {'code': -32602}})

        store = SimpleNamespace(library_filter_nodes=lambda: [{'nodeName': name, 'kind': 'shows'}],
                                query_authored_library_node_page=fallback)
        params = {'name': name, 'kind': 'shows', 'start': 50, 'end': 100}
        result = bridge.dispatch(self.request('Isolde.GetLibraryNodeItems', params), execute, playlists=store)
        self.assertEqual(result['result']['tvshows'][0]['tvshowid'], 3)
        self.assertEqual(calls[0]['directory'], 'library://video/' + name)
        self.assertEqual(calls, [calls[0], (name, 'shows', 50, 100)])

    @unittest.skipUnless(os.name == 'posix', 'Kodi node descriptors use the native profile filesystem')
    def test_custom_node_inventory_skips_folder_routes_and_symbolic_links(self):
        """Expose local metadata filters and preserve folders, aliases, and unsupported definitions."""
        spec = importlib.util.spec_from_file_location('isolde_node_playlists',
            Path(__file__).resolve().parents[1] / 'kodi/service.isolde.bridge/playlists.py')
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as temporary:
            profile = Path(temporary).resolve()
            store = module.Playlists(profile, managed=True)
            self.assertEqual(store.library_filter_nodes(), [])
            root = profile / 'library/video'
            root.mkdir(parents=True)
            valid = root / 'Local.xml'
            valid.write_text('<node type="filter"><label>Local shows</label><content>tvshows</content>'
                             '<rule field="title" operator="contains"><value>Local</value></rule></node>')
            (root / 'Alias.xml').symlink_to(valid)
            (root / 'Folder.xml').write_text('<node type="folder"><path>https://example.invalid</path></node>')
            (root / 'Path filter.xml').write_text('<node type="filter"><content>movies</content>'
                '<rule field="path" operator="is"><value>arbitrary</value></rule></node>')
            nested = root / 'Drama'
            nested.mkdir()
            (nested / 'index.xml').write_text('<node><label>Drama</label></node>')
            (nested / 'Local.xml').write_bytes(valid.read_bytes())
            (root / 'Folder alias').symlink_to(nested, target_is_directory=True)
            self.assertEqual(store.library_filter_nodes(), [
                {'nodeName': 'Drama/Local.xml', 'kind': 'shows', 'title': 'Local shows', 'section': 'Drama'},
                {'nodeName': 'Local.xml', 'kind': 'shows', 'title': 'Local shows', 'section': ''},
            ])

    @unittest.skipUnless(os.name == 'posix', 'Kodi node publishing uses the native profile filesystem')
    def test_custom_node_creation_preserves_packaged_defaults_and_profile_nodes(self):
        """Publish valid filters without replacing existing native nodes or changing the packaged defaults."""
        spec = importlib.util.spec_from_file_location('isolde_node_creation',
            Path(__file__).resolve().parents[1] / 'kodi/service.isolde.bridge/playlists.py')
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary).resolve()
            defaults = root / 'defaults'
            defaults.mkdir()
            packaged = defaults / 'Movies.xml'
            packaged.write_text('<node type="folder"><path>videodb://movies/titles/</path></node>')
            profile = root / 'profile'
            profile.mkdir()
            store = module.Playlists(profile, managed=True, default_node_root=defaults)
            draft = {'title': 'Local dramas', 'kind': 'movies', 'match': 'all', 'sort': 'title',
                     'direction': 'ascending', 'rules': [{'field': 'genre', 'operator': 'is', 'value': 'Drama'}]}
            result = bridge.dispatch(self.request('Isolde.CreateLibraryNode', {'draft': draft}), None, playlists=store)
            self.assertTrue(result['result']['saved'], result)
            first = result['result']['nodeName']
            video = profile / 'library/video'
            self.assertEqual((video / packaged.name).read_bytes(), packaged.read_bytes())
            node = ET.parse(video / first).getroot()
            self.assertEqual((node.get('type'), node.findtext('content'), node.findtext('rule/value')),
                             ('filter', 'movies', 'Drama'))
            calls = []

            def execute(raw):
                """Make the authored file use the same Kodi filter and sort as Preview."""
                request = json.loads(raw)
                calls.append(request)
                if request['method'] == 'Files.GetDirectory':
                    return json.dumps({'error': {'code': -32602}})
                params = request['params']
                self.assertEqual(request['method'], 'VideoLibrary.GetMovies')
                self.assertEqual(params['filter'], {'field': 'genre', 'operator': 'is', 'value': 'Drama'})
                self.assertEqual(params['sort'], {'method': 'title', 'order': 'ascending'})
                return json.dumps({'result': {'movies': [{'movieid': 7, 'title': 'A drama'}],
                    'limits': {'start': 0, 'end': 1, 'total': 1}}})

            query = {'name': first, 'kind': 'movies', 'start': 0, 'end': 50}
            opened = bridge.dispatch(self.request('Isolde.GetLibraryNodeItems', query), execute, playlists=store)
            self.assertEqual(opened['result']['movies'][0]['movieid'], 7)
            self.assertEqual(len(calls), 2)
            node.append(ET.Element('limit'))
            (video / first).write_bytes(ET.tostring(node))
            rejected = bridge.dispatch(self.request('Isolde.GetLibraryNodeItems', query), execute, playlists=store)
            self.assertIn('error', rejected)
            self.assertEqual(len(calls), 3)
            second = store.create_library_node(dict(draft, title='More dramas'))['nodeName']
            self.assertNotEqual(second, first)
            self.assertEqual({row['nodeName'] for row in store.library_filter_nodes()}, {first, second})
            before = {path.name: path.read_bytes() for path in video.iterdir()}
            invalid = dict(draft, rules=[{'field': 'path', 'operator': 'is', 'value': '/tmp/example'}])
            result = bridge.dispatch(self.request('Isolde.CreateLibraryNode', {'draft': invalid}), None, playlists=store)
            self.assertIn('error', result)
            self.assertEqual({path.name: path.read_bytes() for path in video.iterdir()}, before)

    def test_iptv_setup_is_scoped_and_checks_kodi_readback(self):
        """Reject arbitrary add-on requests and require Kodi to report the client enabled."""
        from types import SimpleNamespace
        managed = SimpleNamespace(managed=True)
        calls = []
        active = False

        def execute(raw):
            """Record Kodi requests and emulate one installed, initially disabled client."""
            nonlocal active
            request = json.loads(raw)
            calls.append(request)
            self.assertEqual(request["params"]["addonid"], "pvr.iptvsimple")
            if request["method"] == "Addons.SetAddonEnabled":
                self.assertIs(request["params"]["enabled"], True)
                active = True
                return json.dumps({"result": "OK"})
            return json.dumps({"result": {"addon": {"addonid": "pvr.iptvsimple", "enabled": active}}})

        method = "Isolde.EnableIptvClient"
        self.assertIn("error", bridge.dispatch(self.request(method, {}), execute))
        self.assertIn("error", bridge.dispatch(self.request(method, {"addonid": "other"}), execute, managed))
        self.assertEqual(calls, [])
        self.assertEqual(bridge.dispatch(self.request(method, {}), execute, managed)["result"],
                         {"addonId": "pvr.iptvsimple", "enabled": True})
        self.assertEqual([call["method"] for call in calls],
                         ["Addons.GetAddonDetails", "Addons.SetAddonEnabled", "Addons.GetAddonDetails"])
        self.assertIn("result", bridge.dispatch(self.request(method, {}), execute, managed))
        self.assertEqual(calls[-1]["method"], "Addons.GetAddonDetails")

    def test_music_navigation_uses_bounded_typed_kodi_queries(self):
        """Keep artist and genre navigation scoped to one typed Kodi identity."""
        calls = []

        def execute(raw):
            """Record only requests that pass bridge validation."""
            calls.append(json.loads(raw))
            return json.dumps({"result": {"limits": {"start": 50, "end": 50, "total": 50}}})

        limits = {"start": 50, "end": 100}
        for method, field in (("GetArtists", "artistid"), ("GetGenres", "genreid")):
            self.assertIn("result", bridge.dispatch(self.request(
                "AudioLibrary." + method, {"limits": limits, "sort": {"method": "label"}}), execute))
            self.assertEqual(calls[-1]["params"]["limits"], limits)
            self.assertIn("result", bridge.dispatch(self.request(
                "AudioLibrary.GetSongs", {"limits": limits, "filter": {field: 23}}), execute))
            self.assertEqual(calls[-1]["params"]["filter"], {field: 23})
        for rule in ({"artistid": True}, {"genreid": "23"}, {"genreid": 0}, {"artistid": 1, "genreid": 2}, None):
            self.assertIn("error", bridge.dispatch(self.request(
                "AudioLibrary.GetSongs", {"limits": limits, "filter": rule}), execute))
        self.assertIn("error", bridge.dispatch(self.request(
            "AudioLibrary.GetArtists", {"limits": {"start": 0, "end": 51}}), execute))
        self.assertEqual(len(calls), 4)

    def test_movie_sets_accept_only_bounded_pages_and_typed_membership(self):
        """Keep Kodi set IDs distinct from playlist names or free-form filters."""
        calls = []

        def execute(raw):
            """Record the exact request reaching Kodi."""
            calls.append(json.loads(raw))
            return json.dumps({"result": {"limits": {"start": 0, "end": 0, "total": 0}}})

        limits = {"start": 0, "end": 50}
        self.assertIn("result", bridge.dispatch(self.request(
            "VideoLibrary.GetMovieSets", {"limits": limits, "properties": ["title", "plot"]}), execute))
        self.assertIn("result", bridge.dispatch(self.request(
            "VideoLibrary.GetMovies", {"limits": limits, "filter": {"setid": 17}}), execute))
        self.assertEqual(calls[-1]["params"]["filter"], {"setid": 17})
        for params in ({"limits": limits, "filter": {"setid": True}},
                       {"limits": limits, "filter": {"setid": 17}, "watchedOnly": True}):
            self.assertIn("error", bridge.dispatch(self.request("VideoLibrary.GetMovies", params), execute))
        self.assertEqual(len(calls), 2)

    def test_ordered_video_query_rechecks_visible_items_and_every_page(self):
        """A changed boundary or visible title must stop ordered playback before writes."""
        reads = []
        changed = False

        def execute(raw):
            """Serve confirmed Kodi pages and change the second pass when requested."""
            request = json.loads(raw)
            self.assertEqual(request["method"], "VideoLibrary.GetMovies")
            self.assertEqual(request["params"]["sort"]["method"], "title")
            start = request["params"]["limits"]["start"]
            end = request["params"]["limits"]["end"]
            reads.append((start, end))
            movies = [{"movieid": i + 1} for i in range(start, end)]
            if changed and len(reads) == 4:
                movies[-1]["movieid"] = 200
            return json.dumps({"result": {"movies": movies, "limits": {"start": start, "end": end, "total": 56}}})

        query = {"method": "VideoLibrary.GetMovies",
                 "query": {"sort": {"method": "title", "order": "ascending"}},
                 "start": 2, "total": 56,
                 "items": [{"kind": "movie", "id": i} for i in range(3, 51)]}
        result = bridge.ordered_video_query(query, execute)
        self.assertEqual([row["id"] for row in result], list(range(3, 57)))
        self.assertEqual(reads, [(2, 52), (52, 56), (2, 52), (52, 56)])
        reads.clear()
        changed = True
        with self.assertRaises(ValueError):
            bridge.ordered_video_query(query, execute)

    def test_tv_show_metadata_edit_requires_kodi_readback(self):
        """Accept a show title edit only after Kodi reports that exact value."""
        calls = []
        confirmed = "Corrected title"

        def execute(raw):
            """Give the bridge explicit write acknowledgment and independent read-back."""
            request = json.loads(raw)
            calls.append((request["method"], request["params"]))
            if request["method"] == "VideoLibrary.SetTVShowDetails":
                return json.dumps({"result": "OK"})
            self.assertEqual(request["method"], "VideoLibrary.GetTVShowDetails")
            return json.dumps({"result": {"tvshowdetails": {"title": confirmed}}})

        edit = self.request("VideoLibrary.SetTVShowDetails", {"tvshowid": 7, "details": {"title": "Corrected title"}})
        self.assertEqual(bridge.dispatch(edit, execute)["result"]["ok"], True)
        self.assertEqual(calls, [
            ("VideoLibrary.SetTVShowDetails", {"tvshowid": 7, "title": "Corrected title"}),
            ("VideoLibrary.GetTVShowDetails", {"tvshowid": 7, "properties": ["title"]}),
        ])
        confirmed = "Old title"
        self.assertEqual(bridge.dispatch(edit, execute)["error"]["code"], -32000)
        before = len(calls)
        denied = self.request("VideoLibrary.SetTVShowDetails", {"tvshowid": 7, "details": {"file": "/some/path"}})
        self.assertEqual(bridge.dispatch(denied, execute)["error"]["code"], -32602)
        self.assertEqual(len(calls), before)

    def test_music_video_browse_reads_bounded_kodi_rows(self):
        """Exercise the actual frontend RPC and reject fields outside its read contract."""
        calls = []

        def execute(raw):
            """Return a Kodi music-video identity for the supported page."""
            calls.append(json.loads(raw))
            return json.dumps({"result": {"musicvideos": [{"musicvideoid": 37, "title": "Fixture"}]}})

        params = {"limits": {"start": 0, "end": 50}, "properties": ["title", "art"],
                  "sort": {"method": "title", "order": "ascending", "ignorearticle": True}}
        method = "VideoLibrary.GetMusicVideos"
        reply = bridge.dispatch(self.request(method, params), execute)
        self.assertEqual(reply["result"]["musicvideos"][0]["musicvideoid"], 37)
        self.assertEqual(calls[0]["params"], params)
        for invalid in (dict(params, properties=["file"]), dict(params, limits={"start": 0, "end": 51})):
            self.assertEqual(bridge.dispatch(self.request(method, invalid), execute)["error"]["code"], -32602)
        self.assertEqual(len(calls), 1)

    @unittest.skipUnless(os.name=="posix","Source transactions use the guest's descriptor-relative filesystem")
    def test_source_preview_stale_failure_recovery_and_profile_boundary(self):
        spec=importlib.util.spec_from_file_location("isolde_sources",Path(__file__).resolve().parents[1]/"kodi/service.isolde.bridge/sources.py")
        module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as temporary:
            profile=Path(temporary)/'profile';profile.mkdir();media=Path(temporary)/'media';media.mkdir()
            other=Path(temporary)/'other';other.mkdir()
            control=profile/'isolde';state=[];backup=[];fail_set=False;fail_restore=False;playing=False
            def execute(raw):
                request=json.loads(raw)
                if request['method']=='Player.GetActivePlayers':result=[{'playerid':1}] if playing else []
                else:result={'addons':[{'addonid':'metadata.local','name':'Local metadata'}]}
                return json.dumps({'result':result})
            def builtin(command):
                nonlocal state,backup
                request=json.loads((control/'source-request.json').read_text());operation=request['operation']
                self.assertEqual(command,'IsoldeSources('+request['token']+')')
                ok=True
                if operation=='set':
                    self.assertEqual(request['expected'],state)
                    backup=json.loads(json.dumps(state));(control/'source-config-backup.xml').write_text('<sources/>')
                    (control/'source-native-backup.json').write_text('{}')
                    source=dict(request['source']);state=[row for row in state if (row['category'],row['path'])!=(source['category'],source['path'])]
                    if not source.pop('remove'):state.append(dict(source,singlePath=True))
                    ok=not fail_set
                elif operation=='restore':
                    ok=not fail_restore
                    if ok:state=json.loads(json.dumps(backup))
                elif operation=='scanmusic':
                    self.assertEqual(request['expected'],state)
                    self.assertEqual(request['paths'],[str(media)+'/'])
                    self.assertFalse((control/'source-journal.json').exists())
                (control/'source-reply.json').write_text(json.dumps(dict(version=1,token=request['token'],ok=ok,sources=state,sourceFileExists=True)))
            store=module.Sources(profile,execute,builtin,True,[str(media)])
            draft=dict(name='Movies',path=str(media)+'/',category='video',content='movies',scraper='metadata.local',recursive=True,folderNames=False,noUpdate=False,exclude=False,remove=False)
            preview=store.handle('Isolde.PreviewSource',{'source':draft});self.assertEqual(state,[])
            self.assertFalse((control/'source-journal.json').exists())
            result=store.handle('Isolde.ApplySource',dict(source=draft,revision=preview['revision']))
            self.assertTrue(result['applied']);saved=json.loads(json.dumps(state));self.assertEqual(result['sources'][0]['name'],'Movies')
            self.assertFalse((control/'source-journal.json').exists())
            changed=dict(draft,name='Renamed');preview=store.handle('Isolde.PreviewSource',{'source':changed})
            state[0]['name']='External change'
            with self.assertRaisesRegex(ValueError,'changed after preview'):store.handle('Isolde.ApplySource',dict(source=changed,revision=preview['revision']))
            state=saved;preview=store.handle('Isolde.PreviewSource',{'source':changed});fail_set=True
            with self.assertRaises(ValueError):store.handle('Isolde.ApplySource',dict(source=changed,revision=preview['revision']))
            self.assertEqual(state,saved);self.assertFalse((control/'source-journal.json').exists())
            fail_restore=True
            with self.assertRaises(ValueError):store.handle('Isolde.ApplySource',dict(source=changed,revision=preview['revision']))
            self.assertTrue((control/'source-journal.json').exists())
            fail_restore=False;fail_set=False
            store=module.Sources(profile,execute,builtin,True,[str(media)])
            self.assertEqual(state,saved);self.assertFalse((control/'source-journal.json').exists())
            for unsafe in (dict(draft,path=str(other)+'/'),dict(draft,recursive=1),dict(draft,path=str(media)+'/../other/'),dict(draft,scraper='missing')):
                with self.assertRaises(ValueError):store.handle('Isolde.PreviewSource',{'source':unsafe})
            playing=True
            with self.assertRaisesRegex(ValueError,'Stop playback'):store.handle('Isolde.ApplySource',dict(source=changed,revision=preview['revision']))
            self.assertEqual(state,saved);playing=False
            music=dict(draft,category='music',content='music',scraper='',name='Music')
            self.assertTrue(store.handle('Isolde.PreviewSource',{'source':music})['preview'])
            with self.assertRaisesRegex(ValueError,'Add an allowed music source'):
                store.handle('Isolde.ScanMusic',{})
            music_preview=store.handle('Isolde.PreviewSource',{'source':music})
            store.handle('Isolde.ApplySource',dict(source=music,revision=music_preview['revision']))
            music_saved=json.loads(json.dumps(state))
            self.assertEqual(store.handle('Isolde.ScanMusic',{}),'OK')
            self.assertEqual(state,music_saved)
            moved=Path(temporary)/'original-media'
            media.rename(moved);media.symlink_to(other,target_is_directory=True)
            try:
                with self.assertRaisesRegex(ValueError,'Reconnect'):
                    store.handle('Isolde.ScanMusic',{})
            finally:
                media.unlink();moved.rename(media)
            playing=True
            with self.assertRaisesRegex(ValueError,'Stop playback'):
                store.handle('Isolde.ScanMusic',{})
            playing=False
            remove_music=dict(music,remove=True)
            preview=store.handle('Isolde.PreviewSource',{'source':remove_music})
            store.handle('Isolde.ApplySource',dict(source=remove_music,revision=preview['revision']))
            remove=dict(draft,remove=True);preview=store.handle('Isolde.PreviewSource',{'source':remove})
            store.handle('Isolde.ApplySource',dict(source=remove,revision=preview['revision']))
            self.assertEqual(state,[]);self.assertTrue(media.is_dir());self.assertFalse((other/'isolde').exists())
            unmanaged=module.Sources(other,execute,builtin,False,[str(media)])
            with self.assertRaises(ValueError):unmanaged.handle('Isolde.GetSources',{})

    def test_guide_acceptance_observations_respect_bridge_boundary(self):
        root=Path(__file__).resolve().parents[1]
        for name in ('guide_lifecycle.py','guide_features.py','guide-soak-acceptance.py'):
            tree=ast.parse((root/'tools'/name).read_text())
            for call in ast.walk(tree):
                if not isinstance(call,ast.Call) or not isinstance(call.func,ast.Name) or call.func.id!='rpc' or len(call.args)<2 or not isinstance(call.args[1],ast.Constant):continue
                method=call.args[1].value
                self.assertIn(method,bridge.READ_METHODS|{
                    'Isolde.PlaybackStatus','Isolde.GetArtwork','Isolde.PlaybackControl'},(name,method))
                if method=='Player.GetItem':
                    params=call.args[2];self.assertIsInstance(params,ast.Dict)
                    properties=next(value for key,value in zip(params.keys,params.values) if ast.literal_eval(key)=='properties')
                    self.assertEqual(ast.literal_eval(properties),[],name)
                if method=='Isolde.PlaybackControl':
                    self.assertEqual(ast.literal_eval(call.args[2]),{'action':'stop'},name)
        helper_spec=importlib.util.spec_from_file_location('guide_fixture_identity',root/'tools/guide_lifecycle.py')
        helper=importlib.util.module_from_spec(helper_spec);helper_spec.loader.exec_module(helper)
        observed=[]
        def rpc(directory,method,params):
            def execute(raw):
                observed.append(json.loads(raw));return json.dumps({'result':{'episodes':[{'episodeid':7,'season':1,'episode':2}]}})
            response=bridge.dispatch(self.request(method,params),execute)
            self.assertNotIn('error',response);return response['result']
        media=Path('/known-fixture')
        with patch.object(helper,'fixture_file',side_effect=lambda root,path:path):
            self.assertEqual(helper.episode_fixture(media,7,rpc,None),media/'Isolde Television Fixture/Fixture S01E02.ogv')
            with self.assertRaises(RuntimeError):helper.episode_fixture(media,8,rpc,None)
        self.assertEqual(observed[0]['params'],{'properties':['season','episode'],'limits':{'start':0,'end':50}})

    def test_player_identity_read_is_strict_and_path_free(self):
        calls=[]
        def execute(raw):
            request=json.loads(raw);calls.append(request)
            self.assertEqual(request["method"],"Player.GetItem");self.assertEqual(request["params"]["properties"],[])
            return json.dumps({"result":{"item":{"id":7,"type":"episode","label":"Local fixture"}}})
        for player in (0,1):
            reply=bridge.dispatch(self.request("Player.GetItem",{"playerid":player,"properties":[]}),execute)
            self.assertEqual(reply["result"]["item"]["id"],7);self.assertNotIn("file",reply["result"]["item"])
        self.assertEqual(len(calls),2)
        for params in ({"playerid":True,"properties":[]},{"playerid":"1","properties":[]},{"playerid":2,"properties":[]},
                       {"playerid":1,"properties":[],"extra":0},{"playerid":1,"properties":["file"]},
                       {"playerid":1},{"properties":[]},{"playerid":1,"properties":{}},{"playerid":1,"properties":None}):
            self.assertIn("error",bridge.dispatch(self.request("Player.GetItem",params),lambda _:self.fail("Invalid identity request reached Kodi")))

    def test_subtitle_loading_routes_only_through_managed_playback(self):
        class Playback:
            def __init__(self): self.calls=[]
            def handle(self, method, params):
                self.calls.append((method,params))
                return {"loaded":True}
        playback=Playback()
        params={"path":"/owned/generated.en.srt"}
        response=bridge.dispatch(self.request("Isolde.LoadSubtitle",params),lambda _:self.fail("Subtitle loading must not use raw Kodi RPC"),playback=playback)
        self.assertEqual(response["result"],{"loaded":True})
        self.assertEqual(playback.calls,[("Isolde.LoadSubtitle",params)])

    def test_subtitle_track_operations_route_only_through_managed_playback(self):
        class Playback:
            def __init__(self): self.calls=[]
            def handle(self, method, params):
                self.calls.append((method,params))
                return {"tracks":[],"enabled":False,"selectedId":-1}
        playback=Playback()
        for method,params in (("Isolde.GetSubtitleTracks",{}),("Isolde.SetSubtitleTrack",{"subtitleId":"off"})):
            response=bridge.dispatch(self.request(method,params),lambda _:self.fail("Subtitle track control must not use raw Kodi RPC"),playback=playback)
            self.assertIn("result",response)
        self.assertEqual(playback.calls,[("Isolde.GetSubtitleTracks",{}),("Isolde.SetSubtitleTrack",{"subtitleId":"off"})])

    def test_pvr_broadcast_reads_are_bounded_and_read_only(self):
        calls=[]
        def execute(raw):
            calls.append(json.loads(raw));return json.dumps({"result":{"broadcasts":[],"limits":{"start":0,"end":0,"total":0}}})
        params={"channelid":7,"properties":["title","starttime","endtime"],"limits":{"start":0,"end":50}}
        self.assertIn("result",bridge.dispatch(self.request("PVR.GetBroadcasts",params),execute))
        self.assertEqual(calls[0]["method"],"PVR.GetBroadcasts")
        for invalid in (dict(params,channelid=True),dict(params,channelid=0),dict(params,limits={"start":0,"end":51}),dict(params,properties=["file"]),dict(params,exec="anything")):
            self.assertIn("error",bridge.dispatch(self.request("PVR.GetBroadcasts",invalid),lambda _:self.fail("Invalid PVR read reached Kodi")))

    def test_guide_candidates_join_show_metadata_without_scanning_or_mutating(self):
        calls=[]
        def execute(raw):
            request=json.loads(raw);calls.append(request);method=request["method"];params=request["params"]
            if method=="VideoLibrary.GetEpisodes":
                self.assertEqual(params["limits"],{"start":0,"end":50})
                self.assertNotIn("tag",params["properties"])
                result={"episodes":[{"episodeid":7,"tvshowid":9,"title":"Local cartoon","runtime":1200,"file":"/media/cartoon.mkv","showtitle":"Series","season":1,"episode":1,"firstaired":"2020-01-02",
                    "cast":[{"name":"Fixture actor"}],"streamdetails":{"audio":[{"language":"eng"}]}},
                    {"episodeid":8,"tvshowid":9,"title":"Remote","runtime":1200,"file":"https://example.invalid/video"}],"limits":{"start":0,"end":2,"total":2}}
            elif method=="VideoLibrary.GetTVShowDetails":
                self.assertEqual(params["tvshowid"],9);result={"tvshowdetails":{"studio":["Cartoon Network"],"genre":["Animation"],"tag":["Family"],"year":2019}}
            else:self.fail("Unexpected/mutating guide method: "+method)
            return json.dumps({"result":result})
        result=bridge.dispatch(self.request("Isolde.GuideCandidates",{"kind":"episode","start":0,"end":50}),execute)["result"]
        self.assertEqual(result["skipped"],1);self.assertEqual(len(result["items"]),1)
        item=result["items"][0];self.assertEqual(item["mediaType"],"episode");self.assertEqual(item["mediaId"],7)
        self.assertEqual(item["studio"],["Cartoon Network"]);self.assertEqual(item["genre"],["Animation"]);self.assertEqual(item["year"],2020)
        self.assertEqual(item["tag"],["Family"]);self.assertEqual(item["actor"],["Fixture actor"]);self.assertEqual(item["language"],["eng"])
        self.assertEqual([r["method"] for r in calls],["VideoLibrary.GetEpisodes","VideoLibrary.GetTVShowDetails"])
        for invalid in ({"kind":"shell","start":0,"end":50},{"kind":"movie","start":False,"end":50},{"kind":"movie","start":0,"end":51},{"kind":"movie","start":0,"end":50,"file":"/private"}):
            result=bridge.dispatch(self.request("Isolde.GuideCandidates",invalid),lambda _:self.fail("Invalid parameters reached Kodi"))
            self.assertIn("error",result)

    def test_guide_metadata_requests_obey_kodi_field_enums(self):
        # Supported subset from Omega schema/types.json, not the bridge's field map.
        # Episode deliberately has no tag; parent TVShow does.
        common={"title","file","playcount","year","genre","rating","lastplayed"}
        allowed={"movie":common|{"runtime","studio","tag","director","cast","streamdetails","plot","country"},
                 "episode":(common-{"genre"})|{"runtime","showtitle","season","episode","tvshowid","firstaired","director","cast","streamdetails","plot"},
                 "musicvideo":common|{"runtime","studio","tag","director","streamdetails","artist","album","plot"},
                 "song":(common-{"rating"})|{"duration","artist","album","track","disc","comment"}}
        methods={"movie":("VideoLibrary.GetMovies","movies"),"episode":("VideoLibrary.GetEpisodes","episodes"),
                 "musicvideo":("VideoLibrary.GetMusicVideos","musicvideos"),"song":("AudioLibrary.GetSongs","songs")}
        for kind,(method,key) in methods.items():
            with self.subTest(kind=kind):
                calls=[]
                def execute(raw):
                    request=json.loads(raw);calls.append(request);params=request["params"]
                    if request["method"]==method:
                        self.assertLessEqual(set(params["properties"]),allowed[kind])
                        self.assertEqual(params["limits"],{"start":0,"end":50})
                        row={kind+"id":7,"title":"Local fixture","file":"/media/local.mkv","runtime":1200,"duration":1200,"playcount":0}
                        if kind=="episode":row["tvshowid"]=9
                        row={field:value for field,value in row.items() if field==kind+"id" or field in params["properties"]}
                        result={key:[row],"limits":{"start":0,"end":1,"total":1}}
                    elif request["method"]=="VideoLibrary.GetTVShowDetails" and kind=="episode":
                        self.assertLessEqual(set(params["properties"]),{"title","studio","genre","tag","year","plot","episode"})
                        result={"tvshowdetails":{field:value for field,value in {"tag":["Inherited"]}.items() if field in params["properties"]}}
                    else:self.fail("Unexpected/mutating metadata query: "+request["method"])
                    return json.dumps({"result":result})
                reply=bridge.dispatch(self.request("Isolde.GuideCandidates",{"kind":kind,"start":0,"end":50}),execute)
                self.assertIn("result",reply);self.assertEqual(reply["result"]["skipped"],0)
                item=reply["result"]["items"][0];self.assertEqual((item["mediaType"],item["mediaId"],item["playcount"]),(kind,7,0))
                if kind=="episode":self.assertEqual(item["tag"],["Inherited"])
                self.assertEqual(len(calls),2 if kind=="episode" else 1)

    @unittest.skipUnless(os.name=="posix","Kodi playlist writes run inside the Linux guest")
    def test_smart_decade_playlists_preview_and_preserve_shelf_identity(self):
        """Exercise combined year rules, bounded preview, publication and revision-checked edits."""
        spec=importlib.util.spec_from_file_location('isolde_smart_playlists',Path(__file__).resolve().parents[1]/'kodi/service.isolde.bridge/playlists.py')
        module=importlib.util.module_from_spec(spec);spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as directory:
            store=module.Playlists(directory,managed=True)
            files=Path(directory)/'playlists/video'
            for decade in (1980,1990,2000):
                draft={'title':f'{decade}s Movies','kind':'movies','match':'all','sort':'year','direction':'ascending',
                       'rules':[{'field':'year','operator':'greaterthan','value':str(decade-1)},
                                {'field':'year','operator':'lessthan','value':str(decade+10)}]}
                before=set(files.iterdir())

                def execute(raw):
                    """Confirm that Kodi receives both strict bounds in one AND filter."""
                    params=json.loads(raw)['params']
                    self.assertEqual(params['filter'],{'and':draft['rules']})
                    self.assertEqual(params['limits'],{'start':0,'end':50})
                    return json.dumps({'result':{'movies':[{'movieid':12,'title':'A matching film'}],
                                                   'limits':{'start':0,'end':1,'total':1}}})

                preview=store.preview({'draft':draft},execute)
                self.assertEqual(preview['total'],1)
                self.assertEqual(set(files.iterdir()),before)
                created=store.create({'draft':draft})
                filename=created['playlistName']
                loaded=store.preview({'name':filename,'load':True},execute)
                self.assertEqual(loaded['draft'],draft)
                renamed=dict(draft,title=f'Best of the {decade}s')
                store.edit({'name':filename,'draft':renamed,'revision':loaded['revision']})
                self.assertEqual(store.load_smart(filename)['draft'],renamed)
                with self.assertRaises(ValueError):store.edit({'name':filename,'draft':draft,'revision':loaded['revision']})
                self.assertEqual(store.load_smart(filename)['draft'],renamed)
            self.assertEqual(len(list(files.glob('*.xsp'))),3)
            child = files / 'Child.xsp'
            child.write_bytes(b'<smartplaylist type="movies"><name>Child</name><match>one</match>'
                              b'<rule field="year" operator="is"><value>1990</value></rule>'
                              b'<rule field="year" operator="is"><value>2000</value></rule></smartplaylist>')
            nested_rule = {'field': 'playlist', 'operator': 'is', 'value': child.name}
            nested = dict(draft, title='Nested example', rules=[nested_rule, draft['rules'][0]])

            def preview_nested(raw):
                """Require Kodi to receive a child OR group within the parent AND group."""
                params = json.loads(raw)['params']
                self.assertEqual(params['filter'], {'and': [{'or': [
                    {'field':'year','operator':'is','value':'1990'}, {'field':'year','operator':'is','value':'2000'}]},
                    draft['rules'][0]]})
                return json.dumps({'result': {'movies': [], 'limits': {'start': 0, 'end': 0, 'total': 0}}})

            before = set(files.iterdir())
            self.assertEqual(store.preview({'draft': nested}, preview_nested)['total'], 0)
            self.assertEqual(set(files.iterdir()), before)
            nested_name = store.create({'draft': nested})['playlistName']
            saved_nested = store.load_smart(nested_name)
            self.assertEqual(saved_nested['draft'], nested)

            def reopen_nested(raw):
                """Represent Kodi's stale directory response followed by its validated library query."""
                request = json.loads(raw)
                if request['method'] == 'Files.GetDirectory':
                    return json.dumps({'error': {'code': -32602}})
                self.assertEqual(request['method'], 'VideoLibrary.GetMovies')
                self.assertEqual(request['params']['filter']['and'][1], draft['rules'][0])
                return json.dumps({'result': {'movies': [{'movieid': 22, 'title': 'Matching movie'}],
                    'limits': {'start': 0, 'end': 1, 'total': 1}}})

            page = bridge.dispatch(self.request('Isolde.GetPlaylistItems', {
                'name': nested_name, 'kind': 'movies', 'start': 0, 'end': 50}), reopen_nested, playlists=store)
            self.assertEqual(page['result']['movies'], [{
                'movieid': 22, 'title': 'Matching movie', 'playlistMediaType': 'movie'}])
            cycle = dict(nested, rules=[dict(nested_rule, value=nested_name)])
            with self.assertRaisesRegex(ValueError, 'cyclic'):
                store.edit({'name': nested_name, 'draft': cycle, 'revision': saved_nested['revision']})
            self.assertEqual(store.load_smart(nested_name), saved_nested)
            with self.assertRaisesRegex(ValueError, 'Another Kodi smart playlist'):
                store.rename({'name': child.name, 'newName': 'New child.xsp'})
            with self.assertRaisesRegex(ValueError, 'Another Kodi smart playlist'):
                store.delete({'name': child.name})
            store.rename_title(child.name, 'New display title')
            self.assertEqual(store.load_smart(nested_name), saved_nested)
            with self.assertRaisesRegex(ValueError, 'does not match another Kodi smart playlist filename'):
                store.create({'draft': dict(draft, title=child.name)})
            with self.assertRaisesRegex(ValueError, 'does not match another Kodi smart playlist filename'):
                store.rename_title(nested_name, child.name.lower())
            self.assertEqual(store.load_smart(nested_name), saved_nested)
            imported = files / 'Imported.xsp'
            for extra, description in (
                    (b'<rule field="playlist" operator="is"><value>Kids</value></rule>', 'playlist is · Kids'),
                    (b'<rule field="genre" operator="is"><value>Drama</value><value>Comedy</value></rule>',
                     'genre is · Drama, Comedy'),
                    (b'<limit>12</limit>', 'limit · 12')):
                original = b'<smartplaylist type="movies"><name>Imported</name>' + extra + b'</smartplaylist>'
                imported.write_bytes(original)
                revision = hashlib.sha256(original).hexdigest()
                self.assertEqual(store.load_smart(imported.name), {
                    'inspection': {'title': 'Imported', 'rows': [description]}})
                with self.assertRaises(ValueError):
                    store.edit({'name': imported.name, 'draft': draft, 'revision': revision})
                with self.assertRaises(ValueError):
                    store.edit({'name': imported.name, 'view': 'all', 'value': '', 'revision': revision})
                self.assertEqual(imported.read_bytes(), original)

    @unittest.skipUnless(os.name=="posix","Kodi playlist writes run inside the Linux guest")
    def test_create_playlist_is_kodi_owned_atomic_and_profile_bounded(self):
        module_spec=importlib.util.spec_from_file_location("isolde_playlists",Path(__file__).resolve().parents[1]/"kodi/service.isolde.bridge/playlists.py")
        module=importlib.util.module_from_spec(module_spec);module_spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as directory:
            profile=Path(directory)/"profile";profile.mkdir()
            store=module.Playlists(profile,True)
            params={"name":"Family & friends","kind":"movies","view":"genre","value":"Adventure"}
            result=store.create(params);folder=profile/"playlists/video";saved=folder/result["playlistName"]
            self.assertTrue(saved.is_file());self.assertEqual(saved.stat().st_mode & 0o777,0o600)
            xml=ET.fromstring(saved.read_bytes());self.assertEqual(xml.attrib["type"],"movies")
            self.assertEqual(xml.findtext("name"),"Family & friends");self.assertEqual(xml.find("rule").attrib,{"field":"genre","operator":"is"})
            self.assertEqual(xml.findtext("rule/value"),"Adventure")
            before={p.name:p.read_bytes() for p in folder.iterdir()}
            real_fsync=module.os.fsync;count=0
            def fail_publication(descriptor):
                nonlocal count
                count+=1
                if count==2:raise OSError("Injected directory fsync failure")
                return real_fsync(descriptor)
            with patch.object(module.os,"fsync",side_effect=fail_publication):
                with self.assertRaises(OSError):store.create(dict(params,name="Should roll back"))
            self.assertEqual({p.name:p.read_bytes() for p in folder.iterdir()},before)
            for invalid in (dict(params,name=""),dict(params,view="shell"),dict(params,value="x\x00y"),dict(params,directory="/private")):
                with self.assertRaises(ValueError):store.create(invalid)
            with self.assertRaises(ValueError):module.Playlists(profile,False).create(params)
            other=Path(directory)/"other";other.mkdir();linked=Path(directory)/"linked";linked.symlink_to(other,target_is_directory=True)
            with self.assertRaises(OSError):module.Playlists(linked,True).create(params)
            self.assertEqual(list(other.iterdir()),[])
            reply=bridge.dispatch(self.request("Isolde.CreatePlaylist",params),lambda _:self.fail("No generic RPC for playlist write"),playlists=store)
            self.assertTrue(reply["result"]["saved"])
            self.assertIn("error",bridge.dispatch(self.request("Isolde.CreatePlaylist",params),lambda _:None))
            # Exercise the existing management operations against real owned files.
            renamed='Renamed.xsp'
            store.rename({'name':saved.name,'newName':renamed})
            self.assertFalse(saved.exists());self.assertEqual(ET.fromstring((folder/renamed).read_bytes()).findtext('name'),'Renamed')
            collision=folder/'Collision.xsp';collision.write_bytes(b'existing playlist')
            before={p.name:p.read_bytes() for p in folder.iterdir()}
            with self.assertRaises(ValueError):store.rename({'name':renamed,'newName':collision.name})
            self.assertEqual({p.name:p.read_bytes() for p in folder.iterdir()},before)
            # Actual process death after destination publication must restore on cold open.
            child=os.fork()
            if child==0:
                real_write=store._write
                def crash_after_write(descriptor,name,data):
                    real_write(descriptor,name,data)
                    if name=='Crash.xsp':os._exit(73)
                store._write=crash_after_write
                store.rename({'name':renamed,'newName':'Crash.xsp'});os._exit(1)
            _,status=os.waitpid(child,0);self.assertEqual(os.waitstatus_to_exitcode(status),73)
            store=module.Playlists(profile,True)
            self.assertEqual({p.name:p.read_bytes() for p in folder.iterdir()},before)
            real_write=store._write;failed=False
            def fail_replacement(descriptor,name,data):
                nonlocal failed
                real_write(descriptor,name,data)
                if name==renamed and not failed:failed=True;raise OSError('Injected replacement failure')
            with patch.object(store,'_write',side_effect=fail_replacement):
                with self.assertRaises(OSError):store.sort({'name':renamed,'sort':'year','direction':'descending'})
            self.assertEqual({p.name:p.read_bytes() for p in folder.iterdir()},before)
            preview_params={'name':renamed,'view':'search','value':'Fixture'}
            def execute_preview(raw):
                request=json.loads(raw);self.assertEqual(request['method'],'VideoLibrary.GetMovies')
                self.assertEqual(request['params']['limits'],{'start':0,'end':50})
                self.assertEqual(request['params']['filter'],{'field':'title','operator':'contains','value':'Fixture'})
                return json.dumps({'result':{'movies':[{'movieid':1,'title':'Fixture'}],'limits':{'start':0,'end':1,'total':1}}})
            preview=store.preview(preview_params,execute_preview)
            self.assertEqual({p.name:p.read_bytes() for p in folder.iterdir()},before)
            store.edit(dict(preview_params,revision=preview['revision']))
            edited=(folder/renamed).read_bytes();self.assertEqual(ET.fromstring(edited).findtext('rule/value'),'Fixture')
            with self.assertRaises(ValueError):store.edit(dict(preview_params,revision=preview['revision']))
            self.assertEqual((folder/renamed).read_bytes(),edited)
            store.sort({'name':renamed,'sort':'title','direction':'descending'})
            self.assertEqual(ET.fromstring((folder/renamed).read_bytes()).find('order').get('direction'),'descending')
            member=folder/'Members.m3u8';member.write_text('#EXTM3U\n#EXTINF:1,Alpha\n/a.ogv\n#EXTINF:2,Beta\n/b.ogv\n#EXTINF:3,Gamma\n/c.ogv\n')
            order=store.members({'name':member.name});original=member.read_bytes()
            self.assertEqual([r['title'] for r in order['members']],['Alpha','Beta','Gamma'])
            for invalid in ([0],[True,1,2],[0,0,2],[0,1,3]):
                with self.assertRaises(ValueError):store.reorderPlaylist({'name':member.name,'order':invalid,'revision':order['revision']})
                self.assertEqual(member.read_bytes(),original)
            store.reorderPlaylist({'name':member.name,'order':[2,0,1],'revision':order['revision']})
            self.assertEqual(member.read_text(),'#EXTM3U\n#EXTINF:3,Gamma\n/c.ogv\n#EXTINF:1,Alpha\n/a.ogv\n#EXTINF:2,Beta\n/b.ogv\n')
            with self.assertRaises(ValueError):store.reorderPlaylist({'name':member.name,'order':[0,1,2],'revision':order['revision']})
            store.rename({'name':renamed,'title':'Shelf title'})
            self.assertEqual(ET.fromstring((folder/renamed).read_bytes()).findtext('name'),'Shelf title')
            self.assertEqual(ET.fromstring((folder/renamed).read_bytes()).findtext('rule/value'),'Fixture')
            def lookup_member(raw):
                """Return a real library path for the requested fixture ID."""
                request=json.loads(raw)
                self.assertEqual(request['method'],'VideoLibrary.GetEpisodeDetails')
                self.assertEqual(request['params']['episodeid'],7)
                return json.dumps({'result':{'episodedetails':{'episodeid':7,'title':'Local show','file':'/shows/local.ogv'}}})

            revision=store.members({'name':member.name})['revision']
            store.addPlaylistEntry({'name':member.name,'mediaType':'episode','mediaId':7,'revision':revision},lookup_member)
            self.assertTrue(member.read_text().endswith('#EXTINF:-1,Local show\n/shows/local.ogv\n'))
            with self.assertRaises(ValueError):store.removePlaylistEntry({'name':member.name,'index':3,'revision':revision})
            store.removePlaylistEntry({'name':member.name,'index':3,'revision':store.members({'name':member.name})['revision']})
            self.assertNotIn('/shows/local.ogv',member.read_text())
            foreign=Path(directory)/'untouched.xsp';foreign.write_text('untouched');link=folder/'Link.xsp';link.symlink_to(foreign)
            with self.assertRaises(OSError):store.delete({'name':link.name})
            self.assertEqual(foreign.read_text(),'untouched');link.unlink()
            store.delete({'name':renamed});self.assertFalse((folder/renamed).exists())

    def test_pvr_group_writes_do_not_reach_kodi(self):
        """Refuse unimplemented Kodi group mutations without forwarding the request."""
        for method in ("Isolde.AddToGroup", "Isolde.RemoveFromGroup"):
            request = self.request(method, {"id": 3, "memberid": 9, "type": "channel"})
            reply = bridge.dispatch(request, lambda _: self.fail("Unsupported mutation reached Kodi"))
            self.assertEqual(reply["error"]["code"], -32601)

    def test_native_video_queue_save_reopen_and_failed_write_recovery(self):
        """Verify legacy video snapshots still restore in order."""
        self.check_native_queue_round_trip(False)

    def test_native_audio_queue_save_reopen_and_failed_write_recovery(self):
        """Verify audio writes stay in native queue zero and recover the prior order."""
        self.check_native_queue_round_trip(True)

    def check_native_queue_round_trip(self, audio):
        """Exercise real playlist files and the private RPC contract with Kodi boundary fixtures."""
        modules = {}
        addon = Path(__file__).resolve().parents[1] / "kodi/service.isolde.bridge"
        for name in ("playlists", "playback"):
            spec = importlib.util.spec_from_file_location(name, addon / (name + ".py"))
            modules[name] = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(modules[name])
        with tempfile.TemporaryDirectory() as directory:
            profile = Path(directory)
            (profile / "playlists/video").mkdir(parents=True)
            paths = {1: profile / "one.mkv", 2: profile / "two.mkv"}
            for path in paths.values():
                path.touch()
            first, second = ("song", "song") if audio else ("movie", "episode")
            queue = [(first, 1), (second, 2), (first, 1)]
            adds_before_refusal = None
            refuse_open = True

            def execute(raw):
                """Stand in for Kodi while verifying typed IDs and ordered queue writes."""
                nonlocal adds_before_refusal
                request = json.loads(raw)
                method, params = request["method"], request["params"]
                if method.startswith("Playlist."):
                    self.assertEqual(params["playlistid"], 0 if audio else 1)
                if method == "Playlist.GetItems":
                    start, end = params["limits"]["start"], params["limits"]["end"]
                    self.assertLessEqual(end - start, 50)
                    rows = [{"type": kind, "id": ident, "file": str(paths[ident])}
                            for kind, ident in queue[start:end]]
                    result = {"items": rows, "limits": {"start": start, "end": start + len(rows), "total": len(queue)}}
                elif method == "Player.GetActivePlayers":
                    result = []
                elif method == "Player.Open":
                    self.assertEqual(queue, original)
                    self.assertEqual(params["item"], {"playlistid": 0 if audio else 1, "position": 0})
                    result = "refused" if refuse_open else "OK"
                elif method == "Playlist.Clear":
                    queue.clear()
                    result = "OK"
                elif method == "Playlist.Add":
                    if audio:
                        self.assertEqual(len(params["item"]), 1)
                    if adds_before_refusal == 0:
                        adds_before_refusal = None
                        return json.dumps({"error": {"code": -32000}})
                    if adds_before_refusal is not None:
                        adds_before_refusal -= 1
                    for item in params["item"]:
                        key, ident = next(iter(item.items()))
                        queue.append((key[:-2], ident))
                    result = "OK"
                else:
                    kind = {"AudioLibrary.GetSongDetails": "song", "VideoLibrary.GetMovieDetails": "movie",
                            "VideoLibrary.GetEpisodeDetails": "episode"}[method]
                    self.assertEqual(kind == "song", audio)
                    result = {kind + "details": {"file": str(paths[params[kind + "id"]])}}
                return json.dumps({"result": result})

            playback = modules["playback"].Playback(execute, lambda _: None, managed=True)
            playlists = modules["playlists"].Playlists(profile, managed=True)
            save_params = {"name": "Friday", **({"queue": "audio"} if audio else {})}
            saved = bridge.dispatch(self.request("Isolde.SaveVideoQueue", save_params),
                                    execute, playback=playback, playlists=playlists)["result"]
            filename = saved["playlistName"]
            original = queue[:]
            saved_audio, rows = playlists.read_saved_queue(filename)
            self.assertEqual(saved_audio, audio)
            self.assertEqual([row[:2] for row in rows], original)
            queue[:] = [(second, 2)]
            adds_before_refusal = 1 if audio else 0
            request = self.request("Isolde.RestoreVideoQueue", {"name": filename})
            self.assertIn("error", bridge.dispatch(request, execute, playback=playback, playlists=playlists))
            self.assertEqual(queue, [(second, 2)])
            self.assertEqual(bridge.dispatch(request, execute, playback=playback, playlists=playlists)["result"],
                             {"restored": True, "count": 3, **({"queue": "audio"} if audio else {})})
            self.assertEqual(queue, original)
            if audio:
                append = self.request("Isolde.AppendVideoQueue", {
                    "items": [{"kind": "song", "id": 1}, {"kind": "song", "id": 2}], "queue": "audio"})
                self.assertEqual(bridge.dispatch(append, execute, playback=playback)["result"],
                                 {"appended": True, "count": 2, "queue": "audio"})
                self.assertEqual(queue, original + [("song", 1), ("song", 2)])
            queue[:] = [(second, 2)]
            play_request = self.request("Isolde.RestoreVideoQueue", {"name": filename, "play": True})
            self.assertIn("error", bridge.dispatch(play_request, execute, playback=playback, playlists=playlists))
            self.assertEqual(queue, [(second, 2)])
            refuse_open = False
            started = bridge.dispatch(play_request, execute, playback=playback, playlists=playlists)["result"]
            self.assertEqual((started["state"], started["queueMediaType"], started["queueMediaId"]), ("starting", first, 1))
            self.assertEqual(queue, original)
            if audio:
                # An accepted native open starts the pending attribution. Only a confirmed start advances it.
                catalog_params = {"start": 0, "end": 50, "sort": "recent"}
                list_request = self.request("Isolde.GetMusicPlaylists", catalog_params)
                other = playlists.save_video_queue("Earlier alphabetically", rows, True)["playlistName"]
                playlists.save_video_queue("Video fixture", [("movie", 1, str(paths[1]))])
                before = bridge.dispatch(list_request, execute, playlists=playlists)["result"]["musicplaylists"]
                self.assertEqual([row["playlistName"] for row in before], [other, filename])
                self.assertTrue(all(row["lastListened"] == 0 for row in before))
                playback.confirm_audio_playlist_start()
                playlists.rename_title(filename, "Friday renamed")
                after = bridge.dispatch(list_request, execute, playlists=playlists)["result"]["musicplaylists"]
                self.assertEqual([row["playlistName"] for row in after], [filename, other])
                self.assertGreater(after[0]["lastListened"], 0)
                self.assertEqual((after[0]["title"], after[0]["trackCount"]), ("Friday renamed", 3))

    def test_listening_chart_counts_only_qualified_window_events_for_its_profile(self):
        """Verify opt-in, rolling-window counts, live metadata, and clear independently of playcount."""
        import time
        addon = Path(__file__).resolve().parents[1] / "kodi/service.isolde.bridge/playlists.py"
        spec = importlib.util.spec_from_file_location("listening_playlists", addon)
        module = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(module)
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            for profile in ('first', 'second'):
                (root / profile).mkdir()
            first = module.Playlists(root / 'first', managed=True)
            second = module.Playlists(root / 'second', managed=True)
            self.assertFalse(first.record_listening(42))
            def execute(raw):
                """Supply metadata without supplying or trusting any lifetime playcount."""
                request = json.loads(raw)
                self.assertEqual(request['method'], 'AudioLibrary.GetSongDetails')
                song = request['params']['songid']
                return json.dumps({'result': {'songdetails': {'songid': song, 'title': str(song)}}})
            configure = self.request("Isolde.ConfigureListeningHistory", {"enabled": True})
            self.assertTrue(bridge.dispatch(configure, execute, playlists=first)["result"]["enabled"])
            now = int(time.time())
            for song, days in [(42, 1), (42, 3), (9, 2), (9, 31), (9, 32)]:
                first.record_listening(song, now - days * 86400)
            request = self.request("Isolde.GetListeningChart", {"days": 30, "start": 0, "end": 50})
            result = bridge.dispatch(request, execute, playlists=first)["result"]
            self.assertEqual([(row["songid"], row["chartPlays"]) for row in result["listeningchart"]], [(42, 2), (9, 1)])
            self.assertEqual(bridge.dispatch(request, execute, playlists=second)["result"]["listeningchart"], [])
            clear = self.request("Isolde.ConfigureListeningHistory", {"clear": True})
            self.assertTrue(bridge.dispatch(clear, execute, playlists=first)["result"]["enabled"])
            self.assertEqual(bridge.dispatch(request, execute, playlists=first)["result"]["listeningchart"], [])

    def test_saved_playlist_catalog_and_members_are_read_only_and_bounded(self):
        calls=[]
        def execute(raw):
            req=json.loads(raw);calls.append(req)
            self.assertEqual(req["method"],"Files.GetDirectory")
            params=req["params"];start=params["limits"]["start"]
            self.assertLessEqual(params["limits"]["end"]-start,50)
            if params["directory"].endswith("/video/"):
                files=[{"file":"special://profile/playlists/video/Family films.xsp","label":"Family films"},
                       {"file":"/private/secret.xsp","label":"Foreign"}]
            else:
                self.assertEqual(params["directory"],"special://profile/playlists/video/Family films.xsp")
                files=[{"id":41,"type":"movie","title":"Local film","file":"/private/media.mkv","resume":{"position":7}}]
            return json.dumps({"result":{"files":files,"limits":{"start":start,"end":start+len(files),"total":start+len(files)}}})
        catalog=bridge.dispatch(self.request("Isolde.GetPlaylists"),execute)["result"]
        self.assertEqual([p["playlistName"] for p in catalog["playlists"]],["Family films.xsp"])
        result=bridge.dispatch(self.request("Isolde.GetPlaylistItems",{"name":"Family films.xsp","kind":"movies","start":0,"end":50}),execute)["result"]
        self.assertEqual(result["movies"][0]["movieid"],41)
        self.assertNotIn("file",result["movies"][0])
        self.assertEqual(result["movies"][0]["resume"]["position"],7)
        count=len(calls)
        for name in ("../secret.xsp","/secret.xsp","https://private.xsp","%2e%2e.xsp","bad\x00.xsp","x.txt"):
            self.assertIn("error",bridge.dispatch(self.request("Isolde.GetPlaylistItems",{"name":name,"kind":"movies","start":0,"end":50}),execute))
        self.assertIn("error",bridge.dispatch(self.request("Isolde.GetPlaylistItems",{"name":"Family films.xsp","kind":"movies","start":0,"end":51}),execute))
        self.assertIn("error",bridge.dispatch(self.request("Isolde.GetPlaylists",{"directory":"/private"}),execute))
        self.assertEqual(len(calls),count)

    def test_guide_reads_only_bounded_configured_tv_channels(self):
        calls=[]
        def execute(raw):
            calls.append(json.loads(raw));return '{"jsonrpc":"2.0","id":7,"result":{}}'
        valid={"channelgroupid":"alltv","properties":["channelnumber","broadcastnow","broadcastnext","clientid","uniqueid"],"limits":{"start":0,"end":50}}
        self.assertNotIn("error",bridge.dispatch(self.request("PVR.GetChannels",valid),execute))
        for change in ({"channelgroupid":"allradio"},{"limits":{"start":0,"end":51}},{"properties":["file"]},{"url":"https://example.invalid"}):
            self.assertIn("error",bridge.dispatch(self.request("PVR.GetChannels",dict(valid,**change)),execute))
        self.assertEqual(len(calls),1)

    def test_music_reads_are_bounded_and_reject_arbitrary_filters(self):
        calls = []
        def execute(raw):
            calls.append(json.loads(raw))
            return '{"jsonrpc":"2.0","id":7,"result":{}}'
        for method, params in (("AudioLibrary.GetAlbums", {"properties":["title","artist","art"],"limits":{"start":0,"end":50}}),
                               ("AudioLibrary.GetSongs", {"properties":["title","track"],"filter":{"albumid":41},"limits":{"start":50,"end":100}})):
            self.assertNotIn("error", bridge.dispatch(self.request(method, params), execute))
        for params in ({"filter":{"file":"/private/path"}}, {"filter":{"albumid":True}}, {"filter":{"albumid":0}},
                       {"limits":{"start":0,"end":51}}, {"properties":["file"]}, {"sort":{"method":"random"}}, {"directory":"/private"}):
            self.assertIn("error", bridge.dispatch(self.request("AudioLibrary.GetSongs", params), execute))
        self.assertEqual(len(calls),2)

    def test_local_search_boundary(self):
        calls = []
        def execute(raw):
            calls.append(json.loads(raw))
            return '{"jsonrpc":"2.0","id":7,"result":{"movies":[]}}'
        for field, operator, value in (("title", "contains", "Movie"), ("tag", "is", "Family"),
                                       ("genre", "is", "Drama"), ("inprogress", "true", ""), ("lastplayed", "after", "1970-01-01")):
            result = bridge.dispatch(self.request("VideoLibrary.GetMovies", {"filter": {"field": field, "operator": operator, "value": value}}), execute)
            self.assertNotIn("error", result)
        for rule in ({"field": "playlist", "operator": "is", "value": "https://example.com"},
                     {"url": "https://example.com"}, {"field": "title", "operator": "contains", "value": "x" * 161},
                     {"field":"lastplayed","operator":"after","value":"2026-99-99"},
                     {"field":"lastplayed","operator":"after","value":"20261021"}):
            self.assertIn("error", bridge.dispatch(self.request("VideoLibrary.GetMovies", {"filter": rule}), execute))
        self.assertEqual(len(calls), 5)
        self.assertTrue(all(c["method"] == "VideoLibrary.GetMovies" for c in calls))

    def test_quit_checks_playback_and_both_scanners(self):
        for active, video, music, allowed in (([], False, False, True),
                ([{"playerid": 1}], False, False, False), ([], True, False, False),
                ([], False, True, False), ([], None, False, False)):
            methods = []
            def execute(raw):
                request = json.loads(raw)
                methods.append(request["method"])
                results = {"Player.GetActivePlayers": active,
                           "XBMC.GetInfoBooleans": {"Library.IsScanningVideo": video, "Library.IsScanningMusic": music},
                           "Application.Quit": "OK"}
                return json.dumps({"jsonrpc": "2.0", "id": 7, "result": results[request["method"]]})
            result = bridge.dispatch(self.request("Isolde.QuitIfIdle"), execute)
            self.assertEqual("Application.Quit" in methods, allowed)
            self.assertEqual("error" not in result, allowed)
        self.assertIn("error", bridge.dispatch(self.request("Application.Quit"), lambda _: self.fail("Raw quit allowed")))
        self.assertIn("error", bridge.dispatch(self.request("Isolde.QuitIfIdle", {"force": True}), lambda _: self.fail("Forced quit allowed")))

    def request(self, method, params=None):
        return json.dumps({"jsonrpc": "2.0", "id": 7, "method": method, "params": params or {}})

    def test_supported_read_and_bounded_paging(self):
        received = []
        def execute(raw):
            received.append(json.loads(raw))
            return '{"jsonrpc":"2.0","id":7,"result":{"movies":[]}}'
        result = bridge.dispatch(self.request("VideoLibrary.GetMovies"), execute)
        self.assertEqual(result["result"]["movies"], [])
        self.assertEqual(received[0]["params"]["limits"]["end"], 50)
        result = bridge.dispatch(self.request("VideoLibrary.GetMovies", {"limits": {"end": 10000}}), execute)
        self.assertIn("error", result)
        self.assertEqual(len(received), 1)

    def test_movie_detail_is_read_only_and_bounded(self):
        received = []
        def execute(raw):
            received.append(json.loads(raw))
            return json.dumps({"jsonrpc": "2.0", "id": 7, "result": {
                "moviedetails": {"movieid": 12, "title": "Fixture movie", "year": 2024}}})
        valid = {"movieid": 12, "properties": ["title", "year"]}
        self.assertEqual(bridge.dispatch(self.request("VideoLibrary.GetMovieDetails", valid), execute)["result"]["moviedetails"]["movieid"], 12)
        self.assertEqual(received[0]["params"], valid)
        for params in (
            {"movieid": 0, "properties": ["title"]},
            {"movieid": True, "properties": ["title"]},
            {"movieid": 12.5, "properties": ["title"]},
            {"movieid": 12, "properties": ["file"]},
            {"movieid": 12, "properties": ["title"], "path": "/etc/passwd"},
        ):
            self.assertIn("error", bridge.dispatch(self.request("VideoLibrary.GetMovieDetails", params), execute))
        self.assertEqual(len(received), 1)

    def test_tvshow_detail_is_read_only_and_bounded(self):
        received = []
        def execute(raw):
            received.append(json.loads(raw))
            return json.dumps({"jsonrpc": "2.0", "id": 7, "result": {
                "tvshowdetails": {"tvshowid": 4, "title": "Fixture show", "episode": 8}}})
        valid = {"tvshowid": 4, "properties": ["title", "episode"]}
        result = bridge.dispatch(self.request("VideoLibrary.GetTVShowDetails", valid), execute)
        self.assertEqual(result["result"]["tvshowdetails"]["tvshowid"], 4)
        self.assertEqual(received[0]["params"], valid)
        for params in (
            {"tvshowid": 0, "properties": ["title"]},
            {"tvshowid": 4, "properties": ["file"]},
            {"tvshowid": 4, "properties": ["title"], "path": "/etc/passwd"},
        ):
            self.assertIn("error", bridge.dispatch(self.request("VideoLibrary.GetTVShowDetails", params), execute))
        self.assertEqual(len(received), 1)

    def test_rejects_commands_and_bad_requests(self):
        def forbidden(_):
            self.fail("Unsupported request reached Kodi")
        for raw in ("[1]", "{", self.request("System.Shutdown"), self.request("Files.GetDirectory")):
            self.assertIn("error", bridge.dispatch(raw, forbidden))

    def test_scan_is_restricted_to_configured_sources(self):
        received = []
        def execute(raw):
            received.append(json.loads(raw))
            return '{"jsonrpc":"2.0","id":7,"result":"OK"}'
        self.assertEqual(bridge.dispatch(self.request("VideoLibrary.Scan"), execute)["result"], "OK")
        self.assertEqual(received[0]["params"], {"showdialogs": False})
        class MusicSources:
            def handle(self,method,params):
                self.request=(method,params)
                return 'OK'
        sources=MusicSources()
        self.assertEqual(bridge.dispatch(self.request("AudioLibrary.Scan"), execute,sources=sources)["result"], "OK")
        self.assertEqual(sources.request,('Isolde.ScanMusic',{}))
        self.assertIn('error',bridge.dispatch(self.request("AudioLibrary.Scan"),execute))
        for method, params in (
            ("VideoLibrary.Scan", {"directory": "/etc"}),
            ("VideoLibrary.Scan", {"showdialogs": True}),
            ("AudioLibrary.Scan", {"directory": "/etc"}),
            ("AudioLibrary.Scan", {"limits": {"start": 0, "end": 50}}),
            ("VideoLibrary.Clean", {"directory": "/etc"}),
            ("VideoLibrary.Clean", {"showdialogs": True}),
            ("XBMC.GetInfoBooleans", {"booleans": ["System.HasNetwork"]}),
        ):
            self.assertIn("error", bridge.dispatch(self.request(method, params), execute))
        self.assertEqual(len(received), 1)
        bridge.dispatch(self.request("XBMC.GetInfoBooleans", {"booleans": ["Library.IsScanningVideo"]}), execute)
        self.assertEqual(len(received), 2)
        self.assertEqual(bridge.dispatch(self.request("VideoLibrary.Clean"), execute)["result"], "OK")
        self.assertEqual(received[-1]["params"], {"showdialogs": False})

    def test_movie_facets_and_watched_filter_preserve_search(self):
        """Check composable browse filters are translated and restricted to the supported routes."""
        seen = []

        def execute(raw):
            seen.append(json.loads(raw)["params"])
            return '{"jsonrpc":"2.0","id":7,"result":{"movies":[]}}'

        title = {"field": "title", "operator": "contains", "value": "Fixture"}
        params = {"filter": title, "watchedOnly": True, "facetfilters": {"actor": "Example Actor", "year": "2024"}}
        self.assertIn("result", bridge.dispatch(self.request("VideoLibrary.GetMovies", params), execute))
        self.assertEqual(seen[0]["filter"], {"and": [title,
                         {"field": "playcount", "operator": "greaterthan", "value": "0"},
                         {"field": "actor", "operator": "is", "value": "Example Actor"},
                         {"field": "year", "operator": "is", "value": "2024"}]})
        self.assertNotIn("facetfilters", seen[0])
        self.assertNotIn("watchedOnly", seen[0])
        self.assertIn("error", bridge.dispatch(self.request("VideoLibrary.GetSeasons", {"tvshowid": 1, "watchedOnly": True}), execute))
        self.assertIn("error", bridge.dispatch(self.request("VideoLibrary.GetMovies", {"facetfilters": {"path": "private"}}), execute))
        self.assertEqual(len(seen), 1)

    def test_first_unwatched_episode_is_scoped_to_show_and_season(self):
        """Prevent an episode lookup from selecting an unrelated show or returning a watched row."""
        requests = []

        def execute(raw):
            requests.append(json.loads(raw)["params"])
            return '{"jsonrpc":"2.0","id":7,"result":{"episodes":[]}}'

        query = {"tvshowid": 2, "season": 0, "unwatchedOnly": True, "limits": {"start": 0, "end": 1}}
        method = "VideoLibrary.GetEpisodes"
        self.assertIn("result", bridge.dispatch(self.request(method, query), execute))
        self.assertEqual(requests[0]["filter"], {"field": "playcount", "operator": "is", "value": "0"})
        self.assertEqual(requests[0]["limits"], {"start": 0, "end": 1})
        self.assertNotIn("unwatchedOnly", requests[0])
        del query["season"]
        self.assertIn("error", bridge.dispatch(self.request(method, query), execute))
        self.assertEqual(len(requests), 1)

    def test_watched_write_uses_kodi_parameters_and_confirms_only_ok(self):
        """Keep watched status authoritative by validating the actual Kodi request and reply."""
        for kind in ("Movie", "Episode"):
            method = "VideoLibrary.Set" + kind + "Details"
            identity = kind.lower() + "id"
            seen = []

            def execute(raw):
                seen.append(json.loads(raw))
                return '{"jsonrpc":"2.0","id":7,"result":"OK"}'

            params = {identity: 7, "details": {"playcount": 1}}
            result = bridge.dispatch(self.request(method, params), execute)
            self.assertEqual(result["result"], {"ok": True})
            self.assertEqual(seen[0]["params"], {identity: 7, "playcount": 1})
            rejected = bridge.dispatch(self.request(method, params), lambda _: '{"error":{"code":-32602}}')
            self.assertIn("error", rejected)

    def test_local_socket_permissions_and_duplicate(self):
        with tempfile.TemporaryDirectory() as directory:
            server = bridge.LocalBridge(Path(directory) / "private", lambda raw: '{"jsonrpc":"2.0","id":7,"result":"pong"}')
            server.start()
            self.addCleanup(server.close)
            self.assertEqual(server.socket_path.stat().st_mode & 0o777, 0o600)
            with self.assertRaises(RuntimeError):
                bridge.LocalBridge(server.directory, lambda raw: raw).start()
            # Duplicate detection creates an empty connection; drain it first.
            server.poll()
            worker = threading.Thread(target=server.poll)
            worker.start()
            with socket.socket(socket.AF_UNIX) as client:
                client.settimeout(2)
                client.connect(str(server.socket_path))
                client.sendall(self.request("JSONRPC.Ping").encode() + b"\n")
                self.assertEqual(json.loads(client.recv(4096))["result"], "pong")
            worker.join(timeout=2)
            self.assertFalse(worker.is_alive())
            server.close()
            self.assertFalse(server.socket_path.exists())

    def test_existing_file_preserved(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "rpc.sock"
            path.write_text("user data")
            with self.assertRaises(RuntimeError):
                bridge.LocalBridge(directory, lambda raw: raw).start()
            self.assertEqual(path.read_text(), "user data")

    def test_managed_poster_updates_kodi_and_rolls_back_failed_ack(self):
        import base64
        art_spec = importlib.util.spec_from_file_location("artwork", Path(__file__).resolve().parents[1] / "kodi/service.isolde.bridge/artwork.py")
        module = importlib.util.module_from_spec(art_spec); art_spec.loader.exec_module(module)
        png = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+a2ioAAAAASUVORK5CYII=")
        calls=[]; fail=False
        def execute(raw):
            request=json.loads(raw);calls.append(request)
            if request["method"]=="VideoLibrary.GetMovieDetails":
                return json.dumps({"result":{"moviedetails":{"art":{"poster":"old-poster","fanart":"keep-fanart"}}}})
            self.assertEqual(request["method"],"VideoLibrary.SetMovieDetails")
            if fail and request["params"]["art"]["poster"]!="old-poster":return json.dumps({"error":{"code":-1}})
            return json.dumps({"result":"OK"})
        with tempfile.TemporaryDirectory() as directory:
            art=module.Artwork(execute,directory)
            params={"kind":"movie","id":7,"data":base64.b64encode(png).decode()}
            reply=bridge.dispatch(self.request("Isolde.SetPoster",params),execute,artwork=art)
            self.assertEqual(reply["result"],{"updated":True})
            saved=Path(calls[-1]["params"]["art"]["poster"])
            self.assertEqual(saved.parent,Path(directory));self.assertEqual(saved.read_bytes(),png)
            self.assertEqual(set(calls[-1]["params"]),{"movieid","art"})
            self.assertNotIn("fanart",calls[-1]["params"]["art"])
            art.set_poster(params);self.assertEqual(len(list(Path(directory).iterdir())),1)
            fail=True
            with self.assertRaises(ValueError):art.set_poster(params)
            self.assertEqual(calls[-1]["params"]["art"],{"poster":"old-poster"})
            for invalid in (dict(params,id=True),dict(params,kind="episode"),dict(params,data="invalid"),dict(params,path="/outside")):
                count=len(calls)
                with self.assertRaises(ValueError):art.set_poster(invalid)
                self.assertEqual(len(calls),count)
            saved.unlink();saved.symlink_to(Path(directory)/"missing")
            with self.assertRaises(OSError):art.set_poster(params)
            self.assertTrue(saved.is_symlink())

    def test_stale_socket_recovered(self):
        with tempfile.TemporaryDirectory() as directory:
            with socket.socket(socket.AF_UNIX) as stale:
                stale.bind(str(Path(directory) / "rpc.sock"))
            server = bridge.LocalBridge(directory, lambda raw: raw)
            server.start()
            server.close()


if __name__ == "__main__":
    unittest.main()
