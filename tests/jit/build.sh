#!/bin/bash
b(){ d=/tmp/b_$1_$2; shift 2; (cd $d && make -j2 "$@" > build.log 2>&1; echo "rc=$?" >> build.log); }
b l64 nj
b l64 jt HAVE_JIT=1
b l32 nj CC="gcc -m32" CXX="g++ -m32"
b l32 jt HAVE_JIT=1 CC="gcc -m32" CXX="g++ -m32"
b w64 nj platform=win CC=x86_64-w64-mingw32-gcc CXX=x86_64-w64-mingw32-g++
b w64 jt platform=win HAVE_JIT=1 CC=x86_64-w64-mingw32-gcc CXX=x86_64-w64-mingw32-g++
b w32 nj platform=win CC=i686-w64-mingw32-gcc CXX=i686-w64-mingw32-g++
b w32 jt platform=win HAVE_JIT=1 CC=i686-w64-mingw32-gcc CXX=i686-w64-mingw32-g++
echo ALLDONE > /tmp/h3/build.done
