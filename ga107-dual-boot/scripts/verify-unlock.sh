#!/usr/bin/env bash
# Post-boot verification for the gpu-unlock GA107 (10de:25ec) state.
# Read-only. Exit 0 only when the unlock actually applied.
set -uo pipefail

OK=0
WARN=0
FAIL=0

pass() { printf '[ OK ] %s\n' "$*"; OK=$((OK + 1)); }
warn() { printf '[WARN] %s\n' "$*"; WARN=$((WARN + 1)); }
fail() { printf '[FAIL] %s\n' "$*"; FAIL=$((FAIL + 1)); }

echo "== kernel =="
echo "kernel: $(uname -r)"
echo "cmdline: $(tr ' ' '\n' < /proc/cmdline | grep -E 'gpu_unlock|NVreg_DynamicPowerManagement' | tr '\n' ' ')"

grep -q 'gpu_unlock\.targets=' /proc/cmdline \
	&& pass "gpu_unlock.targets na cmdline" \
	|| fail "gpu_unlock.targets ausente na cmdline"
grep -q 'NVreg_DynamicPowerManagement=0x00' /proc/cmdline \
	&& pass "runtime D3 desligado na cmdline" \
	|| warn "NVreg_DynamicPowerManagement=0x00 ausente: em notebook o GSP-RM pode religar os seletores"

echo
echo "== modulo =="
if command -v dkms >/dev/null; then
	DKMS_LINE="$(dkms status 2>/dev/null | grep -i 'gpu-unlock' | tail -1 || true)"
	[[ -n "$DKMS_LINE" ]] && echo "       $DKMS_LINE"
	if grep -qi 'installed' <<<"${DKMS_LINE:-}"; then
		pass "DKMS instalado"
	else
		warn "DKMS nao reporta 'installed' para o kernel atual"
	fi
fi

if modinfo gpu_unlock >/dev/null 2>&1; then
	pass "modulo gpu_unlock presente em /lib/modules/$(uname -r)"
	modinfo -F signer gpu_unlock 2>/dev/null | sed 's/^/       signer: /'
else
	fail "modinfo nao encontra gpu_unlock"
fi

if command -v lsinitramfs >/dev/null && [[ -f "/boot/initrd.img-$(uname -r)" ]]; then
	if lsinitramfs "/boot/initrd.img-$(uname -r)" 2>/dev/null | grep -qi 'gpu_unlock'; then
		pass "gpu_unlock esta no initramfs"
	else
		fail "gpu_unlock NAO esta no initramfs (veja o hook manual no guia)"
	fi
else
	warn "lsinitramfs indisponivel; pule a checagem do initramfs"
fi

if command -v mokutil >/dev/null; then
	SB_STATE="$(mokutil --sb-state 2>&1 || true)"
	echo "       $SB_STATE"
	if grep -qi 'enabled' <<<"$SB_STATE"; then
		warn "Secure Boot ligado: confirme que a MOK foi enrollada e que o modulo carregou"
	fi
fi

echo
echo "== hardware =="
if command -v lspci >/dev/null; then
	lspci -nn | grep -i '10de:25ec' | sed 's/^/       /' || fail "10de:25ec nao encontrado"
fi
if nvidia-smi >/dev/null 2>&1; then
	pass "driver NVIDIA carregado"
	nvidia-smi --query-gpu=name,driver_version,clocks.sm,power.draw,temperature.gpu \
		--format=csv,noheader | sed 's/^/       /'
else
	fail "nvidia-smi falhou: o driver nao carregou depois do unlock"
fi

echo
echo "== log do gpu_unlock =="
LOG=""
if command -v dmesg >/dev/null; then
	LOG="$(dmesg 2>/dev/null | grep -i 'gpu_unlock' || true)"
	if [[ -z "$LOG" ]] && command -v sudo >/dev/null; then
		LOG="$(sudo -n dmesg 2>/dev/null | grep -i 'gpu_unlock' || true)"
	fi
fi
if [[ -z "$LOG" ]] && command -v journalctl >/dev/null; then
	LOG="$(journalctl -k -b 2>/dev/null | grep -i 'gpu_unlock' || true)"
fi

if [[ -z "$LOG" ]]; then
	fail "nenhuma linha do gpu_unlock no log do kernel (modulo nao executou?)"
else
	printf '%s\n' "$LOG" | sed 's/^/       /'
	echo
	grep -q 'gpu_unlock: unlocked' <<<"$LOG" \
		&& pass "modulo reportou 'unlocked'" \
		|| fail "modulo nao reportou 'unlocked'"
	grep -q 'no supported card' <<<"$LOG" \
		&& fail "modulo viu a placa mas nao tem recipe para ela (patch GA107 ausente?)"
	grep -q 'ss0=0x88888888' <<<"$LOG" \
		&& pass "SS0 = 0x88888888 (BF16 full rate)" \
		|| fail "SS0 nao ficou em 0x88888888"
	grep -q 'ss1=0x8' <<<"$LOG" \
		&& pass "SS1 = 0x8 (IMLA4 full rate)" \
		|| fail "SS1 nao ficou em 0x8"
	grep -q 'plm=0xffffffff' <<<"$LOG" \
		&& pass "FEAT_OVR_PLM = 0xffffffff" \
		|| warn "PLM nao aparece como 0xffffffff no log"
fi

echo
echo "== resumo: $OK ok, $WARN aviso(s), $FAIL falha(s) =="
if (( FAIL == 0 )); then
	echo "Estado consistente. Confirme o ganho com: ./benchmark-unlock.py"
	exit 0
fi
cat <<'EOF'

Se o log tem 'unlocked' mas o benchmark nao muda:
  - confirme nvidia.NVreg_DynamicPowerManagement=0x00 na cmdline;
  - faca cold power cycle (desligar, tirar o carregador, segurar power 30 s);
  - garanta AC ligado e perfil performance.
EOF
exit 1
