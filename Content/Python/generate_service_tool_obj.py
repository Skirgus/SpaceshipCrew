# Minimal OBJ probe without Blender. Tip along +Z, grip at origin. Units = cm.
# author_service_tool.py imports the matching FBX if present, else this OBJ.

from __future__ import annotations

import math
import os
import struct
import zlib

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
MESH_DIR = os.path.join(ROOT, "Content", "Meshes", "EngineerTraining")
ICON_DIR = os.path.join(ROOT, "Content", "UI", "Icons")
OBJ_PATH = os.path.join(MESH_DIR, "SM_ServiceTool.obj")
ICON_PNG = os.path.join(ICON_DIR, "T_Icon_ServiceTool.png")


def cylinder_mesh(radius: float, z0: float, z1: float, segments: int = 16):
    verts = []
    faces = []
    for i in range(segments):
        a0 = (i / segments) * math.tau
        a1 = ((i + 1) / segments) * math.tau
        x0, y0 = math.cos(a0) * radius, math.sin(a0) * radius
        x1, y1 = math.cos(a1) * radius, math.sin(a1) * radius
        base = len(verts)
        verts.extend([(x0, y0, z0), (x1, y1, z0), (x1, y1, z1), (x0, y0, z1)])
        faces.append((base + 1, base + 2, base + 3, base + 4))
    return verts, faces


def box_mesh(cx, cy, cz, sx, sy, sz):
    hx, hy, hz = sx * 0.5, sy * 0.5, sz * 0.5
    verts = [
        (cx - hx, cy - hy, cz - hz),
        (cx + hx, cy - hy, cz - hz),
        (cx + hx, cy + hy, cz - hz),
        (cx - hx, cy + hy, cz - hz),
        (cx - hx, cy - hy, cz + hz),
        (cx + hx, cy - hy, cz + hz),
        (cx + hx, cy + hy, cz + hz),
        (cx - hx, cy + hy, cz + hz),
    ]
    faces = [
        (1, 2, 3, 4),
        (5, 8, 7, 6),
        (1, 5, 6, 2),
        (2, 6, 7, 3),
        (3, 7, 8, 4),
        (4, 8, 5, 1),
    ]
    return verts, faces


def append_mesh(all_v, all_f, verts, faces):
    offset = len(all_v)
    all_v.extend(verts)
    for face in faces:
        all_f.append(tuple(i + offset for i in face))


def write_obj(path: str) -> None:
    verts: list[tuple[float, float, float]] = []
    faces: list[tuple[int, ...]] = []
    append_mesh(verts, faces, *cylinder_mesh(1.55, -7.0, 3.0))
    append_mesh(verts, faces, *cylinder_mesh(1.75, 2.4, 3.2))
    append_mesh(verts, faces, *cylinder_mesh(2.05, 3.0, 12.0))
    append_mesh(verts, faces, *cylinder_mesh(1.35, 12.0, 14.0))
    append_mesh(verts, faces, *cylinder_mesh(0.55, 14.0, 17.2))
    append_mesh(verts, faces, *cylinder_mesh(0.85, 17.2, 18.5))
    append_mesh(verts, faces, *box_mesh(0.0, 1.95, 7.2, 2.6, 0.25, 4.2))
    append_mesh(verts, faces, *box_mesh(0.0, -1.7, 1.2, 0.7, 1.1, 2.4))

    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as handle:
        handle.write("# SM_ServiceTool probe, cm, tip +Z\n")
        for x, y, z in verts:
            handle.write(f"v {x:.4f} {y:.4f} {z:.4f}\n")
        for face in faces:
            handle.write("f " + " ".join(str(i) for i in face) + "\n")
    print("wrote", path, "verts", len(verts), "faces", len(faces))


def write_icon_png(path: str) -> None:
    """Flat amber probe icon on transparent background."""
    size = 128
    pixels = bytearray()
    for y in range(size):
        for x in range(size):
            nx = (x + 0.5) / size
            ny = (y + 0.5) / size
            # Vertical capsule-ish silhouette.
            cx, cy = 0.50, 0.52
            dx = (nx - cx) / 0.14
            dy = (ny - cy) / 0.38
            inside = (dx * dx + dy * dy) <= 1.0 and abs(nx - cx) < 0.16
            tip = (nx - cx) ** 2 / (0.05**2) + (ny - 0.14) ** 2 / (0.10**2) <= 1.0
            screen = abs(nx - 0.58) < 0.03 and 0.40 < ny < 0.68
            if tip:
                pixels.extend((230, 190, 60, 255))
            elif screen:
                pixels.extend((40, 220, 140, 255))
            elif inside:
                t = (ny - 0.25) / 0.55
                r = int(160 + 40 * t)
                g = int(100 + 20 * t)
                b = int(20 + 10 * t)
                pixels.extend((r, g, b, 255))
            else:
                pixels.extend((0, 0, 0, 0))

    def chunk(tag: bytes, data: bytes) -> bytes:
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    raw = b"".join(b"\x00" + bytes(pixels[y * size * 4 : (y + 1) * size * 4]) for y in range(size))
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 9))
    png += chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as handle:
        handle.write(png)
    print("wrote", path, "bytes", len(png))


if __name__ == "__main__":
    write_obj(OBJ_PATH)
    write_icon_png(ICON_PNG)
