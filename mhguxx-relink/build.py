"""Build a standalone Windows x64 Runtime Mod with Zig 0.15.2."""
import argparse,shutil,subprocess
from pathlib import Path
src=Path(__file__).resolve().parent
p=argparse.ArgumentParser()
p.add_argument("--zig",default="zig")
p.add_argument("--out",type=Path,default=src/"out")
args=p.parse_args()
out=args.out.resolve()/"runtime_mods"
mod=out/"hunter-wardrobe"
mod.mkdir(parents=True,exist_ok=True)
subprocess.run([args.zig,"cc","-target","x86_64-windows-gnu","-std=gnu11","-O2","-fno-strict-aliasing","-Wall","-Werror=implicit-function-declaration","-shared","-s",str(src/"hunter_wardrobe.c"),"-lgdi32","-luser32","-o",str(mod/"hunter_wardrobe.dll")],check=True)
shutil.copyfile(src/"mod.ini",mod/"mod.ini")
(mod/"hunter_wardrobe.lib").unlink(missing_ok=True)
(mod/"mods").mkdir(exist_ok=True)
(out/"enabled.txt").write_text("hunter-wardrobe\n",encoding="ascii")
print(mod)

