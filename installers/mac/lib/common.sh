# Shared functions for the double-click installers. Lives in <package>/lib/common.sh.
# Callers set -euo pipefail before sourcing this file.

CK2_PKG_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
CK2_PAYLOAD="$CK2_PKG_DIR/payload"
CK2_RUNTIME="$HOME/Library/Application Support/CorridorKey2-Mac-Plugins"
CK2_MODEL_HOME="$HOME/CorridorKey"
CK2_WITH_MODEL=1
for ck2_arg in "$@"; do
    case "$ck2_arg" in
        --no-model) CK2_WITH_MODEL=0 ;;
        *) printf 'Unknown option: %s (supported: --no-model)\n' "$ck2_arg" >&2; exit 2 ;;
    esac
done

ck2_say() { printf '%s\n' "$*"; }
ck2_die() { printf '\n[CorridorKey 2] Install failed: %s\n' "$*" >&2; exit 1; }

ck2_check_host() {
    [[ $(uname -s) == Darwin && $(uname -m) == arm64 ]] || ck2_die "this package requires an Apple Silicon Mac (macOS arm64)."
    [[ -d "$CK2_PAYLOAD/runtime" ]] || ck2_die "payload is missing. Keep the installer next to its lib and payload folders."
}

ck2_install_runtime() {
    mkdir -p "$CK2_RUNTIME"
    cp -R "$CK2_PAYLOAD/runtime/" "$CK2_RUNTIME/" || ck2_die "could not copy the shared worker files."
    chmod +x "$CK2_RUNTIME/start-worker.command" "$CK2_RUNTIME/Install CorridorKey Model.command" "$CK2_RUNTIME/bin/uv"
    ck2_say "  Shared worker, CVT reference and model tools -> $CK2_RUNTIME"
}

ck2_model_ready() {
    [[ -f "$CK2_MODEL_HOME/ck2_setup.json" && -x "$CK2_MODEL_HOME/.venv/bin/python" ]]
}

ck2_setup_model() {
    if ck2_model_ready; then
        ck2_say "  Model already installed at $CK2_MODEL_HOME (skipped)."
        return 0
    fi
    if [[ $CK2_WITH_MODEL -eq 0 ]]; then
        ck2_say "  Model download skipped (--no-model)."
        ck2_say "  Later: double-click \"$CK2_RUNTIME/Install CorridorKey Model.command\"."
        return 0
    fi
    ck2_say ""
    ck2_say "  The official CorridorKey 2 model (about 5 GB) and a private Python environment"
    ck2_say "  will be downloaded into $CK2_MODEL_HOME."
    ck2_say "  Internet access is required; the CVT licence prompt and SHA-256 checks follow."
    printf '  Download and install the model now? [Y/n] '
    read -r ck2_reply || ck2_reply=n
    case "$ck2_reply" in
        n|N|no|NO|No)
            ck2_say "  Skipped. Later: double-click \"$CK2_RUNTIME/Install CorridorKey Model.command\"." ;;
        *)
            bash "$CK2_RUNTIME/Install CorridorKey Model.command" \
                || ck2_die "model setup did not finish. Re-run \"$CK2_RUNTIME/Install CorridorKey Model.command\" to resume." ;;
    esac
}

ck2_worker_hint() {
    ck2_say ""
    ck2_say "Before rendering, start the local Apple GPU worker and leave it running:"
    ck2_say "  \"$CK2_RUNTIME/start-worker.command\""
    ck2_say "It binds 127.0.0.1:9765 only. On 24 GB Macs, stop it before Nuke's Temporal Shot."
}
