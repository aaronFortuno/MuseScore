"""Check the exact Windows ZIP offered for download, without a Cantai account."""
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET
import zipfile

from package import NAME, SCORE, VERSION


def check_translations(app):
    repo = Path(__file__).resolve().parents[1]
    playback = repo / "src/playback/qml/MuseScore/Playback"
    calls = re.compile(r'(?:qsTranslate|QCoreApplication::translate)\("cantai", ("(?:\\.|[^"\\])*")')
    sources = set()
    for name in ("NotationRegionsBeingProcessedView.qml", "notationregionsbeingprocessedmodel.cpp",
                 "cantaiplayback.h", "cantaistorage.h", "cantaiindex.h", "../../../cantaiprocessing.h"):
        sources.update(json.loads(s) for s in calls.findall((playback / name).read_text(encoding="utf-8")))
    barline_panel = repo / "src/propertiespanel/qml/MuseScore/PropertiesPanel/notation/barlines/BarlineSettings.qml"
    sources.update(json.loads(s) for s in calls.findall(barline_panel.read_text(encoding="utf-8")))
    if not sources:
        raise ValueError("Missing Cantai translation sources")

    for lang in ("ca", "es", "fr"):
        basename = "cantai_" + lang
        if not (app / "locale" / (basename + ".qm")).stat().st_size:
            raise ValueError(f"Empty catalog {basename}")
        doc = ET.parse(repo / "share/locale" / (basename + ".ts"))
        found = set()
        for message in doc.findall("context[name='cantai']/message"):
            source = message.findtext("source")
            value = message.findtext("translation")
            if not value or message.find("translation").get("type") or source in found:
                raise ValueError(f"Invalid translation in {basename}: {source}")
            if sorted(re.findall(r"%\d+", value)) != sorted(re.findall(r"%\d+", source)):
                raise ValueError(f"Placeholders do not match in {basename}: {source}")
            found.add(source)
        if found != sources:
            raise ValueError(f"Translation mismatch in {basename}: {found ^ sources}")
    print(f"Checked {len(sources)} messages in each Cantai catalog")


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
        if ("Studio Personal " + VERSION).encode("utf-16-le") not in (app / "bin/MuseScoreStudio5.exe").read_bytes():
            raise ValueError("The startup version does not match the package")
        for file in ("Crea-drecera.cmd", "LLEGEIX-ME.md", "LICENSE.txt", SCORE + ".mscz"):
            if not (app / file).is_file():
                raise ValueError(f"Missing file {file}")
        check_translations(app)
        fixture = app / "Barlines.mscx"
        saved = root / "barlines.mscz"
        out = root / "score.musicxml"
        jobs = root / "jobs.json"
        jobs.write_text(json.dumps([{"in": str(app / (SCORE + ".mscz")), "out": [str(out)]},
                                    {"in": str(fixture), "out": [str(saved)]}]), encoding="utf-8")
        env = dict(os.environ, APPDATA=str(root / "roaming"),
                   LOCALAPPDATA=str(root / "local"))
        for key in ("CM_CANTAI_MANUAL", "QT_PLUGIN_PATH", "QML2_IMPORT_PATH", "QML_IMPORT_PATH", "QT_QPA_PLATFORM_PLUGIN_PATH"):
            env.pop(key, None)
        env["PATH"] = os.pathsep.join(str(Path(os.environ["SystemRoot"]) / part) for part in ("System32", ""))
        subprocess.run([str(app / "bin/MuseScoreStudio5.exe"), "--user-data-dir", str(root / "profile"),
                        "--audio-output-disabled", "true", "-j", str(jobs)], cwd=app / "bin",
                       env=env, check=True, timeout=180, creationflags=subprocess.CREATE_NO_WINDOW)
        with zipfile.ZipFile(saved) as archive:
            xml = next(name for name in archive.namelist() if name.endswith(".mscx") and "/" not in name)
            exported = ET.fromstring(archive.read(xml))

        def styles(score):
            return [(staff.get("id"), i, bar.findtext("spanStyle"))
                    for staff in score.findall("./Score/Staff")
                    for i, measure in enumerate(staff.findall("Measure"))
                    for bar in measure.iter("BarLine") if bar.findtext("spanStyle")]

        expected = styles(ET.parse(fixture).getroot())
        if not {"dotted", "dashed"}.issubset({s[2] for s in expected}) or styles(exported) != expected:
            raise ValueError(f"Barline connection styles changed: {expected} -> {styles(exported)}")
        print("Barline connections preserved:", len(expected))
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
