# gtetrinet-ng — SPDX-License-Identifier: GPL-2.0-or-later
# unzip with Unix modes and symlinks (the worker has no unzip; zipfile alone drops both)
import os, stat, sys, zipfile
src, dest = sys.argv[1], sys.argv[2]
with zipfile.ZipFile(src) as z:
    for i in z.infolist():
        mode = i.external_attr >> 16
        path = os.path.join(dest, i.filename)
        if not os.path.realpath(path).startswith(os.path.realpath(dest)):
            sys.exit("unsafe path " + i.filename)
        if stat.S_ISLNK(mode):
            os.makedirs(os.path.dirname(path), exist_ok=True)
            if os.path.lexists(path): os.remove(path)
            os.symlink(z.read(i).decode(), path)
            continue
        if i.is_dir():
            os.makedirs(path, exist_ok=True); continue
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with z.open(i) as f, open(path, "wb") as o:
            while True:
                b = f.read(1 << 20)
                if not b: break
                o.write(b)
        if mode & 0o777: os.chmod(path, mode & 0o777)
