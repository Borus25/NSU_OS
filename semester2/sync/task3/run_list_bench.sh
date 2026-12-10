mkdir -p logs

for mode in mutex spinlock rwlock; do
    for n in 100 1000 10000 100000; do
        log="logs/${mode}-${n}.log"
        rc=0
        timeout 30s "./sort-${mode}" >"$log" 2>&1 <<<"$n" || rc=$?

        printf '%-8s n=%-6s exit=%s\n' "$mode" "$n" "$rc"

        awk '
            /^PERF:/ { last = $0 }
            END {
                if (last == "") {
                    print "PERF: нет замеров"
                    exit
                }

                nf = split(last, fields, /[[:space:]]+/)
                for (i = 2; i <= nf; i++) {
                    split(fields[i], kv, "=")
                    value[kv[1]] = kv[2]
                }

                printf "PERF: elapsed=%s user_total=%s sys_total=%s cpu_load=%s cpu_avg=%s\n",
                    value["elapsed"], value["user_total"], value["sys_total"],
                    value["cpu"], value["cpu_avg"]
            }
        ' "$log"

        grep '^TOTAL:' "$log" | tail -n 2
        printf '\n'
    done
done