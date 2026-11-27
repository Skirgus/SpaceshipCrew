"""Tileable reactor textures and the control-screen emissive.

  python tools/blender/generate_reactor_textures.py

Writes 512 px PNGs to Content/Meshes/Reactor/Textures/Source.
"""

from __future__ import annotations

import struct
import zlib
from pathlib import Path

SIZE = 512
OUT = Path(__file__).resolve().parents[2] / "Content" / "Meshes" / "Reactor" / "Textures" / "Source"


def _hash(x: int, y: int) -> float:
	n = (x * 374761393 + y * 668265263) & 0xFFFFFFFF
	n = (n ^ (n >> 13)) * 1274126177 & 0xFFFFFFFF
	return (n & 255) / 255.0


def _png(path: Path, rgba: bytearray) -> None:
	def chunk(tag: bytes, data: bytes) -> bytes:
		return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

	rows = bytearray()
	stride = SIZE * 4
	for y in range(SIZE):
		rows.append(0)
		rows.extend(rgba[y * stride:(y + 1) * stride])
	ihdr = struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0)
	png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(rows), 6)) + chunk(b"IEND", b"")
	path.write_bytes(png)


def _put(buf: bytearray, x: int, y: int, r: int, g: int, b: int, a: int = 255) -> None:
	i = (y * SIZE + x) * 4
	buf[i:i + 4] = bytes((r, g, b, a))


def _fill(buf: bytearray, r: int, g: int, b: int) -> None:
	pixel = bytes((r, g, b, 255))
	for i in range(0, len(buf), 4):
		buf[i:i + 4] = pixel


def _plate_height(cell: int) -> bytearray:
	height = bytearray(SIZE * SIZE)
	for y in range(SIZE):
		for x in range(SIZE):
			lx, ly = x % cell, y % cell
			edge = min(lx, ly, cell - 1 - lx, cell - 1 - ly)
			groove = 0 if edge < 5 else 1
			rivet = 0
			for cx, cy in ((14, 14), (cell - 15, 14), (14, cell - 15), (cell - 15, cell - 15)):
				if (lx - cx) * (lx - cx) + (ly - cy) * (ly - cy) < 16:
					rivet = 1
			grain = int(_hash(x // 2, y // 2) * 18)
			height[y * SIZE + x] = min(255, groove * (150 + grain) + rivet * 70)
	return height


def _albedo_from_height(height: bytearray, base: tuple[int, int, int], groove: tuple[int, int, int]) -> bytearray:
	buf = bytearray(SIZE * SIZE * 4)
	for y in range(SIZE):
		for x in range(SIZE):
			t = height[y * SIZE + x] / 255.0
			speck = _hash(x, y)
			r = int(groove[0] + (base[0] - groove[0]) * t + speck * 8)
			g = int(groove[1] + (base[1] - groove[1]) * t + speck * 8)
			b = int(groove[2] + (base[2] - groove[2]) * t + speck * 6)
			_put(buf, x, y, max(0, min(255, r)), max(0, min(255, g)), max(0, min(255, b)))
	return buf


def _normal_from_height(height: bytearray, strength: float) -> bytearray:
	buf = bytearray(SIZE * SIZE * 4)
	for y in range(SIZE):
		for x in range(SIZE):
			left = height[y * SIZE + (x - 1) % SIZE]
			right = height[y * SIZE + (x + 1) % SIZE]
			down = height[((y - 1) % SIZE) * SIZE + x]
			up = height[((y + 1) % SIZE) * SIZE + x]
			dx = (right - left) * strength
			dy = (up - down) * strength
			# Tangent-space, +Y up in the texture, Z out.
			length = (dx * dx + dy * dy + 1.0) ** 0.5
			nx = int((-dx / length) * 127.5 + 128)
			ny = int((-dy / length) * 127.5 + 128)
			nz = int((1.0 / length) * 127.5 + 128)
			_put(buf, x, y, max(0, min(255, nx)), max(0, min(255, ny)), max(0, min(255, nz)))
	return buf


def _screen() -> bytearray:
	buf = bytearray(SIZE * SIZE * 4)
	_fill(buf, 6, 16, 24)
	for y in range(SIZE):
		for x in range(SIZE):
			if x < 22 or y < 22 or x >= SIZE - 22 or y >= SIZE - 22:
				_put(buf, x, y, 10, 14, 18)
			elif (y // 3) % 2 == 0 and 40 < y < SIZE - 40:
				_put(buf, x, y, 8, 22, 32)
	# Header strip and three level meters.
	for y in range(36, 58):
		for x in range(40, 300):
			_put(buf, x, y, 20, 90, 110)
	meters = ((70, 150), (130, 210), (190, 90))
	for mx, level in meters:
		for y in range(90, 300):
			for x in range(mx, mx + 28):
				_put(buf, x, y, 8, 28, 36)
		for y in range(300 - level, 300):
			for x in range(mx + 4, mx + 24):
				_put(buf, x, y, 40, 210, 220)
	# Core diagram.
	cx, cy, radius = 380, 190, 70
	for y in range(cy - radius, cy + radius):
		for x in range(cx - radius, cx + radius):
			d = ((x - cx) ** 2 + (y - cy) ** 2) ** 0.5
			if d < radius:
				_put(buf, x, y, 8, 30, 40)
			if 46 < d < 58:
				_put(buf, x, y, 30, 170, 190)
			if d < 22:
				_put(buf, x, y, 80, 230, 240)
	# Button row under the meters.
	for index, bx in enumerate((78, 138, 198)):
		for y in range(340, 372):
			for x in range(bx, bx + 22):
				color = (50, 220, 190) if index != 1 else (40, 140, 160)
				_put(buf, x, y, *color)
	return buf


def _soft_glow() -> bytearray:
	buf = bytearray(SIZE * SIZE * 4)
	center = (SIZE - 1) * 0.5
	for y in range(SIZE):
		for x in range(SIZE):
			d = (((x - center) ** 2 + (y - center) ** 2) ** 0.5) / center
			falloff = max(0.0, 1.0 - d)
			falloff = falloff * falloff
			value = int(falloff * 255)
			_put(buf, x, y, value, int(value * 0.95), value)
	return buf


def _light_panel() -> bytearray:
	buf = bytearray(SIZE * SIZE * 4)
	_fill(buf, 40, 42, 40)
	for y in range(SIZE):
		for x in range(SIZE):
			edge = min(x, y, SIZE - 1 - x, SIZE - 1 - y)
			if edge > 48:
				_put(buf, x, y, 230, 236, 220)
			elif edge > 24:
				_put(buf, x, y, 120, 140, 130)
	return buf


def main() -> None:
	OUT.mkdir(parents=True, exist_ok=True)
	hull_h = _plate_height(128)
	dark_h = _plate_height(64)
	floor_h = _plate_height(256)
	_png(OUT / "T_ReactorHull_D.png", _albedo_from_height(hull_h, (168, 176, 182), (70, 76, 82)))
	_png(OUT / "T_ReactorHull_N.png", _normal_from_height(hull_h, 0.035))
	_png(OUT / "T_ReactorDark_D.png", _albedo_from_height(dark_h, (78, 84, 90), (28, 30, 34)))
	_png(OUT / "T_ReactorDark_N.png", _normal_from_height(dark_h, 0.04))
	_png(OUT / "T_ReactorFloor_D.png", _albedo_from_height(floor_h, (150, 154, 148), (55, 58, 56)))
	_png(OUT / "T_ReactorFloor_N.png", _normal_from_height(floor_h, 0.03))
	_png(OUT / "T_ReactorPanel_E.png", _screen())
	_png(OUT / "T_ReactorGlow_E.png", _soft_glow())
	_png(OUT / "T_ReactorLight_E.png", _light_panel())
	print(f"Wrote textures to {OUT}")


if __name__ == "__main__":
	main()
