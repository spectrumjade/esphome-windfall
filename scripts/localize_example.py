#!/usr/bin/env python3
"""Copy an example to a build directory, pointing external_components at this
checkout instead of GitHub, and add dummy secrets (CI and local compile tests).

usage: localize_example.py <example.yaml> <out_dir>
"""
from pathlib import Path
import sys

REMOTE = "source: github://spectrumjade/esphome-windfall"


def main() -> None:
    example, out_dir = Path(sys.argv[1]), Path(sys.argv[2])
    repo = Path(__file__).resolve().parent.parent
    text = example.read_text()
    if REMOTE not in text:
        sys.exit(f"{example}: '{REMOTE}' not found")
    local = f"source:\n      type: local\n      path: {repo / 'components'}"
    out_dir.mkdir(parents=True, exist_ok=True)
    (out_dir / example.name).write_text(text.replace(REMOTE, local))
    (out_dir / "secrets.yaml").write_text(
        'wifi_ssid: "ci-network"\nwifi_password: "ci-password"\n'
    )
    print(out_dir / example.name)


if __name__ == "__main__":
    main()
