AGENTS.md — GJ-TEC-OS
Objetivo
Estas instruções são obrigatórias para o agente de IA que trabalha neste projeto de kernel. Preserve a arquitetura, a estrutura e a cadeia de compilação existentes, salvo solicitação explícita do usuário.
Rotina obrigatória após cada tarefa
Após concluir cada solicitação de implementação, correção, manutenção ou alteração do projeto, e antes de apresentar a resposta final, execute os procedimentos abaixo no terminal, a partir da raiz do projeto. Não apenas sugira ou apresente os comandos: execute-os efetivamente.
1. Compilar os arquivos C++
Execute, nesta ordem:
g++ -m32 -ffreestanding -O2 -Wall -Wextra -std=c++17 -c main.cpp -o main.o
g++ -m32 -ffreestanding -O2 -Wall -Wextra -std=c++17 -c kernel.cpp -o kernel.o
2. Atualizar o binário do kernel
Utilize a etapa de linkedição já existente no projeto, caso necessária, para gerar ou atualizar gj-tec-os.bin a partir dos objetos recém-compilados e dos demais objetos necessários. Verifique também se a estrutura iso/ contém a versão atualizada do kernel no local esperado pela configuração do GRUB.

Não invente parâmetros de linkedição, scripts ou arquivos. Consulte o processo de build existente. Se não houver informações suficientes para atualizar o binário, informe o impedimento e não trate um binário antigo como resultado da compilação atual.
3. Gerar a imagem ISO
grub-mkrescue -o gj-tec-os.iso iso/
4. Executar o kernel no QEMU
Após o sucesso das etapas anteriores, execute obrigatoriamente:
qemu-system-x86_64 -kernel gj-tec-os.bin
Esse deve ser o último comando da rotina normal de compilação e teste. Não substitua o comando por outro modo de inicialização sem autorização do usuário.

Quando o ambiente permitir, mantenha a sessão do QEMU disponível para inspeção. Se o terminal ou o ambiente do agente não permitir sessões interativas ou interface gráfica, informe a limitação. Não afirme que o kernel inicializou corretamente sem evidência do teste.
Regras de execução e validação
- Execute a rotina mesmo quando a alteração de código for pequena.
- Respeite rigorosamente a ordem das etapas e verifique o código de saída dos comandos de compilação e geração da ISO.
- Em caso de falha, não prossiga com artefatos desatualizados. Analise o erro, corrija-o dentro do escopo autorizado e repita a rotina a partir da etapa necessária. Se não for possível corrigir, informe o bloqueio.
- Preserve as flags de compilação, os nomes dos arquivos e a arquitetura de 32 bits utilizada na compilação (-m32).
- Não altere dependências, ferramentas, scripts de build ou configurações do sistema operacional sem autorização.
- Não instale pacotes nem execute comandos com sudo automaticamente.
- Não encerre sessões do QEMU que não tenham sido iniciadas pelo agente.
- Não declare sucesso se algum comando obrigatório não tiver sido executado ou tiver falhado.
Relatório final de cada tarefa
Informe objetivamente:
- Alterações realizadas.
- Resultado da compilação de main.cpp e kernel.cpp.
- Situação da atualização de gj-tec-os.bin.
- Resultado da geração de gj-tec-os.iso.
- Resultado observado da execução no QEMU, distinguindo lançamento do emulador de inicialização comprovada do kernel.
- Erros, avisos e limitações encontrados, quando houver.