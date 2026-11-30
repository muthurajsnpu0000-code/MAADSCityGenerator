"""Download every Poly Haven texture (CC0) at one resolution for the maads.polyhaven pack.
Usage: python mcg_fetch_polyhaven.py <OutDir> [res=1k]
Per texture: <OutDir>/<id>/<id>_diff.jpg, _nor.jpg, _rough.jpg (+ _ao.jpg if present) and index.json with name, categories,
real-world size and file list. Re-running skips files already downloaded, so it can resume after a break.
"""
import json, os, sys, urllib.request, concurrent.futures as cf

OUT = sys.argv[1]; RES = sys.argv[2] if len(sys.argv) > 2 else "1k"
UA = {"User-Agent": "MAADS-City-Generator-pack-builder"}
MAPS = {"Diffuse": "diff", "nor_gl": "nor", "Rough": "rough", "AO": "ao"}

def get(url):
    return urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=60).read()

def fetch(tid, info):
    d = os.path.join(OUT, tid); os.makedirs(d, exist_ok=True)
    files = json.loads(get(f"https://api.polyhaven.com/files/{tid}"))
    got = {}
    for key, short in MAPS.items():
        e = files.get(key, {}).get(RES, {})
        e = e.get("jpg") or e.get("png")
        if not e:
            continue
        ext = os.path.splitext(e["url"])[1]
        dst = os.path.join(d, f"{tid}_{short}{ext}")
        if not os.path.isfile(dst) or os.path.getsize(dst) != e.get("size", -1):
            open(dst, "wb").write(get(e["url"]))
        got[short] = os.path.basename(dst)
    dims = info.get("dimensions") or [2000, 2000]   # millimetres on Poly Haven
    return tid, {"name": info.get("name", tid), "categories": info.get("categories", []), "tags": info.get("tags", []),
                 "size_cm": round(dims[0] / 10.0, 1), "files": got}

def main():
    os.makedirs(OUT, exist_ok=True)
    assets = json.loads(get("https://api.polyhaven.com/assets?t=textures"))
    print(f"[PH] {len(assets)} textures at {RES}", flush=True)
    index, done = {}, 0
    with cf.ThreadPoolExecutor(8) as ex:
        futs = {ex.submit(fetch, k, v): k for k, v in assets.items()}
        for f in cf.as_completed(futs):
            done += 1
            try:
                k, v = f.result()
                if "diff" in v["files"]:
                    index[k] = v
            except Exception as e:
                print(f"[PH] fail {futs[f]}: {e}", flush=True)
            if done % 50 == 0:
                print(f"[PH] {done}/{len(assets)}", flush=True)
                json.dump(index, open(os.path.join(OUT, "index.json"), "w"), indent=1)
    json.dump(index, open(os.path.join(OUT, "index.json"), "w"), indent=1)
    print(f"[PH] done: {len(index)} textures -> {OUT}", flush=True)

main()
