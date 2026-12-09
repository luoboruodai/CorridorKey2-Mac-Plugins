# Nuke 17.1 on Apple Silicon

Two entries are registered under **Keyer** when this directory is on `NUKE_PATH` on macOS arm64:

- **CorridorKey2 (Native Frame)** — the compiled SmartFX-like full-frame node. Start `tools/start-worker.command` in the repository first. `Despill` defaults to 0.5. Other channel layers pass through; output RGBA is premultiplied.
- **CorridorKey2 (Temporal Shot - Mac)** — the Group-based shot workflow. It runs CVT's temporal worker directly and does not need the single-frame HTTP worker.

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

Add the directory to `NUKE_PATH` without replacing existing entries, then restart Nuke. No `.nuke` profile or application bundle is changed by the build.

## Temporal shot

Complete the CVT model setup described in the root README. The shot process reads the same `CK2_CVT_ROOT`, `CK2_MODEL_DIR` and `CK2_MODEL_PYTHON` variables as the AE worker. From a source-tree build it can discover `.local/cvt-corridorkey2`; an installed standalone `dist/nuke` directory requires `CK2_CVT_ROOT` to be set explicitly before Nuke starts.

1. Connect an opaque, single-view, square-pixel plate to **Plate** (input 0). The first implementation deliberately rejects other view/pixel-aspect layouts instead of silently producing a mismatched sequence.
2. Choose an absolute **cache folder**. Every run creates a fresh `CorridorKey-shot-*` generation. Existing generations and exported Reads are not deleted or rewired. CVT's own disposable `cvt-work` directory is confined to the new generation.
3. Set the timeline range, or use **From input** / **Viewer in/out**. Negative timeline frames are reindexed for the worker; the result Read uses the original start frame.
4. Optionally connect a matte to **Hint** (input 1): first frame or every frame, alpha or red channel. Trust defaults to 0.5; white keeps the subject. CVT propagates the hint across its temporal windows.
5. Select **plate to model**:
   - **Viewer role (color_picking)** or **Texture role (matte_paint)**: OCIO transforms the working-linear plate to that display role. CVT clips display-fed input to 0–1. Returned foreground is encoded back to that display role and transformed to scene-linear.
   - **Working linear (no transform)**: pass the working RGB values directly, retaining HDR. The result remains in the working space.
6. Set **temporal window** to 0 for CVT's memory planner, or an explicit frame count. CVT chooses bf16/fp16 according to the Mac; the current adapter has no manual precision knob.
7. Press **Run shot**. Plate/hint EXRs render at full resolution with proxy temporarily disabled, then the separate CVT Python process runs the model on the Apple GPU. The job log is in the generation's `worker.log`. **Cancel** terminates the current local worker; already-written frames remain in that generation.

The worker writes straight, scene-linear RGBA with **no baked despill**. Output switching is immediate: premultiplied FG, straight FG, matte only, or original plate + predicted alpha. **Create Read + Switch** exports a separate result graph. A rerun creates a new generation and Read; the previous Read keeps its old sequence until the new job completes.

There is no automatic overwrite cleanup of the cache root. Retain or remove old generations according to your own storage policy.

## Verification boundary

The NDK node builds and its synthetic-pixel adapter checks full-frame requests, nonzero bounds, row order, source alpha, missing colour channels, premultiplication and cancellation. Shot job tests use the real local process launcher with synthetic EXRs. Actual Nuke discovery/render and real CorridorKey-weight output remain unverified on this development machine because Nuke licence acquisition exits before loading the node and model weights have not been installed. Do not treat those tests as host or model validation.
