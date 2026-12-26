#!/bin/sh
export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
export HOME=/root
BB=/usr/bin/busybox
$BB mount -t proc proc /proc
$BB mount -t sysfs sysfs /sys
$BB mount -t devtmpfs devtmpfs /dev
mkdir -p /dev/shm /dev/pts /run/sshd /tmp /root/.ssh /work/map-local /work/map-shared
chmod 1777 /tmp /dev/shm
chmod 700 /root/.ssh /run/sshd
$BB mount -t tmpfs tmpfs /dev/shm
$BB mount -t devpts devpts /dev/pts
$BB ip link set lo up || $BB ifconfig lo 127.0.0.1 up
$BB mount --bind /work/map-local /work/map-shared
grep -q '^sshd:' /etc/passwd || echo 'sshd:x:107:65534:OpenSSH privsep:/run/sshd:/usr/sbin/nologin' >> /etc/passwd
grep -q '^sshd:' /etc/group || echo 'sshd:x:107:' >> /etc/group
/usr/bin/ssh-keygen -t ed25519 -N '' -q -f /etc/ssh/ssh_host_ed25519_key
/usr/bin/ssh-keygen -t ed25519 -N '' -q -f /root/.ssh/id_ed25519
cp /root/.ssh/id_ed25519.pub /root/.ssh/authorized_keys
chmod 600 /root/.ssh/authorized_keys
cat > /etc/ssh/sf_sshd_config <<'EOF'
Port 2222
ListenAddress 127.0.0.1
HostKey /etc/ssh/ssh_host_ed25519_key
PidFile /run/sshd/sshd.pid
PermitRootLogin yes
PubkeyAuthentication yes
PasswordAuthentication no
KbdInteractiveAuthentication no
PermitEmptyPasswords no
UsePAM no
StrictModes no
AuthorizedKeysFile .ssh/authorized_keys
Subsystem sftp /usr/lib/openssh/sftp-server
LogLevel VERBOSE
EOF
cat > /root/.ssh/sf_config <<'EOF'
Host sfworker
  HostName 127.0.0.1
  Port 2222
  User root
  IdentityFile /root/.ssh/id_ed25519
  IdentitiesOnly yes
  StrictHostKeyChecking yes
  UserKnownHostsFile /root/.ssh/known_hosts
  BatchMode yes
  ConnectTimeout 5
EOF
echo "=== SSH LAB START ==="
/usr/sbin/sshd -t -f /etc/ssh/sf_sshd_config
echo "sshd_config_test=$?"
/usr/sbin/sshd -D -e -f /etc/ssh/sf_sshd_config >/tmp/sshd.log 2>&1 &
SSHD_PID=$!
sleep 1
for i in 1 2 3 4 5 6 7 8 9 10; do
  /usr/bin/ssh-keyscan -T 2 -p 2222 -t ed25519 127.0.0.1 > /root/.ssh/known_hosts 2>/tmp/keyscan.err
  if [ -s /root/.ssh/known_hosts ]; then break; fi
  sleep 1
done
echo "known_hosts:"; cat /root/.ssh/known_hosts
/usr/bin/ssh -F /root/.ssh/sf_config sfworker true
echo "ssh_probe=$?"
cd /work
/tests/ssh_distributed
rc=$?
echo "SSH_DISTRIBUTED_STATUS:$rc"
$BB tail -n 40 /tmp/sshd.log
kill $SSHD_PID 2>/dev/null
$BB poweroff -f
