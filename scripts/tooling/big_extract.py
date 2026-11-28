#!/usr/bin/env python3
"""List or extract files from Generals / Zero Hour .big archives.

Usage:
  big_extract.py list ARCHIVE.big [PATTERN]
  big_extract.py extract ARCHIVE.big DEST_DIR [PATTERN]

PATTERN is a case-insensitive fnmatch glob on the archive path using forward
slashes, e.g. 'Data/INI/Object/*.ini'. Archive paths use backslashes on disk;
extracted files use forward slashes so they mirror the game's Data/ layout.
"""

import fnmatch
import os
import struct
import sys


def read_entries(path):
    with open(path, "rb") as f:
        header = f.read(16)
        if len(header) < 16 or header[:4] not in (b"BIGF", b"BIG4"):
            sys.exit(f"ERROR: {path} is not a BIG archive")
        (count,) = struct.unpack(">I", header[8:12])
        entries = []
        for _ in range(count):
            offset, size = struct.unpack(">II", f.read(8))
            name = bytearray()
            while (c := f.read(1)) not in (b"\0", b""):
                name += c
            entries.append((name.decode("latin-1").replace("\\", "/"), offset, size))
    return entries


def matches(name, pattern):
    return pattern is None or fnmatch.fnmatch(name.lower(), pattern.lower())


def main(argv):
    if len(argv) < 3 or argv[1] not in ("list", "extract"):
        sys.exit(__doc__)
    command, archive = argv[1], argv[2]
    entries = read_entries(archive)

    if command == "list":
        pattern = argv[3] if len(argv) > 3 else None
        for name, _, size in entries:
            if matches(name, pattern):
                print(f"{size:>10}  {name}")
        return

    if len(argv) < 4:
        sys.exit(__doc__)
    dest = os.path.realpath(argv[3])
    pattern = argv[4] if len(argv) > 4 else None
    extracted = 0
    with open(archive, "rb") as f:
        for name, offset, size in entries:
            if not matches(name, pattern):
                continue
            target = os.path.realpath(os.path.join(dest, name))
            if not target.startswith(dest + os.sep):
                sys.exit(f"ERROR: unsafe path in archive: {name}")
            os.makedirs(os.path.dirname(target), exist_ok=True)
            f.seek(offset)
            with open(target, "wb") as out:
                out.write(f.read(size))
            extracted += 1
    print(f"Extracted {extracted} files to {dest}")


if __name__ == "__main__":
    main(sys.argv)
