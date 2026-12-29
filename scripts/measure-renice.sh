#!/bin/sh
# "Proof at final demo": two CPU hogs share one core; lower one's priority.
# Run from anywhere after `make`.
cd "$(dirname "$0")/.." || exit 1
taskset -c 0 ./cpu_hog & A=$!
taskset -c 0 ./cpu_hog & B=$!
trap 'kill $A $B 2>/dev/null' EXIT INT TERM
share() {
    for pid in $A $B; do
        ./procwatch-core "{\"action\":\"get\",\"pid\":$pid,\"sample_ms\":2000}" |
            sed -E 's/.*"pid":([0-9]+).*"cpu_percent":([0-9.]+).*"nice":(-?[0-9]+).*/  PID \1  nice \3  CPU \2%/'
    done
}
sleep 1
echo "Before:"; share
./procwatch-core "{\"action\":\"renice\",\"pid\":$B,\"nice\":10}" >/dev/null || exit 1
echo "After renicing PID $B to 10:"; share
