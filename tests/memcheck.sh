#!/bin/sh
# Every request type under valgrind; exit 99 means a memory error or leak.
cd "$(dirname "$0")/.." || exit 1
for req in '{"action":"list","sample_ms":50}' '{"action":"tree"}' \
    "{\"action\":\"get\",\"pid\":$$}" '{"action":"get","pid":4000000}' \
    '{"action":"signal","pid":1,"signal":"TERM"}' \
    '{"action":"renice","pid":4000000,"nice":1}' \
    '{"action":"get","pid":1,"sample_ms":20}' '{"action":"tree","format":"text"}' \
    '{"action":"list","sort":"mem","order":"desc","filter":"sh","limit":3}' 'not json' ''; do
    printf '%s' "$req" | valgrind -q --error-exitcode=99 --leak-check=full \
        --errors-for-leak-kinds=all ./procwatch-core >/dev/null
    if [ $? -eq 99 ]; then
        echo "valgrind failed for: $req"
        exit 1
    fi
done
echo "memcheck: clean"
