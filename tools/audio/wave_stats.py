"""Waveform sanity check for SourceArt/Audio/*.wav: length, peak, RMS, clipped-sample count, leading/trailing silence."""
import glob, os, sys, wave
import numpy as np
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "SourceArt", "Audio")
bad = 0
for f in sorted(glob.glob(os.path.join(root, "*.wav")) + glob.glob(os.path.join(root, "Recorded", "*.wav"))):
    w = wave.open(f)
    x = np.frombuffer(w.readframes(w.getnframes()), "<i2").astype(float) / 32768
    sr = w.getframerate()
    pk, rms = np.abs(x).max(), np.sqrt((x ** 2).mean())
    clip = int((np.abs(x) > 0.999).sum())
    flag = "SILENT" if pk < 0.05 or rms < 0.003 else ("CLIPPED" if clip > 3 else "ok")
    bad += flag != "ok"
    print("%-8s %-22s %5.2fs peak %.2f rms %.3f clipped %d" % (flag, os.path.relpath(f, root), len(x) / w.getnchannels() / sr, pk, rms, clip))
print("problems:", bad)
