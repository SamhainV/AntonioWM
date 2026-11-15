#!/usr/bin/env python3
"""Summarize raw nested-X11 benchmark CSVs; retain sample counts and maxima."""
import argparse
import collections
import csv
import json
import math
from pathlib import Path


def quantiles(values):
    values = sorted(values)
    return {
        "n": len(values),
        **{
            name: round(values[math.ceil(len(values) * percentile) - 1], 6)
            for name, percentile in (("p50", .5), ("p95", .95), ("p99", .99), ("max", 1))
        },
    }


def summarize(root, versions):
    result = {}
    for version in versions:
        result[version] = {}
        for mode in ("normal", "stress", "large"):
            groups = collections.defaultdict(list)
            directories = sorted(root.glob(f"{version}-{mode}-[0-9]*"))
            directories += sorted((root / version).glob(f"{mode}-[0-9]*"))
            runs = []
            for directory in directories:
                source = directory / "input.csv"
                if not source.exists():
                    continue
                with source.open() as stream:
                    rows = list(csv.reader(stream))
                if not rows:
                    continue
                first = min(int(row[1]) for row in rows)
                last = max(int(row[1]) + int(row[2]) for row in rows)
                counts = collections.Counter()
                for metric, _start, duration in rows:
                    groups[metric].append(int(duration) / 1_000_000)
                    counts[metric] += 1
                heartbeat = directory / "heartbeat.csv"
                if heartbeat.exists():
                    with heartbeat.open() as stream:
                        for _metric, start, duration in csv.reader(stream):
                            if first <= int(start) <= last:
                                groups["heartbeat"].append(int(duration) / 1_000_000)
                log = directory / "client.log"
                failed = log.exists() and any(
                    word in log.read_text(errors="replace")
                    for word in ("timeout", "Assertion", "Aborted")
                )
                runs.append({"directory": str(directory), "samples": dict(counts), "failed": failed})
            if groups:
                result[version][mode] = {
                    "units": "ms", "runs": runs,
                    "metrics": {metric: quantiles(values) for metric, values in groups.items()},
                }
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path)
    parser.add_argument("--versions", nargs="+", default=["stable", "before", "after"])
    arguments = parser.parse_args()
    print(json.dumps(summarize(arguments.root, arguments.versions), indent=2))


if __name__ == "__main__":
    main()
