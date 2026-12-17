#!/usr/bin/env bash
set -euo pipefail
export LC_ALL=C

bin=${1:-./queue-spinlock}
duration=${DURATION:-30s}
reader_cpu=${READER_CPU:-1}
other_cpu=${OTHER_CPU:-2}
repeats=${REPEATS:-1}
out=${OUT_DIR:-"queue-runs-$(date +%Y%m%d-%H%M%S)-$$"}

capacities=(1000 10000 100000 1000000)

if [[ ! -x "$bin" ]]; then
    printf 'Бинарник не найден или не исполняемый: %s\n' "$bin" >&2
    exit 1
fi

if [[ ! "$repeats" =~ ^[1-9][0-9]*$ ]]; then
    printf 'REPEATS должно быть положительным целым числом\n' >&2
    exit 1
fi

mkdir -p "$out"
csv="$out/summary.csv"
printf '%s\n' \
    'max_count,placement,reader_cpu,writer_cpu,yield,repeat,exit_code,status,wall_s,user_s,sys_s,cpu_pct,fifo_error_lines' \
    > "$csv"

for capacity in "${capacities[@]}"; do
    for placement in same_cpu different_cpu; do
        writer_cpu=$reader_cpu
        if [[ "$placement" == different_cpu ]]; then
            writer_cpu=$other_cpu
        fi

        for yield in 0 1; do
            for ((rep = 1; rep <= repeats; ++rep)); do
                stem="$out/n${capacity}-${placement}-y${yield}-r${rep}"
                log="$stem.log"
                timing="$stem.time"

                rc=0
                /usr/bin/time -q -f '%e,%U,%S,%P' -o "$timing" \
                    timeout "$duration" stdbuf -oL -eL \
                    "$bin" "$capacity" "$reader_cpu" "$writer_cpu" "$yield" \
                    > "$log" 2>&1 || rc=$?

                errors=$(awk '/ERROR: get value is / { ++n } END { print n+0 }' "$log")

                status=early_exit
                if grep -q '^set_cpu(.*):' "$log"; then
                    status=affinity_error
                elif (( rc == 124 )); then
                    status=timed_out
                fi

                wall= user= sys= cpu=
                if [[ -s "$timing" ]]; then
                    IFS=, read -r wall user sys cpu < "$timing" || true
                    cpu=${cpu%\%}
                fi

                printf '%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s\n' \
                    "$capacity" "$placement" "$reader_cpu" "$writer_cpu" \
                    "$yield" "$rep" "$rc" "$status" \
                    "$wall" "$user" "$sys" "$cpu" "$errors" >> "$csv"

                printf 'n=%-4s %-13s CPU=%s/%s yield=%s run=%s %-14s FIFO errors=%s\n' \
                    "$capacity" "$placement" "$reader_cpu" "$writer_cpu" \
                    "$yield" "$rep" "$status" "$errors"
            done
        done
    done
done

printf '\nТаблица: %s\n' "$csv"