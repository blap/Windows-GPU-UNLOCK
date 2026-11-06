#!/usr/bin/env bash
# Add the gpu_unlock kernel parameters to GRUB (idempotent, backs up first).
set -euo pipefail

GRUB_FILE="/etc/default/grub"
STAMP="$(date +%Y%m%d-%H%M%S)"

if [[ $EUID -ne 0 ]]; then
	echo "Rode com sudo: sudo $0" >&2
	exit 1
fi
[[ -f "$GRUB_FILE" ]] || { echo "nao encontrei $GRUB_FILE" >&2; exit 1; }

cp -a "$GRUB_FILE" "${GRUB_FILE}.bak-${STAMP}"
echo "backup: ${GRUB_FILE}.bak-${STAMP}"

ADD=""
grep -q 'gpu_unlock\.targets=' "$GRUB_FILE" || ADD="${ADD} gpu_unlock.targets=all"
grep -q 'NVreg_DynamicPowerManagement=' "$GRUB_FILE" || ADD="${ADD} nvidia.NVreg_DynamicPowerManagement=0x00"

if [[ -n "$ADD" ]]; then
	if grep -q '^GRUB_CMDLINE_LINUX_DEFAULT=' "$GRUB_FILE"; then
		sed -i "s|^GRUB_CMDLINE_LINUX_DEFAULT=\"\\(.*\\)\"|GRUB_CMDLINE_LINUX_DEFAULT=\"\\1${ADD}\"|" "$GRUB_FILE"
	else
		echo "GRUB_CMDLINE_LINUX_DEFAULT=\"${ADD# }\"" >> "$GRUB_FILE"
	fi
	echo "parametros adicionados:${ADD}"
else
	echo "parametros ja configurados"
fi

if ! grep -q '^GRUB_DISABLE_OS_PROBER=' "$GRUB_FILE"; then
	echo 'GRUB_DISABLE_OS_PROBER=false' >> "$GRUB_FILE"
	echo "GRUB_DISABLE_OS_PROBER=false adicionado"
fi

grep -n '^GRUB_CMDLINE_LINUX_DEFAULT=\|^GRUB_DISABLE_OS_PROBER=' "$GRUB_FILE"
update-grub

cat <<'EOF'

OK. Falta:
  1. garantir a assinatura do modulo (Secure Boot) e reiniciar para enrollar a MOK;
  2. desligar, tirar o carregador e segurar o power por 30 s (cold power cycle);
  3. conferir depois do boot:
       grep -o 'gpu_unlock[^ ]*' /proc/cmdline
       sudo dmesg | grep -i gpu_unlock
       ./verify-unlock.sh
EOF
