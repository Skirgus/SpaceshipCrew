"""Hatch texture for a sliding door leaf. Symmetric, so a mirrored right leaf matches."""

from pathlib import Path

import numpy as np
from PIL import Image, ImageFilter

OUT = Path(r"H:\Projects\SpaceshipCrew\Content\Meshes\Doors\Textures\Source")
OUT.mkdir(parents=True, exist_ok=True)

W, H = 1024, 2048

STEEL = np.array([46, 58, 70], np.float32)
PLATE = np.array([72, 88, 104], np.float32)
FRAME = np.array([132, 146, 158], np.float32)
SHADOW = np.array([22, 28, 34], np.float32)
YELLOW = np.array([214, 154, 18], np.float32)
BLACK = np.array([18, 20, 22], np.float32)
CYAN = np.array([30, 220, 255], np.float32)


def save(arr, name, mode):
	img = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), mode=mode)
	path = OUT / name
	img.save(path, compress_level=3)
	print("saved", path, img.size)


def rect(mask_y0, mask_y1, mask_x0, mask_x1):
	return slice(mask_y0, mask_y1), slice(mask_x0, mask_x1)


albedo = np.zeros((H, W, 3), np.float32)
albedo[:] = STEEL
height = np.full((H, W), 130, np.float32)
emit = np.zeros((H, W, 3), np.float32)
rough = np.full((H, W), 150, np.float32)
metal = np.full((H, W), 170, np.float32)
ao = np.full((H, W), 230, np.float32)


def paint(y0, y1, x0, x1, color, h=None, r=None, m=None, a=None, e=None):
	ys, xs = rect(y0, y1, x0, x1)
	albedo[ys, xs] = color
	if h is not None:
		height[ys, xs] = h
	if r is not None:
		rough[ys, xs] = r
	if m is not None:
		metal[ys, xs] = m
	if a is not None:
		ao[ys, xs] = a
	if e is not None:
		emit[ys, xs] = e


# Hazard bands, top and bottom. Reads as a hatch even when the leaf is small.
for index, y in enumerate(range(0, 120, 24)):
	color = YELLOW if index % 2 == 0 else BLACK
	paint(y, y + 24, 0, W, color, h=155, r=90, m=40, a=210)
	paint(H - (y + 24), H - y, 0, W, color, h=155, r=90, m=40, a=210)

# Outer stile and caps.
paint(120, H - 120, 0, 118, FRAME, h=210, r=70, m=210)
paint(120, H - 120, W - 118, W, FRAME, h=210, r=70, m=210)
paint(120, 210, 118, W - 118, FRAME, h=200, r=70, m=200)
paint(H - 210, H - 120, 118, W - 118, FRAME, h=200, r=70, m=200)

# Recessed bay behind the plates.
paint(210, H - 210, 118, W - 118, SHADOW, h=70, r=170, m=80, a=140)

def plate(y0, y1):
	paint(y0, y1, 156, W - 156, PLATE, h=165, r=120, m=160, a=220)
	# Inner bevel.
	paint(y0 + 18, y0 + 28, 174, W - 174, FRAME, h=190, r=80, m=190)
	paint(y1 - 28, y1 - 18, 174, W - 174, SHADOW, h=110, r=140, m=120, a=170)
	# Cyan slit along the inner edge of each plate.
	slit_y0 = y1 - 46 if y0 < H // 2 else y0 + 28
	paint(slit_y0, slit_y0 + 16, 210, W - 210, CYAN, h=90, r=40, m=40, e=CYAN)


plate(250, 900)
plate(H - 900, H - 250)

# Center lock rail.
paint(900, H - 900, 140, W - 140, np.array([58, 70, 82], np.float32), h=185, r=85, m=200, a=210)
paint(968, H - 968, 470, W - 470, FRAME, h=230, r=60, m=220)
# Diamond in the middle of the rail.
cy, cx = H // 2, W // 2
yy, xx = np.mgrid[0:H, 0:W]
diamond = np.abs(yy - cy) * 0.72 + np.abs(xx - cx) < 78
albedo[diamond] = FRAME
height[diamond] = 240
rough[diamond] = 55
metal[diamond] = 230
inner = np.abs(yy - cy) * 0.72 + np.abs(xx - cx) < 36
albedo[inner] = np.array([28, 160, 190], np.float32)
emit[inner] = CYAN
height[inner] = 200

# Chevrons on the lock rail, pointing at the center. Symmetric, so X-mirror is identical.
def chevron(direction):
	for step in range(3):
		x_mid = cx + direction * (150 + step * 70)
		arm = np.abs(yy - cy) < 8 + np.abs(xx - x_mid) * 0.0
		band = (np.abs(xx - x_mid) < 18) & (np.abs(yy - cy) < 52)
		# Two diagonal strokes.
		stroke = (np.abs((yy - cy) - direction * (xx - x_mid) * 0.55) < 7) & (np.abs(xx - x_mid) < 46) & (np.abs(yy - cy) < 36)
		stroke2 = (np.abs((yy - cy) + direction * (xx - x_mid) * 0.55) < 7) & (np.abs(xx - x_mid) < 46) & (np.abs(yy - cy) < 36)
		mask = stroke | stroke2
		albedo[mask] = YELLOW
		height[mask] = 225
		rough[mask] = 80
		metal[mask] = 80
		_ = arm, band


chevron(1)
chevron(-1)

# Bolts down each stile.
for y in range(180, H - 160, 150):
	for x in (58, W - 58):
		bolt = (yy - y) ** 2 + (xx - x) ** 2 <= 16 ** 2
		albedo[bolt] = np.array([168, 178, 186], np.float32)
		height[bolt] = 245
		rough[bolt] = 50
		metal[bolt] = 230
		cap = (yy - y) ** 2 + (xx - x) ** 2 <= 7 ** 2
		albedo[cap] = np.array([90, 98, 106], np.float32)
		height[cap] = 220

# Fine grain so the metal is not a flat fill.
rng = np.random.default_rng(11)
grain = rng.random((H // 4, W // 4))
grain = np.array(Image.fromarray((grain * 255).astype(np.uint8), mode="L").resize((W, H), Image.BICUBIC), np.float32)
grain = (grain - 128.0) / 255.0
albedo += grain[..., None] * 14
albedo = np.clip(albedo, 0, 255)

# Groove darkening already in the recess. Soften the height for a normal map.
height_img = Image.fromarray(np.clip(height, 0, 255).astype(np.uint8), mode="L")
height_img = height_img.filter(ImageFilter.GaussianBlur(radius=1.2))
h = np.asarray(height_img, dtype=np.float32) / 255.0
dx = np.roll(h, -1, axis=1) - np.roll(h, 1, axis=1)
dy = np.roll(h, -1, axis=0) - np.roll(h, 1, axis=0)
nx = -dx * 3.2
ny = -dy * 3.2
nz = np.ones_like(h)
length = np.sqrt(nx * nx + ny * ny + nz * nz)
normal = np.stack([(nx / length + 1) * 0.5, (ny / length + 1) * 0.5, (nz / length + 1) * 0.5], axis=-1)

orm = np.stack([ao, rough, metal], axis=-1)

save(albedo, "T_DoorLeaf_D.png", "RGB")
save(normal * 255.0, "T_DoorLeaf_N.png", "RGB")
save(orm, "T_DoorLeaf_ORM.png", "RGB")
save(emit, "T_DoorLeaf_E.png", "RGB")
print("ALL DONE")
