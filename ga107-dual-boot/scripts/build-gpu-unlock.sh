#!/usr/bin/env bash
# Build and install gpu-unlock with GA107 (10de:25ec) support on Debian/Ubuntu.
# Run as a normal user, not with sudo: the script calls sudo where needed.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PATCH="${SCRIPT_DIR}/../patches/ga107-25ec.patch"
REPO_URL="https://github.com/Zagitta/gpu-unlock.git"
DIR="${HOME}/src/gpu-unlock"
REF="main"
CONFIGURE=0

usage() {
	cat <<EOF
Uso (sem sudo):
  ./build-gpu-unlock.sh [opcoes]

  --dir DIR       diretorio do clone (padrao: \$HOME/src/gpu-unlock)
  --ref REF       branch/tag/commit (padrao: main)
  --patch FILE    patch GA107 (padrao: ../patches/ga107-25ec.patch)
  --configure     tambem configura /etc/default/grub e roda update-grub
  -h, --help      esta ajuda
EOF
}

while [[ $# -gt 0 ]]; do
	case "$1" in
		--dir) DIR="$2"; shift 2 ;;
		--ref) REF="$2"; shift 2 ;;
		--patch) PATCH="$2"; shift 2 ;;
		--configure) CONFIGURE=1; shift ;;
		-h|--help) usage; exit 0 ;;
		*) echo "opcao desconhecida: $1" >&2; usage; exit 2 ;;
	esac
done

if [[ $EUID -eq 0 ]]; then
	echo "Rode como usuario normal; o script chama sudo quando precisa." >&2
	exit 1
fi
command -v sudo >/dev/null || { echo "sudo nao encontrado" >&2; exit 1; }
[[ -f "$PATCH" ]] || { echo "patch nao encontrado: $PATCH" >&2; exit 1; }

echo "== 1/5: dependencias =="
sudo apt-get update
sudo apt-get install -y git build-essential dkms libelf-dev \
	"linux-headers-$(uname -r)" python3 zstd debhelper dh-sequence-dkms \
	dpkg-dev fakeroot xz-utils

echo "== 2/5: codigo =="
if [[ -d "$DIR/.git" ]]; then
	origin="$(git -C "$DIR" config --get remote.origin.url || true)"
	case "$origin" in
		*gpu-unlock*) echo "reutilizando $DIR" ;;
		*) echo "$DIR existe mas nao e o repo gpu-unlock (origin=$origin)" >&2; exit 1 ;;
	esac
else
	mkdir -p "$(dirname "$DIR")"
	git clone "$REPO_URL" "$DIR"
fi

cd "$DIR"
git rev-parse --verify "$REF" >/dev/null 2>&1 || { echo "ref inexistente: $REF" >&2; exit 1; }
git checkout "$REF"
echo "HEAD: $(git log -1 --oneline)"

echo "== 3/5: patch GA107 =="
if grep -q 'GA107(0x25ec)' kernel/gpu_unlock/recipes.c; then
	echo "patch ja presente"
else
	git apply --check "$PATCH"
	git apply "$PATCH"
	echo "patch aplicado"
fi
grep -n 'GA107' kernel/gpu_unlock/recipes.c

echo "== 4/5: build (baixa ~2-3 GB de inputs em ~/.cache/gpu-unlock) =="
make deb
ls -l build/deb/*.deb

echo "== 5/5: instalacao =="
sudo apt-get install -y ./build/deb/gpu-unlock-dkms_*.deb ./build/deb/gpu-unlock-firmware_*.deb
dkms status | grep -i gpu-unlock || true

cat <<EOF

Instalado. Conferencias obrigatorias:
  modinfo gpu_unlock | grep -E 'signer|sig_id'
  lsinitramfs /boot/initrd.img-\$(uname -r) | grep -i gpu

EOF

if [[ $CONFIGURE -eq 1 ]]; then
	sudo "${SCRIPT_DIR}/configure-grub.sh"
else
	cat <<EOF
Falta a cmdline do kernel. Rode:
  sudo ${SCRIPT_DIR}/configure-grub.sh
ou adicione manualmente em /etc/default/grub:
  gpu_unlock.targets=all nvidia.NVreg_DynamicPowerManagement=0x00
EOF
fi
