# Full RepairTorch polish pipeline (use anim → BP wiring).
# UnrealEditor-Cmd -ExecutePythonScript=H:/Projects/SpaceshipCrew/Content/Python/author_repair_torch_polish.py

from __future__ import annotations

import unreal


def main() -> None:
    unreal.log("[RepairTorchPolish] start")
    # Import sibling scripts by path (Content/Python may not be on sys.path as package).
    import importlib.util
    from pathlib import Path

    root = Path(unreal.Paths.project_content_dir()) / "Python"

    def run(name: str) -> None:
        path = root / name
        unreal.log(f"[RepairTorchPolish] run {path}")
        spec = importlib.util.spec_from_file_location(name.replace(".py", ""), str(path))
        mod = importlib.util.module_from_spec(spec)
        assert spec.loader is not None
        spec.loader.exec_module(mod)
        mod.main()

    run("author_repair_torch_use.py")
    run("author_repair_torch.py")
    unreal.log("[RepairTorchPolish] done")


if __name__ == "__main__":
    main()
