# marksave.py <card.mcd> <out.mcd>: marks the first save on a card, so that it starts beside the farm's tree (src/port/card.c)
import sys
d = bytearray(open(sys.argv[1], 'rb').read()); e = next(i for i in range(1, 16) if d[i * 128] == 0x51) * 128
d[e + 64:e + 68] = b'TREE'; x = 0
for b in d[e:e + 127]: x ^= b
d[e + 127] = x; open(sys.argv[2], 'wb').write(d); print('marked', bytes(d[e + 10:e + 30]).rstrip(b'\0').decode())
