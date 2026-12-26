#!/bin/sh
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
export HOME=/root
/usr/bin/busybox mount -t proc proc /proc
/usr/bin/busybox mount -t sysfs sysfs /sys
/usr/bin/busybox mount -t devtmpfs devtmpfs /dev
mkdir -p /dev/shm /dev/pts /tmp /work
chmod 1777 /tmp /dev/shm
/usr/bin/busybox mount -t tmpfs tmpfs /dev/shm
/usr/bin/busybox mount -t devpts devpts /dev/pts
echo "=== VALGRIND LAB START ==="
/usr/bin/valgrind --version
echo "RUN core_conformance"
cd /tests
/usr/bin/valgrind --error-exitcode=99 --leak-check=full --show-leak-kinds=definite --errors-for-leak-kinds=definite --track-origins=yes /tests/core_conformance
rc1=$?
echo "VALGRIND_STATUS:$rc1:core_conformance"
cd /work
echo "RUN incremental_oracle 1 3"
/usr/bin/valgrind --error-exitcode=99 --leak-check=full --show-leak-kinds=definite --errors-for-leak-kinds=definite --track-origins=yes /tests/incremental_oracle 1 3
rc2=$?
echo "VALGRIND_STATUS:$rc2:incremental_oracle"
echo "VALGRIND_DONE rc1=$rc1 rc2=$rc2"
/usr/bin/busybox poweroff -f
