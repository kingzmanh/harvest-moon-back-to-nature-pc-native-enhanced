# Lists (and optionally extracts) the ISO9660 filesystem of a MODE2/2352 PS1 disc image.
# usage: iso_ls.py disc.bin [outdir]
import sys, os, struct
SECT = 2352
def read_sector(f, lba):
    f.seek(lba * SECT); return f.read(SECT)
def user(f, lba):  # Form1 user data
    return read_sector(f, lba)[24:24+2048]
def walk(f, lba, size, path, out):
    data = b''.join(user(f, lba + i) for i in range((size + 2047)//2048))
    off = 0
    while off < len(data):
        l = data[off]
        if l == 0:
            off = (off // 2048 + 1) * 2048; continue
        rec = data[off:off+l]
        ext = struct.unpack_from('<I', rec, 2)[0]; sz = struct.unpack_from('<I', rec, 10)[0]
        flags = rec[25]; nl = rec[32]; name = rec[33:33+nl]
        off += l
        if name in (b'\0', b'\1'): continue
        name = name.decode('ascii', 'replace').split(';')[0]
        # XA system use: attributes tell Form2/interleaved files
        su = rec[33+nl+(1 - nl % 2):]
        xa_attr = struct.unpack_from('>H', su, 4)[0] if len(su) >= 14 and su[6:8] == b'XA' else 0
        full = path + '/' + name
        if flags & 2:
            out.append((full, ext, sz, 'DIR', xa_attr)); walk(f, ext, sz, full, out)
        else:
            out.append((full, ext, sz, 'FILE', xa_attr))
f = open(sys.argv[1], 'rb')
pvd = user(f, 16)
root = pvd[156:156+34]
rext = struct.unpack_from('<I', root, 2)[0]; rsz = struct.unpack_from('<I', root, 10)[0]
print('volume:', pvd[40:72].decode().strip(), 'sectors:', struct.unpack_from('<I', pvd, 80)[0])
out = []; walk(f, rext, rsz, '', out)
for p, e, s, t, a in out:
    print(f'{t:4} lba={e:7} size={s:10} attr={a:04x} {p}')
if len(sys.argv) > 2:
    od = sys.argv[2]
    for p, e, s, t, a in out:
        dst = os.path.join(od, p.lstrip('/'))
        if t == 'DIR': os.makedirs(dst, exist_ok=True); continue
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        raw = (a & 0x3000) != 0 and not (a & 0x0800)  # Form2 / interleaved -> keep raw 2352 sectors
        with open(dst, 'wb') as o:
            n = (s + 2047)//2048
            if raw:
                for i in range(n): o.write(read_sector(f, e + i))
            else:
                buf = b''.join(user(f, e + i) for i in range(n)); o.write(buf[:s])
