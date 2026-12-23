#!/bin/sh
# Copy the browser and the TLS library to a checkout of the browser's own
# repository, https://github.com/eliel9012/links-rhapsody.  The work is done
# here; README.md, docs/ and COPYING belong to that repository and are not
# touched.   usage: tools/exporta-navegador.sh CHECKOUT
set -e
[ -d "$1" ] || { echo "usage: $0 checkout"; exit 2; }
repo=$(cd "$(dirname "$0")/.." && pwd)
out=$(cd "$1" && pwd)
for d in app patches src; do rm -rf "$out/$d"; cp -R "$repo/browser/$d" "$out/"; done
cp "$repo"/browser/*.sh "$repo/browser/SHA256SUMS" "$out/"
rm -rf "$out/tls"
cp -R "$repo/tls" "$out/"
find "$out" -name .DS_Store -delete
