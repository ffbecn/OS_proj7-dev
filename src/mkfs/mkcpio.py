#!/usr/bin/env python3
"""Build a deterministic SVR4 'newc' (070701) cpio archive for initramfs.

Usage:
  python3 mkfs/mkcpio.py <output.cpio> <archive_name>=<host_path> [...]
"""

import os
import sys

CPIO_MAGIC = b"070701"
S_IFREG = 0o100000


def align4(n: int) -> int:
    return (n + 3) & ~3


def pack_entry(ino: int, mode: int, name: str, data: bytes) -> bytes:
    name_bytes = name.encode("utf-8") + b"\x00"
    namesize = len(name_bytes)
    filesize = len(data)
    nlink = 1

    header = (
        f"070701"
        f"{ino:08x}"
        f"{mode:08x}"
        f"{0:08x}"          # uid
        f"{0:08x}"          # gid
        f"{nlink:08x}"
        f"{0:08x}"          # mtime (0 for deterministic builds)
        f"{filesize:08x}"
        f"{0:08x}"          # devmajor
        f"{0:08x}"          # devminor
        f"{0:08x}"          # rdevmajor
        f"{0:08x}"          # rdevminor
        f"{namesize:08x}"
        f"{0:08x}"          # check
    ).encode("ascii")
    assert len(header) == 110

    hdr_pad = b"\x00" * (align4(110 + namesize) - (110 + namesize))
    data_pad = b"\x00" * (align4(filesize) - filesize)
    return header + name_bytes + hdr_pad + data + data_pad


def main(argv: list[str]) -> int:
    if len(argv) < 2:
        print(
            "usage: mkcpio.py <output.cpio> [<name>=<path> ...]",
            file=sys.stderr,
        )
        return 1

    out_path = argv[1]
    chunks: list[bytes] = []
    seen: set[str] = set()
    ino = 1

    for spec in argv[2:]:
        if "=" in spec:
            arc_name, host_path = spec.split("=", 1)
        else:
            host_path = spec
            arc_name = os.path.basename(host_path)

        arc_name = arc_name.lstrip("/")
        while arc_name.startswith("./"):
            arc_name = arc_name[2:]
        if not arc_name or "/" in arc_name:
            print(f"mkcpio: invalid flat entry name '{arc_name}'", file=sys.stderr)
            return 1
        if arc_name in seen:
            print(f"mkcpio: duplicate entry '{arc_name}'", file=sys.stderr)
            return 1
        seen.add(arc_name)

        with open(host_path, "rb") as f:
            data = f.read()

        is_elf = data[:4] == b"\x7fELF"
        mode = S_IFREG | (0o755 if is_elf else 0o644)
        chunks.append(pack_entry(ino, mode, arc_name, data))
        ino += 1

    chunks.append(pack_entry(0, 0, "TRAILER!!!", b""))
    blob = b"".join(chunks)
    # Pad archive total size to 16 bytes for clean section placement.
    if len(blob) % 16 != 0:
        blob += b"\x00" * (16 - (len(blob) % 16))

    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(blob)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
