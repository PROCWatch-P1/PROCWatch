#!/bin/sh
# Sprint 1 live terminal demo. Run with: make demo
cd "$(dirname "$0")/.." || exit 1
run() { echo; echo "\$ procwatch-core '$1'"; ./procwatch-core "$1"; }
pause() { printf '\n-- press Enter --'; read -r _; }

sleep 300 & S=$!
trap 'kill -KILL $S 2>/dev/null' EXIT
run '{"action":"list","sort":"mem","order":"desc","limit":5,"format":"text"}'; pause
run "{\"action\":\"get\",\"pid\":$S}"; pause
run "{\"action\":\"signal\",\"pid\":$S,\"signal\":\"SIGSTOP\"}"
run "{\"action\":\"signal\",\"pid\":$S,\"signal\":\"SIGCONT\"}"
run "{\"action\":\"renice\",\"pid\":$S,\"nice\":10}"; pause
run "{\"action\":\"signal\",\"pid\":$S,\"signal\":\"SIGTERM\"}"
run '{"action":"signal","pid":1,"signal":"SIGKILL"}'
run 'not json'
