#!/usr/bin/env python3
"""Build an isolated instrumented WM; never run it in the current X session."""
import argparse
import re
import shutil
import subprocess
from pathlib import Path


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    source = parser.add_mutually_exclusive_group()
    source.add_argument("--ref", default="HEAD")
    source.add_argument("--working-tree", action="store_true")
    args = parser.parse_args()
    repo = Path(__file__).resolve().parent.parent
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    target = output / "source"
    if target.exists():
        parser.error(f"refusing to replace existing directory: {target}")
    target.mkdir()
    if args.working_tree:
        for name in ("Makefile", "config.h"):
            shutil.copy2(repo / name, target / name)
        for name in ("src", "include"):
            shutil.copytree(repo / name, target / name)
    else:
        commit = subprocess.check_output(
            ["git", "rev-parse", "--verify", "--end-of-options", args.ref + "^{commit}"],
            cwd=repo, text=True,
        ).strip()
        archive = subprocess.run(["git", "archive", commit], cwd=repo, capture_output=True, check=True)
        subprocess.run(["tar", "-xf", "-", "-C", str(target)], input=archive.stdout, check=True)
    header = output / "scope.h"
    shutil.copy2(repo / "tests/x11_profile_scope.h", header)
    scopes = {
        "task_preview.c": [("thumbnail_snapshot", "thumbnail_snapshot")],
        "client.c": [("client_manage", "client_manage"), ("client_reap_destroyed", "client_reap_destroyed")],
        "events.c": [("events_reap_destroyed", "events_reap_destroyed")],
        "icon.c": [("icon_load_client", "icon_load_client")],
        "draw.c": [("draw_text_ellipsized", "draw_text_ellipsized")],
    }
    for filename, preferred, fallback in (
        ("taskbar.c", "taskbar_render", "taskbar_update"),
        ("switcher.c", "switcher_render", "switcher_refresh"),
    ):
        text = (target / "src" / filename).read_text()
        name = preferred if re.search(r"\b" + preferred + r"\([^;]*?\)\n\{", text, re.S) else fallback
        scopes[filename] = [(name, preferred)]
    for filename, functions in scopes.items():
        path = target / "src" / filename
        text = path.read_text()
        for name, tag in functions:
            text = re.sub(
                r"(\b" + name + r"\([^;]*?\)\n\{)",
                lambda match: match[0] + '\n    AWM_PERF_SCOPE("' + tag + '");',
                text, count=1, flags=re.S,
            )
        path.write_text('#include "' + str(header) + '"\n' + text)
    with (output / "build.log").open("w") as log:
        subprocess.run(
            ["cc", "-O2", "-std=c11", "-Wall", "-Wextra", "-Werror", "-fPIC", "-shared",
             str(repo / "tests/x11_transaction_trace.c"), "-o", str(output / "trace.so"), "-lX11", "-ldl"],
            stdout=log, stderr=subprocess.STDOUT, check=True,
        )
        subprocess.run(
            ["make", "-j4", "CFLAGS=-O2 -g -std=c11 -Wall -Wextra -Werror", "LDFLAGS=-rdynamic"],
            cwd=target, stdout=log, stderr=subprocess.STDOUT, check=True,
        )
    print(f"Instrumented binary: {target / 'antoniowm'}")
    print(f"Test-only LD_PRELOAD: {output / 'trace.so'}; AWM_GRAB_TRACE chooses the output CSV")
    print("Use only through an isolated runner. Performance comparisons must use uninstrumented binaries.")


if __name__ == "__main__":
    main()
