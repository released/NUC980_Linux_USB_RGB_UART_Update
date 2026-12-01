#!/bin/sh
# Every product build also retains a complete blank-Flash NuWriter release.
set -eu
project=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
exec sh "$project/scripts/build_product.sh" "$@"
