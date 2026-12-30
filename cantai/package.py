"""Make a personal Windows test bundle from a MuseScore installation."""
import hashlib
import io
import re
from pathlib import Path
import sys
import zipfile

HERE = Path(__file__).resolve().parent
HEADER = HERE.parent / "src/appshell/widgets/splashscreen/studiopersonalversion.h"
VERSION = re.search(r'^#define STUDIO_PERSONAL_VERSION "(\d+\.\d+\.\d+)"$', HEADER.read_text("utf-8"), re.M)[1]
NAME = f"MuseScore-Studio-Personal-{VERSION}-Windows-x64"
SCORE = "T12-L-01-independent"
FOLDERS = {"bin", "extensions", "licenses", "locale", "plugins", "sound",
           "styles", "tables", "templates", "wallpapers", "workspaces"}
EXES = {"bin/MuseScoreStudio5.exe", "bin/museupdater.exe"}


def package(install):
    required = ("bin/MuseScoreStudio5.exe", "bin/Qt6Core.dll", "bin/platforms/qwindows.dll",
                "bin/Qt6Quick.dll", "bin/qml/QtQuick/qmldir", "templates/categories.json")
    for path in required:
        if not (install / path).is_file():
            raise SystemExit("Missing runtime file: " + path)
    output = install.parent / (NAME + ".zip")
    temp = output.with_suffix(".zip.tmp")
    launcher = (HERE / "Crea-drecera.cmd").read_text(encoding="utf-8").replace("\n", "\r\n")
    sample = io.BytesIO()
    with zipfile.ZipFile(sample, "w", zipfile.ZIP_DEFLATED) as score:
        for path in ("META-INF/container.xml", SCORE + ".mscx", "audiosettings.json"):
            score.write(HERE / "sample" / path, path)
    with zipfile.ZipFile(temp, "w", zipfile.ZIP_DEFLATED, compresslevel=5) as archive:
        for folder in sorted(FOLDERS):
            for file in sorted((install / folder).rglob("*")):
                if not file.is_file():
                    continue
                path = file.relative_to(install).as_posix()
                if not file.resolve().is_relative_to(install) or file.is_symlink():
                    raise SystemExit("Unexpected link: " + path)
                if file.suffix.lower() == ".exe" and path not in EXES:
                    continue
                if file.suffix.lower() in {".wav", ".mscz", ".bak", ".pdb", ".ini", ".log", ".tmp"}:
                    raise SystemExit("Unexpected file in installation: " + path)
                archive.write(file, NAME + "/" + path)
        archive.writestr(NAME + "/Crea-drecera.cmd", launcher.encode())
        archive.write(HERE.parent / "src/engraving/tests/barline_data/barline-span-style.mscx", NAME + "/Barlines.mscx")
        archive.writestr(NAME + "/" + SCORE + ".mscz", sample.getvalue())
        archive.write(HERE / "README.md", NAME + "/LLEGEIX-ME.md")
        archive.write(HERE.parent / "LICENSE.txt", NAME + "/LICENSE.txt")
    with zipfile.ZipFile(temp) as archive:
        bad = archive.testzip()
        if bad:
            raise SystemExit("ZIP verification failed: " + bad)
    temp.replace(output)
    print(output)
    print(output.stat().st_size, hashlib.sha256(output.read_bytes()).hexdigest())


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Usage: python cantai/package.py <install>")
    package(Path(sys.argv[1]).resolve())
