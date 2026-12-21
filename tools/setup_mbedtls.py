#!/usr/bin/env python3
"""Install the pinned public Mbed TLS sources as a project-local Arduino library."""
import argparse
import hashlib
import json
import sys
from pathlib import Path, PurePosixPath
import shutil
import tarfile
import tempfile
import urllib.request

ROOT = Path(__file__).resolve().parents[1]
LOCK = json.loads((ROOT / "build-dependencies.json").read_text(encoding="utf-8"))["mbedtls"]
VERSION = LOCK["version"]
ARCHIVE = f"mbedtls-{VERSION}.tar.bz2"
URL = f"https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-{VERSION}/{ARCHIVE}"
SHA256 = LOCK["archive_sha256"]
DEST = ROOT / "third_party" / "OpenPuckMbedTLS"
CACHE = ROOT / "third_party" / ".cache" / ARCHIVE
SOURCES = frozenset("""asn1parse.c asn1write.c bignum.c bignum_core.c
bignum_mod.c bignum_mod_raw.c constant_time.c hmac_drbg.c md.c oid.c
platform.c platform_util.c rsa.c rsa_alt_helpers.c sha256.c""".split())


def verify_archive(archive: Path) -> None:
    digest = hashlib.sha256(archive.read_bytes()).hexdigest()
    if digest != SHA256:
        raise ValueError(f"SHA256 mismatch: {digest}; expected {SHA256}")


def prepare_library(archive: Path, stage: Path) -> None:
    verify_archive(archive)
    src = stage / "src"
    src.mkdir(parents=True)
    seen = set()
    with tarfile.open(archive, "r:bz2") as tar:
        for entry in tar:
            path = PurePosixPath(entry.name)
            parts = path.parts
            if not entry.isfile() or path.is_absolute() or ".." in parts:
                continue
            if len(parts) < 2 or parts[0] != f"mbedtls-{VERSION}":
                continue
            if len(parts) == 2 and parts[1] in ("LICENSE", "NOTICE", "README.md"):
                target = stage / parts[1]
            elif len(parts) >= 3 and parts[1] == "include":
                target = src.joinpath(*parts[2:])
            elif len(parts) == 3 and parts[1] == "library" and (
                parts[2] in SOURCES or parts[2].endswith(".h")
            ):
                target = src / parts[2]
                if parts[2] in SOURCES:
                    seen.add(parts[2])
            else:
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            with tar.extractfile(entry) as inp, target.open("wb") as out:
                shutil.copyfileobj(inp, out)
    if seen != SOURCES:
        raise ValueError(f"Missing source files: {sorted(SOURCES - seen)}")
    for required in (stage / "LICENSE", src / "mbedtls" / "rsa.h",
                     src / "mbedtls" / "version.h", src / "common.h",
                     src / "mbedtls" / "mbedtls_config.h"):
        if not required.is_file():
            raise ValueError(f"Missing required file {required.name}")
    shutil.copyfile(ROOT / "tools" / "mbedtls_config.h",
                    src / "mbedtls" / "mbedtls_config.h")
    (src / "OpenPuckMbedTLS.h").write_text(
        "#pragma once\n#include <mbedtls/version.h>\n", encoding="utf-8", newline="\n")
    (stage / "library.properties").write_text(
        "name=OpenPuckMbedTLS\nversion=" + VERSION + "\n"
        "author=Mbed TLS Contributors\nmaintainer=OpenPuck\n"
        "sentence=Project-local Mbed TLS RSA/SHA256 backend.\n"
        "paragraph=Selected unmodified upstream C sources with a minimal OpenPuck configuration.\n"
        "category=Data Processing\nurl=https://github.com/Mbed-TLS/mbedtls\n"
        "architectures=rp2040\nincludes=OpenPuckMbedTLS.h\n", encoding="utf-8", newline="\n")
    (stage / "SOURCE.txt").write_text(
        f"{URL}\nSHA256 {SHA256}\n"
        "Selected C modules and headers; only mbedtls_config.h replaced.\n"
        "Original source license and copyright notices retained.\n",
        encoding="utf-8", newline="\n")


def file_hashes(root: Path):
    if root.is_symlink() or not root.is_dir():
        raise ValueError(f"Not a regular library directory: {root}")
    hashes = {}
    for path in root.rglob("*"):
        if path.is_symlink():
            raise ValueError(f"Unexpected symlink in library: {path}")
        if path.is_dir():
            continue
        if not path.is_file():
            raise ValueError(f"Unexpected non-regular file in library: {path}")
        hashes[path.relative_to(root).as_posix()] = hashlib.sha256(path.read_bytes()).hexdigest()
    return hashes


def check_cache():
    if not CACHE.is_file() or CACHE.is_symlink() or not DEST.is_dir():
        raise ValueError("Missing authenticated Mbed TLS cache. Run tools/setup_mbedtls.py first.")
    with tempfile.TemporaryDirectory() as tmp:
        expected = Path(tmp) / "library"
        prepare_library(CACHE, expected)
        reference, installed = file_hashes(expected), file_hashes(DEST)
        missing = sorted(reference.keys() - installed.keys())
        extra = sorted(installed.keys() - reference.keys())
        changed = sorted(name for name in reference.keys() & installed.keys()
                         if reference[name] != installed[name])
        if missing or extra or changed:
            raise ValueError(f"Mbed TLS cache differs from pinned archive: "
                             f"missing={missing[:5]}, extra={extra[:5]}, modified={changed[:5]}. "
                             "Run tools/setup_mbedtls.py to repair.")
    print(f"Mbed TLS {VERSION}: archive SHA-256 and installed files verified")


def install(archive: Path) -> None:
    # Never replace the current library until the pinned archive is validated.
    verify_archive(archive)
    DEST.parent.mkdir(parents=True, exist_ok=True)
    CACHE.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=DEST.parent) as tmp:
        stage = Path(tmp) / "library"
        backup = Path(tmp) / "previous"
        archive_stage = Path(tmp) / ARCHIVE
        shutil.copyfile(archive, archive_stage)
        prepare_library(archive_stage, stage)
        if DEST.exists() or DEST.is_symlink():
            if DEST.is_symlink() or not (DEST / "SOURCE.txt").is_file():
                raise ValueError(f"Unrecognized destination {DEST}; move it first")
            DEST.rename(backup)
        try:
            stage.rename(DEST)
            archive_stage.replace(CACHE)
        except OSError:
            if DEST.exists():
                shutil.rmtree(DEST)
            if backup.exists():
                backup.rename(DEST)
            raise
    print(f"Mbed TLS {VERSION} installed: {DEST}")
    print(f"Archive SHA256: {SHA256}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    options = parser.add_mutually_exclusive_group()
    options.add_argument("--archive", type=Path, help="Use the official downloaded .tar.bz2 offline")
    options.add_argument("--check", action="store_true", help="Verify only; never download or repair")
    args = parser.parse_args()
    try:
        if args.check:
            check_cache()
            return 0
        if args.archive:
            install(args.archive)
            check_cache()
            return 0
        try:
            check_cache()
            return 0
        except (OSError, ValueError, tarfile.TarError) as e:
            print(f"Cache needs preparation: {e}")
        if CACHE.is_file() and not CACHE.is_symlink():
            try:
                verify_archive(CACHE)
            except ValueError:
                print("Cached archive does not match the pinned SHA-256; downloading a fresh copy.")
            else:
                install(CACHE)
                check_cache()
                return 0
        with tempfile.TemporaryDirectory() as tmp:
            archive = Path(tmp) / ARCHIVE
            print(f"Downloading {URL}", flush=True)
            with urllib.request.urlopen(URL, timeout=60) as inp, archive.open("wb") as out:
                shutil.copyfileobj(inp, out)
            install(archive)
        check_cache()
        return 0
    except (OSError, ValueError, tarfile.TarError) as e:
        print(f"Mbed TLS setup failed: {e}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
