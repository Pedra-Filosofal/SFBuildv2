"""Build a bootable initramfs from the existing QEMU lab's Ubuntu base plus locally
downloaded Ubuntu 24.04 Valgrind/OpenSSH package payloads. No admin required on
Windows. Run on the host with Python; QEMU boots the resulting cpio.gz.

Usage: python build_rootfs.py --assets <tsan_lab> --lab <SFBuildv2/.linux_lab> --init init-valgrind.sh --out valgrind.cpio.gz [--add local:guest ...]
"""
import argparse, gzip, io, os, stat, subprocess, sys, tarfile
from pathlib import Path

def norm(name):
    while name.startswith('./'): name = name[2:]
    name = name.lstrip('/')
    name = name.rstrip('/')
    return name

SKIP_PREFIXES = ('usr/share/doc/', 'usr/share/man/', 'usr/share/locale/', 'usr/share/info/',
                 'usr/share/bash-completion/', 'usr/share/zsh/', 'usr/share/fish/', 'var/lib/apt/lists/', 'var/cache/')
# Keep symlinks even when their target content is skipped.

def load_entries(asset_root):
    entries = {}
    def add_tar(tf):
        hard = []
        for m in tf:
            name = norm(m.name)
            if not name or name == '.' or name.startswith('/') or '..' in name.split('/'): continue
            if any(name.startswith(p) for p in SKIP_PREFIXES): continue
            mode = m.mode & 0o7777
            if m.isdir(): entries[name] = ('d', stat.S_IFDIR | 0o755, None)
            elif m.issym(): entries[name] = ('l', stat.S_IFLNK | 0o777, m.linkname)
            elif m.isreg():
                data = tf.extractfile(m).read()
                entries[name] = ('f', stat.S_IFREG | mode, data)
            elif m.islnk(): hard.append((name, norm(m.linkname)))
        for name, target in hard:
            e = entries.get(target)
            if e and e[0] == 'f': entries[name] = ('f', stat.S_IFREG | 0o755, e[2])
    with tarfile.open(Path(asset_root) / 'dl' / 'ubuntu-base.tar.gz', 'r:gz') as tf: add_tar(tf)
    ar = Path(asset_root).parent / 'SFBuildv2' / '.linux_lab' / 'dl' / 'ar'
    if not ar.exists():
        ar = Path(__file__).resolve().parents[2] / '.linux_lab' / 'dl' / 'ar'
    for payload in sorted(ar.glob('*.data.tar')):
        with tarfile.open(payload, 'r:') as tf: add_tar(tf)
    return entries

def ensure_parent(entries, name):
    parts = name.split('/')[:-1]
    cur = ''
    for p in parts:
        cur = (cur + '/' + p).lstrip('/')
        if cur not in entries: entries[cur] = ('d', stat.S_IFDIR | 0o755, None)
        elif entries[cur][0] != 'd': raise RuntimeError('parent is not directory: ' + cur)

def write_cpio(out, entries, ino_start=1):
    buf = bytearray(); ino = ino_start
    def pad4(b): return b + b'\x00' * ((4 - len(b) % 4) % 4)
    for name in sorted(entries, key=lambda n: (n.count('/'), n)):
        typ, mode, data = entries[name]
        b = b'' if typ == 'd' else (data.encode() if typ == 'l' else data)
        nb = name.encode() + b'\x00'; ino += 1
        fields = [ino, mode, 0, 0, 1, 0, len(b), 0, 0, 0, 0, len(nb), 0]
        hdr = b'070701' + b''.join(('%08x' % x).encode() for x in fields)
        buf += pad4(hdr + nb) + pad4(b)
    nb = b'TRAILER!!!\x00'; ino += 1
    hdr = b'070701' + b''.join(('%08x' % x).encode() for x in [0,0,0,0,1,0,0,0,0,0,0,len(nb),0])
    buf += pad4(hdr + nb)
    with gzip.open(out, 'wb', compresslevel=1) as f: f.write(buf)
    return len(buf)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--assets', required=True); ap.add_argument('--init', required=True); ap.add_argument('--out', required=True)
    ap.add_argument('--add', action='append', default=[], help='local:guest')
    a = ap.parse_args()
    entries = load_entries(a.assets)
    # Static busybox gives small networking and shutdown applets independent of systemd.
    bb = Path(a.assets) / 'dl' / 'busybox'
    if bb.exists():
        ensure_parent(entries, 'usr/bin/busybox'); entries['usr/bin/busybox'] = ('f', stat.S_IFREG | 0o755, bb.read_bytes())
        for app in ('ip', 'ifconfig', 'route', 'hostname'):
            entries['usr/bin/' + app] = ('l', stat.S_IFLNK | 0o777, 'busybox')
    for spec in a.add:
        local, guest = spec.rsplit(':', 1); guest = norm(guest)
        ensure_parent(entries, guest); entries[guest] = ('f', stat.S_IFREG | 0o755, Path(local).read_bytes())
    script = Path(a.init).read_text(encoding='utf-8').replace('\r\n', '\n')
    ensure_parent(entries, 'init'); entries['init'] = ('f', stat.S_IFREG | 0o755, script.encode())
    size = write_cpio(a.out, entries)
    print(f'wrote {a.out}: {size} cpio bytes, {len(entries)} entries, {os.path.getsize(a.out)} gzip bytes')

if __name__ == '__main__':
    main()
