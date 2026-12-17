"""Keep the Cantai changes to the pinned muse submodule in this fork."""
from pathlib import Path
import argparse
import subprocess

HERE = Path(__file__).resolve().parent
MUSE = HERE.parent / "muse"
PATCH = HERE / "muse.patch"
PIN = "c9eeeaba0a25b199077245b5f66604f3b4eee1a9"
SAMPLER = "framework/musesampler/internal/"
NEW = SAMPLER + "cantailocalclips.h"
FILES = ["framework/audio/main/internal/audioconfiguration.cpp"] + [
    SAMPLER + name for name in ("musesamplersequencer.cpp", "musesamplersequencer.h",
                                 "musesamplerwrapper.cpp", "musesamplerwrapper.h")
]


def git(*args, expected=(0,)):
    result = subprocess.run(["git", "-C", str(MUSE), *args], stdout=subprocess.PIPE)
    if result.returncode not in expected:
        raise SystemExit("Git failed. Check the muse submodule before continuing.")
    return result.stdout


def snapshot():
    data = git("diff", "--no-ext-diff", "--no-textconv", "--full-index", "HEAD", "--", *FILES)
    if (MUSE / NEW).is_file():
        data += git("diff", "--no-index", "--full-index", "--", "/dev/null", NEW, expected=(1,))
    return data.replace(b"\r\n", b"\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["check", "apply", "save", "unapply"])
    action = parser.parse_args().action
    if not (MUSE / ".git").exists() or git("rev-parse", "HEAD").decode().strip() != PIN:
        raise SystemExit("Expected muse at " + PIN + ". Run git submodule update --init --recursive.")
    current = snapshot()
    if action == "save":
        if not current or not (MUSE / NEW).is_file():
            raise SystemExit("Missing Cantai changes. Existing patch left untouched.")
        PATCH.write_bytes(current)
        print("Saved", PATCH)
        return
    patch = PATCH.read_bytes().replace(b"\r\n", b"\n")
    if current and current != patch:
        raise SystemExit("Local edits in muse. Review them first. No files replaced.")
    if action == "check" and not current:
        raise SystemExit("Run python cantai/framework.py apply before building.")
    remove = action == "unapply"
    if bool(current) == remove and action != "check":
        args = ["--reverse"] if remove else []
        git("apply", "--check", *args, str(PATCH))
        git("apply", *args, str(PATCH))
    if snapshot() != (b"" if remove else patch):
        raise SystemExit("Framework verification failed.")
    print("Original muse restored." if remove else "Cantai framework verified.")


if __name__ == "__main__":
    main()
