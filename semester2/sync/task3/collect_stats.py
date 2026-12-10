#!/usr/bin/env python3

import argparse
import csv
import re
import sys
from pathlib import Path

MODES = ("mutex", "spinlock", "rwlock")
NAME_RE = re.compile(r"(mutex|spinlock|rwlock)-(\d+)\.log")
KV_RE = re.compile(r"\b([a-z_]+)=([0-9]+(?:\.[0-9]+)?)(?:s|%)?")
SWAP_RE = re.compile(r"\bswap\[(\d+)\]:\s+attempts=(\d+)\s+count=(\d+)")

COLUMNS = [
    "lock", "n", "elapsed_s",
    "user_total_s", "sys_total_s", "cpu_load_pct", "cpu_avg_pct",
    "asc", "desc", "eq", "attempts", "swaps",
]

HEADERS = [
    "Примитив", "Узлов", "Время, с",
    "User total, с", "Sys total, с", "CPU интервал, %", "CPU среднее, %",
    "ASC", "DESC", "EQUAL", "Попытки", "Перестановки",
]


def last_snapshot(path):
    perf_keys = ("elapsed", "user_total", "sys_total", "cpu", "cpu_avg")
    scan_keys = ("asc", "desc", "eq")
    pending = None
    last = None

    with path.open(encoding="utf-8", errors="replace") as log:
        for line in log:
            if line.startswith("PERF:"):
                pending = dict(KV_RE.findall(line))
                continue

            if not line.startswith("TOTAL:") or pending is None:
                continue

            scans = dict(KV_RE.findall(line.split("|", 1)[0]))
            swappers = SWAP_RE.findall(line)

            if (
                all(k in pending for k in perf_keys)
                and all(k in scans for k in scan_keys)
                and sorted(i for i, _, _ in swappers) == ["0", "1", "2"]
            ):
                last = [
                    *(pending[k] for k in perf_keys),
                    *(int(scans[k]) for k in scan_keys),
                    sum(int(attempts) for _, attempts, _ in swappers),
                    sum(int(count) for _, _, count in swappers),
                ]

            pending = None

    return last


def main():
    parser = argparse.ArgumentParser(
        description="Собрать итоговую таблицу из логов лабораторной 2.3."
    )
    parser.add_argument("logs_dir", nargs="?", type=Path, default=Path("logs"))
    args = parser.parse_args()

    rows = []
    for path in args.logs_dir.glob("*.log"):
        match = NAME_RE.fullmatch(path.name)
        if not match:
            continue

        mode, n = match.groups()
        snapshot = last_snapshot(path)
        if snapshot is None:
            print(f"Пропущен {path}: нет полной пары PERF + TOTAL", file=sys.stderr)
            continue

        rows.append([mode, int(n), *snapshot])

    if not rows:
        parser.exit(1, f"Нет подходящих замеров в {args.logs_dir}\n")

    rows.sort(key=lambda row: (row[1], MODES.index(row[0])))

    with open("summary.csv", "w", encoding="utf-8", newline="") as out:
        writer = csv.writer(out)
        writer.writerow(COLUMNS)
        writer.writerows(rows)

    with open("summary.md", "w", encoding="utf-8") as out:
        print("| " + " | ".join(HEADERS) + " |", file=out)
        print("| :--- | " + " | ".join(["---:"] * (len(HEADERS) - 1)) + " |", file=out)
        for row in rows:
            print("| " + " | ".join(map(str, row)) + " |", file=out)

    print(f"Собрано строк: {len(rows)}. Таблицы: summary.csv и summary.md")


if __name__ == "__main__":
    main()