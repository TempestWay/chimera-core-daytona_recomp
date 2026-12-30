# Daytona USA XBLA para Chimera 12/12 (414da0c9)

Não ofereço suporte nem me responsabilizo pelo uso do código.

**Em desenvolvimento. O jogo ainda não é jogável no core nativo.**

O projeto anterior com bridge foi descontinuado. A tela do menu podia reaparecer por um quadro e a partida prosseguia da posição anterior. Os arquivos antigos permanecem para referência. Não instale o core antigo nem substitua a libchimera.dll.

## Execução no miniBox

O código em `native/guest.c` interpreta um subconjunto de PowerPC dentro de core.wbx. O miniBox guarda registradores, imagem em memória, pilha, dados do kernel e heap. Cada avanço do depurador executa uma instrução ou uma chamada de sistema implementada. Uma operação desconhecida interrompe a CPU e registra o endereço e a causa. Não há processo auxiliar, DLL do jogo, Lua ou leitura da partida anterior.

O pacote de diagnóstico se chama `daytona_cpu_test.chimeraCore` para evitar confusão com projetos antigos. Não gera vídeo ou áudio do jogo. O relógio de vídeo do pacote serve apenas ao protocolo do Chimera. Os passos medidos aqui são instruções, não quadros de corrida.

## Teste local de restauração

O teste depende da árvore local de desenvolvimento em Windows x64 com PowerShell 7, LLVM do VS 2022 Build Tools, miniBox em `../lp-kit` e o checkout de springah/daytona_recomp em `../daytona-source` na revisão d7288bb540ec604c62392ad9ced70b6e73408ab9. Requer as bibliotecas estáticas do SDK e o build.ninja de win-amd64-release já configurado. A imagem de teste depende desse build específico.

1. Com o default.xex original em extracted, execute `./native/fixture.ps1` para preparar os dados locais de teste. O SDK em modo ferramenta carrega a imagem durante a preparação. Nenhum código do SDK é vinculado ao core.
2. Execute `./native/test.ps1`. Ele compila o core e usa o chimera-run oficial de 12/12 em diretórios isolados em build/native.
3. O teste salva após 389 passos, recarrega em outros processos e compara os cinco domínios após 390, 640 e 885 passos com entradas neutras. Também volta de 885 para 390 pelo histórico. O próximo endereço é 0x824FEB2C, RtlInitializeCriticalSection.

Ainda faltam o carregamento direto do pacote LIVE, instruções e serviços do Xbox 360, temporização por quadro, gráficos, áudio e a leitura dos controles pelo jogo. O teste não valida o TAStudio em corrida. Mantenha imagens, estados, código gerado e arquivos do jogo fora do Git.
