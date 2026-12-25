# The thunder of the storm: a real one, made ready for the game.
#   python tools/thunder.py <recording> [assets/thunder.wav]          (needs ffmpeg)
# The recording is "Thunder, Close" by Fission9, https://freesound.org/people/Fission9/sounds/505113/
# (Creative Commons 0). It is cut to begin with the bang; what no speaker plays is taken out,
# and the roll after the bang is lifted, because the ear follows and a loudspeaker does not.
import sys, subprocess, wave
import numpy as np
R = 44100
x = np.frombuffer(subprocess.run(['ffmpeg', '-v', 'error', '-i', sys.argv[1], '-f', 's16le', '-ac', '2', '-ar', str(R), '-'], capture_output=True, check=True).stdout, '<i2').reshape(-1, 2).astype(float)
q = np.abs(x).max(1); on = max(0, int(np.argmax(q > 0.12 * q.max())) - int(0.004 * R)); x = x[on:on + int(8.2 * R)]
S = np.fft.rfft(x, axis=0); f = np.maximum(np.fft.rfftfreq(len(x), 1 / R), 1); x = np.fft.irfft(S / (1 + (45 / f) ** 4)[:, None], len(x), axis=0)

n = 64; m = len(x) // n; e = (np.abs(x).max(1) / np.abs(x).max())[:m * n].reshape(m, n).max(1)
for way, hz in ((range(m), 0.9), (range(m - 1, -1, -1), 14)):          # how loud it is just now: falls slowly, and knows the bang beforehand
    l = 0; k = np.exp(-2 * np.pi * hz * n / R)
    for i in way: l = max(e[i], l * k); e[i] = l
x *= np.interp(np.arange(len(x)), np.arange(m) * n + n / 2, np.maximum(e, 0.03) ** -0.55)[:, None]
x *= 2 / np.abs(x).max(); x = x / (1 + np.abs(x) ** 3) ** (1 / 3); x[-R:] *= (0.5 + 0.5 * np.cos(np.linspace(0, np.pi, R)))[:, None]
with wave.open(sys.argv[2] if len(sys.argv) > 2 else 'assets/thunder.wav', 'wb') as w:
    w.setnchannels(2); w.setsampwidth(2); w.setframerate(R); w.writeframes((x / np.abs(x).max() * 32000).astype('<i2').tobytes())
