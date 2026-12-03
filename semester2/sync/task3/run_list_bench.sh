#!/usr/bin/env bash

set -euo pipefail
export LC_ALL=C

duration=${DURATION:-30}
out=${OUT_DIR:-list-results-$(date +%Y%m%d-%H%M%S)}

locks=(spinlock rwlock mutex)
sizes=(100 1000 10000 100000)

for lock in "${locks[@]}"; do
    if [[ ! -x "./sort-$lock" ]]; then
        printf 'Нет исполняемого файла: ./sort-%s\n' "$lock" >&2
        exit 1
    fi
done

mkdir -p "$out"
csv="$out/samples.csv"
printf '%s\n' \
    'lock,n,elapsed_s,interval_s,user_s,sys_s,cpu_pct,user_total_s,sys_total_s,cpu_avg_pct,asc,desc,eq,swap0_attempts,swap0_count,swap1_attempts,swap1_count,swap2_attempts,swap2_count' \
    > "$csv"

for lock in "${locks[@]}"; do
    for n in "${sizes[@]}"; do
        log="$out/$lock-$n.log"
        printf 'Запуск: %-8s n=%-6s %ss → %s\n' "$lock" "$n" "$duration" "$log"

        rc=0
        timeout -k 2s "${duration}s" "./sort-$lock" \
            <<< "$n" > "$log" 2>&1 || rc=$?

        # 124 — штатное завершение по лимиту времени.
        if (( rc != 124 )); then
            printf 'Неожиданное завершение (код %d): %s\n' "$rc" "$log" >&2
        fi

        if ! awk -v lock="$lock" -v n="$n" '
            BEGIN { OFS = "," }

            function value(field) {
                sub(/^[^=]*=/, "", field)
                sub(/[s%]$/, "", field)
                return field
            }

            /^PERF:/ {
                perf = value($2)
                for (i = 3; i <= 9; ++i)
                    perf = perf OFS value($i)
                ready = 1
                next
            }

            /^TOTAL:/ && ready && NF == 16 {
                print lock, n, perf, value($2), value($3), value($4), \
                    value($7), value($8), value($11), value($12), \
                    value($15), value($16)
                ready = 0
                ++rows
            }

            END { if (!rows) exit 1 }
        ' "$log" >> "$csv"; then
            printf 'Нет полных пар PERF/TOTAL: %s\n' "$log" >&2
        fi
    done
done

printf 'Готово: %s\n' "$csv"