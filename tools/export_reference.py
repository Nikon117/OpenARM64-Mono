# SPDX-License-Identifier: GPL-3.0-or-later
"""Optional Windows-only experiment. Export an empty Unity Android project."""

import argparse
import json
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--editor", required=True, type=Path, help="Directory with Unity.exe")
    options = parser.parse_args()
    editor = options.editor.resolve()
    unity = editor / "Unity.exe"
    if not unity.is_file() or not (editor / "Data/PlaybackEngines/AndroidPlayer").is_dir():
        parser.error("Use Unity 2019.4.41f2 for Windows with Android Build Support.")
    (ROOT / "out").mkdir(exist_ok=True)
    work = Path(tempfile.mkdtemp(prefix="reference-", dir=ROOT / "out"))
    project = work / "Project"
    for folder in ["Assets/Editor", "ProjectSettings", "Packages"]:
        (project / folder).mkdir(parents=True)
    (project / "ProjectSettings/ProjectVersion.txt").write_text(
        "m_EditorVersion: 2019.4.41f2\nm_EditorVersionWithRevision: 2019.4.41f2 (6b23d448b533)\n",
        encoding="ascii")
    (project / "Packages/manifest.json").write_text(json.dumps({"dependencies": {}}), encoding="ascii")
    script = "ExportReference.cs"
    (project / "Assets/Editor" / script).write_bytes((ROOT / "examples/reference" / script).read_bytes())
    log = work / "export.log"
    print(f"Reference log: {log}", flush=True)
    subprocess.run([unity, "-projectPath", project, "-buildTarget", "Android", "-quit",
                    "-executeMethod", "ExportReference.Run", "-logFile", log], check=True)
    pair = work / "export/unityLibrary/src/main/jniLibs/arm64-v8a"
    if "OAM_REFERENCE_READY " not in log.read_text(encoding="utf8", errors="replace") or not all(
            (pair / name).is_file() for name in ["libunity.so", "libil2cpp.so"]):
        raise SystemExit(f"Incomplete export, see {log}")
    print(f'Pass this to tools/build.py: --reference "{pair}"')


if __name__ == "__main__":
    main()
