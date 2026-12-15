#!/bin/sh
ok=0; n=0
for f in "$@"; do
  python3 /tmp/toraw.py "$f" /tmp/ocrp/r.raw
  want=$(echo "$f" | grep -o 'p[0-9a-z]*-[0-9a-z]*-[0-9a-z]*' | tr g q)
  out=$(/tmp/ocrp/ncc /tmp/ocrp/r.raw); got=$(echo "$out" | sed 's/.*\[\(.*\)\].*/\1/' | tr g q)
  n=$((n+1)); if [ "$got" = "$want" ]; then ok=$((ok+1)); echo "OK   $(basename $f) $out"; else echo "FAIL $(basename $f) $out"; fi
done
echo "$ok / $n"
