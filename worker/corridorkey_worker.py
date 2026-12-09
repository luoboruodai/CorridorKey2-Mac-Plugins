#!/usr/bin/env python3
"""Local Apple Silicon single-frame worker for the native AE and Nuke effects."""
import argparse
import hashlib
import math
import os
import platform
import sys
import tempfile
import traceback
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path

MAX_PIXELS = 4096 * 2304
MAX_SIDE = 8192
DEFAULT_CVT = Path(__file__).resolve().parents[1] / '.local' / 'cvt-corridorkey2'
CVT_MODULES = {
    'ck2_mps.py': 'bb8416217aaf869813242b2b26932354a4f56fb88635079558f4dcdb28e004c2',
    'ck2_worker.py': '8df7c211fc77db3a065d9f9661fd99081f7eb98c62a938536df8944eb553cd9f',
}


def model_root(path):
    path = Path(path).expanduser().resolve()
    for candidate in (path, path / 'CorridorKey2.0'):
        if (candidate / 'corridorkey/runtime.py').is_file():
            return candidate
    raise ValueError(f'No CorridorKey 2 runtime under {path}. Run the CVT model setup first.')


def apply_cvt(cvt_root, precision):
    if sys.platform != 'darwin' or platform.machine() != 'arm64':
        raise RuntimeError('This worker requires Apple Silicon macOS')
    folder = Path(cvt_root).expanduser().resolve() / 'worker'
    for name, digest in CVT_MODULES.items():
        path = folder / name
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != digest:
            raise ValueError(f'Expected pinned CVT module {path}; see README for the tested revision')
    os.environ.setdefault('PYTORCH_ENABLE_MPS_FALLBACK', '1')
    sys.path.insert(0, str(folder))
    import ck2_mps
    from ck2_worker import choose_precision, mac_brand
    precision = choose_precision(mac_brand()) if precision == 'auto' else precision
    ck2_mps.apply(precision)
    return precision


class InvalidFrame(ValueError):
    pass


class UpstreamKeyer:
    def __init__(self, upstream, cvt_root, precision='auto'):
        upstream = model_root(upstream)
        os.environ['HF_HUB_OFFLINE'] = '1'
        os.environ['TRANSFORMERS_OFFLINE'] = '1'
        os.environ['OPENCV_IO_ENABLE_OPENEXR'] = '1'
        self.precision = apply_cvt(cvt_root, precision)
        sys.path.insert(0, str(upstream))
        import cv2
        import numpy as np
        from corridorkey import runtime
        paths = runtime.RuntimePaths.from_package(upstream)
        paths.validate()
        if not cv2.haveImageWriter('.exr'):
            raise RuntimeError('CVT Python with float OpenEXR support is required')
        self.model = runtime.load_model(paths, device='mps')
        self.cv2, self.np, self.runtime = cv2, np, runtime

    def __call__(self, width, height, despill, data):
        cv2, np, runtime = self.cv2, self.np, self.runtime
        rgb = np.frombuffer(data, dtype='<f4').reshape(height, width, 3)
        if not np.isfinite(rgb).all():
            raise InvalidFrame('Input contains NaN or infinity')
        with tempfile.TemporaryDirectory(prefix='ck2-frame-') as scratch:
            root = Path(scratch)
            plate, output = root / 'plate', root / 'result'
            plate.mkdir()
            if not cv2.imwrite(str(plate / '000000.exr'), np.ascontiguousarray(rgb[:, :, ::-1]),
                               [cv2.IMWRITE_EXR_TYPE, cv2.IMWRITE_EXR_TYPE_FLOAT]):
                raise RuntimeError('Could not write float32 input plate')
            cfg = runtime.InferenceConfig(
                hann_chunk=1, hann_stride=1, num_frames=1, auto_vram=False,
                outputs={'cutout'}, frame_dir_linear=True, output_format='exr',
                exr_dtype='float', despill_strength=despill, temp_dir=root / 'scratch')
            runtime.run_inference(self.model, str(plate), str(output), cfg, runtime.WriterConfig(),
                                  initial_hint_path=None, hint_video_path=None)
            bgra = cv2.imread(str(output / 'plate_cutout_exr' / 'cutout_000000.exr'), cv2.IMREAD_UNCHANGED)
            if bgra is None or bgra.shape != (height, width, 4) or bgra.dtype != np.float32:
                raise RuntimeError('Expected a matching float32 cutout EXR')
            if not np.isfinite(bgra).all() or (bgra[:, :, 3] < 0).any() or (bgra[:, :, 3] > 1).any():
                raise RuntimeError('Cutout contains invalid color or alpha values')
            return np.ascontiguousarray(bgra[:, :, [2, 1, 0, 3]], dtype='<f4').tobytes()


class FrameHandler(BaseHTTPRequestHandler):
    timeout = 30

    def reply(self, status, body, mime='text/plain; charset=utf-8'):
        self.send_response(status)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == '/health':
            self.reply(200, b'CorridorKey worker v1 ready (local Apple MPS)\n')
        else:
            self.reply(404, b'Unknown path')

    def do_POST(self):
        if self.path != '/v1/frame':
            return self.reply(404, b'Unknown path')
        if self.headers.get('Content-Type') != 'application/octet-stream':
            return self.reply(415, b'Expected a binary float32 frame')
        try:
            w, h = int(self.headers['X-CK-Width']), int(self.headers['X-CK-Height'])
            despill, length = float(self.headers['X-CK-Despill']), int(self.headers['Content-Length'])
            if not (0 < w <= MAX_SIDE and 0 < h <= MAX_SIDE and w*h <= MAX_PIXELS):
                raise InvalidFrame('Unsupported frame dimensions')
            if not math.isfinite(despill) or not 0 <= despill <= 1 or length != w*h*12:
                raise InvalidFrame('Invalid despill or input byte count')
        except (ValueError, TypeError, OverflowError):
            return self.reply(400, b'Invalid or missing dimensions, despill or Content-Length')
        try:
            data = self.rfile.read(length)
            if len(data) != length:
                raise InvalidFrame('Incomplete frame')
            rgba = self.server.key_frame(w, h, despill, data)
            if len(rgba) != w*h*16:
                raise RuntimeError('Wrong RGBA byte count from backend')
        except InvalidFrame as exc:
            return self.reply(400, str(exc).encode('utf-8'))
        except TimeoutError:
            return self.reply(408, b'Frame upload timed out')
        except Exception as exc:
            traceback.print_exc()
            return self.reply(500, str(exc).encode('utf-8', errors='replace')[:768])
        try:
            self.reply(200, rgba, 'application/octet-stream')
        except (BrokenPipeError, ConnectionResetError):
            pass


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--upstream', type=Path, default=os.getenv('CK2_MODEL_DIR', '~/CorridorKey'))
    parser.add_argument('--cvt-root', type=Path, default=os.getenv('CK2_CVT_ROOT', DEFAULT_CVT))
    parser.add_argument('--precision', choices=('auto', 'bf16', 'fp16', 'fp32'), default='auto')
    parser.add_argument('--port', type=int, default=os.getenv('CORRIDORKEY_PORT', '9765'))
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error('--port must be in 1..65535')
    with HTTPServer(('127.0.0.1', args.port), FrameHandler, bind_and_activate=False) as server:
        server.request_queue_size = 32
        server.server_bind()
        server.key_frame = UpstreamKeyer(args.upstream, args.cvt_root, args.precision)
        server.server_activate()
        print(f'CorridorKey worker ready on 127.0.0.1:{args.port} (MPS, {server.key_frame.precision}); Ctrl+C to stop.', flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == '__main__':
    main()
