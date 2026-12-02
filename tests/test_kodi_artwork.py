import base64
import importlib.util
import json
from pathlib import Path
import tempfile
import unittest


spec = importlib.util.spec_from_file_location(
    "artwork", Path(__file__).resolve().parents[1] / "kodi/service.isolde.bridge/artwork.py"
)
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


class ArtworkTests(unittest.TestCase):
    def test_music_video_art_routes_to_kodi_video_details(self):
        """Keep the music video's identity when asking Kodi for managed artwork."""
        calls = []

        def execute(raw):
            """Return an empty art map so the test can verify the request offline."""
            calls.append(json.loads(raw))
            return json.dumps({"result": {"musicvideodetails": {"art": {}}}})

        with tempfile.TemporaryDirectory() as directory:
            result = module.Artwork(execute, directory).get({"kind": "musicvideo", "id": 37, "role": "thumb"})
        self.assertEqual(result, {"mime": "", "data": ""})
        self.assertEqual(len(calls), 1)
        self.assertEqual(calls[0]["method"], "VideoLibrary.GetMusicVideoDetails")
        self.assertEqual(calls[0]["params"], {"musicvideoid": 37, "properties": ["art"]})

    def test_backdrop_prefers_cached_fanart_without_changing_poster_reads(self):
        """Keep the two artwork roles distinct for the same focused movie."""
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            images = {name: b"\x89PNG\r\n\x1a\n" + name.encode() for name in ("poster", "fanart")}
            for name, data in images.items():
                (root / name).write_bytes(data)

            def execute(raw):
                """Expose two Kodi textures through the real artwork dispatch boundary."""
                request = json.loads(raw)
                if request["method"] == "Textures.GetTextures":
                    result = {"textures": [{"cachedurl": request["params"]["filter"]["value"]}]}
                else:
                    result = {"moviedetails": {"art": {"poster": "poster", "fanart": "fanart"}}}
                return json.dumps({"result": result})

            art = module.Artwork(execute, directory)
            for role in ("poster", "backdrop"):
                params = {"kind": "movie", "id": 1}
                if role == "backdrop":
                    params["role"] = role
                self.assertEqual(base64.b64decode(art.get(params)["data"]), images["fanart" if role == "backdrop" else "poster"])

    def test_music_art_uses_audio_library_identity_without_network(self):
        """Use Kodi audio identities even when the requested artwork is missing."""
        with tempfile.TemporaryDirectory() as directory:
            calls = []

            def execute(raw):
                """Return an empty Kodi artwork map and record the actual request."""
                request = json.loads(raw)
                calls.append(request)
                kind = "album" if request["method"] == "AudioLibrary.GetAlbumDetails" else "song"
                return json.dumps({"result": {kind + "details": {"art": {}}}})

            art = module.Artwork(execute, directory)
            for kind in ("album", "song"):
                self.assertEqual(art.get({"kind": kind, "id": 41}), {"mime": "", "data": ""})
            self.assertEqual(
                [call["method"] for call in calls],
                ["AudioLibrary.GetAlbumDetails", "AudioLibrary.GetSongDetails"],
            )
            self.assertEqual(calls[0]["params"], {"albumid": 41, "properties": ["art"]})

    def test_episode_surface_roles_use_kodi_owned_art_and_offline_fallbacks(self):
        """Exercise each declared artwork role without creating a second cache or using the network."""
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            art_references = {
                "tvshow.poster": "series-poster",
                "tvshow.fanart": "series-fanart",
                "tvshow.banner": "series-banner",
                "tvshow.landscape": "series-landscape",
                "tvshow.clearlogo": "series-logo",
                "cast": "episode-cast",
                "thumb": "episode-thumb",
            }
            images = {name: b"\x89PNG\r\n\x1a\n" + name.encode() for name in art_references.values()}
            for name, raw in images.items():
                (root / name).write_bytes(raw)
            calls = []

            def execute(raw):
                """Serve inherited episode artwork and its cached files through Kodi's API."""
                request = json.loads(raw)
                calls.append(request["method"])
                if request["method"] == "VideoLibrary.GetEpisodeDetails":
                    self.assertEqual(request["params"], {"episodeid": 12, "properties": ["art"]})
                    result = {"episodedetails": {"art": art_references}}
                else:
                    self.assertEqual(request["method"], "Textures.GetTextures")
                    name = request["params"]["filter"]["value"]
                    result = {"textures": [{"cachedurl": name}]}
                return json.dumps({"result": result})

            art = module.Artwork(execute, root)
            roles = {"poster": "series-poster", "fanart": "series-fanart", "backdrop": "series-fanart",
                     "banner": "series-banner", "landscape": "series-landscape", "clearlogo": "series-logo", "cast": "episode-cast",
                     "thumb": "episode-thumb"}
            for role, name in roles.items():
                with self.subTest(role=role):
                    before = len(calls)
                    result = art.get({"kind": "episode", "id": 12, "role": role})
                    self.assertEqual(result["mime"], "image/png")
                    self.assertEqual(base64.b64decode(result["data"]), images[name])
                    self.assertEqual(calls[before:], ["VideoLibrary.GetEpisodeDetails", "Textures.GetTextures"])

            del art_references["cast"]
            fallback = art.get({"kind": "episode", "id": 12, "role": "cast"})
            self.assertEqual(base64.b64decode(fallback["data"]), images["episode-thumb"])
            self.assertEqual({path.name: path.read_bytes() for path in root.iterdir()}, images)


    def test_cached_art_uses_kodi_api_without_downloading(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "a").mkdir()
            image = b"\x89PNG\r\n\x1a\nfixture"
            (root / "a/test.png").write_bytes(image)
            calls = []
            def execute(raw):
                request = json.loads(raw); calls.append(request)
                result = {"episodedetails": {"art": {"thumb": "image://https%3A%2F%2Fexample.invalid%2Fart.png/"}}}
                if request["method"] == "Textures.GetTextures":
                    result = {"textures": [{"cachedurl": "a/test.png"}]}
                return json.dumps({"result": result})
            art = module.Artwork(execute, root)
            result = art.get({"kind": "episode", "id": 12})
            self.assertEqual(base64.b64decode(result["data"]), image)
            self.assertEqual([c["method"] for c in calls], ["VideoLibrary.GetEpisodeDetails", "Textures.GetTextures"])
            self.assertEqual(calls[1]["params"]["filter"]["value"], "https://example.invalid/art.png")
            self.assertEqual((root / "a/test.png").read_bytes(), image)

    def test_no_network_or_cache_population_for_missing_art(self):
        with tempfile.TemporaryDirectory() as directory:
            calls = []
            def execute(raw):
                request = json.loads(raw); calls.append(request["method"])
                result = {"tvshowdetails": {"art": {"poster": "https://example.invalid/missing.png"}}}
                if request["method"] == "Textures.GetTextures": result = {"textures": [{"cachedurl": "../private.png"}]}
                return json.dumps({"result": result})
            self.assertEqual(module.Artwork(execute, directory).get({"kind": "tvshow", "id": 1}), {"mime": "", "data": ""})
            self.assertEqual(calls, ["VideoLibrary.GetTVShowDetails", "Textures.GetTextures"])
            self.assertEqual(list(Path(directory).iterdir()), [])

    def test_rejects_paths_and_invalid_identities(self):
        art = module.Artwork(lambda _: self.fail("Invalid request reached Kodi"), "/tmp")
        for params in ({"file": "/etc/passwd"}, {"kind": "movie", "id": True}, {"kind": "movie", "id": 0},
                       {"kind": "unknown", "id": 1}, {"kind": "movie", "id": 1, "url": "https://example.invalid"}):
            with self.assertRaises(ValueError): art.get(params)

    def test_fresh_art_uses_bounded_kodi_image_vfs_and_closes_it(self):
        """Verify bounded Kodi VFS reads and cleanup for every accepted or refused size."""
        class Image:
            def __init__(self, size):
                """Record the size Kodi reports and whether a read was attempted."""
                self.length = size
                self.closed = False
                self.reads = []

            def size(self):
                """Expose Kodi's advertised size before reading."""
                return self.length

            def readBytes(self, limit):
                """Record the upper bound and return inert PNG bytes."""
                self.reads.append(limit)
                return b"\x89PNG\r\n\x1a\nfixture"

            def close(self):
                """Record that the bridge closed the Kodi VFS handle."""
                self.closed = True

        with tempfile.TemporaryDirectory() as directory:
            url = "https://example.invalid/fresh.png"
            opened = []

            def execute(raw):
                """Return an art reference with no existing texture-cache entry."""
                method = json.loads(raw)["method"]
                if method == "Textures.GetTextures":
                    return json.dumps({"result": {"textures": []}})
                return json.dumps({"result": {"moviedetails": {"art": {"poster": url, "fanart": url}}}})

            for size in (32, 1024 * 1024 + 1, 0):
                image = Image(size)

                def open_image(path):
                    """Record the Kodi VFS URL used for this attempt."""
                    opened.append(path)
                    return image

                result = module.Artwork(execute, directory, open_image).get({"kind": "movie", "id": 1})
                self.assertTrue(image.closed)
                self.assertEqual(bool(result["data"]), size == 32)
                self.assertEqual(image.reads, [1024 * 1024 + 1] if size == 32 else [])
            self.assertEqual(opened, ["image://https%3A%2F%2Fexample.invalid%2Ffresh.png/"] * 3)
            self.assertEqual(list(Path(directory).iterdir()), [])


if __name__ == "__main__":
    unittest.main()
