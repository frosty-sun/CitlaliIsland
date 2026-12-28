#!/usr/bin/env bash
# Convenience wrapper for Git Bash. Usage: ./build.sh [Release|Debug] [Version]
set -euo pipefail
config="${1:-Release}"
version="${2:-}"
if [ -z "$version" ] && [ -f "$(dirname "$0")/VERSION" ]; then
  version="$(tr -d '[:space:]' < "$(dirname "$0")/VERSION")"
fi
if [ -n "$version" ]; then
  powershell -NoProfile -ExecutionPolicy Bypass -File "$(dirname "$0")/build.ps1" -Configuration "$config" -Version "$version"
else
  powershell -NoProfile -ExecutionPolicy Bypass -File "$(dirname "$0")/build.ps1" -Configuration "$config"
fi
