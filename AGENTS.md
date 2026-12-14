# AGENTS.md — GJ-TEC-OS

## Objetivo

Preserve a arquitetura, a estrutura e a cadeia de compilação existentes. Faça alterações cirúrgicas e mantenha o código e a documentação consistentes.

## Inicialização do sistema

- A forma padrão de iniciar o GJ-TEC-OS é executar `./iniciar.sh` a partir da raiz do projeto.
- Após o kernel iniciar, mostre o menu `1. Usar` ou `2. Instalar`; Enter seleciona Usar por padrão. A instalação ainda não está implementada: informar isso e não modificar o disco quando essa opção for selecionada.
- O script muda para o diretório onde está localizado, carrega `gj-tec-os.bin` e conecta `gj-tec-os-dados.img` como disco persistente. Ele configura QEMU NAT com uma NIC RTL8139, CPU `max` (RDRAND) e RTC em UTC, além da máquina e do dispositivo de áudio. Não substitua esse fluxo por `qemu-system-x86_64 -kernel ...` ou por inicialização direta da ISO: esses comandos ignoram a configuração e o disco usados no fluxo normal.
- O script exige que `gj-tec-os-dados.img` exista. Para anexar um diretório já montado no host, use `./iniciar.sh "/caminho/do/diretorio"`. Para usar uma imagem de disco externa, use `./iniciar.sh --imagem "/caminho/volume.raw"`; o script cria um overlay temporário para não gravar diretamente na imagem original.
- No sistema convidado, os programas de inicialização `.gje` ficam no diretório virtual `inicializacao/` (equivalente a `/inicializacao`), dentro do disco de dados do GJ-TEC-OS — não em uma pasta homônima do host. No boot, o kernel cria esse diretório se necessário, instala `hardware.gje` e executa os programas `.gje` encontrados nele. Depois, o console inicia em `/`.
- Preserve `iso/`: ela contém os arquivos de boot usados para gerar e testar a imagem ISO, embora o fluxo padrão de execução seja `./iniciar.sh`.

## Ajuda interna obrigatória

O comando `ajuda` deve apresentar informações reais do OS e todos os comandos públicos implementados, incluindo sintaxe, argumentos e descrição. O comando `sistema` deve exibir as informações oficiais do OS: nome, versão quando definida, arquitetura e funcionalidades existentes. Mantenha a versão única definida no código sincronizada com `ajuda`, `sistema` e `README.md`. Não invente versões nem anuncie funcionalidades futuras.

Mantenha o catálogo centralizado de comandos como fonte única para reconhecimento e geração da ajuda sempre que a arquitetura atual permitir. Ao criar, modificar, renomear ou remover um comando, atualize esse catálogo e a ajuda na mesma tarefa. Mantenha `sistema` e `ajuda` sincronizados quando informações ou funcionalidades do OS mudarem.

Como a tela VGA não oferece rolagem interativa, a ajuda deve mostrar os comandos em páginas navegáveis, com o número da página atual e o total, uma entrada por linha e controles explícitos. Na implementação atual, use as setas cima/baixo para navegar, Enter para avançar e Esc para sair da ajuda. Inclua também as orientações de entrada e atalhos efetivamente suportados. Não omita comandos como `history`.

Antes de concluir alterações em comandos ou informações do OS, confira a correspondência entre o que o console reconhece e o que `ajuda` e `sistema` exibem. Quando for possível interagir com o QEMU, execute `ajuda` e confira a navegação e a listagem completa. Se não for possível interagir, informe que essa validação em execução está pendente.

## Rede e firewall

- A rede implementada destina-se ao QEMU user-mode NAT e usa RTL8139 por polling, lwIP `NO_SYS` com IPv4 e Mbed TLS para HTTPS. Inicialize a interface e solicite DHCP automaticamente durante o boot, antes de executar programas de inicialização e disponibilizar o console. `rede` exibe o estado e tenta DHCP caso ainda não haja endereço; `ping` e `web` também devem inicializar a rede se necessário.
- O firewall de pacotes em `network/packet_filter.cpp` deve continuar no caminho de entrada e saída, antes de entregar quadros ao lwIP ou ao dispositivo. Valide comprimentos, endereços, checksums e flags antes de aceitar pacotes; a política stateful em `firewall.hpp` não substitui essa validação.
- A política de saída permite DHCP, DNS UDP, ICMP echo e TCP somente nas portas 80/443. A entrada é bloqueada por padrão e aceita apenas respostas associadas a fluxos iniciados pelo OS e DHCP enquanto houver solicitação ativa. ARP fica limitado à interface e à sub-rede configurada, com a exceção estrita das sondagens ACD de DHCP (origem `0.0.0.0`) e dos quadros correspondentes necessários para detectar conflito de endereço. Não adicione encaminhamento ou serviços de entrada sem solicitação explícita.
- Os temporizadores lwIP precisam de `sys_now()` monotônico com resolução de milissegundos; mantenha-o separado do relógio de parede UTC usado por `time()` e pelos certificados. A resolução de um segundo do RTC, sozinha, é insuficiente para timers ACD/DHCP.
- Fragmentos IPv4, opções IPv4, protocolos não suportados e quadros malformados são descartados. Não altere para uma permissão ampla nem aceite configurações de firewall não confiáveis.
- TLS exige certificado confiável, nome do servidor correspondente, RTC válido e RDRAND; a validação de certificados deve falhar fechada. Não enfraqueça a verificação de hostname/certificados nem substitua a entropia criptográfica por RDTSC.
- A pilha usa o heap do kernel; monitore o limite inicial de memória definido por `linker.ld` e `loader.s`. Se ele mudar, mantenha coerentes o mapa de páginas de identidade e o limite do linker. Use `make test` para os testes do firewall, parser de pacotes e compatibilidade freestanding.
- Só declare conectividade externa ou proteção efetivamente observada depois de testar no QEMU. Inspeção do código e testes host não comprovam DHCP, DNS, Internet ou HTTPS em execução.

## Rotina de compilação e validação

Após cada solicitação de implementação, correção ou manutenção, execute os passos abaixo, nesta ordem, a partir da raiz do repositório. Não instale pacotes nem use `sudo` sem autorização.

1. Compile os arquivos C++:

   ```sh
   g++ -m64 -ffreestanding -mno-red-zone -mgeneral-regs-only -fno-pie -O2 -Wall -Wextra -std=c++17 -c main.cpp -o main.o
   g++ -m64 -ffreestanding -mno-red-zone -mgeneral-regs-only -fno-pie -O2 -Wall -Wextra -std=c++17 -c kernel.cpp -o kernel.o
   ```

2. Atualize o kernel:

   ```sh
   make gj-tec-os.bin
   ```

   O alvo compila o driver, o firewall, lwIP e Mbed TLS nas configurações freestanding do projeto. Confirme que `gj-tec-os.bin` foi atualizado. Copie a imagem nova para `iso/boot/gj-tec-os.bin`, conforme o caminho usado pela configuração do GRUB.

3. Gere a ISO:

   ```sh
   grub-mkrescue -o gj-tec-os.iso iso/
   ```

4. Inicie o sistema pelo fluxo padrão:

   ```sh
   ./iniciar.sh
   ```

   Esse deve ser o último comando da rotina normal de compilação e teste. Se a geração da ISO falhar, ainda tente `./iniciar.sh` quando a compilação e a linkedição tiverem sido concluídas, pois o script inicia o kernel diretamente e não depende da ISO. Não substitua o script por outra forma de inicialização. Não encerre sessões QEMU que não tenham sido iniciadas durante a tarefa.

Respeite a arquitetura x86-64, as flags e os nomes existentes. Em caso de falha, analise o erro e repita a rotina a partir da etapa necessária; não trate artefatos antigos como resultados novos. Se o terminal não permitir observar ou interagir com o QEMU, informe essa limitação e não afirme que o boot ou os testes interativos foram comprovados.

## Relatório final

Informe as alterações realizadas, os resultados da compilação de `main.cpp` e `kernel.cpp`, da atualização de `gj-tec-os.bin`, da geração da ISO e da execução de `./iniciar.sh`. Diferencie o lançamento do QEMU da inicialização comprovada do kernel e informe se `ajuda` foi conferido interativamente. Registre erros, avisos e limitações.
