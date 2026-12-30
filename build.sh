set -eu
mkdir -p build
/usr/bin/python3 generate.py
sr="$PWD/kit/build/guest-sysroot"
flags=(-O2 -fvisibility=hidden -mcmodel=large -fcf-protection=none -fno-stack-protector -fno-pic -fno-pie)
g++ "${flags[@]}" -U_FORTIFY_SOURCE -std=c++17 -fno-exceptions -fno-rtti -Iupstream/src -c verify.cpp -o build/verify.o
gcc "${flags[@]}" -specs "$sr/lib/musl-gcc.specs" -Ikit/extern/emulibc -Ikit/source/guest/include -Ikit/extern/jsmn -Ibuild \
  guest.c build/verify.o kit/build/source/guest/emulibc.c.o -static -no-pie -Wl,--eh-frame-hdr,--no-relax,-z,stack-size=8388608 \
  -T kit/source/guest/linkscript.T -lgcc -lc -o build/core.wbx
python3 package.py

