#!/usr/bin/env python3
"""
Convert user-supplied .obj or .glb 3D car meshes into OpenWMMT-PSP's
lightweight binary .bzm format (BZM1).

Binary layout (little-endian):
  uint32 magic      = b"BZM1" (0x314D5A42)
  uint32 vert_count = N (multiple of 3)
  N * { uint32 abgr; float x, y, z; }
"""
import argparse, base64, json, math, os, struct, sys

BZM_MAGIC = b"BZM1"
SKIP_WORDS = ("texblend", "shadow", "gnd", "ground", "punch_add", "lightadd", "collision", "dummy")

def abgr(r, g, b, a=255):
    r = max(0, min(255, int(r)))
    g = max(0, min(255, int(g)))
    b = max(0, min(255, int(b)))
    return ((a & 255) << 24) | ((b & 255) << 16) | ((g & 255) << 8) | (r & 255)

def bake_tris(raw_tris, target_len=4.35, max_tris=1200, rgb=(45, 118, 225)):
    if not raw_tris:
        raise ValueError("No triangles found in source mesh.")
    all_pts = [p for t in raw_tris for p in t]
    minx = min(p[0] for p in all_pts); maxx = max(p[0] for p in all_pts)
    miny = min(p[1] for p in all_pts); maxy = max(p[1] for p in all_pts)
    minz = min(p[2] for p in all_pts); maxz = max(p[2] for p in all_pts)
    dx, dz = maxx - minx, maxz - minz
    swap_xz = dx > dz
    cx, cz = (minx + maxx) * 0.5, (minz + maxz) * 0.5
    scale = target_len / max(dx if swap_xz else dz, 1e-6)

    scored = []
    seen = set()
    for rp0, rp1, rp2 in raw_tris:
        pts = []
        for p in (rp0, rp1, rp2):
            x = (p[0] - cx) * scale
            y = (p[1] - miny) * scale
            z = (p[2] - cz) * scale
            if swap_xz:
                x, z = z, x
            pts.append((x, y, z))
        p0, p1, p2 = pts
        ux, uy, uz = p1[0]-p0[0], p1[1]-p0[1], p1[2]-p0[2]
        vx, vy, vz = p2[0]-p0[0], p2[1]-p0[1], p2[2]-p0[2]
        nx, ny, nz = uy*vz - uz*vy, uz*vx - ux*vz, ux*vy - uy*vx
        area2 = math.sqrt(nx*nx + ny*ny + nz*nz)
        if area2 < 1e-5:
            continue
        k = tuple(sorted((round(p[0], 3), round(p[1], 3), round(p[2], 3)) for p in pts))
        if k in seen:
            continue
        seen.add(k)
        scored.append((area2, (nx/area2, ny/area2, nz/area2), p0, p1, p2))

    scored.sort(key=lambda t: t[0], reverse=True)
    kept = scored[:max_tris]

    lx, ly, lz = 0.38, 0.85, 0.35
    llen = math.sqrt(lx*lx + ly*ly + lz*lz)
    lx, ly, lz = lx/llen, ly/llen, lz/llen

    out_verts = []
    for _, (nx, ny, nz), p0, p1, p2 in kept:
        shade = 0.42 + 0.58 * abs(nx*lx + ny*ly + nz*lz)
        col = abgr(rgb[0]*shade, rgb[1]*shade, rgb[2]*shade, 255)
        for x, y, z in (p0, p1, p2):
            out_verts.append((col, x, y, z))
    return out_verts

def load_obj(path):
    verts, tris = [], []
    with open(path, "r", encoding="utf-8", errors="ignore") as f:
        for line in f:
            if line.startswith("v "):
                parts = line.split()
                verts.append((float(parts[1]), float(parts[2]), float(parts[3])))
            elif line.startswith("f "):
                idx = [int(tok.split("/")[0]) - 1 for tok in line.split()[1:]]
                for i in range(1, len(idx) - 1):
                    tris.append((verts[idx[0]], verts[idx[i]], verts[idx[i+1]]))
    return tris

def _read_acc(gltf, bin_data, idx):
    acc = gltf["accessors"][idx]
    bv = gltf["bufferViews"][acc["bufferView"]]
    off = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    nc = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[acc["type"]]
    fc = {5120: "b", 5121: "B", 5122: "h", 5123: "H", 5125: "I", 5126: "f"}[acc["componentType"]]
    st = bv.get("byteStride") or (struct.calcsize(fc) * nc)
    out = []
    for i in range(acc["count"]):
        vals = struct.unpack_from("<" + fc * nc, bin_data, off + i * st)
        out.append(vals[0] if nc == 1 else vals)
    return out

def _mat_mul(a, b):
    return [sum(a[k*4+r]*b[c*4+k] for k in range(4)) for c in range(4) for r in range(4)]

def _local_mat(node):
    if "matrix" in node:
        return list(node["matrix"])
    tx, ty, tz = node.get("translation", [0.0, 0.0, 0.0])
    qx, qy, qz, qw = node.get("rotation", [0.0, 0.0, 0.0, 1.0])
    sx, sy, sz = node.get("scale", [1.0, 1.0, 1.0])
    xx, yy, zz = qx*qx, qy*qy, qz*qz
    xy, xz, yz = qx*qy, qx*qz, qy*qz
    wx, wy, wz = qw*qx, qw*qy, qw*qz
    return [
        (1-2*(yy+zz))*sx, 2*(xy+wz)*sx, 2*(xz-wy)*sx, 0,
        2*(xy-wz)*sy, (1-2*(xx+zz))*sy, 2*(yz+wx)*sy, 0,
        2*(xz+wy)*sz, 2*(yz-wx)*sz, (1-2*(xx+yy))*sz, 0,
        tx, ty, tz, 1
    ]

def _xform(m, p):
    x, y, z = p
    return (m[0]*x+m[4]*y+m[8]*z+m[12], m[1]*x+m[5]*y+m[9]*z+m[13], m[2]*x+m[6]*y+m[10]*z+m[14])

def load_glb(path):
    with open(path, "rb") as f:
        raw = f.read()
    magic, _, _ = struct.unpack_from("<III", raw, 0)
    if magic != 0x46546C67:
        raise ValueError("Not a valid GLB file.")
    jlen, _ = struct.unpack_from("<II", raw, 12)
    gltf = json.loads(raw[20:20+jlen].decode("utf-8"))
    blen, _ = struct.unpack_from("<II", raw, 20 + jlen)
    bin_data = raw[28+jlen:28+jlen+blen]

    nodes = gltf.get("nodes", [])
    meshes = gltf.get("meshes", [])
    mats = gltf.get("materials", [])
    tris = []

    def walk(ni, pm):
        n = nodes[ni]
        wm = _mat_mul(pm, _local_mat(n))
        nn = n.get("name", "").lower()
        if any(w in nn for w in SKIP_WORDS):
            return
        if "mesh" in n:
            mesh = meshes[n["mesh"]]
            mn = mesh.get("name", "").lower()
            if not any(w in mn for w in SKIP_WORDS):
                for pr in mesh.get("primitives", []):
                    if pr.get("mode", 4) != 4 or "POSITION" not in pr["attributes"]:
                        continue
                    matn = mats[pr["material"]].get("name", "").lower() if "material" in pr else ""
                    if any(w in matn for w in SKIP_WORDS):
                        continue
                    pos = [_xform(wm, p) for p in _read_acc(gltf, bin_data, pr["attributes"]["POSITION"])]
                    idxs = _read_acc(gltf, bin_data, pr["indices"]) if "indices" in pr else list(range(len(pos)))
                    for i in range(0, len(idxs) - 2, 3):
                        tris.append((pos[idxs[i]], pos[idxs[i+1]], pos[idxs[i+2]]))
        for ch in n.get("children", []):
            walk(ch, wm)

    ident = [1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]
    for r in gltf["scenes"][gltf.get("scene", 0)]["nodes"]:
        walk(r, ident)
    return tris

def write_bzm(verts, out_path):
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(BZM_MAGIC)
        f.write(struct.pack("<I", len(verts)))
        for col, x, y, z in verts:
            f.write(struct.pack("<Ifff", col, x, y, z))

def main():
    ap = argparse.ArgumentParser(description="Convert .obj/.glb mesh to OpenWMMT-PSP .bzm binary format")
    ap.add_argument("input", help="Source .obj or .glb mesh")
    ap.add_argument("output", help="Output .bzm path (e.g. PSP/GAME/OpenWMMT/data/cars/s30.bzm)")
    ap.add_argument("--length", type=float, default=4.35, help="Target car length in meters")
    ap.add_argument("--max-tris", type=int, default=1200, help="Max triangles after decimation")
    ap.add_argument("--color", default="45,118,225", help="Base RGB color, e.g. 45,118,225")
    args = ap.parse_args()

    rgb = tuple(int(c) for c in args.color.split(","))
    ext = os.path.splitext(args.input)[1].lower()
    if ext == ".obj":
        raw_tris = load_obj(args.input)
    elif ext == ".glb":
        raw_tris = load_glb(args.input)
    else:
        sys.exit(f"Unsupported input format: {ext} (use .obj or .glb)")

    verts = bake_tris(raw_tris, target_len=args.length, max_tris=args.max_tris, rgb=rgb)
    write_bzm(verts, args.output)
    print(f"Wrote {args.output}: {len(verts)//3} tris ({len(verts)} verts, {os.path.getsize(args.output):,} bytes)")

if __name__ == "__main__":
    main()
