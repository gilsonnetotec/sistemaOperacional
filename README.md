# GJ-TEC-OS

**Versão:** 2.0  
**Arquitetura:** x86-64

GJ-TEC-OS é um sistema operacional experimental, compilado como kernel freestanding. Ele oferece console interativo, sistema de arquivos persistente e ferramentas para interpretar e compilar programas C, C++ e Assembly para executáveis GJE.

## Estado do projeto

- O menu inicial oferece **Usar** e **Instalar**. Enter ou `1` inicia o sistema; `2` informa que o instalador ainda não está disponível e não altera o disco.
- A rede está integrada ao fluxo padrão do QEMU por uma NIC RTL8139 e user-mode NAT. O firewall valida quadros e pacotes antes da pilha lwIP: permite saída DHCP, DNS UDP, ICMP echo e TCP nas portas 80/443; bloqueia entradas não solicitadas e protocolos não suportados. ARP é restrito à interface/sub-rede, incluindo apenas as sondagens ACD e respostas necessárias à configuração DHCP.
- Os timers de rede usam um contador monotônico em milissegundos calibrado pelo RTC; a hora UTC do RTC continua sendo usada separadamente para validar certificados HTTPS.
- A rede é inicializada automaticamente durante o boot e tenta obter um endereço por DHCP antes de disponibilizar o console. Se não houver resposta, o boot continua após o timeout e `rede`, `ping <host>` ou `web <url>` podem tentar inicializar a conexão novamente. HTTPS requer certificado confiável, hostname válido, RTC correto e suporte a RDRAND da CPU configurada pelo launcher.
- A implementação atual é IPv4 e destinada ao QEMU; não oferece suporte a NICs físicas, IPv6, fragmentação IP, serviços de entrada ou garantia de conectividade fora de execução validada.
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

O build também requer GCC/G++, GNU assembler/linker/binutils, GRUB, xorriso e mtools. Os componentes lwIP, Mbed TLS e o bundle de CAs estão incluídos no repositório; licenças e adaptações estão descritas em [THIRD_PARTY.md](./THIRD_PARTY.md). Execute `make test` para os testes host do firewall e do parser de rede.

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

O launcher configura NAT de usuário, RTL8139, CPU `max` para RDRAND e RTC em UTC. O DHCP é solicitado automaticamente no boot. No console, `rede` e `ifconfig` (alias somente para consulta) mostram o estado da interface; `route` lista as rotas IPv4; `nslookup example.com` consulta DNS; e `netstat` mostra conexões TCP e descartes do firewall. Também estão disponíveis `ping example.com` para ICMP e `web https://example.com/` para uma requisição HTTPS com validação do certificado e do hostname. O firewall não permite conexões de entrada não solicitadas e limita as conexões de saída.

## Inicialização de programas

Os programas `.gje` executados automaticamente no boot ficam em `/inicializacao` **dentro do sistema de arquivos do OS**, armazenado na imagem de dados. Isso não corresponde a uma pasta no host. Depois da inicialização, o console começa em `/`.

No console, use `ajuda` para consultar sintaxe, descrições e atalhos. Por exemplo:

```text
ajuda
sistema
rede
ifconfig
route
nslookup example.com
netstat
ping example.com
web https://example.com/
ls
```

