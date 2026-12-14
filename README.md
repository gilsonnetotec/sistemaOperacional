# GJ-TEC-OS

**Versão:** 1.0  
**Arquitetura:** x86-64

GJ-TEC-OS é um sistema operacional experimental, compilado como kernel freestanding. Ele oferece console interativo, sistema de arquivos persistente e ferramentas para interpretar e compilar programas C, C++ e Assembly para executáveis GJE.

## Estado do projeto

- O menu inicial oferece **Usar** e **Instalar**. Enter ou `1` inicia o sistema; `2` informa que o instalador ainda não está disponível e não altera o disco.
- O firewall em `firewall.hpp` é apenas um núcleo de políticas. Ainda não há driver de rede nem pilha IP integrada; portanto, o sistema não filtra tráfego de rede.
- O comando `ajuda` lista os comandos disponíveis no console; `sistema` exibe as informações do OS.

## Compilar e gerar a ISO

Execute na raiz do repositório:

```sh
g++ -m64 -ffreestanding -mno-red-zone -mgeneral-regs-only -fno-pie -O2 -Wall -Wextra -std=c++17 -c main.cpp -o main.o
g++ -m64 -ffreestanding -mno-red-zone -mgeneral-regs-only -fno-pie -O2 -Wall -Wextra -std=c++17 -c kernel.cpp -o kernel.o
make gj-tec-os.bin
cp gj-tec-os.bin iso/boot/gj-tec-os.bin
grub-mkrescue -o gj-tec-os.iso iso/
```

O build também requer as ferramentas do GNU assembler/linker/binutils, GRUB, xorriso e mtools.

## Iniciar

A forma padrão de iniciar o sistema é:

```sh
./iniciar.sh
```

O script inicia o kernel no QEMU e conecta `gj-tec-os-dados.img`, que guarda os arquivos persistentes do OS. Essa imagem precisa existir. O script também aceita um diretório já montado ou uma imagem externa:

```sh
./iniciar.sh "/media/usuario/VOLUME"
./iniciar.sh --imagem volume.raw
```

Para a imagem externa, o script usa um overlay temporário, preservando o arquivo original. Faça cópia de segurança de `gj-tec-os-dados.img` antes de alterá-la ou substituí-la.

## Inicialização de programas

Os programas `.gje` executados automaticamente no boot ficam em `/inicializacao` **dentro do sistema de arquivos do OS**, armazenado na imagem de dados. Isso não corresponde a uma pasta no host. Depois da inicialização, o console começa em `/`.

No console, use `ajuda` para consultar sintaxe, descrições e atalhos. Por exemplo:

```text
ajuda
sistema
ls
```

