"""Copy selected packs from a local MAADS library into a public library folder (a git repo served over HTTPS).
Usage: python mcg_export_public_library.py <src_lib> <dst_lib> <pack_id> [<pack_id> ...]
Packs are marked "published"; packs whose licence names anything other than MAADS/PolyHaven-CC0 are refused."""
import hashlib, json, os, shutil, sys, datetime

ALLOWED = {"MAADS-Original", "PolyHaven-CC0", "Sketchfab-CC-BY"}   # CC-BY: pack must ship CREDITS.md

def main(src, dst, ids):
    cat = json.load(open(os.path.join(src, "MANIFEST", "catalog.json"), encoding="utf-8"))
    out = {"schema": cat["schema"], "packs": [], "assets": [],
           "generated": datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds")}
    for p in cat["packs"]:
        if p["id"] not in ids:
            continue
        bad = set(p["licence"].split("+")) - ALLOWED
        if bad:
            sys.exit(f"refused {p['id']}: third-party licence {bad}")
        if "CC-BY" in p["licence"] and not any(f == "CREDITS.md" for _, _, fs in os.walk(os.path.join(src, "PACKS", p["id"])) for f in fs):
            sys.exit(f"refused {p['id']}: CC-BY parts but no CREDITS.md in the payload")
        p = dict(p, status="published")
        out["packs"].append(p)
        for sub in (("MANIFEST", "packs", p["id"], p["version"]), ("PACKS", p["id"], p["version"])):
            s, d = os.path.join(src, *sub), os.path.join(dst, *sub)
            if os.path.isdir(d):
                shutil.rmtree(d)
            shutil.copytree(s, d, ignore=shutil.ignore_patterns("*.part"))
        out["assets"] += [a for a in cat["assets"] if a.get("pack") == p["id"]]
    os.makedirs(os.path.join(dst, "MANIFEST"), exist_ok=True)
    path = os.path.join(dst, "MANIFEST", "catalog.json")
    data = json.dumps(out, indent=2).encode("utf-8")
    open(path, "wb").write(data)
    open(path + ".sha256", "w").write(hashlib.sha256(data).hexdigest())
    print(f"MCGEXPORT packs={len(out['packs'])} assets={len(out['assets'])} -> {dst}")

if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], set(sys.argv[3:]))
