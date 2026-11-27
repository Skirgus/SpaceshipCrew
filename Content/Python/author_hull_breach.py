# BP_HullBreach: damaged panel, severity material, air-leak Niagara.
# Also marks BP_RepairTorch as a held repair tool.
# UnrealEditor-Cmd -ExecutePythonScript=H:/Projects/SpaceshipCrew/Content/Python/author_hull_breach.py

from __future__ import annotations

import math
import os
import struct
import zlib

import unreal

BP_DIR = "/Game/Blueprints/Damage"
BP_NAME = "BP_HullBreach"
BP_PATH = f"{BP_DIR}/{BP_NAME}"
MAT_DIR = "/Game/Materials/Damage"
MAT_PATH = f"{MAT_DIR}/M_HullBreach"
STREAK_PATH = f"{MAT_DIR}/M_AirflowStreak"
PLANE_PATH = "/Engine/BasicShapes/Plane"
TORCH_PATH = "/Game/Blueprints/Items/BP_RepairTorch"


def log(msg: str) -> None:
    unreal.log(f"[HullBreach] {msg}")


def _expr(mat, cls, x, y):
    return unreal.MaterialEditingLibrary.create_material_expression(mat, cls, x, y)


def _const(mat, value, x, y):
    node = _expr(mat, unreal.MaterialExpressionConstant, x, y)
    node.set_editor_property("r", float(value))
    return node


def _const3(mat, color, x, y):
    node = _expr(mat, unreal.MaterialExpressionConstant3Vector, x, y)
    node.set_editor_property("constant", color)
    return node


def _load_or_create_material(path: str, name: str):
    unreal.EditorAssetLibrary.make_directory(MAT_DIR)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.EditorAssetLibrary.load_asset(path)
        unreal.MaterialEditingLibrary.delete_all_material_expressions(mat)
        return mat
    factory = unreal.MaterialFactoryNew()
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, MAT_DIR, unreal.Material, factory)


HOLE_PNG = unreal.Paths.project_content_dir() + "Materials/Damage/T_HullBreach.png"
HOLE_TEX = f"{MAT_DIR}/T_HullBreach"


def _png_chunk(tag: bytes, data: bytes) -> bytes:
    crc = zlib.crc32(tag + data) & 0xFFFFFFFF
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)


def _write_png(path: str, width: int, height: int, rgba: bytes) -> None:
    rows = []
    stride = width * 4
    for y in range(height):
        rows.append(b"\x00" + rgba[y * stride:(y + 1) * stride])
    ihdr = struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + _png_chunk(b"IHDR", ihdr)
        + _png_chunk(b"IDAT", zlib.compress(b"".join(rows), 9))
        + _png_chunk(b"IEND", b"")
    )
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as handle:
        handle.write(png)


def _paint_hole_texture(size: int = 512) -> bytes:
    """Рваный тёмный проём и металлический кант. Углы прозрачные."""
    buf = bytearray(size * size * 4)
    center = (size - 1) * 0.5
    for y in range(size):
        for x in range(size):
            dx = (x - center) / center
            dy = (y - center) / center
            radius = math.hypot(dx, dy)
            angle = math.atan2(dy, dx)
            void_r = (
                0.40
                + 0.055 * math.sin(6.0 * angle + 1.1)
                + 0.028 * math.sin(13.0 * angle)
                + 0.012 * math.sin(21.0 * angle + 0.4)
            )
            edge = void_r + 0.16 + 0.028 * math.sin(4.0 * angle + 2.0) + 0.012 * math.sin(9.0 * angle)
            grain = 0.5 + 0.5 * math.sin(x * 0.41) * math.sin(y * 0.27 + x * 0.05)
            alpha = 0
            red = green = blue = 0
            if radius < edge + 0.025:
                if radius < void_r:
                    shade = radius / max(void_r, 0.001)
                    red = int(4 + 10 * shade)
                    green = int(6 + 12 * shade)
                    blue = int(10 + 16 * shade)
                    alpha = 255
                else:
                    band = (radius - void_r) / max(edge - void_r, 0.001)
                    metal = int(28 + 55 * (1.0 - band) + 18 * grain)
                    red = metal
                    green = metal + 6
                    blue = metal + 14
                    if math.sin(angle * 3.0 + radius * 18.0) > 0.82:
                        red //= 2
                        green //= 2
                        blue //= 2
                    lip = abs(radius - void_r)
                    if lip < 0.02:
                        red = min(255, red + 18)
                        green = min(255, green + 22)
                        blue = min(255, blue + 26)
                    alpha = 255 if radius < edge else int(255 * max(0.0, 1.0 - (radius - edge) / 0.025))
            index = (y * size + x) * 4
            buf[index:index + 4] = bytes((red, green, blue, alpha))
    return bytes(buf)


def _import_hole_texture():
    _write_png(HOLE_PNG, 512, 512, _paint_hole_texture())
    task = unreal.AssetImportTask()
    task.filename = HOLE_PNG
    task.destination_path = MAT_DIR
    task.destination_name = "T_HullBreach"
    task.replace_existing = True
    task.automated = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    tex = unreal.EditorAssetLibrary.load_asset(HOLE_TEX)
    if tex:
        tex.set_editor_property("srgb", True)
        tex.set_editor_property("compression_no_alpha", False)
        unreal.EditorAssetLibrary.save_loaded_asset(tex)
    log(f"hole texture {tex}")
    return tex


def ensure_material():
    tex = _import_hole_texture()
    mat = _load_or_create_material(MAT_PATH, "M_HullBreach")
    if not mat or not tex:
        log("failed to create hole material")
        return None

    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    try:
        mat.set_editor_property("opacity_mask_clip_value", 0.4)
    except Exception:
        pass

    sample = _expr(mat, unreal.MaterialExpressionTextureSample, -300, 0)
    sample.set_editor_property("texture", tex)
    unreal.MaterialEditingLibrary.connect_material_property(sample, "RGB", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    unreal.MaterialEditingLibrary.connect_material_property(sample, "A", unreal.MaterialProperty.MP_OPACITY_MASK)
    compiled = unreal.MaterialEditingLibrary.recompile_material(mat)
    count = unreal.MaterialEditingLibrary.get_num_material_expressions(mat)
    log(f"hole material compiled={compiled} expressions={count}")
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log(f"hole material {MAT_PATH}")
    return mat


def ensure_streak_material():
    mat = _load_or_create_material(STREAK_PATH, "M_AirflowStreak")
    if not mat:
        log("failed to create streak material")
        return None

    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)

    color = _const3(mat, unreal.LinearColor(0.55, 0.72, 0.82, 1.0), -200, 0)
    unreal.MaterialEditingLibrary.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    opacity = _const(mat, 0.55, -200, 160)
    unreal.MaterialEditingLibrary.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)

    unreal.MaterialEditingLibrary.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log(f"streak material {STREAK_PATH}")
    return mat


def set_torch_held_repair() -> None:
    if not unreal.EditorAssetLibrary.does_asset_exist(TORCH_PATH):
        log("repair torch blueprint missing")
        return

    blueprint = unreal.EditorAssetLibrary.load_asset(TORCH_PATH)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    generated = unreal.load_object(None, f"{TORCH_PATH}.BP_RepairTorch_C")
    if not generated:
        log("repair torch generated class missing")
        return

    cdo = unreal.get_default_object(generated)
    cdo.set_editor_property("primary_use_is_held", True)
    cdo.set_editor_property("repairs_module_damage", True)
    cdo.set_editor_property("repair_trace_distance", 200.0)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    unreal.EditorAssetLibrary.save_loaded_asset(blueprint)
    log("BP_RepairTorch held repair enabled")


def main() -> None:
    log("start")
    parent = unreal.load_class(None, "/Script/SpaceshipCrew.ModuleDamage")
    if not parent:
        log("AModuleDamage missing. Compile C++ first.")
        return

    material = ensure_material()
    ensure_streak_material()
    mesh = unreal.EditorAssetLibrary.load_asset(PLANE_PATH)

    if not unreal.EditorAssetLibrary.does_asset_exist(BP_PATH):
        unreal.EditorAssetLibrary.make_directory(BP_DIR)
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", parent)
        blueprint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            BP_NAME, BP_DIR, unreal.Blueprint, factory
        )
    else:
        blueprint = unreal.EditorAssetLibrary.load_asset(BP_PATH)

    if not blueprint:
        log("failed to create blueprint")
        return

    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    generated = unreal.load_object(None, f"{BP_PATH}.{BP_NAME}_C")
    if not generated:
        log("generated class missing")
        return

    cdo = unreal.get_default_object(generated)
    cdo.set_editor_property("severity", 5)
    breach = cdo.get_editor_property("breach_mesh")
    if breach and mesh:
        breach.set_static_mesh(mesh)
        if material:
            breach.set_material(0, material)
        log(f"mesh → {breach.get_editor_property('static_mesh')}")

    leak = cdo.get_editor_property("leak_vfx")
    if leak:
        leak.set_asset(None)
        log("cleared fountain niagara")

    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(blueprint)
    log(f"done → {BP_PATH} saved={saved}")
    set_torch_held_repair()


if __name__ == "__main__":
    main()
