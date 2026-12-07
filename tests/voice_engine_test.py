# Voice Cloner engine script (Source/voice/zonevoice.py): argument order, level matching, the peak limiter.
# Run with the Voice Cloner's own Python (it has numpy, scipy, soundfile):
#   "<app data>/Voice Cloner/env/bin/python" tests/voice_engine_test.py
import os, sys, tempfile
import numpy as np, soundfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "Source", "voice"))
import zonevoice as zv

fails = 0


def check(ok, what):
    global fails
    print(("PASS  " if ok else "FAIL  ") + what)
    fails += 0 if ok else 1


# the app puts the file list last, after the options; argparse must still read every option
sys.argv = ["zonevoice.py", "convert", "--applio", "/a", "--voice", "/v", "--out", "/o", "--pitch", "-12", "--cancel-file", "/c", "/song.wav"]
seen = {}
zv.convert = lambda a: seen.update(vars(a))
zv.watch_cancel = lambda p: None
zv.main()
check(seen.get("files") == ["/song.wav"] and seen.get("pitch") == -12 and seen.get("cancel_file") == "/c", "options before the file list are all read (this broke every job once)")

sr = 48000
t = np.arange(sr * 2) / sr
quiet = 0.1 * np.sin(2 * np.pi * 220 * t)
hot = quiet.copy()
hot[sr // 2: sr // 2 + 200] *= 25          # a few loud peaks, 2.5 x full scale
out = zv.limit(hot.astype(np.float32), sr)
check(np.abs(out).max() <= 0.98 + 1e-6, "the limiter keeps every peak under full scale")
check(np.allclose(out[sr:], hot[sr:], atol=1e-6), "...and leaves the parts away from the peaks untouched")
check(np.array_equal(zv.limit(quiet.astype(np.float32), sr), quiet.astype(np.float32)), "audio already under the ceiling passes through unchanged")

with tempfile.TemporaryDirectory() as d:
    ref, new = os.path.join(d, "ref.wav"), os.path.join(d, "new.wav")
    soundfile.write(ref, 0.3 * np.sin(2 * np.pi * 330 * t), sr, subtype="FLOAT")
    soundfile.write(new, 0.03 * np.sin(2 * np.pi * 330 * t), sr, subtype="FLOAT")   # 20 dB quieter
    zv.match_level(ref, new)
    y, _ = soundfile.read(new)
    check(abs(20 * np.log10(np.sqrt(np.mean(y ** 2)) / np.sqrt(np.mean((0.3 * np.sin(2 * np.pi * 330 * t)) ** 2)))) < 0.1, "the new vocal comes back as loud as the one it replaces")

print(f"{fails} FAILED" if fails else "ALL PASS")
sys.exit(fails)
