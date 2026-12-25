#!/usr/bin/env python3
"""Pack the two upright ID62R shells for the console. Python 3.10+, no dependencies.

Input is the checked binary STL print pair, in mm. Output is a display-only
glTF with normalized 16-bit positions. The print pair stays unchanged.
"""
import argparse
import hashlib
import json
import math
import struct
from pathlib import Path

DIGEST = {
    "Front": "cdb62d7609f7712f68c86f14c37d3e34fb2ad765ee2e30b4732a762e86560c9c",
    "Rear": "07eda7fe92b915fae7e3821898920de59b17e81ff894c2d4a6aeefd989fb1f9c"
}
MM = 64
POS = 32767 / MM
TRI = struct.Struct("<12fH")
VERT = struct.Struct("<3hxx3bx")


def point(x, y, z, front):
    return (x - 36.6, 62.5 - y, 4.25 - z) if front else (x - 36.6, y - 62.5, z - 4.25)


def unit(v):
    k = math.hypot(*v)
    if k < 1.e-12:
        raise ValueError("Degenerate normal")
    return tuple(i / k for i in v)


def dot(a, b):
    return sum(x * y for x, y in zip(a, b))


def read(folder, name):
    data = (folder / f"ID62R_{name}_mm.stl").read_bytes()
    if hashlib.sha256(data).hexdigest() != DIGEST[name]:
        raise ValueError(f"Expected the checked ID62R {name} print mesh")
    count, = struct.unpack_from("<I", data, 80)
    assert len(data) == 84 + count * TRI.size
    front = name == "Front"
    for tr in TRI.iter_unpack(memoryview(data)[84:]):
        face = [point(*tr[j:j + 3], front) for j in (3, 6, 9)]
        a, b, c = face
        x, y, z = (b[i] - a[i] for i in range(3))
        u, v, w = (c[i] - a[i] for i in range(3))
        normal = unit((y*w-z*v, z*u-x*w, x*v-y*u))
        yield face, normal


def surface(folder, name):
    corners, indices, groups = [], [], {}
    for face, normal in read(folder, name):
        coords = [tuple(round(x * POS) for x in p) for p in face]
        if len(set(coords)) < 3:
            continue
        for i, coord in enumerate(coords):
            # The angle weighting keeps long, narrow bevel triangles from
            # darkening adjacent fillets. Leave the parting line sharp.
            p = face[i]
            u, v = (unit(tuple(x-y for x, y in zip(face[j], p))) for j in (i-1, (i+1) % 3))
            weight = math.acos(max(-1, min(1, dot(u, v))))
            candidates = groups.setdefault(coord, [])
            idx = next((j for j in candidates if dot(normal, corners[j][1]) >= .84), None)
            if idx is None:
                idx = len(corners)
                corners.append((coord, normal, [0., 0., 0.]))
                candidates.append(idx)
            acc = corners[idx][2]
            for k in range(3):
                acc[k] += weight * normal[k]
            indices.append(idx)
    size = len(corners)
    verts = bytearray(VERT.size * size)
    for i, (coord, normal, acc) in enumerate(corners):
        direction = unit(acc) if math.hypot(*acc) > 1.e-10 else normal
        VERT.pack_into(verts, VERT.size * i, *coord, *(round(x * 127) for x in direction))
    print(name, size, "vertices,", len(indices)//3, "triangles")
    return verts, indices, list(map(min, zip(*groups))), list(map(max, zip(*groups)))


def chunk(kind, data, pad=b"\0"):
    data += pad * (-len(data) % 4)
    return struct.pack("<I4s", len(data), kind) + data


def pack(folder):
    binary = bytearray()
    views, attrs, nodes, meshes = [], [], [], []
    for name in DIGEST:
        verts, indices, lo, hi = surface(folder, name)
        base, a = len(views), len(attrs)
        size = len(verts) // VERT.size
        small = size < 65536
        idx = struct.pack(f"<{len(indices)}{'H' if small else 'I'}", *indices)
        views.append(dict(buffer=0, byteOffset=len(binary), byteLength=len(verts), byteStride=VERT.size, target=34962))
        binary.extend(verts)
        views.append(dict(buffer=0, byteOffset=len(binary), byteLength=len(idx), target=34963))
        binary.extend(idx)
        binary.extend(b"\0" * (-len(binary) % 4))
        attrs += [dict(bufferView=base, byteOffset=0, componentType=5122, normalized=True,
                       count=size, type="VEC3", min=lo, max=hi),
                  dict(bufferView=base, byteOffset=8, componentType=5120, normalized=True, count=size, type="VEC3"),
                  dict(bufferView=base+1, componentType=5123 if small else 5125, count=len(indices), type="SCALAR")]
        nodes.append(dict(name=name, mesh=len(meshes), scale=[MM / 1000] * 3))
        meshes.append(dict(name=name, primitives=[dict(attributes=dict(POSITION=a, NORMAL=a+1),
                                                       indices=a+2, material=0)]))
    ext = ["KHR_mesh_quantization"]
    mat = dict(name="Graphite PA12", pbrMetallicRoughness=dict(baseColorFactor=[.05,.054,.061,1],
                                                                 metallicFactor=0, roughnessFactor=.89))
    meta = dict(asset=dict(version="2.0", generator="InkCard ID62R"), extensionsUsed=ext,
                extensionsRequired=ext, scene=0, scenes=[dict(nodes=[0,1])], nodes=nodes, meshes=meshes,
                materials=[mat], buffers=[dict(byteLength=len(binary))], bufferViews=views, accessors=attrs)
    blocks = chunk(b"JSON", json.dumps(meta, separators=(",",":")).encode(), b" ") + chunk(b"BIN\0", binary)
    return struct.pack("<4sII", b"glTF", 2, 12 + len(blocks)) + blocks


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, help="ID62R STL pair directory")
    parser.add_argument("--output", type=Path, default=Path(__file__).resolve().parents[1]/"web/src/id62r.glb")
    args = parser.parse_args()
    out = pack(args.folder)
    args.output.write_bytes(out)
    print(len(out), "bytes", hashlib.sha256(out).hexdigest())
