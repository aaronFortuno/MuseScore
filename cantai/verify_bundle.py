"""Check the exact Windows ZIP offered for download, without a Cantai account."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile

from package import NAME, SCORE


def verify(directory):
    bundle = directory / (NAME + ".zip")
    with tempfile.TemporaryDirectory(prefix="cm-", dir=directory) as tmp:
        root = Path(tmp)
        with zipfile.ZipFile(bundle) as archive:
            for name in archive.namelist():
                if not name.startswith(NAME + "/") or not (root / name).resolve().is_relative_to(root / NAME):
                    raise ValueError(f"Invalid archive entry {name}")
            archive.extractall(root)
        app = root / NAME
        for file in ("Obre-Cantai.cmd", "LLEGEIX-ME.md", "LICENSE.txt", SCORE + ".mscz"):
            if not (app / file).is_file():
                raise ValueError(f"Missing file {file}")
        out = root / "score.musicxml"
        jobs = root / "jobs.json"
        jobs.write_text(json.dumps([{"in": str(app / (SCORE + ".mscz")), "out": [str(out)]}]), encoding="utf-8")
        env = dict(os.environ, CM_CANTAI_MANUAL="1", APPDATA=str(root / "roaming"),
                   LOCALAPPDATA=str(root / "local"))
        for key in ("QT_PLUGIN_PATH", "QML2_IMPORT_PATH", "QML_IMPORT_PATH", "QT_QPA_PLATFORM_PLUGIN_PATH"):
            env.pop(key, None)
        env["PATH"] = os.pathsep.join(str(Path(os.environ["SystemRoot"]) / part) for part in ("System32", ""))
        subprocess.run([str(app / "bin/MuseScoreStudio5.exe"), "--user-data-dir", str(root / "profile"),
                        "--audio-output-disabled", "true", "-j", str(jobs)], cwd=app / "bin",
                       env=env, check=True, timeout=180, creationflags=subprocess.CREATE_NO_WINDOW)
        doc = ET.parse(out)
        lyrics = [e.text for e in doc.findall("part/measure[5]/note/lyric/text")]
        if len(doc.findall("part/measure")) != 8 or lyrics != ["Can", "ta", "Vo", "la"]:
            raise ValueError(f"Unexpected score export, bar 5 lyrics {lyrics}")
    digest = hashlib.sha256(bundle.read_bytes()).hexdigest()
    print(bundle.name, digest)
    if os.getenv("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a", encoding="utf-8") as outputs:
            print(f"zip={bundle.as_posix()}\nfilename={bundle.name}\nsha256={digest}", file=outputs)


if __name__ == "__main__":
    verify(Path(sys.argv[1]).resolve())
