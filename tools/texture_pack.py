"""Optimize the disposable, validated asset tree created by tools/stage.zig."""
from pathlib import Path
import argparse
import io
import sys
import zlib
from PIL import Image


def materials(path, target, cache, cook_glb):
    # Exporters and the character editor still need the original humanoid GLB.
    if path.name == "humanoid.glb":
        return 0
    source = path.read_bytes()
    detailed = "characters" in path.parts or any(k in path.stem for k in ("vehicle", "rider", "bike"))
    result, changed = cook_glb(source, target, cache, detailed)
    if not changed or len(zlib.compress(result, 5)) >= len(zlib.compress(source, 5)):
        return 0
    index = path.with_suffix(".glb.parts")
    if index.is_file():
        version, size, rest = index.read_bytes().split(b" ", 2)
        if version != b"lc-parts-1" or int(size) != len(source):
            raise ValueError(f"Invalid part index for {path}")
        index.write_bytes(b"lc-parts-1 %d " % len(result) + rest)
    path.write_bytes(result)
    return len(changed)


def tutorial(sheet):
    # Runtime rendering references only the combined sheet. Keep the exact
    # pre-resize dimensions used by the layout code, including optional slots.
    originals = sorted((sheet.parent / "images").glob("*.png"))
    records = []
    for p in originals:
        with Image.open(p) as src:
            w, h = src.size
        if not (0 < w <= 4096 and 0 < h <= 4096 and len(p.stem) < 32
                and p.stem.isascii() and not any(c.isspace() for c in p.stem)):
            raise ValueError(f"Invalid guide image {p}")
        records.append(f"{p.stem} {w} {h}\n")
    with Image.open(sheet) as atlas:
        # Keep the cell origins and one transparent edge for clamped sampling.
        bounds = atlas.getbbox()
        if bounds:
            width = min(atlas.width, ((bounds[2] + 511) // 512) * 512 + 1)
            height = min(atlas.height, bounds[3] + 1)
            atlas = atlas.crop((0, 0, width, height))
        buf = io.BytesIO()
        atlas.save(buf, "PNG", compress_level=6)
    if len(buf.getvalue()) < sheet.stat().st_size:
        sheet.write_bytes(buf.getvalue())
    if records:
        sheet.with_suffix(".sizes").write_text("lc-images-1\n" + "".join(records), encoding="ascii")
        for p in originals:
            p.unlink()
    return len(records)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("profile", choices=("astc", "bc7"))
    p.add_argument("sdk_tools", type=Path)
    p.add_argument("staged", type=Path)
    p.add_argument("cache", type=Path)
    args = p.parse_args()
    root = args.staged.resolve()
    if not (root / "assets").is_dir() or (root / "games").exists() or (root / ".git").exists():
        p.error("Expected the temporary prepare-assets tree")
    sys.path.insert(0, str(args.sdk_tools.resolve()))
    from fieldwork_textures import cook_glb
    converted = sum(materials(f, args.profile, args.cache, cook_glb)
                    for f in sorted(root.rglob("*.glb")))
    compacted = sum(tutorial(f) for f in sorted(root.glob("bundled/*/assets/tutorial.png")))
    print(f"Prepared {converted} GPU mip chains and replaced {compacted} redundant guide images")


if __name__ == "__main__":
    main()
