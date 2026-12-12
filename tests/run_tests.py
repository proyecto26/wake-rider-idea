#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Run Wake Rider's native unit tests and its Host simulator replays.

Run from anywhere inside an esp-mosaico-vibe workspace, with the Python
environment used for mosaico.py:

    python3 tests/run_tests.py            # unit tests, receiver manifest and every replay
    python3 tests/run_tests.py --unit     # unit tests and the receiver manifest only

Each replay in tests/*.json holds simulator input events, optional
checkpoints (run the headless simulator for `frames` and compare the listed
state fields) and an optional `pad_rx_script`: a joystick packet script,
relative to the project, that the receiver's Host stand-in replays through
the PAD_RX_SCRIPT environment variable (components/pad_rx/README.md).
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

PROJECT = Path(__file__).resolve().parent.parent
WORKSPACE_CLI = PROJECT.parent.parent / "mosaico.py"
UNIT_TARGETS = {
    "model_test": ["tests/model_test.c", "components/app_game/app_game.c"],
    "pad_rx_test": [
        "tests/pad_rx_test.c",
        "components/pad_rx/pad_rx_core.c",
        "components/app_pad/pad_packet.c",
    ],
    "pad_packet_test": ["tests/pad_packet_test.c", "components/app_pad/pad_packet.c"],
}


def run_unit_tests() -> bool:
    compiler = os.environ.get("CC") or shutil.which("cc") or shutil.which("gcc")
    if not compiler:
        print("no C compiler found (set CC)", file=sys.stderr)
        return False
    passed = True
    with tempfile.TemporaryDirectory() as work:
        for name, sources in UNIT_TARGETS.items():
            binary = Path(work) / name
            command = [compiler, "-std=c11", "-Wall", "-Wextra", "-Werror", "-o", str(binary)]
            command += ["-I", str(PROJECT / "components/app_game/include")]
            command += [str(PROJECT / source) for source in sources] + ["-lm"]
            subprocess.run(command, check=True)
            ok = subprocess.run([str(binary)], stdout=subprocess.DEVNULL).returncode == 0
            print(f"{'ok  ' if ok else 'FAIL'} {name}")
            passed = ok and passed
    return passed


def check_pad_rx_manifest() -> bool:
    """The vendored receiver must match components/pad_rx/pad_rx.sha256."""
    manifest = PROJECT / "components" / "pad_rx" / "pad_rx.sha256"
    passed = True
    for line in manifest.read_text(encoding="utf-8").splitlines():
        digest, name = line.split(maxsplit=1)
        if hashlib.sha256((PROJECT / name).read_bytes()).hexdigest() != digest:
            print(f"FAIL pad_rx.sha256: {name} differs from the vendored copy")
            passed = False
    print(f"{'ok  ' if passed else 'FAIL'} pad_rx.sha256")
    return passed


def simulate(scenario: Path, frames: int, state_path: Path, script: str | None) -> dict | None:
    command = [
        sys.executable,
        str(WORKSPACE_CLI),
        "game",
        "sim",
        "--project",
        str(PROJECT),
        "--headless",
        "--frames",
        str(frames),
        "--scenario",
        str(scenario),
        "--state-output",
        str(state_path),
    ]
    env = dict(os.environ)
    env.pop("PAD_RX_SCRIPT", None)
    if script:
        env["PAD_RX_SCRIPT"] = str(PROJECT / script)
    result = subprocess.run(command, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    if result.returncode != 0:
        sys.stderr.write(result.stderr[-2000:])
        return None
    return json.loads(state_path.read_text(encoding="utf-8"))


def run_replay(scenario: Path, work: Path) -> bool:
    spec = json.loads(scenario.read_text(encoding="utf-8"))
    script = spec.get("pad_rx_script")
    passed = True
    for checkpoint in spec.get("checkpoints", []):
        frames = int(checkpoint["frames"])
        state = simulate(scenario, frames, work / f"{scenario.stem}-{frames}.json", script)
        if state is None:
            print(f"FAIL {scenario.name} @{frames}: the simulator failed")
            passed = False
            continue
        for key, expected in checkpoint["expect"].items():
            if state.get(key) != expected:
                print(f"FAIL {scenario.name} @{frames}: {key}={state.get(key)!r}, expected {expected!r}")
                passed = False
    print(f"{'ok  ' if passed else 'FAIL'} {scenario.name}")
    return passed


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--unit", action="store_true", help="run only the unit tests and the manifest check")
    args = parser.parse_args()
    passed = run_unit_tests()
    passed = check_pad_rx_manifest() and passed
    if not args.unit:
        if not WORKSPACE_CLI.is_file():
            print(f"mosaico.py not found at {WORKSPACE_CLI}", file=sys.stderr)
            return 2
        with tempfile.TemporaryDirectory() as work:
            for scenario in sorted((PROJECT / "tests").glob("*.json")):
                passed = run_replay(scenario, Path(work)) and passed
    return 0 if passed else 1


if __name__ == "__main__":
    sys.exit(main())
