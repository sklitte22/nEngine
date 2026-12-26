#!/usr/bin/env python3
"""
nengine animation packs (run by `make`, like tex2c.py, in the game's folder).

Every folder under assets/ that holds .nanm files gets one pack next to it:

    assets/objects/x/anim/*.nanm  ->  assets/objects/x/anim.nanp

The game reads the whole pack the first time it needs a clip from that folder
(Anim_Load in skelanime.c) and keeps every clip in it loaded, so starting an
animation never opens a file. Code does not change: it still asks for
"objects/x/anim/run.nanm"; a clip missing from the pack is read from its own file.

A pack is written again only when a .nanm in its folder is newer than it, or a
file was added or removed (the folder changed).

Format (little endian):
    char magic[4] = "NANP", u32 version = 1, u32 count,
    count x { u8 nameLen, char name[nameLen], u32 offset, u32 size },
    the .nanm files one after another, as they are.
"""
import os
import struct
import sys

VERSION = 1


def pack_folder(folder, files, out_path):
    files = sorted(files)
    names = [f.encode("utf-8") for f in files]
    for n in names:
        if len(n) > 95:
            raise ValueError(f"name too long for a pack (95 bytes max): {n.decode()}")

    index_size = 12 + sum(1 + len(n) + 8 for n in names)
    blobs = []
    offset = index_size
    entries = []
    for f, n in zip(files, names):
        with open(os.path.join(folder, f), "rb") as fh:
            data = fh.read()
        entries.append((n, offset, len(data)))
        blobs.append(data)
        offset += len(data)

    tmp = out_path + ".tmp"
    with open(tmp, "wb") as out:
        out.write(b"NANP")
        out.write(struct.pack("<II", VERSION, len(entries)))
        for n, off, size in entries:
            out.write(struct.pack("<B", len(n)))
            out.write(n)
            out.write(struct.pack("<II", off, size))
        for data in blobs:
            out.write(data)
    os.replace(tmp, out_path)


def needs_pack(folder, files, out_path):
    if not os.path.isfile(out_path):
        return True
    built = os.path.getmtime(out_path)
    if os.path.getmtime(folder) > built:  # a file was added or removed
        return True
    return any(os.path.getmtime(os.path.join(folder, f)) > built for f in files)


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else "assets"
    if not os.path.isdir(root):
        return
    for folder, dirs, files in os.walk(root):
        dirs.sort()
        anims = [f for f in files if f.endswith(".nanm")]
        if not anims or folder.rstrip("/") == root.rstrip("/"):
            continue
        out_path = folder.rstrip("/") + ".nanp"
        if needs_pack(folder, anims, out_path):
            pack_folder(folder, anims, out_path)
            size = os.path.getsize(out_path)
            print(f"anim pack: {out_path} ({len(anims)} clips, {size // 1024} KB)")


if __name__ == "__main__":
    main()
