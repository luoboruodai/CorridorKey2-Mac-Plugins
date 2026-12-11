CorridorKey 2 - Mac installer package (unofficial, Apple Silicon arm64)
====================================================================

WHAT THIS INSTALLS
- The native plug-in for your host (After Effects, or Nuke 17.1).
- The shared local Apple GPU worker and pinned CVT reference files in
  ~/Library/Application Support/CorridorKey2-Mac-Plugins
- The official CorridorKey 2 model and a private Python environment in
  ~/CorridorKey (downloaded during setup; about 5 GB, internet required).

HOW TO INSTALL
1. Keep this folder intact (the installer needs its lib and payload folders).
2. Double-click "Install CorridorKey 2 AE.command" (After Effects) or
   "Install CorridorKey 2 Nuke.command" (Nuke 17.1).
   If macOS blocks it, right-click -> Open, or run it from Terminal with bash.
3. Confirm the model download when asked. The CVT licence prompt and SHA-256
   verification are preserved. An interrupted download can be resumed by
   double-clicking "Install CorridorKey Model.command" in the runtime folder
   above. To install only the plug-in, run the installer with --no-model.
4. Restart your host application (save your work first).

BEFORE RENDERING
Start the local worker and leave it running:
  ~/Library/Application Support/CorridorKey2-Mac-Plugins/start-worker.command
It listens on 127.0.0.1:9765 only and loads the model onto the Apple GPU.

IN AFTER EFFECTS
Apply Keying -> CorridorKey 2. Set Working RGB to match the project:
Scene-linear sRGB / Rec.709, or sRGB (encoded). Other primaries, log, PQ and
HLG are not auto-converted.

IN NUKE 17.1 (matching licence required)
Keyer -> CorridorKey2 (Native Frame) for the current frame.
Keyer -> CorridorKey2 (Temporal Shot - Mac) for a whole shot.
On 24 GB Macs, stop start-worker.command before running a Temporal Shot so
two copies of the model are not held in memory. If CVT's memory guard trips
while other apps hold compressed RAM, see the node's compressed-RAM opt-in.

NOTES
- No model weights are bundled in this package; they are fetched from the
  official publishers by the preserved CVT setup with checksum verification.
- Corridor Key Licence 2.0 (CC BY-NC-SA 4.0 with additional terms) applies;
  see the bundled LICENSE and Creative-Video-Tips.txt. uv is redistributed
  under the MIT terms in uv-MIT.txt.
- Unofficial project; not endorsed by Corridor Digital, Adobe or Foundry.
  The official supported product is at https://corridorkey.com
