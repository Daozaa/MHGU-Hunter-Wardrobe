"""Package only the public files. Exclude local configuration, enabled lists and QA assets."""
from pathlib import Path
from zipfile import ZipFile,ZIP_DEFLATED
import argparse,hashlib
src=Path(__file__).resolve().parent
p=argparse.ArgumentParser()
p.add_argument("--build",type=Path,default=src/"out")
p.add_argument("--dist",type=Path,default=src/"dist")
args=p.parse_args()
args.dist.mkdir(parents=True,exist_ok=True)
release="MHGUXX_Hunter_Wardrobe_v3.0.0-beta.6_Relink_Win64"
plugin=Path("runtime_mods/hunter-wardrobe")
common=['README.md','LICENSE','Install.ps1','Install.cmd','API-LICENSE.txt']
dll=args.build/plugin/'hunter_wardrobe.dll'
assert dll.read_bytes()[:2]==b'MZ'
assert (args.build/plugin/'mod.ini').read_bytes()==(src/'mod.ini').read_bytes()
for suffix in ['', '_source']:
    path=args.dist/(release+suffix+'.zip')
    with ZipFile(path,'w',ZIP_DEFLATED,compresslevel=9) as z:
        for f in common:z.write(src/f,f)
        if suffix:
            for f in ['build.py','package.py','mod.ini','hunter_wardrobe.c','host/LICENSE','sdk/README.md','sdk/observer.c','sdk/mod.ini']:
                z.write(src/f,f)
            for pat in ['*.inc','*.h','host/*.h']:
                for f in sorted(src.glob(pat)):z.write(f,f.relative_to(src))
        else:
            z.write(src/'host/LICENSE','licenses/Relink-MulanPSL-2.0.txt')
            z.writestr(str(plugin.as_posix())+"/mods/","")
            for f in ['mod.ini' ,'hunter_wardrobe.dll']:z.write(args.build/plugin/f,plugin/f)
    with ZipFile(path) as z:
        assert z.testzip() is None
        assert len(z.namelist())==len(set(z.namelist()))
        assert not any('/data/' in f or f.endswith(('.nro','enabled.txt')) for f in z.namelist())
    print(path,path.stat().st_size,hashlib.sha256(path.read_bytes()).hexdigest())

