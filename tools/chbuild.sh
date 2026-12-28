#!/bin/bash
#
# Builds every project found under the given paths.
# Folders holding a .skip file are ignored.

if [ $# -eq 0 ]; then
  echo "Usage: [CH_PATH=chibios] [CHC_PATH=contrib] [CH_CLEAN=1] $0 PATH..." >&2
  exit 1
fi

jobs=$(nproc)
args=()
[ -n "$CH_PATH" ] && args+=("CHIBIOS=$CH_PATH")
[ -n "$CHC_PATH" ] && args+=("CHIBIOS_CONTRIB=$CHC_PATH")

ok=0
failed=()
skipped=()

while IFS= read -r -d '' dir; do
  if [ -f "$dir/.skip" ]; then
    skipped+=("$dir")
    continue
  fi
  echo "BUILDING: $dir"
  [ -n "$CH_CLEAN" ] && make -C "$dir" "${args[@]}" --quiet clean
  if make -C "$dir" "${args[@]}" --quiet -j "$jobs" > /dev/null; then
    ok=$((ok + 1))
  else
    failed+=("$dir")
  fi
done < <(find "$@" -name Makefile -printf '%h\0' | sort -z)

echo
echo "$ok builds ok, ${#failed[@]} failed, ${#skipped[@]} skipped"
[ ${#skipped[@]} -gt 0 ] && printf 'SKIPPED: %s\n' "${skipped[@]}"
[ ${#failed[@]} -gt 0 ] && printf 'FAILED: %s\n' "${failed[@]}"

# An empty search is an error, it usually means a wrong path.
[ $ok -gt 0 ] && [ ${#failed[@]} -eq 0 ]
