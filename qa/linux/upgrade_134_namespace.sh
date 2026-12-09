#!/bin/bash
# Invoked exclusively after unshare created user/mount/PID/network namespaces.
set -euo pipefail
qa_scratch=$1
qa_root="$qa_scratch/root"
test "$(id -u)" = 0
qa_lower=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["base_root"])' "$qa_scratch/case.json")
mount --make-rprivate /
mount -t overlay overlay -o "lowerdir=$qa_lower,upperdir=$qa_scratch/upper,workdir=$qa_scratch/work,userxattr" "$qa_root"
mount --bind "$qa_scratch/inputs" "$qa_root/mnt"
mount -o remount,bind,ro "$qa_root/mnt"
for qa_pair in home:home root-home:root run:run tmp:tmp; do
    mount --bind "$qa_scratch/${qa_pair%%:*}" "$qa_root/${qa_pair##*:}"
done
mount -t tmpfs -o size=32m,mode=755 tmpfs "$qa_root/dev"
for qa_device in null zero random urandom; do
    touch "$qa_root/dev/$qa_device"
    mount --bind "/dev/$qa_device" "$qa_root/dev/$qa_device"
done
mkdir -m 1777 "$qa_root/dev/shm"
mount -t proc proc "$qa_root/proc"
ip link set lo up
test "$(ip -o link show | wc -l)" -eq 1
ip -j address show > "$qa_scratch/network.json"
# Both hosts mapping and trust update live only in the throwaway overlay.
printf '127.0.0.1 localhost lajkto.eu\n::1 localhost\n' > "$qa_root/etc/hosts"
cp "$qa_scratch/certs/ca.crt" "$qa_root/usr/local/share/ca-certificates/cath-test.crt"
chroot "$qa_root" /usr/bin/env -i TMPDIR=/tmp PATH=/usr/local/sbin:/usr/sbin:/sbin:/usr/bin:/bin DEBIAN_FRONTEND=noninteractive /usr/sbin/update-ca-certificates > "$qa_scratch/ca.log" 2>&1
mkdir -p "$qa_root/usr/local/bin"
cat > "$qa_root/usr/local/bin/qa-browser" <<'BROWSER'
#!/bin/sh
printf '%s\n' "$@" >> /home/browser-open.log
exit 0
BROWSER
chmod 755 "$qa_root/usr/local/bin/qa-browser"
ln -sf qa-browser "$qa_root/usr/local/bin/xdg-open"
# Makes the disposable X socket visible to host-side XTest/ffmpeg in this namespace.
mount --bind "$qa_scratch/tmp" /tmp
export TMPDIR="$qa_scratch/tmp"
python3 "$qa_scratch/test.py" --inside "$qa_scratch"
