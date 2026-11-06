#!/usr/bin/env bash
# Read-only preflight for the gpu-unlock GA107 build on Debian/Ubuntu.
# Prints PASS/WARN/FAIL and exits non-zero if a hard requirement is missing.
set -uo pipefail

OK=0
WARN=0
FAIL=0

pass() { printf '[ OK ] %s\n' "$*"; OK=$((OK + 1)); }
warn() { printf '[WARN] %s\n' "$*"; WARN=$((WARN + 1)); }
fail() { printf '[FAIL] %s\n' "$*"; FAIL=$((FAIL + 1)); }

echo "== sistema =="
if [[ -r /etc/os-release ]]; then
	# shellcheck disable=SC1091
	. /etc/os-release
	echo "distro: ${PRETTY_NAME:-desconhecida}"
	case " ${ID:-} ${ID_LIKE:-} " in
		*" debian "*|*" ubuntu "*) pass "familia Debian/Ubuntu" ;;
		*) warn "fora de Debian/Ubuntu; os comandos do guia assumem apt" ;;
	esac
else
	warn "/etc/os-release ausente"
fi
echo "kernel: $(uname -r)"
echo "arch:   $(uname -m)"
[[ "$(uname -m)" == "x86_64" ]] && pass "x86_64" || fail "arquitetura nao x86_64"

echo
echo "== GPU =="
if command -v lspci >/dev/null; then
	if lspci -nn | grep -qi '10de:25ec'; then
		pass "GeForce RTX 3050 6GB Laptop (10de:25ec) visivel"
		lspci -nn | grep -i '10de:25ec' | sed 's/^/       /'
	else
		fail "10de:25ec nao encontrado no lspci"
	fi
else
	fail "lspci ausente (apt install pciutils)"
fi

if command -v nvidia-smi >/dev/null && nvidia-smi >/dev/null 2>&1; then
	pass "driver NVIDIA carregado"
	nvidia-smi --query-gpu=name,driver_version,memory.total --format=csv,noheader | sed 's/^/       /'
	DRIVER_TEXT="$(nvidia-smi 2>/dev/null | head -3)"
	if grep -qi 'open kernel' <<<"$DRIVER_TEXT"; then
		echo "       variante: open kernel modules"
	else
		echo "       variante: proprietary (os relatos usam open; ambas tendem a funcionar)"
	fi
else
	warn "nvidia-smi indisponivel: instale o driver NVIDIA antes do gpu_unlock"
fi

echo
echo "== build =="
if [[ -d "/lib/modules/$(uname -r)/build" ]]; then
	pass "headers do kernel $(uname -r)"
else
	fail "faltam headers: sudo apt install linux-headers-$(uname -r)"
fi
command -v dkms >/dev/null && pass "dkms presente" || fail "dkms ausente"
command -v zstd >/dev/null && pass "zstd presente" || fail "zstd ausente"
command -v python3 >/dev/null && pass "python3 presente" || fail "python3 ausente"
command -v dpkg-buildpackage >/dev/null && pass "dpkg-buildpackage presente" || fail "dpkg-dev ausente"

echo
echo "== Secure Boot =="
if command -v mokutil >/dev/null; then
	SB_STATE="$(mokutil --sb-state 2>&1 || true)"
	echo "       $SB_STATE"
	if grep -qi 'enabled' <<<"$SB_STATE"; then
		warn "Secure Boot ligado: a MOK precisa estar enrollada antes do boot"
	elif grep -qi 'disabled' <<<"$SB_STATE"; then
		pass "Secure Boot desligado"
	fi
else
	warn "mokutil ausente: sudo apt install mokutil"
fi

echo
echo "== initramfs =="
GEN=""
[[ -d /etc/initramfs-tools ]] && GEN="${GEN} initramfs-tools"
[[ -d /usr/lib/dracut ]] && GEN="${GEN} dracut"
[[ -f /etc/mkinitcpio.conf ]] && GEN="${GEN} mkinitcpio"
if [[ -n "$GEN" ]]; then
	pass "gerador(es):${GEN}"
else
	fail "nenhum gerador de initramfs reconhecido"
fi
if command -v lsinitramfs >/dev/null && [[ -f "/boot/initrd.img-$(uname -r)" ]]; then
	if lsinitramfs "/boot/initrd.img-$(uname -r)" 2>/dev/null | grep -qi 'gpu_unlock'; then
		pass "gpu_unlock ja esta no initramfs"
	else
		warn "gpu_unlock ainda nao esta no initramfs (esperado antes do build)"
	fi
fi

echo
echo "== cmdline =="
if grep -q 'gpu_unlock\.targets=' /proc/cmdline; then
	pass "gpu_unlock.targets presente"
else
	warn "gpu_unlock.targets ausente (esperado antes da configuracao)"
fi
if grep -q 'NVreg_DynamicPowerManagement=0x00' /proc/cmdline; then
	pass "NVreg_DynamicPowerManagement=0x00 presente"
else
	warn "NVreg_DynamicPowerManagement=0x00 ausente (obrigatorio em notebook)"
fi

echo
echo "== disco =="
df -h / | sed 's/^/       /'
AVAIL_GB="$(df -BG --output=avail / | tail -1 | tr -dc '0-9')"
if [[ -n "$AVAIL_GB" ]] && (( AVAIL_GB < 5 )); then
	fail "menos de 5 GB livres em / (build baixa ~2-3 GB de inputs)"
else
	pass "espaco em / suficiente para o build"
fi

echo
echo "== resumo: $OK ok, $WARN aviso(s), $FAIL falha(s) =="
(( FAIL == 0 )) || exit 1
exit 0
