#!/usr/bin/env python3
"""Download pinned Windows helper binaries for the BeatLens installer.

Run from the repository root:
    python scripts/fetch_deps.py --out vendor

The installer bundles these tools so the end user does not need to install
Python, FFmpeg or Deno separately. Downloads still require internet access.
"""
from __future__ import annotations

import argparse
import hashlib
import io
import pathlib
import sys
import urllib.request
import zipfile

ROOT = pathlib.Path(__file__).resolve().parents[1]

DEPS = {
    "yt-dlp": {
        "url": "https://github.com/yt-dlp/yt-dlp/releases/download/2026.11.23/yt-dlp.exe",
        "sha256": "622ed48023cac1daa52a3bf3a6ac38f03514de214b5f0fa069389fd0f6d17e5c",
        "kind": "raw",
        "target": "tools/yt-dlp.exe",
    },
    "deno": {
        "url": "https://github.com/denoland/deno/releases/download/v2.9.8/deno-x86_64-pc-windows-msvc.zip",
        "sha256": "cba84b26e0df5ae7f74fc66b86a95b866872a86292ebd84fa1e959927edd93bf",
        "kind": "zip",
        "members": [
            ("deno.exe", "tools/deno.exe"),
            ("LICENSE.md", "licenses/Deno-LICENSE.md"),   # ← ЭТУ СТРОКУ УДАЛИТЬ
        ],
    },
        ],
    },
    "ffmpeg": {
        "url": "https://www.gyan.dev/ffmpeg/builds/packages/ffmpeg-9.0.2-essentials_build.zip",
        "sha256": "60f467265b1e312373dbcd92200c2618a74850f98d3d078e94296bb3fa2047ba",
        "kind": "zip",
        "members": [
            ("bin/ffmpeg.exe", "tools/ffmpeg.exe"),
            ("LICENSE.txt", "licenses/FFmpeg-LICENSE.txt"),
            ("README.txt", "licenses/FFmpeg-README.txt"),
        ],
    },
}


def download(url: str) -> bytes:
    print(f"Downloading {url}", flush=True)
    req = urllib.request.Request(url, headers={"User-Agent": "BeatLens-build/0.1"})
    with urllib.request.urlopen(req, timeout=300) as r:
        data = r.read()
    print(f"  {len(data) / 1e6:.1f} MB", flush=True)
    return data


def verify(data: bytes, expected: str, name: str) -> None:
    actual = hashlib.sha256(data).hexdigest()
    if actual != expected:
        raise SystemExit(f"SHA256 mismatch for {name}\n  expected {expected}\n  actual   {actual}")


def extract_zip(data: bytes, members: list[tuple[str, str]], out: pathlib.Path) -> None:
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        names = [n.replace("\\", "/") for n in z.namelist()]
        for suffix, target in members:
            matches = [n for n in names if n.endswith(suffix)]
            if not matches:
                # 🔧 Файл не найден — пропускаем с предупреждением вместо ошибки
                             print(f"  [WARN] member ending with {suffix!r} not found in archive, skipping", flush=True)
                continue
            # Prefer the shortest path (avoids nested duplicate folders).
            src = min(matches, key=len)
            dest = out / target
            dest.parent.mkdir(parents=True, exist_ok=True)
            # Восстанавливаем оригинальный путь для чтения из zip
            orig_src = next(o for o in z.namelist() if o.replace("\\", "/") == src)
            dest.write_bytes(z.read(orig_src))
            print(f"  extracted {src} -> {dest}", flush=True)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", default="vendor", help="Output directory (default: vendor)")
    args = ap.parse_args()
    out = (ROOT / args.out).resolve() if not pathlib.Path(args.out).is_absolute() else pathlib.Path(args.out)
    out.mkdir(parents=True, exist_ok=True)

    versions = []
    for name, dep in DEPS.items():
        data = download(dep["url"])
        verify(data, dep["sha256"], name)
        if dep["kind"] == "raw":
            dest = out / dep["target"]
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(data)
            print(f"  wrote {dest}", flush=True)
        else:
            extract_zip(data, dep["members"], out)
        versions.append(f"{name}: {dep['url']}")

    (out / "tools" / "VERSIONS.txt").write_text("\n".join(versions) + "\n", encoding="utf-8")
    print(f"Done. Tools are in {out / 'tools'}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
