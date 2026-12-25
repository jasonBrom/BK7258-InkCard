"""Build an installable Home Assistant ZIP from a fixed list of public files."""

import argparse
import json
from pathlib import Path
import re
from zipfile import ZIP_STORED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
COMPONENT = ROOT / "custom_components" / "inkcard"
FILES = (
    "__init__.py",
    "binary_sensor.py",
    "config_flow.py",
    "const.py",
    "coordinator.py",
    "entity.py",
    "manifest.json",
    "protocol.py",
    "sensor.py",
    "strings.json",
    "translations/en.json",
    "translations/zh-Hans.json",
    "wifi.py",
)


def build(target: Path) -> str:
    manifest = json.loads((COMPONENT / "manifest.json").read_text("utf-8"))
    version = manifest["version"]
    if manifest["domain"] != "inkcard" or not re.fullmatch(r"\d+\.\d+\.\d+", version):
        raise ValueError("Invalid InkCard manifest or version")
    if target.suffix.lower() != ".zip" or target.is_symlink():
        raise ValueError("Provide the path of an output .zip file")
    contents = {}
    for name in (*FILES, "LICENSE"):
        src = ROOT / "LICENSE" if name == "LICENSE" else COMPONENT / name
        if src.is_symlink() or src.resolve() != src.absolute():
            raise ValueError(f"Expected a regular source file: {name}")
        text = src.read_text(encoding="utf-8")
        if name.endswith(".json"):
            json.loads(text)
        if name.endswith(".py"):
            compile(text, name, "exec")
        contents[f"custom_components/inkcard/{name}"] = text.encode()
    target.parent.mkdir(parents=True, exist_ok=True)
    # Avoid timestamps, platform-specific separators and zlib version changes.
    with ZipFile(target, "w") as dst:
        for name, data in contents.items():
            item = ZipInfo(name, (2026, 1, 1, 0, 0, 0))
            item.create_system = 3
            item.external_attr = 0o100644 << 16
            dst.writestr(item, data, compress_type=ZIP_STORED)
    with ZipFile(target) as result:
        if result.testzip() or result.namelist() != list(contents):
            raise ValueError("Invalid component package")
        if any(result.read(key) != val for key, val in contents.items()):
            raise ValueError("Incorrect file contents")
    return version


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    print("InkCard", build(args.output), args.output.name)
