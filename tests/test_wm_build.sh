# Source from a runner after cd to the project root. Build only in its owned run.
# An explicit WM_BINARY is retained for comparisons and sanitizer builds.
prepare_test_wm() {
    test_build_root=$1
    if [ -n "${WM_BINARY:-}" ]; then
        WM_BINARY=$(realpath -- "$WM_BINARY")
        [ -x "$WM_BINARY" ] || { echo 'WM_BINARY is not executable' >&2; return 1; }
    else
        mkdir "$test_build_root/wm-source"
        cp -R Makefile config.h include src "$test_build_root/wm-source/"
        make -C "$test_build_root/wm-source" all >"$test_build_root/build.log" 2>&1 || {
            cat "$test_build_root/build.log" >&2
            return 1
        }
        WM_BINARY="$test_build_root/wm-source/antoniowm"
    fi
    export WM_BINARY
    sha256sum -- "$WM_BINARY" >"$test_build_root/wm-binary.sha256"
}
