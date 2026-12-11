"""Local file contract for Creative Video Tips' CorridorKey 2 worker (no Nuke/torch imports)."""
from dataclasses import dataclass
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile


CVT_PIN = "9ac2b8c2928f9259b3b71851ce965cba3e798638"
_CVT_FILES = {
    "ck2_worker.py": "8df7c211fc77db3a065d9f9661fd99081f7eb98c62a938536df8944eb553cd9f",
    "ck2_mps.py": "bb8416217aaf869813242b2b26932354a4f56fb88635079558f4dcdb28e004c2",
    "ck2_progress.py": "2a5bc347f80b7ff6aedfdb78ea3a487597b3d4263af58f73e1c77ba800bcd097",
}
PATTERN = "%08d.exr"
COLOURS = {"Viewer role (color_picking)": "color_picking", "Texture role (matte_paint)": "matte_paint",
           "Working linear (no transform)": None}


def local_path(value, label):
    path = Path(value).expanduser()
    if not path.is_absolute():
        raise ValueError(f"Set {label} to an absolute local path.")
    return path


@dataclass(frozen=True)
class Runtime:
    python: Path
    worker: Path
    model: Path

    @classmethod
    def configured(cls):
        cvt = os.environ.get("CK2_CVT_ROOT")
        if not cvt:
            package = Path(__file__).resolve().parent
            workspace = package.parent.parent
            if package != workspace / "dist/nuke" or not (workspace / "native/nuke/build.sh").is_file():
                raise ValueError("Set CK2_CVT_ROOT to the local cvt-corridorkey2 checkout.")
            cvt = workspace / ".local/cvt-corridorkey2"
        scripts = local_path(cvt, "CK2_CVT_ROOT") / "worker"
        for name, digest in _CVT_FILES.items():
            path = scripts / name
            if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != digest:
                raise ValueError(f"Expected {path} from CVT revision {CVT_PIN} (CK2_CVT_ROOT).")
        root = local_path(os.environ.get("CK2_MODEL_DIR", "~/CorridorKey"), "CK2_MODEL_DIR")
        python = local_path(os.environ.get("CK2_MODEL_PYTHON", root / ".venv/bin/python"), "CK2_MODEL_PYTHON")
        if not python.is_file() or not os.access(python, os.X_OK):
            raise ValueError(f"No executable model Python at {python} (CK2_MODEL_PYTHON).")
        model = root if (root / "corridorkey/runtime.py").is_file() else root / "CorridorKey2.0"
        if not (model / "corridorkey/runtime.py").is_file():
            raise ValueError(f"No CorridorKey 2 model checkout under {root} (CK2_MODEL_DIR).")
        if not any((model / "weights" / ("corridorkey_v2" + ext)).is_file() for ext in (".safetensors", ".pt")):
            raise ValueError(f"No local CorridorKey 2 weights in {model / 'weights'}. Complete model setup first.")
        return cls(python, scripts / "ck2_worker.py", model)


def check_sequence(folder, count):
    names = {PATTERN % i for i in range(count)}
    files = [p for p in folder.iterdir() if not p.name.startswith(".")]
    if {p.name for p in files} != names:
        raise ValueError(f"Incomplete or unexpected sequence in {folder}; expected {count} frames from zero.")
    for frame in files:
        if frame.is_symlink() or not frame.is_file():
            raise ValueError(f"Not a regular EXR: {frame}")
        with frame.open("rb") as f:
            if f.read(4) != b"\x76\x2f\x31\x01":
                raise ValueError(f"Not an EXR: {frame}")


@dataclass(frozen=True)
class Shot:
    directory: Path
    first: int
    count: int
    colour: str
    hint: str
    strength: float
    window: int
    allow_compressed_memory: bool = False

    @classmethod
    def new(cls, cache, first, last, colour, hint, strength, window, allow_compressed_memory=False):
        count = last - first + 1
        if not 1 <= count <= 100_000_000:
            raise ValueError("Choose a nonempty range that fits an eight-digit sequence.")
        if colour not in COLOURS or hint not in ("none", "first", "every") or not 0 <= strength <= 1:
            raise ValueError("Invalid model colour, hint mode or hint strength.")
        if window < 0:
            raise ValueError("Window must be 0 (automatic) or a positive frame count.")
        window = min(window, count) if window else 0
        root = local_path(cache, "cache folder").resolve()
        if any(c in str(root) for c in "[]%#$*?\\\r\n"):
            raise ValueError("Choose a cache path without expression, sequence or wildcard characters ([]%#$*?\\).")
        root.mkdir(parents=True, exist_ok=True)
        directory = Path(tempfile.mkdtemp(prefix="CorridorKey-shot-", dir=root))
        for sub in ("plate", "hint", "result"):
            (directory / sub).mkdir()
        return cls(directory, first, count, colour, hint, strength, window, bool(allow_compressed_memory))

    def launch(self, runtime, gui):
        check_sequence(self.directory / "plate", self.count)
        check_sequence(self.directory / "hint", {"none": 0, "first": 1, "every": self.count}[self.hint])
        out, work = self.directory / "result", self.directory / "cvt-work"
        if work.exists() or work.is_symlink() or out.is_symlink() or any(out.iterdir()):
            raise ValueError(f"Refusing to reuse scratch or output in {self.directory}.")
        hint = {"mode": self.hint, "strength": self.strength, "carry": True}
        if self.hint != "none":
            hint["dir"] = str(self.directory / "hint")
        spec = {"model_dir": str(runtime.model), "frames_dir": str(self.directory / "plate"),
                "work_dir": str(work), "output_dir": str(out), "output_names": [PATTERN % i for i in range(self.count)],
                "input_linear": COLOURS[self.colour] is None, "hint": hint, "window": self.window or "auto",
                "skip_memory_check": self.allow_compressed_memory,
                "precision": "auto", "private": True, "title": f"CorridorKey | {self.first}–{self.first+self.count-1}"}
        job = self.directory / "job.json"
        with job.open("x", encoding="utf-8") as f:
            json.dump(spec, f, indent=2)
        env = {k: v for k, v in os.environ.items() if k not in ("PYTHONPATH", "PYTHONHOME", "PYTHONUSERBASE", "PYTHONSTARTUP", "__PYVENV_LAUNCHER__")}
        env.update(PYTHONNOUSERSITE="1", PYTHONDONTWRITEBYTECODE="1", PYTORCH_ENABLE_MPS_FALLBACK="1",
                   HF_HUB_OFFLINE="1", TRANSFORMERS_OFFLINE="1", OPENCV_IO_ENABLE_OPENEXR="1")
        if not gui:
            env["CK2_NO_WINDOW"] = "1"
        with (self.directory / "worker.log").open("xb") as log:
            return subprocess.Popen([str(runtime.python), "-B", "-u", str(runtime.worker), "run", str(job)],
                                    cwd=runtime.model, env=env, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)

    def result(self, returncode):
        if returncode:
            raise RuntimeError(f"CVT worker exited {returncode}. See {self.directory / 'worker.log'}")
        check_sequence(self.directory / "result", self.count)
        return str(self.directory / "result" / PATTERN)
