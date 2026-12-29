"""nv_bsa: read one file out of a Fallout 3 / New Vegas BSA (version 104), for the installer (anim/INSTALLER.md).

    nv_bsa.py ARCHIVE.bsa 'meshes\\characters\\_male\\skeleton.nif' OUT

The layout (UESP's BSA format, v104): a 36-byte header, folder records (hash, file count, offset), then per folder
its name (when the archive keeps folder names) and its file records (hash, size, offset), then the file names. A
file's data may start with its full path (archive flag 0x100) and is zlib-compressed when the archive's flag 4 and
the size's bit 30 differ (the first 4 bytes are then the original size).
"""
import struct
import sys
import zlib


class BSA:
    def __init__(self, path):
        self.path = path
        with open(path, "rb") as f:
            d = f.read(36)
            magic, ver, off, self.flags, nfold, nfile, _, _, _ = struct.unpack("<4sIIIIIIII", d)
            if magic != b"BSA\0" or ver != 104:
                raise ValueError("%s: not a v104 BSA" % path)
            f.seek(off)
            folders = [struct.unpack("<QII", f.read(16)) for _ in range(nfold)]
            records = []  # (folder name, size, offset)
            for _h, count, _o in folders:
                name = ""
                if self.flags & 1:
                    n = f.read(1)[0]
                    name = f.read(n).rstrip(b"\0").decode("latin1")
                for _ in range(count):
                    _fh, size, foff = struct.unpack("<QII", f.read(16))
                    records.append((name, size, foff))
            names = f.read().split(b"\0") if self.flags & 2 else []
        self.files = {}
        for i, (folder, size, foff) in enumerate(records):
            fname = names[i].decode("latin1") if i < len(names) else str(i)
            self.files[(folder + "\\" + fname).lower()] = (size, foff)

    def read(self, name):
        size, off = self.files[name.lower().replace("/", "\\")]
        compressed = bool(self.flags & 4) != bool(size & 0x40000000)
        size &= 0x3FFFFFFF
        with open(self.path, "rb") as f:
            f.seek(off)
            if self.flags & 0x100:
                n = f.read(1)[0]
                f.read(n)
                size -= n + 1
            d = f.read(size)
        return zlib.decompress(d[4:]) if compressed else d


if __name__ == "__main__":
    open(sys.argv[3], "wb").write(BSA(sys.argv[1]).read(sys.argv[2]))
