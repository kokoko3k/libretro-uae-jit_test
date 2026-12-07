cd /tmp/b_a64_nj && make -j2 CC=aarch64-linux-gnu-gcc CXX=aarch64-linux-gnu-g++ > build.log 2>&1; echo rc=$? >> build.log
cd /tmp/b_a64_jt && make -j2 HAVE_JIT=1 CC=aarch64-linux-gnu-gcc CXX=aarch64-linux-gnu-g++ > build.log 2>&1; echo rc=$? >> build.log
touch /tmp/h3/builda.done
