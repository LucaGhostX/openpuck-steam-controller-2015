#!/usr/bin/env python3
"""Offline tests for the dependency preflight and pinned-archive cache."""
import contextlib
import hashlib
import io
from pathlib import Path
import subprocess
import sys
import tarfile
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
import check_dependencies as checker
import setup_mbedtls as setup


class DependencyTests(unittest.TestCase):
    def setUp(self):
        self.version = {"VersionString": "1.6.0"}
        self.cores = {"platforms": [{"id": "rp2040:rp2040", "installed_version": "5.6.0"},
                                    {"id": "esp32:esp32", "installed_version": "4.0.0"}]}
        self.libs = {"installed_libraries": [
            {"library": {"name": "Pico PIO USB", "version": "0.7.3"}}]}

    def check(self):
        with patch.object(checker, "cli_json", side_effect=[self.version, self.cores, self.libs]):
            with contextlib.redirect_stdout(io.StringIO()):
                checker.check_cli("mock-cli")

    def test_exact_versions_and_unrelated_core(self):
        self.check()

    def test_cli_mismatch(self):
        self.version["VersionString"] = "1.6.1"
        with self.assertRaisesRegex(ValueError, "Arduino CLI: expected"):
            self.check()

    def test_core_mismatch(self):
        self.cores["platforms"][0]["installed_version"] = "6.5.0"
        with self.assertRaisesRegex(ValueError, "rp2040:rp2040: expected"):
            self.check()

    def test_missing_core(self):
        self.cores["platforms"].pop(0)
        with self.assertRaisesRegex(ValueError, "not installed"):
            self.check()

    def test_pio_mismatch_or_missing(self):
        self.libs["installed_libraries"][0]["library"]["version"] = "0.7.4"
        with self.assertRaisesRegex(ValueError, "Pico PIO USB: expected"):
            self.check()
        self.libs["installed_libraries"].clear()
        with self.assertRaisesRegex(ValueError, "not installed"):
            self.check()

    def test_duplicate_pio_and_external_tinyusb(self):
        self.libs["installed_libraries"].append(self.libs["installed_libraries"][0])
        with self.assertRaisesRegex(ValueError, "Multiple Pico PIO USB"):
            self.check()
        self.libs["installed_libraries"][1] = {
            "library": {"name": "Adafruit TinyUSB Library", "version": "3.7.0"}}
        with self.assertRaisesRegex(ValueError, "External Adafruit TinyUSB"):
            self.check()

    def test_cli_json_machine_output(self):
        with patch.object(subprocess, "run",
                          return_value=subprocess.CompletedProcess([], 0, '{"VersionString":"1.6.0"}', '')) as run:
            self.assertEqual(checker.cli_json("path with spaces", "version"), self.version)
            self.assertEqual(run.call_args.args[0], ["path with spaces", "version", "--json"])
        with patch.object(subprocess, "run", side_effect=FileNotFoundError):
            with self.assertRaisesRegex(ValueError, "CLI not found"):
                checker.cli_json("missing", "version")
        with patch.object(subprocess, "run",
                          return_value=subprocess.CompletedProcess([], 0, 'bad json', '')):
            with self.assertRaisesRegex(ValueError, "Cannot read"):
                checker.cli_json("bad", "version")


class CacheTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        self.archive = self.root / "fixture.tar.bz2"
        self.dest = self.root / "third_party" / "OpenPuckMbedTLS"
        self.cache = self.dest.parent / ".cache" / setup.ARCHIVE
        # A synthetic archive exercises the actual extraction and comparison code.
        # Only the test temporarily substitutes its digest; the production lock is untouched.
        files = {f"library/{name}": b"/* fixture */\n" for name in setup.SOURCES}
        files.update({"LICENSE": b"license\n", "include/mbedtls/rsa.h": b"rsa\n",
                      "include/mbedtls/version.h": b"version\n",
                      "include/mbedtls/mbedtls_config.h": b"upstream config\n",
                      "library/common.h": b"common\n"})
        with tarfile.open(self.archive, "w:bz2") as tar:
            for name, data in files.items():
                entry = tarfile.TarInfo(f"mbedtls-{setup.VERSION}/{name}")
                entry.size = len(data)
                tar.addfile(entry, io.BytesIO(data))
        fixture_hash = hashlib.sha256(self.archive.read_bytes()).hexdigest()
        overrides = patch.multiple(setup, DEST=self.dest, CACHE=self.cache, SHA256=fixture_hash)
        overrides.start()
        self.addCleanup(overrides.stop)
        # Keep setup output silent during the test without changing production output.
        context = contextlib.redirect_stdout(io.StringIO())
        context.__enter__()
        self.addCleanup(context.__exit__, None, None, None)

    def test_missing_and_old_cache(self):
        self.dest.mkdir(parents=True)
        (self.dest / "SOURCE.txt").write_text("old")
        with self.assertRaisesRegex(ValueError, "Missing authenticated"):
            setup.check_cache()
        setup.install(self.archive)
        setup.check_cache()

    def test_full_integrity_and_offline_repair(self):
        setup.install(self.archive)
        setup.check_cache()
        original = setup.file_hashes(self.dest)
        self.assertEqual((self.dest / "src/mbedtls/mbedtls_config.h").read_bytes(),
                         (setup.ROOT / "tools/mbedtls_config.h").read_bytes())
        changed = self.dest / "src/rsa.c"
        changed.write_bytes(b"tampered")
        with self.assertRaisesRegex(ValueError, "modified=.*rsa.c"):
            setup.check_cache()
        setup.install(self.cache)
        self.assertEqual(original, setup.file_hashes(self.dest))
        (self.dest / "src/unexpected.c").write_bytes(b"extra")
        with self.assertRaisesRegex(ValueError, "extra=.*unexpected.c"):
            setup.check_cache()
        setup.install(self.cache)
        changed.unlink()
        with self.assertRaisesRegex(ValueError, "missing=.*rsa.c"):
            setup.check_cache()
        setup.install(self.cache)
        setup.check_cache()

    def test_corrupt_archive_never_overwrites_library(self):
        setup.install(self.archive)
        original = setup.file_hashes(self.dest)
        self.cache.write_bytes(b"bad")
        with self.assertRaisesRegex(ValueError, "SHA256 mismatch"):
            setup.check_cache()
        with self.assertRaisesRegex(ValueError, "SHA256 mismatch"):
            setup.install(self.cache)
        self.assertEqual(original, setup.file_hashes(self.dest))

    def test_unrelated_destination_preserved(self):
        self.dest.mkdir(parents=True)
        existing = self.dest / "keep.txt"
        existing.write_text("unrelated")
        with self.assertRaisesRegex(ValueError, "Unrecognized destination"):
            setup.install(self.archive)
        self.assertEqual(existing.read_text(), "unrelated")
        self.assertFalse(self.cache.exists())

    def test_setup_repairs_from_cache_without_network(self):
        setup.install(self.archive)
        original = setup.file_hashes(self.dest)
        modified = self.dest / "src/rsa.c"
        modified.write_bytes(b"tampered")
        with patch.object(sys, "argv", ["setup_mbedtls.py", "--check"]), \
             patch.object(setup.urllib.request, "urlopen", side_effect=AssertionError("network")), \
             contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(setup.main(), 1)
        self.assertEqual(modified.read_bytes(), b"tampered")
        with patch.object(sys, "argv", ["setup_mbedtls.py"]), \
             patch.object(setup.urllib.request, "urlopen", side_effect=AssertionError("network")):
            self.assertEqual(setup.main(), 0)
        self.assertEqual(original, setup.file_hashes(self.dest))

    def test_check_does_not_download(self):
        with patch.object(sys, "argv", ["setup_mbedtls.py", "--check"]), \
             patch.object(setup.urllib.request, "urlopen", side_effect=AssertionError("network")), \
             contextlib.redirect_stderr(io.StringIO()):
            self.assertEqual(setup.main(), 1)
        self.assertFalse(self.dest.exists())


if __name__ == "__main__":
    unittest.main()
