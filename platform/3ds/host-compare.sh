#!/usr/bin/env bash
# Run from the upstream source root with two local JAR paths.
set -euo pipefail
if [[ $# != 2 ]]; then
    echo "Usage: $0 ORIGINAL_JAR RESTORED_JAR" >&2
    exit 2
fi
original="$(realpath "$1")"
restored="$(realpath "$2")"
make host classlib
results="$(mktemp -d /tmp/nanojava-host-XXXXXX)"
printf 'Results: %s\n' "$results"
cat > "$results/mute.c" <<'C'
#include <stdbool.h>
bool __wrap_pal_audio_available(void) { return false; }
C
mapfile -d '' objects < <(find build/host/obj -name '*.o' -print0)
gcc -o "$results/nanojava-muted" "$results/mute.c" "${objects[@]}" -Wl,--wrap=pal_audio_available -lm
keys='3000:-5,3100:-5:up,4100:-5,4200:-5:up,5300:-7,5400:-7:up,6500:-5,6600:-5:up,12000:-6,12100:-6:up,13200:-4,13300:-4:up,14000:-4,14100:-4:up,14800:-2,14900:-2:up,15600:-2,15700:-2:up,16400:-3,16500:-3:up,17200:-1,17300:-1:up,18000:-7,18100:-7:up,18900:-7,19000:-7:up,19700:-6,19800:-6:up,20600:-7,20700:-7:up,21600:-4,21700:-4:up,22400:-1,22500:-1:up'
for profile in original restored; do
    if [[ $profile == original ]]; then jar="$original"; else jar="$restored"; fi
    NANOJAVA_STATS=1 "$results/nanojava-muted" --run-ms 23500 --trace-exceptions \
        --data "$results/rms-$profile" --screenshot "$results/$profile.ppm" \
        --shot-every 500 --keys "$keys" "$jar" > "$results/$profile.log" 2>&1 &
    pids+=("$!")
done
status=0
for pid in "${pids[@]}"; do
    wait "$pid" || status=1
done
exit "$status"
