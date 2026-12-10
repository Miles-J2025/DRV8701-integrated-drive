#!/usr/bin/env python3
"""按固定提交下载所有原始 PNG，并验证 Git blob SHA-1；不修改任何已有文件。"""
import hashlib, json, pathlib, urllib.request
root = pathlib.Path(__file__).resolve().parent
for item in json.loads((root / "gallery-manifest.json").read_text(encoding="utf-8")):
    p = root / "assets" / item["path"].removeprefix("docs/")
    b = p.read_bytes() if p.exists() else urllib.request.urlopen(item["url"], timeout=30).read()
    actual = hashlib.sha1(f"blob {len(b)}\0".encode() + b).hexdigest()
    if actual != item["git_blob_sha"]:
        raise RuntimeError(f"SHA mismatch: {p}")
    if not p.exists():
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(b)
    print("OK", p.relative_to(root))
