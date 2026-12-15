from PIL import Image; import struct,sys
im=Image.open(sys.argv[1]).convert('RGBA'); W,H=im.size; b=bytearray(im.tobytes())
b[0::4],b[2::4]=b[2::4],b[0::4]
open(sys.argv[2],'wb').write(struct.pack('ii',W,H)+bytes(b))
