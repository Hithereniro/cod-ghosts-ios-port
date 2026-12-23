#!/usr/bin/env python3
"""Copy Call of Duty: Ghosts' content package out of the Install Disc image.

The app installs the package on its next launch when the file is in its Documents folder under its
own name, 8C7CB7BEC20F69AFB35D9D2461CD7C528BD1714141.
"""

import argparse
import hashlib
from pathlib import Path
import sys

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
from verify_disc import DiscImage

NAME = "8C7CB7BEC20F69AFB35D9D2461CD7C528BD1714141"
PACKAGE = f"content/0000000000000000/415608fc/00000002/{NAME.lower()}"
SIZE = 2099101696
SHA256 = "8ff500a11011b56c2cbb4c8f903fe6c3f7d1234ac1b6b320ab733be69ce7bdec"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("install_disc", type=Path, help="the Install Disc ISO")
    parser.add_argument("destination", type=Path, help=f"folder to write {NAME} into")
    args = parser.parse_args()
    try:
        with args.install_disc.open("rb") as stream:
            # find_file reports a missing file, as on the Game Disc, which has no package.
            entry = DiscImage(stream, args.install_disc.stat().st_size).find_file(PACKAGE)
            if entry.length != SIZE:
                raise ValueError(f"unexpected package size {entry.length}")
            args.destination.mkdir(parents=True, exist_ok=True)
            target = args.destination / NAME
            digest = hashlib.sha256()
            stream.seek(entry.offset)
            left = entry.length
            with target.open("wb") as out:
                while left:
                    block = stream.read(min(left, 64 << 20))
                    if not block:
                        raise ValueError("the image ended inside the package")
                    digest.update(block)
                    out.write(block)
                    left -= len(block)
        if digest.hexdigest() != SHA256:
            target.unlink()
            raise ValueError("the package differs from the one this port was tested with")
    except (OSError, ValueError) as exc:
        parser.exit(1, f"FAIL: {exc}\n")
    print(f"Wrote {target} ({SIZE} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
