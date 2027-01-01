"""Build the Windows plugin, run portable checks and validate the x64 package."""
import os
from pathlib import Path
import shutil
import subprocess
import sys
import zipfile

import pefile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
BUILD = ROOT / "build"
AUDIO = ROOT / "clip_pencil_sound"
WAVES = [AUDIO / "pencil_loop.wav", *sorted((AUDIO / "sound_candidates").glob("*.wav"))]
ZIG = os.environ.get("ZIG") or shutil.which("zig")
if not ZIG:
    import ziglang
    ZIG = str(Path(ziglang.__file__).parent / ("zig.exe" if os.name == "nt" else "zig"))
FLAGS = ["-std=c11", "-Wall", "-Wextra", "-Werror"]
WIN = [ZIG, "cc", "-target", "x86_64-windows-gnu", "-Os", *FLAGS]


def run(*args):
    subprocess.run(args, check=True, cwd=HERE, stdin=subprocess.DEVNULL)


def build():
    run(ZIG, "rc", "/fo", "../build/sound.res", "sound.rc")
    run(*WIN, "-shared", "paint.c", "stroke.c", "audio.c", "sound.c", "../build/sound.res",
        "-ldsound", "-luser32", "-lcomdlg32", "-o", "../build/StrokeSound.cpm")
    plugin = BUILD / "StrokeSound.cpm"
    with pefile.PE(str(plugin)) as binary:
        assert binary.FILE_HEADER.Machine == 0x8664 and binary.is_dll()
        assert [s.name for s in binary.DIRECTORY_ENTRY_EXPORT.symbols] == [b"TriglavPluginCall"]
        assert {5, 10} <= {e.id for e in binary.DIRECTORY_ENTRY_RESOURCE.entries}
        assert WAVES[0].read_bytes() in plugin.read_bytes()
        print("PASS x64 DLL, entry point, settings dialog and embedded pencil")
    return plugin


def main():
    BUILD.mkdir(exist_ok=True)
    test = BUILD / ("test_stroke.exe" if os.name == "nt" else "test_stroke")
    compiler = [ZIG, "cc"] if os.name == "nt" else [os.environ.get("CC", "cc")]
    run(*compiler, *FLAGS, "stroke.c", "test_stroke.c", "-o", test)
    run(test, *WAVES)
    run(sys.executable, AUDIO / "test_logic.py")
    run(sys.executable, AUDIO / "sound_candidates/test_candidates.py")
    plugin = build()
    run(*WIN, "host_test.c", "audio.c", "stroke.c", "-ldsound", "-luser32", "-lgdi32", "-o", "../build/host_test.exe")
    if os.name == "nt" or os.environ.get("WINE"):
        runner = [] if os.name == "nt" else [os.environ["WINE"]]
        # Windows resolves the executable before applying the child's cwd.
        host = (BUILD / "host_test.exe").resolve() if os.name == "nt" else "host_test.exe"
        for args in (["audio"], []):
            subprocess.run([*runner, host, *args], cwd=BUILD, check=True, timeout=120)
    else:
        print("SKIPPED Windows test host (run build/host_test.exe from build)")
    archive = BUILD / "StrokeSound-Windows-x64.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
        for source in [plugin, ROOT / "README.md", HERE / "CSPBridge-LICENSE.txt"]:
            z.write(source, source.name)
        for source in WAVES:
            z.write(source, "Sounds/" + source.name)
    with zipfile.ZipFile(archive) as z:
        assert z.testzip() is None and z.read(plugin.name) == plugin.read_bytes()
    print("PASS", archive)


if __name__ == "__main__":
    main()
