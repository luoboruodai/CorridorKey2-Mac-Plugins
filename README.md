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
- CVT recommends **64 GB or more memory** for its temporal workflow. This development machine has 24 GB and has not completed real-model validation, so no smaller-memory support claim is made.
- After Effects or Nuke 17.1 with the corresponding native SDK/NDK for building. Nuke binaries must match the host's major/minor version.
- Internet and roughly 15 GB free disk for the one-time model/Python setup. Model weights are about 5 GB. A working `uv` executable is required by the setup wrapper.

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

The wrapper preserves CVT's licence prompt and SHA-256 verification. It creates `~/CorridorKey/CorridorKey2.0`, installs its private Python environment, downloads official model/foundation weights and asks CVT's worker to load the model on the Apple GPU. It refuses to overwrite an unrelated nonempty directory or mismatched source tree. A completed CVT installation at another absolute path can be supplied as the first argument. To use a different CVT checkout, set `CK2_CVT_ROOT`.

No commercial CorridorKey trial is downloaded. The setup fetches open-source code and weights from the publishers specified by the CVT installer.

## Build and use After Effects

Point `AE_SDK_ROOT` at a licensed After Effects SDK containing `Headers/AE_Effect.h`:

```sh
AE_SDK_ROOT=/path/to/ae-sdk native/ae/build.sh
```

The result is `dist/ae/CorridorKey 2.plugin`, an ad-hoc-signed arm64 bundle. Copy the complete bundle into the AE `Plug-ins` directory, save your work and restart AE yourself. No installer or host files are modified by the build.

Start the local worker in a terminal and leave it running:

```sh
bash tools/start-worker.command
```

The worker binds only `127.0.0.1:9765`. A custom `CK2_MODEL_DIR` (the CVT install folder, or its `CorridorKey2.0` child), `CK2_MODEL_PYTHON`, `CK2_CVT_ROOT` and `CORRIDORKEY_PORT` are supported. In AE, select **Working RGB** to match the project: `Scene-linear sRGB / Rec.709` or `sRGB (encoded)`. Other primaries, camera log, PQ and HLG are not auto-converted. Add **Keying → CorridorKey 2** to the footage layer.

## Build and use Nuke

```sh
NUKE_SDK=/path/to/Nuke17.1v2.app native/nuke/build.sh
```

Keep `dist/nuke/CorridorKey2.dylib`, `menu.py` and the shot-workflow files together. Add that directory to `NUKE_PATH` without replacing existing entries, then restart Nuke. The native node is under **Keyer → CorridorKey2**; the temporal shot entry and its installation/configuration are documented in [native/nuke/README.md](native/nuke/README.md).

The supplied Python/worker is intended for the same CVT Python environment as the AE effect. Nuke's shot adapter invokes it as a separate local process; Nuke's own Python is not required to host PyTorch.

## Verification status

- AE binary: rebuilt and passed isolated callback tests for all six combinations of 8/16/32 bpc and linear/encoded sRGB, including offset regions, padded rows, alpha/HDR, cancellation and missing-worker handling. PiPL resource 16000, entry-point exports, bundle architecture/signature and strict signature verification were checked.
- Shared frame transport: compiled and exercised with asymmetric pixel rows, signed/HDR values, straight alpha, malformed responses, invalid mattes and in-flight cancellation.
- Nuke native node: built against Nuke 17.1v2 NDK; independent synthetic-pixel checks cover a full-frame request, nonzero bounds, vertical orientation, source alpha and premultiplication. This machine's isolated Nuke launches exited 100 before loading the node while requesting licences.
- **Not yet demonstrated:** real AE/Nuke host discovery, real CorridorKey-weight inference through these integrations, or an end-to-end keyed shot. Synthetic callback/worker responses are transport tests, not evidence of model quality. No model weights were installed during source development, and no paid or trial plug-in is included.

Do not describe a successful compile, licence check or health endpoint as a successful key.

## Source and licence

Upstream and reference revisions:

- [CorridorKey 2.0](https://github.com/nikopueringer/CorridorKey2.0), `485f5e9ab759ead6138cc990776184b59d6ea971`.
- [Creative Video Tips / CVT CorridorKey 2](https://github.com/creativevideotips/cvt-corridorkey2), `9ac2b8c2928f9259b3b71851ce965cba3e798638`; supplies the Apple MPS adapter and shot worker.
- [CorridorKey 2.0 Nuke reference](https://github.com/gireshahid33/CorridorKey2.0-Nuke), `6bb58b1e7b603aae254d65ca5633fed2abf91850`; supplies the shot-node interaction and Read + Switch workflow being adapted for macOS.

This derivative retains the CorridorKey name and uses the **Corridor Key Licence 2.0** (CC BY-NC-SA 4.0 with additional terms), not a generic MIT/Apache/GPL licence. Read [LICENSE](LICENSE) and [CVT's notice](licenses/Creative-Video-Tips.txt). The original model was designed and trained by Zachary Harris with Niko Pueringer / Corridor Digital; CVT's Mac work is by Chadwick / Creative Video Tips.

The code must remain freely accessible; resale/repackaging and paid inference services are restricted. Commercial software integration requires the specified separate agreement, and organisations above the stated revenue threshold need per-user CorridorKey seats. The model weights and their foundation models retain their own licences. This project is unofficial and is not endorsed by Corridor Digital, Adobe or Foundry. The official supported product is at [corridorkey.com](https://corridorkey.com).
