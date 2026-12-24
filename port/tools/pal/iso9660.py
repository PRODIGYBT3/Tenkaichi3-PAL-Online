"""Minimal ISO 9660 reader for the PAL port tools (standard library only, Windows and Linux).

    from iso9660 import Iso
    with Iso(path) as iso:
        for f in iso.files():          # IsoFile(path, offset, size)
            ...
        data = iso.read_file("SLES_549.45")

No 7z needed. Reads the primary volume descriptor at sector 16 and walks the directory records."""
import struct
from collections import namedtuple

SECTOR = 2048
IsoFile = namedtuple("IsoFile", "path offset size")


def _u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


class Iso:
    def __init__(self, path):
        self.path = str(path)
        self.f = open(self.path, "rb")
        self.f.seek(16 * SECTOR)
        pvd = self.f.read(SECTOR)
        if pvd[:7] != b"\x01CD001\x01":
            self.f.close()
            raise ValueError(f"{path}: not an ISO 9660 disc image")
        self.volume_id = pvd[40:72].decode("ascii", "replace").strip()
        root = pvd[156:156 + pvd[156]]
        self._files = []
        self._walk(_u32(root, 2), _u32(root, 10), "", set())
        self._by_path = {f.path.upper(): f for f in self._files}

    def __enter__(self):
        return self

    def __exit__(self, *a):
        self.close()

    def close(self):
        self.f.close()

    def _walk(self, extent, size, prefix, seen):
        if extent in seen:
            return
        seen.add(extent)
        self.f.seek(extent * SECTOR)
        data = self.f.read(size)
        pos = 0
        while pos < len(data):
            n = data[pos]
            if n == 0:
                pos = (pos // SECTOR + 1) * SECTOR
                continue
            rec = data[pos:pos + n]
            pos += n
            if len(rec) < 34 or 33 + rec[32] > len(rec):
                raise ValueError("damaged directory record")
            raw = rec[33:33 + rec[32]]
            if raw in (b"\x00", b"\x01"):
                continue
            name = raw.decode("ascii", "replace").split(";", 1)[0]
            ext, length, is_dir = _u32(rec, 2), _u32(rec, 10), bool(rec[25] & 2)
            path = prefix + name
            if is_dir:
                self._walk(ext, length, path + "/", seen)
            else:
                self._files.append(IsoFile(path, ext * SECTOR, length))

    def files(self):
        return list(self._files)

    def find(self, path):
        return self._by_path.get(path.upper())

    def read(self, offset, size):
        self.f.seek(offset)
        b = self.f.read(size)
        if len(b) != size:
            raise ValueError("the disc image is cut short")
        return b

    def read_file(self, path):
        f = self.find(path)
        if f is None:
            raise FileNotFoundError(path)
        return self.read(f.offset, f.size)

    def copy_file(self, f, out_path, chunk=1 << 20):
        self.f.seek(f.offset)
        left = f.size
        with open(out_path, "wb") as dst:
            while left:
                b = self.f.read(min(left, chunk))
                if not b:
                    raise ValueError("the disc image is cut short")
                dst.write(b)
                left -= len(b)
