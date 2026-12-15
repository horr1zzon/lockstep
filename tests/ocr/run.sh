#!/bin/sh
# Проверка чтения кода лобби на скриншотах: python3 gen_test.py (пересобрать из detect.inc), затем ./run.sh
set -e
cd "$(dirname "$0")"
g++ -O2 -std=c++17 -I../../src/friends ocr_test.cpp -o /tmp/ocr_test
for f in *.png; do
  python3 -c "
from PIL import Image; import struct,sys
im=Image.open(sys.argv[1]).convert('RGBA'); W,H=im.size; b=bytearray(im.tobytes())
b[0::4],b[2::4]=b[2::4],b[0::4]
open('/tmp/ocr_in.raw','wb').write(struct.pack('ii',W,H)+bytes(b))" "$f"
  want=$(echo "$f" | grep -o 'p[0-9a-z]*-[0-9a-z]*-[0-9a-z]*')
  m=""; case "$f" in crop_*) m=crop;; esac
  got=$(/tmp/ocr_test /tmp/ocr_in.raw $m | sed 's/.*\[\(.*\)\].*/\1/')
  [ "$got" = "$want" ] && echo "OK   $f" || echo "FAIL $f: $got"
done
