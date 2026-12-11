# Nuke 17.1 on Apple Silicon

Two entries are registered under **Keyer** when this directory is on `NUKE_PATH` on macOS arm64:

- **CorridorKey2 (Native Frame)** — the compiled SmartFX-like full-frame node. Start `tools/start-worker.command` in the repository first. `Despill` defaults to 0.5. Other channel layers pass through; output RGBA is premultiplied.
- **CorridorKey2 (Temporal Shot - Mac)** — the Group-based shot workflow. It runs CVT's temporal worker directly and does not use the single-frame HTTP worker. **On 24 GB Macs, stop `start-worker.command` before running a shot** so only one copy of the model is loaded in memory.

## Build

Clone the exact reference used for graph excerpts, then run the build script:

```sh
mkdir -p .local
git clone https://github.com/gireshahid33/CorridorKey2.0-Nuke.git .local/CorridorKey2.0-Nuke
git -C .local/CorridorKey2.0-Nuke checkout 6bb58b1e7b603aae254d65ca5633fed2abf91850
NUKE_SDK=/path/to/Nuke17.1v2.app native/nuke/build.sh
```

`NUKE_SDK` may also be the app's `Contents/MacOS` directory. The script verifies the pinned graph source by SHA-256, generates `ck2_shot_graph.py` and copies its licence, compiles the arm64 NDK node, and stages everything under `dist/nuke`. An alternative reference checkout can be supplied with `CK2_NUKE_REF_ROOT`, but its bytes must match the tested revision.

Keep these installed files together:

- `CorridorKey2.dylib`
- `menu.py`
- `ck2_shot.py`
- `ck2_shot_job.py`
- `ck2_shot_graph.py`
- `CorridorKey-Nuke-LICENSE.txt`

Add the directory to `NUKE_PATH` without replacing existing entries, then restart Nuke. No `.nuke` profile or application bundle is changed by the build. `CorridorKey2.dylib` must be built against the same Nuke major/minor version as the host (17.1v2 above) and requires a matching Nuke 17.1 licence.

## Temporal shot

Complete the CVT model setup described in the root README. The shot process reads the same `CK2_CVT_ROOT`, `CK2_MODEL_DIR` and `CK2_MODEL_PYTHON` variables as the AE worker. From a source-tree build it can discover `.local/cvt-corridorkey2`; an installed standalone `dist/nuke` directory requires `CK2_CVT_ROOT` to be set explicitly before Nuke starts.

**Memory on 24 GB Macs:** for large shots, stop the single-frame HTTP worker (`start-worker.command`) before pressing **Run shot** so only one copy of the model is loaded. CVT's planner estimates free RAM from `vm_stat` (ignoring macOS compressed memory held by apps such as After Effects) plus an 8 GB HD baseline; on a 24 GB Mac with AE open this can abort even HD `window=1`, although measured MPS peak at 960×540 (`window=1–2`) was ~5.5–6.7 GB. If other apps hold compressed RAM and the shot is short/HD, enable **Run when apps hold compressed RAM (24 GB Macs)** on the node (off by default; it sets CVT's `skip_memory_check` flag in the job file without modifying CVT's files). Physical memory limits still apply.

1. Connect an opaque, single-view, square-pixel plate to **Plate** (input 0). The first implementation deliberately rejects other view/pixel-aspect layouts instead of silently producing a mismatched sequence.
2. Choose an absolute **cache folder**. Every run creates a fresh `CorridorKey-shot-*` generation. Existing generations and exported Reads are not deleted or rewired. CVT's own disposable `cvt-work` directory is confined to the new generation.
3. Set the timeline range, or use **From input** / **Viewer in/out**. Negative timeline frames are reindexed for the worker; the result Read uses the original start frame.
4. Optionally connect a matte to **Hint** (input 1): first frame or every frame, alpha or red channel. Trust defaults to 0.5; white keeps the subject. CVT propagates the hint across its temporal windows.
5. Select **plate to model**:
   - **Viewer role (color_picking)** or **Texture role (matte_paint)**: OCIO transforms the working-linear plate to that display role. CVT clips display-fed input to 0–1. Returned foreground is encoded back to that display role and transformed to scene-linear.
   - **Working linear (no transform)**: pass the working RGB values directly, retaining HDR. The result remains in the working space.
6. Set **temporal window** to 0 for CVT's memory planner, or an explicit frame count (values larger than the shot length are clamped to the shot length, matching CVT). CVT chooses bf16/fp16 according to the Mac; the current adapter has no manual precision knob.
7. Press **Run shot**. Plate/hint EXRs render at full resolution with proxy temporarily disabled, then the separate CVT Python process runs the model on the Apple GPU. The job log is in the generation's `worker.log`. **Cancel** terminates the current local worker; already-written frames remain in that generation.

The worker writes straight, scene-linear RGBA with **no baked despill**. Output switching is immediate: premultiplied FG, straight FG, matte only, or original plate + predicted alpha. **Create Read + Switch** exports a separate result graph. A rerun creates a new generation and Read; the previous Read keeps its old sequence until the new job completes.

There is no automatic overwrite cleanup of the cache root. Retain or remove old generations according to your own storage policy.

## Verification boundary

- **Native frame node:** verified in a licensed Nuke 17.1v2 session on an M5 Pro (24 GB, bf16) with official CorridorKey 2 weights: rendering a 960×540 green-screen photo produced a 32-bit float EXR whose alpha matched direct worker inference (mean 0.18699 vs 0.1870, ~3.4–3.9 s per warm frame). Synthetic-pixel adapter tests additionally cover nonzero bounds, row order, source alpha, missing colour channels, premultiplication and cancellation.
- **Temporal Shot node:** verified end to end in Nuke 17.1v2 on the same plate (2 frames, `temporal_window=2`, Viewer `color_picking` role). Float32 premultiplied EXR output matched the native frame's alpha (MAE 0.000131, correlation 0.999998), exported Read + Switch matched the Group output bit-for-bit, and prior cache generations were left untouched. On this 24 GB Mac, CVT's default `vm_stat` memory guard aborted while After Effects held compressed RAM; the end-to-end run used the node's compressed-RAM opt-in (measured MPS peak ~5.5–6.7 GB). Internal knob name is `temporal_window` (avoiding Nuke's reserved Group `window` knob).
