#!/usr/bin/env python3
"""Create local Unreal engine settings once, without overwriting existing settings."""

from pathlib import Path
import re
import sys


def setup_local_config(project_root: Path) -> bool:
    """Return True if created; False if the local file already exists."""
    config_dir = project_root / "Config"
    destination = config_dir / "DefaultEngine.ini"
    # Do not read or print existing local settings: they may contain credentials.
    if destination.exists() or destination.is_symlink():
        print("Kept existing Config/DefaultEngine.ini; nothing was overwritten.")
        return False

    template = config_dir / "DefaultEngine.template.ini"
    contents = template.read_bytes()
    decoded = contents.decode("utf-8-sig")
    if re.search(r"(?im)^\s*[+.!-]?SecurityToken\s*=", decoded):
        raise ValueError("Template contains a SecurityToken key; refusing to copy it.")

    # Exclusive creation also protects against another process creating the file
    # between the existence check and this write.
    try:
        with destination.open("xb") as output:
            output.write(contents)
    except FileExistsError:
        print("Kept existing Config/DefaultEngine.ini; nothing was overwritten.")
        return False
    print("Created Config/DefaultEngine.ini from the safe template.")
    print("This local file is ignored by Git. Do not force-add it.")
    return True


if __name__ == "__main__":
    try:
        setup_local_config(Path(__file__).resolve().parents[1])
    except (OSError, UnicodeError, ValueError) as error:
        print(f"Local configuration setup failed: {error}", file=sys.stderr)
        sys.exit(1)
