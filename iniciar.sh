#!/bin/sh
set -eu

cd "$(dirname "$0")"
if [ ! -f gj-tec-os-dados.img ]; then
    printf '%s\n' 'Disco de dados gj-tec-os-dados.img não encontrado.' >&2
    exit 1
fi

exec qemu-system-x86_64 -kernel gj-tec-os.bin \
    -drive file=gj-tec-os-dados.img,format=raw,if=ide,index=0 \
    -name 'GJ-TEC-OS com disco'
