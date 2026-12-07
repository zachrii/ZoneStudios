"""Zone Studios Voice Cloner engine.

Runs inside the Voice Cloner's own Python (set up by setup.sh / setup.ps1) next to a pinned copy of
Applio (MIT, github.com/IAHispano/Applio) and Demucs (MIT). Zone Studios talks to it only through
command-line arguments and the lines it prints:
    PROGRESS <0..1> <text>    how far along the job is
    DONE <json>               the job finished; json lists the files it made
    ERROR <text>              the job failed; text is plain English for the user

    python zonevoice.py train   --applio DIR --voices DIR --name NAME [--epochs N] FILE...
    python zonevoice.py convert --applio DIR --voice DIR --out DIR [--pitch N] [--already-vocals] FILE
    python zonevoice.py warm    --applio DIR          (downloads the vocal splitter once, during setup)
Every job also takes --cancel-file PATH: when that file appears the job stops itself and everything it started.
"""
import argparse, json, os, re, shutil, subprocess, sys, tempfile

os.environ.setdefault("PYTORCH_ENABLE_MPS_FALLBACK", "1")   # Apple GPUs: run the few ops they lack on the CPU instead of failing
# keep downloaded models inside the Voice Cloner folder (next to this script), not scattered in the user's home
os.environ.setdefault("TORCH_HOME", os.path.join(os.path.dirname(os.path.abspath(__file__)), "cache", "torch"))

AUDIO = (".wav",)   # Zone Studios converts every format to WAV before calling us


def say(kind, *parts):
    print(kind, *parts, flush=True)


def progress(x, text):
    say("PROGRESS", f"{max(0.0, min(1.0, x)):.3f}", text)


def run(cmd, cwd, lo, hi, label, epochs=0):
    """Runs a step, streaming its output; moves the bar from lo to hi as training epochs finish."""
    p = subprocess.Popen(cmd, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace", bufsize=1)
    tail = []
    for line in p.stdout:
        line = line.rstrip()
        tail = (tail + [line])[-25:]
        m = re.search(r"epoch[=: ]+(\d+)", line, re.I) if epochs else None
        if m:
            progress(lo + (hi - lo) * min(1.0, int(m.group(1)) / epochs), f"{label}: round {m.group(1)} of {epochs}")
    if p.wait() != 0:
        sys.stderr.write("\n".join(tail) + "\n")
        raise RuntimeError(f"{label} failed. The last lines it printed are in the Voice Cloner log.")
    progress(hi, label + ": done")


def device():
    try:
        import torch
        if torch.cuda.is_available():
            return "cuda"
        if torch.backends.mps.is_available():
            return "mps"
    except Exception:
        pass
    return "cpu"


_demucs = None


def separate(files, work, lo, hi):
    """Splits each WAV into vocals and everything else with Demucs (htdemucs_ft). Returns [(vocals, rest)].
    Zone Studios hands us WAV copies, so no ffmpeg is needed: soundfile reads and writes everything."""
    global _demucs
    import numpy as np, soundfile, soxr, torch
    from demucs.apply import apply_model
    from demucs.pretrained import get_model
    dev = device()
    if _demucs is None:
        progress(lo, "Loading the vocal splitter")
        _demucs = get_model("htdemucs_ft").eval()
    model = _demucs
    out = []
    for i, f in enumerate(files):
        progress(lo + (hi - lo) * i / len(files), f"Pulling the vocal out of {os.path.basename(f)}")
        wav, sr = soundfile.read(f, always_2d=True, dtype="float32")
        if wav.shape[1] == 1:
            wav = np.repeat(wav, 2, axis=1)
        wav = np.ascontiguousarray(wav[:, :2])
        ms = model.samplerate
        x = torch.from_numpy(np.ascontiguousarray((soxr.resample(wav, sr, ms, quality="VHQ") if sr != ms else wav).T))
        ref = x.mean(0)
        mean, std = ref.mean(), ref.std() + 1e-8
        with torch.no_grad():
            try:
                s = apply_model(model, ((x - mean) / std)[None], device=dev, shifts=1, split=True, overlap=0.25, progress=False)[0]
            except Exception:
                if dev == "cpu":
                    raise
                s = apply_model(model, ((x - mean) / std)[None], device="cpu", shifts=1, split=True, overlap=0.25, progress=False)[0]
        vocals = (s[model.sources.index("vocals")] * std + mean).numpy().T
        if sr != ms:
            vocals = soxr.resample(vocals, ms, sr, quality="VHQ")
        n = min(len(vocals), len(wav))
        vocals = np.vstack([vocals[:n], np.zeros((len(wav) - n, 2), np.float32)])
        rest = wav - vocals    # the beat is the song minus the vocal, at the song's own rate, so nothing else in it changes
        stem = os.path.join(work, f"sep{i:03d}")
        vp, rp = stem + "_vocals.wav", stem + "_rest.wav"
        soundfile.write(vp, vocals, sr, subtype="FLOAT")
        soundfile.write(rp, rest, sr, subtype="FLOAT")
        out.append((vp, rp))
    progress(hi, "Vocals split")
    return out


def watch_cancel(path):
    """Stops this job and every process it started when Zone Studios asks (cancel file) or quits (parent gone)."""
    import threading, time
    parent = os.getppid()

    def loop():
        while True:
            time.sleep(0.5)
            gone = os.name != "nt" and os.getppid() != parent
            if gone or (path and os.path.exists(path)):
                try:
                    import psutil
                    for c in psutil.Process().children(recursive=True):
                        c.kill()
                except Exception:
                    pass
                say("ERROR", "Stopped.")
                os._exit(2)

    threading.Thread(target=loop, daemon=True).start()


def gpu_note():
    d = device()
    progress(0.0, {"cuda": "Using your NVIDIA graphics card", "mps": "Using your Mac's graphics chip"}.get(
        d, "No supported graphics card found: this will work, but slowly"))


def warm(a):
    # Applio saves its downloads relative to its own folder, so it has to run from there
    run([sys.executable, os.path.join(a.applio, "core.py"), "prerequisites", "--pretraineds-hifigan", "--models", "--no-exe"],
        a.applio, 0.0, 0.7, "Downloading the base voice models (about 1 GB)")
    progress(0.7, "Downloading the vocal splitter")
    from demucs.pretrained import get_model
    get_model("htdemucs_ft")
    say("DONE", json.dumps({"device": device()}))


def train(a):
    files = [f for f in a.files if f.lower().endswith(AUDIO) and os.path.isfile(f)]
    if not files:
        raise RuntimeError("Add at least one audio file of the voice.")
    name = re.sub(r"[^A-Za-z0-9 _-]", "", a.name).strip() or "voice"
    core = os.path.join(a.applio, "core.py")
    py = sys.executable
    gpu_note()
    with tempfile.TemporaryDirectory(prefix="zonevoice-") as work:
        vocals = files if a.already_vocals else [v for v, _ in separate(files, work, 0.0, 0.25)]
        data = os.path.join(work, "dataset")
        os.makedirs(data)
        for i, v in enumerate(vocals):
            dest = os.path.join(data, f"{i:03d}.wav")
            shutil.copy(v, dest)
        shutil.rmtree(os.path.join(a.applio, "logs", name), ignore_errors=True)
        cores = str(max(1, min(16, (os.cpu_count() or 4) - 1)))
        run([py, core, "preprocess", "--model-name", name, "--dataset-path", data, "--sample-rate", "48000",
             "--cpu-cores", cores, "--cut-preprocess", "Automatic", "--process-effects", "--normalization-mode", "post"],
            a.applio, 0.25, 0.3, "Cutting the vocals into clips")
        run([py, core, "extract", "--model-name", name, "--f0-method", "rmvpe", "--cpu-cores", cores, "--gpu", "0",
             "--sample-rate", "48000", "--embedder-model", "contentvec"], a.applio, 0.3, 0.4, "Learning the voice's pitch and tone")
        run([py, core, "train", "--model-name", name, "--total-epoch", str(a.epochs), "--save-every-epoch", "10",
             "--save-only-latest", "--sample-rate", "48000", "--batch-size", "8", "--gpu", "0", "--pretrained",
             "--index-algorithm", "Auto", "--vocoder", "HiFi-GAN"], a.applio, 0.4, 0.98, "Training", epochs=a.epochs)
        logs = os.path.join(a.applio, "logs", name)
        pths = sorted((f for f in os.listdir(logs) if f.endswith(".pth") and not f.startswith(("G_", "D_"))),
                      key=lambda f: os.path.getmtime(os.path.join(logs, f)))
        idx = [f for f in os.listdir(logs) if f.endswith(".index")]
        if not pths:
            raise RuntimeError("Training finished without a voice file. Try again with more vocals.")
        dest = os.path.join(a.voices, name)
        os.makedirs(dest, exist_ok=True)
        shutil.copy(os.path.join(logs, pths[-1]), os.path.join(dest, "voice.pth"))
        if idx:
            shutil.copy(os.path.join(logs, idx[0]), os.path.join(dest, "voice.index"))
        shutil.rmtree(logs, ignore_errors=True)   # the training checkpoints are hundreds of MB we no longer need
    say("DONE", json.dumps({"voice": dest}))


def match_level(ref_path, path):
    """Makes the new vocal as loud as the vocal it replaces (measured on the sung parts, not the gaps)."""
    import numpy as np, soundfile
    def loud(y):
        y = y if y.ndim == 1 else y.mean(1)
        n = 2048
        frames = np.sqrt(np.mean(y[: len(y) // n * n].reshape(-1, n) ** 2, axis=1) + 1e-12)
        top = frames[frames >= np.percentile(frames, 60)] if len(frames) else frames
        return float(np.sqrt(np.mean(top ** 2))) if len(top) else 0.0
    ref, _ = soundfile.read(ref_path, dtype="float32")
    y, sr = soundfile.read(path, dtype="float32")
    r, o = loud(ref), loud(y)
    if r > 1e-5 and o > 1e-5:
        soundfile.write(path, limit(y * (r / o), sr), sr, subtype="FLOAT")


def limit(y, sr, ceiling=0.98, ms=5.0):
    """Smooth look-ahead peak limiter: same loudness, peaks held under `ceiling` without clicks or clipping."""
    import numpy as np
    from scipy.ndimage import minimum_filter1d, uniform_filter1d
    peak = np.abs(y) if y.ndim == 1 else np.abs(y).max(axis=1)
    need = np.minimum(1.0, ceiling / np.maximum(peak, 1e-9))
    if need.min() >= 1.0:
        return y
    w = max(3, int(sr * ms / 1000) | 1)
    g = uniform_filter1d(minimum_filter1d(need, w, mode="nearest"), w, mode="nearest")   # never above what each sample needs
    g = np.minimum(g, need)
    return y * (g if y.ndim == 1 else g[:, None])


def convert(a):
    if not a.files:
        raise RuntimeError("Choose a song to convert.")
    f = a.files[0]
    pth = os.path.join(a.voice, "voice.pth")
    if not os.path.isfile(pth):
        raise RuntimeError("That voice has no model file. Train it again.")
    index = os.path.join(a.voice, "voice.index")
    os.makedirs(a.out, exist_ok=True)
    stem = os.path.splitext(os.path.basename(f))[0]
    gpu_note()
    with tempfile.TemporaryDirectory(prefix="zonevoice-") as work:
        if a.already_vocals:
            vocals, rest = f, None
        else:
            vocals, rest = separate([f], work, 0.0, 0.5)[0]
        sung = os.path.join(a.out, f"{stem} - {os.path.basename(a.voice)} vocal (AI voice).wav")
        run([sys.executable, os.path.join(a.applio, "core.py"), "infer", "--input-path", vocals, "--output-path", sung,
             "--pth-path", pth, "--index-path", index if os.path.isfile(index) else "", "--pitch", str(a.pitch),
             "--index-rate", "0.75", "--protect", "0.33", "--volume-envelope", "1", "--f0-method", "rmvpe",
             "--embedder-model", "contentvec", "--export-format", "WAV"], a.applio, 0.5 if rest else 0.0, 1.0, "Singing it in the new voice")
        match_level(vocals, sung)
        made = {"vocal": sung}
        if rest:
            beat = os.path.join(a.out, f"{stem} - instrumental.wav")
            shutil.copy(rest, beat)
            made["instrumental"] = beat
    say("DONE", json.dumps(made))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("job", choices=["train", "convert", "warm"])
    ap.add_argument("--applio", required=True)
    ap.add_argument("--voices")
    ap.add_argument("--name", default="voice")
    ap.add_argument("--epochs", type=int, default=200)
    ap.add_argument("--voice")
    ap.add_argument("--out")
    ap.add_argument("--pitch", type=int, default=0)
    ap.add_argument("--already-vocals", action="store_true")
    ap.add_argument("--cancel-file")
    ap.add_argument("files", nargs="*")
    a = ap.parse_intermixed_args()   # options may come before or after the file list
    try:
        watch_cancel(a.cancel_file)
        {"train": train, "convert": convert, "warm": warm}[a.job](a)
    except Exception as e:
        say("ERROR", str(e).replace("\n", " "))
        sys.exit(1)


if __name__ == "__main__":
    main()
