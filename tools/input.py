# builds an HMBTN_INPUT script: input.py "1000:start,1100:start" "1300-9000/24:cross+start" ...
# A-B/S:x+y presses x, y in turn every S blanks from A to B
import sys, re
o = []
for a in sys.argv[1:]:
    m = re.match(r'(\d+)-(\d+)/(\d+):(.*)', a)
    if not m: o.append(a); continue
    b = m[4].split('+')
    for k, t in enumerate(range(int(m[1]), int(m[2]), int(m[3]))): o.append('%d:%s' % (t, b[k % len(b)]))
print(','.join(o))
