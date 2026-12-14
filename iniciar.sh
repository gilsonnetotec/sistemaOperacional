#!/bin/sh
set -eu

backing=
if [ "$#" -eq 1 ] && [ -d "$1" ]; then
    backing="fat:$(realpath -- "$1")"
elif [ "$#" -eq 2 ] && [ "$1" = --imagem ] && [ -f "$2" ]; then
    backing="$(realpath -- "$2")"
elif [ "$#" -ne 0 ]; then
    printf '%s\n' 'Uso: ./iniciar.sh [pasta montada | --imagem arquivo.raw]' >&2
    exit 1
fi

cd "$(dirname "$0")"
if [ ! -f gj-tec-os-dados.img ]; then
    printf '%s\n' 'Disco de dados gj-tec-os-dados.img não encontrado.' >&2
    exit 1
fi

set -- -kernel gj-tec-os.bin \
    -machine pc,pcspk-audiodev=gjtec-speaker \
    -cpu max \
    -rtc base=utc,clock=host \
    -audiodev "${GJTEC_AUDIO_BACKEND:-sdl},id=gjtec-speaker" \
    -netdev user,id=gjtec-net \
    -device rtl8139,netdev=gjtec-net \
    -drive file=gj-tec-os-dados.img,format=raw,if=ide,index=0 \
    -name 'GJ-TEC-OS com disco'

if [ -z "$backing" ]; then
    exec qemu-system-x86_64 "$@"
fi

# IDE needs a writable backend. Keep any writes in a disposable overlay.
temporary_directory="$(mktemp -d /tmp/gjtec-externo.XXXXXXXX)"
trap 'rm -f -- "$temporary_directory/externo.qcow2"; rmdir -- "$temporary_directory"' 0
overlay="$temporary_directory/externo.qcow2"
qemu-img create -q -f qcow2 -F raw -b "$backing" "$overlay"
exec 3<&0
qemu-system-x86_64 "$@" -drive "file=$overlay,format=qcow2,if=ide,index=1" <&3 &
emulator=$!
stop_emulator() {
    kill -TERM "$emulator" 2>/dev/null || true
    wait "$emulator" 2>/dev/null || true
    exit "$1"
}
trap 'stop_emulator 130' INT
trap 'stop_emulator 143' TERM
wait "$emulator"
