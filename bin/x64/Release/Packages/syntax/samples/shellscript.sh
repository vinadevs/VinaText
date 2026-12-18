#!/usr/bin/env bash
# comment
set -euo pipefail
name="${1:-world}"
for f in *.txt; do
  if [[ -f "$f" ]]; then
    echo "Hello $name: $(wc -l < "$f")"
  fi
done
