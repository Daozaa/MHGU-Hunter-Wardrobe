"""Build Windows x64 and, with --ndk, Android ARM64 from the same sources."""
import argparse
from pathlib import Path
import shutil

from build_targets import build_runtime

src = Path(__file__).resolve().parent
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--zig", default="zig")
parser.add_argument("--ndk", type=Path, help="Optional Android NDK root directory (r28 or later)")
parser.add_argument("--out", type=Path, default=src / "out")
args = parser.parse_args()
out = args.out.resolve() / "runtime_mods"
mod = out / "hunter-wardrobe"
build_runtime(src, mod, "hunter_wardrobe", args.zig, args.ndk, ["-lgdi32", "-luser32"])
shutil.copy2(src / "settings_groups.ini", mod)
(mod / "mods").mkdir(exist_ok=True)
(out / "enabled.txt").write_text("hunter-wardrobe\n", encoding="ascii")
print(mod)
