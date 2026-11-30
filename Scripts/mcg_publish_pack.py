"""Publisher: copy a built pack (content plugin) into the MAADS library and write its manifests.

Library layout (the one download source; a local folder today, the same tree on a web host later):
  <lib>/MANIFEST/catalog.json (+ .sha256)            every published pack and asset
  <lib>/MANIFEST/packs/<id>/<version>/pack.json      file list with size + SHA-256 per payload
  <lib>/PACKS/<id>/<version>/<payload>/...           the files the MCG plugin downloads
Usage: python mcg_publish_pack.py <pack.json spec> [--publish]
Without --publish the pack is written as "draft" (never shown to users).
"""
import hashlib, json, os, shutil, sys, datetime

def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()

ALLOWED = {".uplugin", ".uasset", ".umap", ".ubulk", ".uexp", ".png", ".json", ".txt", ".md"}

def main(spec_path, publish):
    spec = json.load(open(spec_path, encoding="utf-8-sig"))
    lib, pid, ver = spec["library"], spec["id"], spec["version"]
    status = "published" if publish else "draft"
    payloads = {}
    total = 0
    for key, src in spec["payloads"].items():
        dst_root = os.path.join(lib, "PACKS", pid, ver, key)
        if os.path.isdir(dst_root):
            shutil.rmtree(dst_root)
        files = []
        for root, _, names in os.walk(src):
            for n in names:
                full = os.path.join(root, n)
                rel = os.path.relpath(full, src).replace("\\", "/")
                if rel.split("/")[0] in ("Binaries", "Source", "Intermediate", "Saved", "DerivedDataCache"):
                    continue  # packs never carry code or build output
                if os.path.splitext(n)[1].lower() not in ALLOWED:
                    continue
                dst = os.path.join(dst_root, rel)
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                shutil.copy2(full, dst)
                size = os.path.getsize(dst); total += size
                files.append({"path": rel, "size": size, "sha256": sha256(dst)})
        files.sort(key=lambda f: f["path"])
        payloads[key] = {"mount": spec.get("mount", ""), "files": files}
    pieces = json.load(open(spec["pieces"], encoding="utf-8-sig"))["pieces"]
    if spec.get("thumbs"):   # catalogue thumbnails, fetched on their own (not part of the payload)
        tdir = os.path.join(lib, "PACKS", pid, ver, "thumbnails"); os.makedirs(tdir, exist_ok=True)
        for p in pieces:
            src = os.path.join(spec["thumbs"], p["name"] + ".png")
            if os.path.isfile(src):
                shutil.copy2(src, os.path.join(tdir, p["id"] + ".png"))
    pack = {"schema": "maads.pack/1", "id": pid, "version": ver, "min_mcg": spec.get("min_mcg", "0.2.0"),
            "name": spec["name"], "changelog": spec.get("changelog", ""),
            "licence": {"id": spec["licence_id"], "redistributable": spec["redistributable"]},
            "assets": [p["id"] for p in pieces], "depends": [], "payloads": payloads}
    man_rel = f"MANIFEST/packs/{pid}/{ver}/pack.json"
    os.makedirs(os.path.join(lib, os.path.dirname(man_rel)), exist_ok=True)
    json.dump(pack, open(os.path.join(lib, man_rel), "w", encoding="utf-8"), indent=2)

    cat_path = os.path.join(lib, "MANIFEST", "catalog.json")
    cat = json.load(open(cat_path, encoding="utf-8")) if os.path.isfile(cat_path) else {"schema": "maads.catalog/1", "packs": [], "assets": []}
    cat["packs"] = [p for p in cat["packs"] if p["id"] != pid] + [{
        "id": pid, "version": ver, "min_mcg": pack["min_mcg"], "status": status, "name": spec["name"], "city": spec.get("city", ""),
        "categories": spec.get("categories", []), "licence": spec["licence_id"], "manifest": man_rel, "size_bytes": total}]
    cat["assets"] = [a for a in cat["assets"] if a.get("pack") != pid] + [{
        "id": p["id"], "pack": pid, "name": p.get("display", p["name"].replace("BLR_", "").replace("_", " ")), "type": p.get("type", "STREET_PROP"),
        "category": spec.get("category_map", {}).get(p["category"], p["category"]), "city": spec.get("city", ""),
        "tags": ["Bengaluru", p["category"]], "dimensions_cm": p["size_cm"], "version": 1,
        "thumbnail": f"PACKS/{pid}/{ver}/thumbnails/{p['id']}.png"} for p in pieces]
    cat["generated"] = datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds")
    json.dump(cat, open(cat_path, "w", encoding="utf-8"), indent=2)
    open(cat_path + ".sha256", "w").write(sha256(cat_path))
    print(f"[MCGPUBLISH] {pid} {ver} ({status}): {sum(len(p['files']) for p in payloads.values())} files, {total / 1048576:.1f} MB -> {lib}")

if __name__ == "__main__":
    main(sys.argv[1], "--publish" in sys.argv)
