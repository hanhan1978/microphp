#!/usr/bin/env bash
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
source "$root/toolchain.lock"
actual=$(git -C "$root/php-src" rev-parse HEAD)
[[ "$actual" == "$PHP_COMMIT" ]] || { echo "php-src does not match toolchain.lock" >&2; exit 1; }
[[ -z "$(git -C "$root/php-src" status --porcelain)" ]] || { echo "php-src must be clean; preserve edits as patches first" >&2; exit 1; }
mkdir -p "$root/build"
dest=$(mktemp -d "$root/build/php-src.XXXXXXXX")
trap 'rm -rf -- "$dest"' EXIT
git -C "$root/php-src" archive HEAD | tar -x -C "$dest"
while IFS= read -r entry || [[ -n "$entry" ]]; do
    [[ -z "$entry" || "$entry" == \#* ]] && continue
    [[ "$entry" =~ ^[A-Za-z0-9][A-Za-z0-9._-]*\.patch$ ]] || { echo "Invalid patch name: $entry" >&2; exit 1; }
    patch --dry-run --batch --forward --fuzz=0 -d "$dest" -p1 < "$root/patches/$entry"
    patch --batch --forward --fuzz=0 -d "$dest" -p1 < "$root/patches/$entry"
done < "$root/patches/series"
# Generated copies are disposable; never reset or clean the submodule.
rm -rf -- "$root/build/php-src"
mv -- "$dest" "$root/build/php-src"
trap - EXIT
printf 'Prepared PHP sources: %s\n' "$root/build/php-src"
