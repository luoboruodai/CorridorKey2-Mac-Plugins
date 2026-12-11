# Installer packages

Double-click installers for Apple Silicon Macs. Each zip carries the built
plug-in, the shared local worker, a trimmed pinned CVT reference (runtime
`worker/` plus the model `setup/`), an unmodified arm64 `uv` binary and the
licence notices. Model weights are never bundled: the installer runs the
preserved CVT setup, which downloads them from the official publishers with
SHA-256 verification and CVT's licence prompt.

## Build

Build the AE and Nuke payloads and prepare the pinned CVT checkout first
(see the root README), then run:

```sh
installers/build-packages.sh
```

Outputs land in `dist/installers/` (git-ignored):

- `CorridorKey2-AE-macOS-arm64.zip`
- `CorridorKey2-Nuke17.1-macOS-arm64.zip`
- `SHA256SUMS.txt`

`UV_BIN` selects the `uv` executable to bundle (default: `command -v uv`);
`CK2_CVT_ROOT` selects the pinned CVT checkout. The build verifies the two
pinned CVT worker modules by SHA-256 before packaging. An optional first
argument changes the output directory.

## What an installer does

1. Requires macOS arm64; no sudo and no `git` needed on the user's machine.
2. Copies the shared runtime to
   `~/Library/Application Support/CorridorKey2-Mac-Plugins`
   (worker, trimmed CVT reference, `start-worker.command`,
   `Install CorridorKey Model.command`, `tools/setup-model.command`,
   `bin/uv`, licences).
3. AE: copies `CorridorKey 2.plugin` into the user-level MediaCore
   `Plug-ins/7.0` directory. Nuke: copies the node files into
   `~/.nuke/CorridorKey2-Mac-Plugins` and registers them in `~/.nuke/init.py`
   inside a marked block; any pre-existing file is backed up first, a marked
   block is replaced (not duplicated) on re-runs, and an unrelated existing
   CorridorKey configuration is left untouched.
4. Skips the model when `~/CorridorKey/ck2_setup.json` and its Python exist;
   otherwise offers to download it. `--no-model` installs only the plug-in
   side. `Install CorridorKey Model.command` in the runtime folder installs
   or resumes the model later with the same checksums and licence prompt.
5. Prints how to restart the host and start the worker. It never starts a
   persistent worker by itself (the model holds several GB of RAM).

The installers only write inside the current user's home directory. Nothing
is signed or notarized: macOS may require right-click -> Open on the
`.command` files.

## Windows status

There is **no Windows installer**, and one cannot be produced on this Mac:
the AE/Nuke binaries must be rebuilt with MSVC against the Windows AE SDK /
Nuke NDK, and the inference backend is CVT's Apple MPS adapter, which only
runs on macOS (a Windows port needs a different backend such as CUDA or
DirectML plus a new worker). Do not describe the macOS zips as cross-platform.
Windows users should use the official CorridorKey product
(https://corridorkey.com) until a real Windows port exists.
