# CorridorKey 2 · Mac AE / Nuke Plugins

**Unofficial Apple Silicon integrations of CorridorKey 2 for Adobe After Effects and Nuke.** Built from source, not a repackaged commercial plugin. The model runs on the Mac's own Apple GPU; no NVIDIA machine, SSH tunnel or paid inference service is required.

This is a **development source tree**, not a claim of completed production validation. Plug-ins, weights, host SDKs and reference repositories are kept separate. No model weights, footage, host SDKs or generated installers are committed.

## What is implemented

- **After Effects:** a native SmartFX effect, `Keying → CorridorKey 2`. Supports CPU rendering at 8/16/32 bpc, scene-linear sRGB/Rec.709 or encoded sRGB, padded rows and region-of-interest requests. Despill defaults to 0.5. Current-frame inference returns premultiplied RGBA and multiplies the predicted matte by source alpha.
- **Nuke 17.1:** a native `CorridorKey2` graph node for current-frame inference, plus the shot workflow adapted from the reference Nuke project. The shot workflow uses full-range temporal windows, optional first/every-frame hints and a Read + Switch result graph. See [Nuke notes](native/nuke/README.md) for its exact controls and build/install entry.
- **Apple GPU backend:** reuses the pinned Creative Video Tips (CVT) MPS adapter and worker against the unmodified, pinned CorridorKey 2 runtime. Both reference projects use CorridorKey commit `485f5e9ab759ead6138cc990776184b59d6ea971`.

AE current-frame rendering is not the same as full-shot temporal inference. Use the Nuke shot workflow, or the reference CVT shot job, when temporal consistency matters.

## Requirements

- Apple Silicon Mac; macOS 14 or newer recommended, matching the CVT reference.
- CVT recommends **64 GB or more memory** for its temporal workflow. Single-frame keying with real weights has been verified on a 24 GB M5 Pro (bf16). **On 24 GB Macs, stop the single-frame worker (`start-worker.command`) before running Nuke's Temporal Shot**, so two copies of the model do not exhaust CVT's memory budget.
- After Effects or Nuke 17.1 with the corresponding native SDK/NDK for building. Nuke binaries must match the host's major/minor version (tested with a licensed Nuke 17.1v2) and require a matching Nuke 17.1 licence. After Effects must be restarted after installing the plug-in bundle.
- Internet and roughly 15 GB free disk for the one-time model/Python setup. Model weights are about 5 GB. A working `uv` executable is required by the setup wrapper.

## One-click installer packages (macOS)

Prebuilt double-click installers can be assembled with:

```sh
installers/build-packages.sh
```

This produces `dist/installers/CorridorKey2-AE-macOS-arm64.zip` and `CorridorKey2-Nuke17.1-macOS-arm64.zip` (plus SHA-256 sums). Each zip carries the built plug-in, the shared worker, a trimmed pinned CVT reference and an unmodified arm64 `uv`; no model weights, SDKs or footage are bundled. On an Apple Silicon Mac the user unzips and double-clicks `Install CorridorKey 2 AE.command` or `Install CorridorKey 2 Nuke.command`: it copies the runtime and plug-in into the user's home (no sudo or git required), registers Nuke in `~/.nuke/init.py` with a backup and an idempotent marked block, then offers to download the official model through the preserved CVT setup. `--no-model` skips the download; `Install CorridorKey Model.command` in the installed runtime resumes it later. The installer never starts a persistent worker by itself.

Package assembly, the exact layout and the sandbox test coverage are documented in [installers/README.md](installers/README.md). **There is no Windows installer:** the native binaries and the Apple MPS backend are macOS-only, so a Windows package requires a separate MSVC build and a different inference backend.

## Prepare the model on this Mac

Clone the pinned CVT reference into the private dependency directory:

```sh
mkdir -p .local
git clone https://github.com/creativevideotips/cvt-corridorkey2.git .local/cvt-corridorkey2
git -C .local/cvt-corridorkey2 checkout 9ac2b8c2928f9259b3b71851ce965cba3e798638
```

Run the interactive setup:

```sh
bash tools/setup-model.command
```

The wrapper preserves CVT's licence prompt and SHA-256 verification. It creates `~/CorridorKey/CorridorKey2.0`, installs its private Python environment, downloads official model/foundation weights and asks CVT's worker to load the model on the Apple GPU. It refuses to overwrite an unrelated nonempty directory or mismatched source tree. If setup is interrupted after the source download, running the same command again resumes in place once `CorridorKey2.0` matches CVT's source checksums; CVT keeps any partial Python/weight downloads and verifies every file before finishing. An installation folder can be supplied as the first argument. To use a different CVT checkout, set `CK2_CVT_ROOT`.

No commercial CorridorKey trial is downloaded. The setup fetches open-source code and weights from the publishers specified by the CVT installer.

## Build and use After Effects

Point `AE_SDK_ROOT` at a licensed After Effects SDK containing `Headers/AE_Effect.h`:

```sh
AE_SDK_ROOT=/path/to/ae-sdk native/ae/build.sh
```

The result is `dist/ae/CorridorKey 2.plugin`, an ad-hoc-signed arm64 bundle. Copy the complete bundle into the AE `Plug-ins` directory, save your work and **restart After Effects** yourself; AE only discovers newly installed plug-ins at launch. No installer or host files are modified by the build.

Start the local worker in a terminal and leave it running:

```sh
bash tools/start-worker.command
```

The worker binds only `127.0.0.1:9765`. A custom `CK2_MODEL_DIR` (the CVT install folder, or its `CorridorKey2.0` child), `CK2_MODEL_PYTHON`, `CK2_CVT_ROOT` and `CORRIDORKEY_PORT` are supported. In AE, select **Working RGB** to match the project: `Scene-linear sRGB / Rec.709` or `sRGB (encoded)`. Other primaries, camera log, PQ and HLG are not auto-converted. Add **Keying → CorridorKey 2** to the footage layer.

## Build and use Nuke

```sh
NUKE_SDK=/path/to/Nuke17.1v2.app native/nuke/build.sh
```

Keep `dist/nuke/CorridorKey2.dylib`, `menu.py` and the shot-workflow files together. Add that directory to `NUKE_PATH` without replacing existing entries, then restart Nuke (a matching Nuke 17.1 installation and licence are required). The native node is under **Keyer → CorridorKey2**; the temporal shot entry and its installation/configuration are documented in [native/nuke/README.md](native/nuke/README.md).

The supplied Python/worker is intended for the same CVT Python environment as the AE effect. Nuke's shot adapter invokes CVT's temporal worker as a separate local process; Nuke's own Python is not required to host PyTorch. On 24 GB Macs, avoid holding two copies of the model at once for large shots, and see [native/nuke/README.md](native/nuke/README.md) if CVT's `vm_stat` memory guard triggers while other apps hold compressed RAM.

## Verification status

Checked on an Apple M5 Pro (24 GB unified memory) with Python 3.12.14 / PyTorch 2.15.0 (bf16):

- Model setup and worker: official CorridorKey 2 weights and all 34 files listed by CVT passed SHA-256 verification. Real-model inference through the local HTTP worker succeeded on a 960×540 green-screen photo (~17 s cold; ~3.4–3.9 s per warm frame from Nuke).
- Nuke 17.1v2 native and Temporal Shot nodes: verified in a licensed Nuke 17.1v2 session with real weights. The native node rendered a 32-bit float EXR matching direct worker output (mean 0.18699 vs 0.1870). The Temporal Shot workflow (2 frames, `temporal_window=2`, Viewer `color_picking` role) produced float32 premultiplied EXRs matching the native frame's alpha (MAE 0.000131, correlation 0.999998), exported Read + Switch output matched the Group bit-for-bit, and earlier cache generations were preserved. Independent synthetic-pixel checks cover full-frame requests, nonzero bounds, vertical orientation, source alpha and premultiplication.
- After Effects 26.5: after copying the bundle and restarting AE, `app.effects` reports matchName `io.corridorkey2.ae.keyer`. Driving the installed `CorridorKey 2.plugin` bundle directly through its SmartFX entry points (32-bpc scene-linear, nonzero input/output origins, padded rows, upstream bounds expansion) against the real MPS worker keyed the same 960×540 plate in ~3.5 s warm: alpha mean 0.18714 vs the Nuke native node's 0.18699 (alpha MAE 0.000704, premultiplied RGB MAE 0.000493, strictly premultiplied). The binary also passed isolated callback tests for all six combinations of 8/16/32 bpc and linear/encoded sRGB, including offset regions, padded rows, alpha/HDR, cancellation and missing-worker handling; PiPL resource 16000, entry-point exports, bundle architecture and strict signature verification were checked.
- Shared frame transport: compiled and exercised with asymmetric pixel rows, signed/HDR values, straight alpha, malformed responses, invalid mattes and in-flight cancellation.
- **Not yet demonstrated:** an interactive comp render inside the After Effects GUI (or `aerender` on a saved `.aep`) — AE's GUI on the test machine had a user project open, and a standalone `-noui` / Render Engine launch waits for a project file rather than running `-r` scripts without one. Direct-binary SmartFX and synthetic callback tests do not exercise AE's own render queue, so a quick check in an AE comp is still recommended. Synthetic callback/transport tests alone are not evidence of model quality, and broader host/GPU validation is still needed. No model weights, footage or paid/trial plug-ins are included in this repository.

Do not describe a successful compile, licence check or health endpoint as a successful key.

## Source and licence

Upstream and reference revisions:

- [CorridorKey 2.0](https://github.com/nikopueringer/CorridorKey2.0), `485f5e9ab759ead6138cc990776184b59d6ea971`.
- [Creative Video Tips / CVT CorridorKey 2](https://github.com/creativevideotips/cvt-corridorkey2), `9ac2b8c2928f9259b3b71851ce965cba3e798638`; supplies the Apple MPS adapter and shot worker.
- [CorridorKey 2.0 Nuke reference](https://github.com/gireshahid33/CorridorKey2.0-Nuke), `6bb58b1e7b603aae254d65ca5633fed2abf91850`; supplies the shot-node interaction and Read + Switch workflow being adapted for macOS.

This derivative retains the CorridorKey name and uses the **Corridor Key Licence 2.0** (CC BY-NC-SA 4.0 with additional terms), not a generic MIT/Apache/GPL licence. Read [LICENSE](LICENSE) and [CVT's notice](licenses/Creative-Video-Tips.txt). The original model was designed and trained by Zachary Harris with Niko Pueringer / Corridor Digital; CVT's Mac work is by Chadwick / Creative Video Tips.

The code must remain freely accessible; resale/repackaging and paid inference services are restricted. Commercial software integration requires the specified separate agreement, and organisations above the stated revenue threshold need per-user CorridorKey seats. The model weights and their foundation models retain their own licences. This project is unofficial and is not endorsed by Corridor Digital, Adobe or Foundry. The official supported product is at [corridorkey.com](https://corridorkey.com).
