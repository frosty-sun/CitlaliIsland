#!/usr/bin/env bash
# Convenience wrapper for Git Bash. Usage: ./build.sh [Release|Debug] [Version]
set -euo pipefail
config="${1:-Release}"
version="${2:-7.3.0}"
powershell -NoProfile -ExecutionPolicy Bypass -File "$(dirname "$0")/build.ps1" -Configuration "$config" -Version "$version"
