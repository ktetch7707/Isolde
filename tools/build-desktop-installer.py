#!/usr/bin/env python3
"""Package the graphical bootstrap for the corresponding signed desktop release."""

import argparse
import re
import shutil
import subprocess
import tempfile
from pathlib import Path


def build(version, arch, output):
    """Build a small launcher package without installing anything on the build host."""
    if not re.fullmatch(r"[0-9]{1,5}(?:\.[0-9]{1,5}){3}", version):
        raise ValueError("Expected a four-part Isolde release version")
    if arch not in ("amd64", "arm64"):
        raise ValueError("Unsupported Ubuntu architecture")
    output.mkdir(parents=True, exist_ok=True)
    artifact = output / f"install-isolde_{version}_{arch}.deb"
    if artifact.exists():
        raise FileExistsError(artifact)
    sources = Path(__file__).resolve().parent
    with tempfile.TemporaryDirectory() as scratch:
        stage = Path(scratch) / "package"
        files = stage / "usr/lib/isolde-installer"
        files.mkdir(parents=True)
        for name in ("desktop-installer.py", "update-appliance.py", "isolde-signing-key.pub"):
            shutil.copyfile(sources / name, files / name)
            (files / name).chmod(0o644)
        (files / "release").write_text(f"{version} {arch}\n")
        apps = stage / "usr/share/applications"
        apps.mkdir(parents=True)
        (apps / "org.isolde.Installer.desktop").write_text(
            "[Desktop Entry]\nType=Application\nName=Install Isolde\n"
            "Comment=Download and install Isolde\nIcon=system-software-install\n"
            "Exec=/usr/bin/python3 -I /usr/lib/isolde-installer/desktop-installer.py\n"
            "Terminal=false\nCategories=Utility;\n"
        )
        control = stage / "DEBIAN"
        control.mkdir()
        (control / "control").write_text(
            f"Package: isolde-installer\nVersion: {version}\nArchitecture: {arch}\n"
            "Maintainer: Isolde contributors\nSection: utils\nPriority: optional\n"
            "Depends: python3, python3-gi, gir1.2-gtk-4.0, pkexec, openssl, ca-certificates, apt\n"
            "Description: Graphical installer for Isolde\n"
            " Downloads, verifies and installs the corresponding Isolde desktop release.\n"
        )
        subprocess.run(["dpkg-deb", "--root-owner-group", "--build", stage, artifact], check=True)
    return artifact


def main():
    """Build the bootstrap for the version and architecture selected by release CI."""
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True)
    parser.add_argument("--arch", required=True)
    parser.add_argument("--output-dir", type=Path, required=True)
    args = parser.parse_args()
    print(build(args.version, args.arch, args.output_dir))


if __name__ == "__main__":
    main()
