#!/usr/bin/env bash
# Remove gpu-unlock and its kernel parameters. Reversible rollback.
set -euo pipefail

GRUB_FILE="/etc/default/grub"
STAMP="$(date +%Y%m%d-%H%M%S)"

if [[ $EUID -ne 0 ]]; then
	echo "Rode com sudo: sudo $0" >&2
	exit 1
fi

echo "== pacotes =="
if dpkg -l 2>/dev/null | grep -q '^ii  gpu-unlock'; then
	apt-get remove --purge -y gpu-unlock-dkms gpu-unlock-firmware
else
	echo "pacotes gpu-unlock nao instalados"
fi

echo "== dkms =="
if command -v dkms >/dev/null; then
	dkms status 2>/dev/null | grep -i 'gpu-unlock' | while read -r line; do
		echo "resto: $line"
	done || true
fi

echo "== hook manual do initramfs =="
HOOK="/etc/initramfs-tools/hooks/gpu-unlock"
if [[ -f "$HOOK" ]] && grep -q 'manual_add_modules gpu_unlock' "$HOOK"; then
	rm -f "$HOOK"
	echo "removido $HOOK"
else
	echo "nada a remover"
fi

echo "== cmdline =="
if [[ -f "$GRUB_FILE" ]]; then
	cp -a "$GRUB_FILE" "${GRUB_FILE}.bak-${STAMP}"
	sed -i -E \
		's/[[:space:]]*gpu_unlock\.targets=[^"[:space:]]*//g; s/[[:space:]]*nvidia\.NVreg_DynamicPowerManagement=[^"[:space:]]*//g' \
		"$GRUB_FILE"
	echo "backup: ${GRUB_FILE}.bak-${STAMP}"
	grep -n '^GRUB_CMDLINE_LINUX_DEFAULT=' "$GRUB_FILE" || true
	update-grub
else
	echo "nao encontrei $GRUB_FILE"
fi

if command -v update-initramfs >/dev/null; then
	update-initramfs -u -k all
elif command -v dracut >/dev/null; then
	dracut --force
fi

cat <<'EOF'

Rollback concluido. Os registradores voltam ao stock no proximo cold boot.
Se ainda quiser conferir:
  lsinitramfs /boot/initrd.img-$(uname -r) | grep -i gpu_unlock
  sudo dmesg | grep -i gpu_unlock
EOF
