# Splits A_FILE.BIN into its 32 members (A_FILE.HDT holds the start offsets).
# usage: afile_unpack.py game_dir out_dir
import sys, os, struct
g, o = sys.argv[1:3]
NAMES = ('gf.bin face.bin messege0.bin messege1.bin messege2.bin messege3.bin messege4.bin Font_all.tex DEBUG.bin '
 'sound.stm PdaSamp.bin GF_FARM.bin event_s.bin evch.bin Status.bin saveload.bin Slp.bin GF_MG1.bin MG1.bin GF_MG2.bin '
 'MG2.bin GF_MG3.bin MG3.bin GF_MG4.bin MG4.bin GF_MG5.bin MG5.bin GF_TITLE.bin GF_STAFF.bin MesEv.bin GF_swind.bin gf_mcard.bin').split()
h = open(os.path.join(g, 'A_FILE.HDT'), 'rb').read()
off = struct.unpack('<%dI' % (len(h) // 4), h)
f = open(os.path.join(g, 'A_FILE.BIN'), 'rb'); os.makedirs(o, exist_ok=True)
for i, n in enumerate(NAMES):
    f.seek(off[i]); d = f.read(off[i + 1] - off[i])
    open(os.path.join(o, '%02d_%s' % (i, n)), 'wb').write(d); print('%2d %08x %9d %s' % (i, off[i], len(d), n))
