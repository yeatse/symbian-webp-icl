"""Packs files into the flat archive that unpack.pl reads in the Windows XP guest."""
import pathlib
import sys

root, out = pathlib.Path(sys.argv[1]), sys.argv[2]
with open(out, "wb") as archive:
    for top in sys.argv[3:]:
        for path in sorted((root / top).rglob("*")):
            if path.suffix in {".c", ".h", ".cpp", ".hrh", ".rss", ".mmp", ".mmh", ".inf", ".pkg"}:
                data = path.read_bytes()
                archive.write(f"{path.relative_to(root).as_posix()} {len(data)}\n".encode() + data)
