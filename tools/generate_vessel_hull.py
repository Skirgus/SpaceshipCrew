"""
Continuous-hull training ship.

Exterior of every module uses one hull texture, UV'd in centimetres so
neighbouring cells continue the same plate. Interiors use a material for
the room's job. The reactor interior is shielding, not the hull paint.

  python tools/generate_vessel_hull.py

Grid: 800 x 800 x 400 cm. Meshes are local-centered FBX. Placements are
RelativeTransform translations.
"""

from __future__ import annotations

import json
import struct
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
MESH_DIR = ROOT / "Content" / "Meshes" / "Vessel"
TEX_DIR = MESH_DIR / "Textures" / "Source"

PANEL = 800.0
HALF = 400.0
HEIGHT = 400.0
HALF_Z = 200.0
WALL = 20.0
FLOOR_T = 16.0
FLOOR_Z = -(HALF_Z - FLOOR_T * 0.5)  # -192
CEIL_Z = HALF_Z - 9.0  # 191
WALL_OFF_1 = HALF - 10.0  # 390
FACE_OFF_1 = HALF - 9.0  # 391
# Same passage as the corridor-kit door the bridge uses: 240 wide, 260 tall from the floor.
DOOR_HALF_W = 120.0
DOOR_Z0 = -184.0
DOOR_Z1 = 76.0
SIZE = 512


def _png(path: Path, rgba: bytearray) -> None:
	def chunk(tag: bytes, data: bytes) -> bytes:
		return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

	rows = bytearray()
	stride = SIZE * 4
	for y in range(SIZE):
		rows.append(0)
		rows.extend(rgba[y * stride:(y + 1) * stride])
	ihdr = struct.pack(">IIBBBBB", SIZE, SIZE, 8, 6, 0, 0, 0)
	path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(bytes(rows), 6)) + chunk(b"IEND", b""))


def _put(buf: bytearray, x: int, y: int, r: int, g: int, b: int) -> None:
	i = (y * SIZE + x) * 4
	buf[i:i + 4] = bytes((max(0, min(255, r)), max(0, min(255, g)), max(0, min(255, b)), 255))


def _fill(buf: bytearray, r: int, g: int, b: int) -> None:
	pixel = bytes((r, g, b, 255))
	for i in range(0, len(buf), 4):
		buf[i:i + 4] = pixel


def _hash(x: int, y: int) -> float:
	n = (x * 374761393 + y * 668265263) & 0xFFFFFFFF
	n = (n ^ (n >> 13)) * 1274126177 & 0xFFFFFFFF
	return (n & 255) / 255.0


def _plates(base: tuple[int, int, int], groove: tuple[int, int, int], cell: int, band: tuple[int, int, int] | None = None, band_y0: int = 0, band_y1: int = 0) -> bytearray:
	buf = bytearray(SIZE * SIZE * 4)
	_fill(buf, *base)
	for y in range(SIZE):
		for x in range(SIZE):
			lx, ly = x % cell, y % cell
			edge = min(lx, ly, cell - 1 - lx, cell - 1 - ly)
			speck = int(_hash(x, y) * 10)
			if edge < 3:
				color = groove
			elif edge < 6:
				color = tuple((base[i] + groove[i]) // 2 for i in range(3))
			else:
				color = base
			if band and band_y0 <= y < band_y1 and (y // 8) % 2 == 0:
				color = band
			_put(buf, x, y, color[0] + speck - 5, color[1] + speck - 5, color[2] + speck - 5)
	return buf


def write_textures() -> None:
	TEX_DIR.mkdir(parents=True, exist_ok=True)
	sets = {
		"T_Hull": ((176, 186, 194), (92, 102, 112), 128, None, 0, 0),
		"T_Corridor": ((198, 202, 206), (120, 126, 132), 128, (70, 110, 130), 40, 70),
		"T_Cargo": ((150, 140, 126), (78, 70, 60), 128, (180, 140, 40), 24, 56),
		"T_Lab": ((226, 232, 234), (150, 170, 176), 256, (40, 160, 170), 36, 52),
		"T_Cabin": ((196, 176, 156), (120, 96, 80), 256, (150, 90, 70), 300, 328),
		"T_Airlock": ((170, 174, 170), (70, 74, 72), 128, (210, 170, 30), 20, 64),
		"T_Engineering": ((150, 162, 154), (70, 86, 78), 128, (40, 120, 90), 36, 60),
		"T_ReactorShield": ((58, 64, 60), (18, 20, 18), 64, (210, 180, 20), 400, 448),
		"T_Bridge": ((70, 84, 98), (28, 36, 48), 128, (40, 140, 180), 28, 48),
		"T_Viewport": ((12, 28, 42), (8, 16, 24), 512, (30, 90, 120), 200, 280),
	}
	for name, (base, groove, cell, band, y0, y1) in sets.items():
		_png(TEX_DIR / f"{name}.png", _plates(base, groove, cell, band, y0, y1))
		print("texture", name)


class Mesh:
	def __init__(self) -> None:
		self.verts: list[tuple[float, float, float]] = []
		self.uvs: list[tuple[float, float]] = []
		self.norms: list[tuple[float, float, float]] = []
		self.polys: list[tuple[int, int, int, int, int]] = []

	def quad(self, corners: list[tuple[float, float, float]], uvs: list[tuple[float, float]], normal: tuple[float, float, float], mat: int) -> None:
		base = len(self.verts)
		self.verts.extend(corners)
		self.uvs.extend(uvs)
		self.norms.extend([normal] * 4)
		self.polys.append((base, base + 1, base + 2, base + 3, mat))

	def box(self, bmin: tuple[float, float, float], bmax: tuple[float, float, float], mats: dict[str, int]) -> None:
		x0, y0, z0 = bmin
		x1, y1, z1 = bmax
		faces = [
			("+x", (x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1), (1, 0, 0), (y0, z0, y1, z1)),
			("-x", (x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (-1, 0, 0), (y0, z0, y1, z1)),
			("+y", (x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1), (0, 1, 0), (x0, z0, x1, z1)),
			("-y", (x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1), (0, -1, 0), (x0, z0, x1, z1)),
			("+z", (x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1), (0, 0, 1), (x0, y0, x1, y1)),
			("-z", (x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (x0, y0, z0), (0, 0, -1), (x0, y0, x1, y1)),
		]
		for key, a, b, c, d, n, span in faces:
			u0, v0, u1, v1 = span
			# Horizontal faces tile in centimetres on both axes. Vertical faces
			# use height for V so one texture covers the full bulkhead.
			v_scale = PANEL if key in ("+z", "-z") else HEIGHT
			self.quad(
				[a, b, c, d],
				[(u0 / PANEL, v0 / v_scale), (u1 / PANEL, v0 / v_scale), (u1 / PANEL, v1 / v_scale), (u0 / PANEL, v1 / v_scale)],
				n,
				mats[key],
			)


def _wall_mats(interior_key: str) -> dict[str, int]:
	mats = {k: 0 for k in ("+x", "-x", "+y", "-y", "+z", "-z")}
	mats[interior_key] = 1
	return mats


def _add_lr(mesh: Mesh, sign: float, sx: float, doors: list[float]) -> None:
	"""Left/right wall. sign -1 is left. sx is the module half-extent on X."""
	y = sign * (HALF - 10.0)
	interior = "+y" if sign < 0 else "-y"
	mats = _wall_mats(interior)
	for a, b in _spans(sx, doors):
		mesh.box((a, y - WALL * 0.5, -HALF_Z), (b, y + WALL * 0.5, HALF_Z), mats)
	for center in doors:
		mesh.box((center - DOOR_HALF_W, y - WALL * 0.5, DOOR_Z1), (center + DOOR_HALF_W, y + WALL * 0.5, HALF_Z), mats)
		mesh.box((center - DOOR_HALF_W, y - WALL * 0.5, -HALF_Z), (center + DOOR_HALF_W, y + WALL * 0.5, DOOR_Z0), mats)


def _add_fb(mesh: Mesh, sign: float, sx: float, sy: float, doors: list[float]) -> None:
	"""Front/back wall. sign +1 is front (+X). sy is the module half-extent on Y."""
	x = sign * (sx - 9.0)
	interior = "+x" if sign < 0 else "-x"
	mats = _wall_mats(interior)
	for a, b in _spans(sy, doors):
		mesh.box((x - WALL * 0.5, a, -HALF_Z), (x + WALL * 0.5, b, HALF_Z), mats)
	for center in doors:
		mesh.box((x - WALL * 0.5, center - DOOR_HALF_W, DOOR_Z1), (x + WALL * 0.5, center + DOOR_HALF_W, HALF_Z), mats)
		mesh.box((x - WALL * 0.5, center - DOOR_HALF_W, -HALF_Z), (x + WALL * 0.5, center + DOOR_HALF_W, DOOR_Z0), mats)


def _spans(half: float, doors: list[float]) -> list[tuple[float, float]]:
	"""Solid intervals along a wall, cutting door openings."""
	cuts = [(-half, half)]
	for center in doors:
		opening = (center - DOOR_HALF_W, center + DOOR_HALF_W)
		nxt = []
		for a, b in cuts:
			if opening[1] <= a or opening[0] >= b:
				nxt.append((a, b))
				continue
			if a < opening[0]:
				nxt.append((a, opening[0]))
			if b > opening[1]:
				nxt.append((opening[1], b))
		cuts = nxt
	# Header and sill stay: the cut above only removed the full-height slab.
	# Rebuild as full-height solids beside the door, plus header/sill in the door span.
	return [(a, b) for a, b in cuts if b - a > 1.0]


def _add_shell_floor(mesh: Mesh, sx: float, sy: float) -> None:
	mesh.box((-sx, -sy, FLOOR_Z - FLOOR_T * 0.5), (sx, sy, FLOOR_Z + FLOOR_T * 0.5), {"+x": 0, "-x": 0, "+y": 0, "-y": 0, "+z": 1, "-z": 0})


def _add_shell_ceil(mesh: Mesh, sx: float, sy: float) -> None:
	mesh.box((-sx, -sy, CEIL_Z - FLOOR_T * 0.5), (sx, sy, CEIL_Z + FLOOR_T * 0.5), {"+x": 0, "-x": 0, "+y": 0, "-y": 0, "+z": 0, "-z": 1})


def _add_shell(mesh: Mesh, sx: float, sy: float, doors: dict[str, list[float]]) -> None:
	"""Floor and ceiling span the footprint. doors keys: left, right, front, back. Values are centres along the wall."""
	mesh.box((-sx, -sy, FLOOR_Z - FLOOR_T * 0.5), (sx, sy, FLOOR_Z + FLOOR_T * 0.5), {"+x": 0, "-x": 0, "+y": 0, "-y": 0, "+z": 1, "-z": 0})
	mesh.box((-sx, -sy, CEIL_Z - FLOOR_T * 0.5), (sx, sy, CEIL_Z + FLOOR_T * 0.5), {"+x": 0, "-x": 0, "+y": 0, "-y": 0, "+z": 0, "-z": 1})
	_add_lr(mesh, -1.0, sx, doors.get("left", []))
	_add_lr(mesh, 1.0, sx, doors.get("right", []))
	_add_fb(mesh, 1.0, sx, sy, doors.get("front", []))
	_add_fb(mesh, -1.0, sx, sy, doors.get("back", []))


class _Bin:
	"""FBX 7400 binary writer. Node layout matches Blender's exporter, which ufbx imports."""

	def __init__(self) -> None:
		self.b = bytearray()

	def _u32(self, value: int) -> None:
		self.b += struct.pack("<I", value)

	def _u8(self, value: int) -> None:
		self.b += struct.pack("<B", value)

	def node(self, name: str, props: list[bytes], children=None) -> None:
		start = len(self.b)
		self._u32(0)
		self._u32(len(props))
		self._u32(sum(len(prop) for prop in props))
		raw = name.encode("ascii")
		self._u8(len(raw))
		self.b += raw
		for prop in props:
			self.b += prop
		if children:
			children()
			self.b += b"\x00" * 13
		struct.pack_into("<I", self.b, start, len(self.b))


def _pi(value: int) -> bytes:
	return b"I" + struct.pack("<i", int(value))


def _pl(value: int) -> bytes:
	return b"L" + struct.pack("<q", int(value))


def _pd(value: float) -> bytes:
	return b"D" + struct.pack("<d", float(value))


def _ps(value: str | bytes) -> bytes:
	raw = value.encode("utf-8") if isinstance(value, str) else value
	return b"S" + struct.pack("<I", len(raw)) + raw


def _arr_d(values: list[float]) -> bytes:
	raw = struct.pack("<" + "d" * len(values), *values)
	return b"d" + struct.pack("<III", len(values), 0, len(raw)) + raw


def _arr_i(values: list[int]) -> bytes:
	raw = struct.pack("<" + "i" * len(values), *values)
	return b"i" + struct.pack("<III", len(values), 0, len(raw)) + raw


def _p(name: str, kind: str, label: str, flag: str, *numbers: float) -> list[bytes]:
	props = [_ps(name), _ps(kind), _ps(label), _ps(flag)]
	for number in numbers:
		if kind == "int":
			props.append(_pi(int(number)))
		else:
			props.append(_pd(number))
	return props


def _fbx(path: Path, mesh: Mesh) -> tuple[float, float, float]:
	if not mesh.verts:
		raise RuntimeError(path.name)
	xs = [v[0] for v in mesh.verts]
	ys = [v[1] for v in mesh.verts]
	zs = [v[2] for v in mesh.verts]
	cx = (min(xs) + max(xs)) * 0.5
	cy = (min(ys) + max(ys)) * 0.5
	cz = (min(zs) + max(zs)) * 0.5
	verts = [(v[0] - cx, v[1] - cy, v[2] - cz) for v in mesh.verts]
	gid = 200000 + (sum(path.name.encode("ascii")) % 500000)
	mid = gid + 1
	flat_v = [coord for vert in verts for coord in vert]
	poly_index: list[int] = []
	for a, b, c, d, _mat in mesh.polys:
		poly_index.extend((a, b, c, -(d + 1)))
	normals = [coord for normal in mesh.norms for coord in normal]
	uvs = [coord for uv in mesh.uvs for coord in uv]
	corner_index = list(range(len(mesh.norms)))
	materials = [poly[4] for poly in mesh.polys]

	out = _Bin()
	out.b += b"Kaydara FBX Binary  \x00\x1a\x00" + struct.pack("<I", 7400)

	def header() -> None:
		out.node("FBXHeaderVersion", [_pi(1003)])
		out.node("FBXVersion", [_pi(7400)])
		out.node("Creator", [_ps("SpaceshipCrew")])

	out.node("FBXHeaderExtension", [], header)

	def settings() -> None:
		out.node("Version", [_pi(1000)])

		def props() -> None:
			# Same axis block as the Blender meshes already in the project.
			# Coordinates themselves are Unreal centimetres; import leaves them unconverted.
			for prop in (
				_p("UpAxis", "int", "Integer", "", 2),
				_p("UpAxisSign", "int", "Integer", "", 1),
				_p("FrontAxis", "int", "Integer", "", 1),
				_p("FrontAxisSign", "int", "Integer", "", 1),
				_p("CoordAxis", "int", "Integer", "", 0),
				_p("CoordAxisSign", "int", "Integer", "", -1),
				_p("UnitScaleFactor", "double", "Number", "", 1),
				_p("OriginalUnitScaleFactor", "double", "Number", "", 1),
			):
				out.node("P", prop)

		out.node("Properties70", [], props)

	out.node("GlobalSettings", [], settings)

	def objects() -> None:
		def geometry() -> None:
			out.node("GeometryVersion", [_pi(124)])
			out.node("Vertices", [_arr_d(flat_v)])
			out.node("PolygonVertexIndex", [_arr_i(poly_index)])

			def normals_node() -> None:
				out.node("Version", [_pi(102)])
				out.node("Name", [_ps("")])
				out.node("MappingInformationType", [_ps("ByPolygonVertex")])
				out.node("ReferenceInformationType", [_ps("IndexToDirect")])
				out.node("Normals", [_arr_d(normals)])
				out.node("NormalsIndex", [_arr_i(corner_index)])

			out.node("LayerElementNormal", [_pi(0)], normals_node)

			def uv_node() -> None:
				out.node("Version", [_pi(101)])
				out.node("Name", [_ps("UVMap")])
				out.node("MappingInformationType", [_ps("ByPolygonVertex")])
				out.node("ReferenceInformationType", [_ps("IndexToDirect")])
				out.node("UV", [_arr_d(uvs)])
				out.node("UVIndex", [_arr_i(corner_index)])

			out.node("LayerElementUV", [_pi(0)], uv_node)

			def material_node() -> None:
				out.node("Version", [_pi(101)])
				out.node("Name", [_ps("")])
				out.node("MappingInformationType", [_ps("ByPolygon")])
				out.node("ReferenceInformationType", [_ps("IndexToDirect")])
				out.node("Materials", [_arr_i(materials)])

			out.node("LayerElementMaterial", [_pi(0)], material_node)

			def layer() -> None:
				out.node("Version", [_pi(100)])

				def element(kind: str) -> None:
					out.node("Type", [_ps(kind)])
					out.node("TypedIndex", [_pi(0)])

				out.node("LayerElement", [], lambda: element("LayerElementNormal"))
				out.node("LayerElement", [], lambda: element("LayerElementUV"))
				out.node("LayerElement", [], lambda: element("LayerElementMaterial"))

			out.node("Layer", [_pi(0)], layer)

		out.node("Geometry", [_pl(gid), _ps(path.stem.encode("ascii") + b"\x00\x01Geometry"), _ps("Mesh")], geometry)

		def model() -> None:
			out.node("Version", [_pi(232)])

			def props() -> None:
				out.node("P", _p("Lcl Translation", "Lcl Translation", "", "A", 0, 0, 0))
				out.node("P", _p("Lcl Rotation", "Lcl Rotation", "", "A", 0, 0, 0))
				out.node("P", _p("Lcl Scaling", "Lcl Scaling", "", "A", 1, 1, 1))

			out.node("Properties70", [], props)
			out.node("MultiLayer", [_pi(0)])
			out.node("MultiTake", [_pi(0)])
			# Binary bool, not the ASCII token "T".
			out.node("Shading", [b"C\x01"])
			out.node("Culling", [_ps("CullingOff")])

		out.node("Model", [_pl(mid), _ps(path.stem.encode("ascii") + b"\x00\x01Model"), _ps("Mesh")], model)

	out.node("Objects", [], objects)

	def connections() -> None:
		out.node("C", [_ps("OO"), _pl(mid), _pl(0)])
		out.node("C", [_ps("OO"), _pl(gid), _pl(mid)])

	out.node("Connections", [], connections)
	out.b += b"\x00" * 13
	path.write_bytes(out.b)
	return (cx, cy, cz)


def _obj(path: Path, mesh: Mesh) -> tuple[float, float, float]:
	"""Wavefront OBJ in centimetres, Z up. Slot 0 is Hull, slot 1 is Interior."""
	if not mesh.verts:
		raise RuntimeError(path.name)
	xs = [v[0] for v in mesh.verts]
	ys = [v[1] for v in mesh.verts]
	zs = [v[2] for v in mesh.verts]
	cx = (min(xs) + max(xs)) * 0.5
	cy = (min(ys) + max(ys)) * 0.5
	cz = (min(zs) + max(zs)) * 0.5
	verts = [(v[0] - cx, v[1] - cy, v[2] - cz) for v in mesh.verts]
	lines = ["# SpaceshipCrew centimetres, Z up"]
	for v in verts:
		lines.append(f"v {v[0]:.4f} {v[1]:.4f} {v[2]:.4f}")
	for u, v in mesh.uvs:
		lines.append(f"vt {u:.5f} {v:.5f}")
	for n in mesh.norms:
		lines.append(f"vn {n[0]:.4f} {n[1]:.4f} {n[2]:.4f}")
	for mat, label in ((0, "Hull"), (1, "Interior")):
		faces = [poly for poly in mesh.polys if poly[4] == mat]
		if not faces:
			continue
		lines.append(f"usemtl {label}")
		for a, b, c, d, _mat in faces:
			def corner(index: int) -> str:
				n = index + 1
				return f"{n}/{n}/{n}"
			lines.append(f"f {corner(a)} {corner(b)} {corner(c)} {corner(d)}")
	path.write_bytes(("\n".join(lines) + "\n").encode("utf-8"))
	return (cx, cy, cz)


def _prop(mesh: Mesh, bmin, bmax, mat: int) -> None:
	mats = {k: mat for k in ("+x", "-x", "+y", "-y", "+z", "-z")}
	mesh.box(bmin, bmax, mats)


def build() -> None:
	write_textures()
	MESH_DIR.mkdir(parents=True, exist_ok=True)
	placements: dict[str, list[float]] = {}

	def save(name: str, mesh: Mesh) -> None:
		loc = _obj(MESH_DIR / f"{name}.obj", mesh)
		placements[name] = [round(loc[0], 2), round(loc[1], 2), round(loc[2], 2)]
		print(name, placements[name], "polys", len(mesh.polys))

	def part(name: str, builder) -> None:
		mesh = Mesh()
		builder(mesh)
		save(name, mesh)

	part("SM_V_Floor", lambda m: _add_shell_floor(m, HALF, HALF))
	part("SM_V_Ceil", lambda m: _add_shell_ceil(m, HALF, HALF))
	part("SM_V_Floor2", lambda m: _add_shell_floor(m, PANEL, HALF))
	part("SM_V_Ceil2", lambda m: _add_shell_ceil(m, PANEL, HALF))
	# Authored as the left wall and the back wall. Yaw 180 turns them into right and front.
	part("SM_V_WallLR", lambda m: _add_lr(m, -1.0, HALF, []))
	part("SM_V_WallRight", lambda m: _add_lr(m, 1.0, HALF, []))
	part("SM_V_FrameLR", lambda m: _add_lr(m, -1.0, HALF, [0.0]))
	part("SM_V_WallFB", lambda m: _add_fb(m, -1.0, HALF, HALF, []))
	part("SM_V_WallFront", lambda m: _add_fb(m, 1.0, HALF, HALF, []))
	part("SM_V_FrameFB", lambda m: _add_fb(m, -1.0, HALF, HALF, [0.0]))
	part("SM_V_FrameFront", lambda m: _add_fb(m, 1.0, HALF, HALF, [0.0]))

	# Bridge viewport: a solid pane set into the bow wall, same hull family, dark glass color.
	view = Mesh()
	# Sits inside the bow-wall hole (Y ±150, Z -184..116) and overlaps the frame.
	_prop(view, (784.0, -170.0, -200.0), (798.0, 170.0, 140.0), 0)
	save("SM_V_BridgeViewport", view)

	# Reactor machine, named so the training game mode can find "Reactor_Machine".
	machine = Mesh()
	_prop(machine, (-80.0, -260.0, -184.0), (140.0, -80.0, 40.0), 1)
	save("SM_Reactor_Machine_TV2", machine)

	# Purpose props, interior material.
	props = {
		"SM_V_CargoCrate": ((-180, -180, -184), (20, 20, -40)),
		"SM_V_LabBench": ((-200, -280, -184), (200, -180, -40)),
		"SM_V_CabinBunk": ((-280, -200, -184), (-40, 40, -60)),
		# Floor to just above the oxygen and power screens, so they sit on the face.
		"SM_V_EngConsole": ((200, -280, -184), (500, -160, 8)),
	}
	for name, (a, b) in props.items():
		mesh = Mesh()
		_prop(mesh, a, b, 1)
		save(name, mesh)

	# Exterior pods. Slot 0 is hull. A band uses slot 1, tinted per role in UE.
	pods = {
		"SM_V_Pod": (HALF, HALF, HALF_Z * 0.72),
	}
	for name, (sx, sy, sz) in pods.items():
		mesh = Mesh()
		_prop(mesh, (-sx + 30, -sy + 30, -sz), (sx - 30, sy - 30, sz - 20), 0)
		save(name, mesh)
	band = Mesh()
	_prop(band, (-HALF + 40, -HALF + 40, -20), (HALF - 40, HALF - 40, 24), 1)
	save("SM_V_PodBand", band)

	(MESH_DIR / "placements.json").write_text(json.dumps(placements, indent=2), encoding="utf-8")
	print("placements", len(placements))


if __name__ == "__main__":
	build()
