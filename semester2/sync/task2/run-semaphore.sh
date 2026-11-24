#!/usr/bin/env bash
set -eu

# Usage: bash SCRIPT [binary [duration [repeats]]]
bin=${1:-./queue-semaphore}
duration=${2:-30s}
repeats=${3:-1}
if (( $# > 3 )) || [[ ! $repeats =~ ^[1-9][0-9]*$ ]]; then
    echo "Usage: $0 [binary [duration [repeats]]]" >&2
    exit 2
fi
if [[ ! -f $bin || ! -x $bin ]]; then
    printf 'Executable not found: %s\n' "$bin" >&2
    exit 2
fi
[[ $bin == */* ]] || bin=./$bin
export LC_ALL=C
mkdir -p results
out=$(mktemp -d results/semaphore.XXXXXX)
csv=$out/summary.csv
printf '%s\n' 'case,repeat,max_count,reader_cpu,writer_cpu,yield,exit_code,status,fifo_errors,elapsed_s,user_s,sys_s,cpu_pct,size_last,add_attempts,get_attempts,add_count,get_count' > "$csv"
printf 'Results: %s\n' "$out"

while read -r id cap reader writer yield_flag; do
    for ((rep=1; rep<=repeats; rep++)); do
        log="$out/case-${id}-run-${rep}.log"
        err="$out/case-${id}-run-${rep}.err"
        rc=0
        timeout "$duration" stdbuf -oL "$bin" "$cap" "$reader" "$writer" "$yield_flag" > "$log" 2> "$err" || rc=$?
        errors=$(awk '/ERROR: get value/{n++} END{print n+0}' "$log")
        case "$rc" in
            124) status=timeout ;;
            139) status=segfault ;;
            134) status=abort ;;
            0) status=exited ;;
            *) status=failed ;;
        esac
        metrics=$(awk '
            /^perf:/ {
                for (i=2;i<=NF;i++) {
                    split($i,p,"="); sub(/[s%]$/, "", p[2]);
                    m[p[1]]=p[2];
                }
            }
            /^queue stats: current size / {
                line=$0; gsub(/[^0-9 -]+/, " ", line);
                sub(/^ +/, "", line); split(line,v,/ +/);
                size=v[1]; aa=v[2]; ga=v[3]; ac=v[5]; gc=v[6];
            }
            END {printf "%s,%s,%s,%s,%s,%s,%s,%s,%s",m["elapsed"],m["user_total"],m["sys_total"],m["cpu_avg"],size,aa,ga,ac,gc}
        ' "$log")
        printf '%s,%s,%s,%s,%s,%s,%s,%s,%s,%s\n' "$id" "$rep" "$cap" "$reader" "$writer" "$yield_flag" "$rc" "$status" "$errors" "$metrics" >> "$csv"
        printf 'case=%s run=%s status=%s fifo_errors=%s\n' "$id" "$rep" "$status" "$errors"
    done
done <<'CASES'
1 1000 1 1 1
2 10000 1 1 1
3 100000 1 1 1
4 1000000 1 1 1
5 1000 1 2 1
6 10000 1 2 1
7 100000 1 2 1
8 1000000 1 2 1
9 1000 1 1 0
10 1000000 1 1 0
11 1000 1 2 0
12 1000000 1 2 0
CASES
printf 'Summary: %s\n' "$csv"
