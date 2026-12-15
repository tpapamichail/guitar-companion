#!/usr/bin/env bash
# Sourced from the repository root by build-app.sh and test.sh.
# SwiftPM #10557: Swift Build 6.4 uses Xcode's testing paths with standalone
# Command Line Tools. Provide the expected layout locally, only for SwiftPM.
GC_CLT_ROOT=""
GC_DEVELOPER_DIR="$(xcode-select -p)"
if [[ "$GC_DEVELOPER_DIR" == /Library/Developer/CommandLineTools &&
      ! -d "$GC_DEVELOPER_DIR/Developer" &&
      -d "$GC_DEVELOPER_DIR/Library/Developer/Frameworks" &&
      -d "$GC_DEVELOPER_DIR/Library/Developer/usr/lib" &&
      "$(swift --version 2>&1)" == *"Swift version 6.4."* ]]; then
    GC_CLT_ROOT="$(pwd -P)/.build/CommandLineTools"
    mkdir -p "$GC_CLT_ROOT/Developer/Library"
    for part in usr Library SDKs; do
        ln -sfn "$GC_DEVELOPER_DIR/$part" "$GC_CLT_ROOT/$part"
    done
    ln -sfn "$GC_DEVELOPER_DIR/Library/Developer/usr" "$GC_CLT_ROOT/Developer/usr"
    ln -sfn "$GC_DEVELOPER_DIR/Library/Developer/Frameworks" "$GC_CLT_ROOT/Developer/Library/Frameworks"
fi

gc_swiftpm() {
    if [[ -n "$GC_CLT_ROOT" ]]; then
        DEVELOPER_DIR="$GC_CLT_ROOT" swift "$@"
    else
        swift "$@"
    fi
}
