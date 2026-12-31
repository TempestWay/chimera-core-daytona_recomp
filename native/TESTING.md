# Daytona USA XBLA para Chimera 12/12 (414da0c9)

Não ofereço suporte nem me responsabilizo pelo uso do código.

**Em desenvolvimento. O jogo ainda não é jogável no core nativo.**

O projeto anterior com bridge foi descontinuado. A tela do menu podia reaparecer por um quadro e a partida prosseguia da posição anterior. Os arquivos antigos permanecem para referência. Não instale o core antigo nem substitua a libchimera.dll.

## Execução no miniBox

O código em `native/guest.c` interpreta um subconjunto de PowerPC dentro de core.wbx. O miniBox guarda registradores, imagem em memória, pilha, dados do kernel e heap. O teste agrupa as instruções em lotes configuráveis e intercala as threads do Xbox 360. Uma operação desconhecida interrompe a CPU e registra o endereço e a causa. Não há processo auxiliar, DLL do jogo, Lua ou leitura da partida anterior.

O pacote de diagnóstico se chama `daytona_cpu_test.chimeraCore` para evitar confusão com projetos antigos. O core monta o pacote LIVE em modo de leitura, usa uma imagem de inicialização local e processa os primeiros comandos PM4 da GPU. Os avanços ainda medem lotes de instruções. A segunda troca de imagem ainda ocorre durante a inicialização.

## Teste local de restauração

O teste depende da árvore local de desenvolvimento em Windows x64 com PowerShell 7, LLVM do VS 2022 Build Tools, miniBox em `../lp-kit` e o checkout de springah/daytona_recomp em `../daytona-source` na revisão d7288bb540ec604c62392ad9ced70b6e73408ab9. Requer as bibliotecas estáticas do SDK e o build.ninja de win-amd64-release já configurado. A imagem de teste depende desse build específico.

1. Com o default.xex original em extracted, execute `./native/fixture.ps1` para preparar os dados locais de teste. O SDK em modo ferramenta carrega a imagem durante a preparação. Nenhum código do SDK é vinculado ao core.
2. Execute `./native/test.ps1 -Package "caminho-do-pacote-LIVE"`. Ele compila o core e usa o chimera-run oficial de 12/12 em diretórios isolados em build/native.
3. O teste salva após 998 lotes de 107 mil passos e recarrega em processos novos. Compara a CPU, a GPU, a imagem e o conteúdo comprimido do estado com execuções desde o início nos lotes 999 e 1000. Também compara a CPU ao voltar pelo histórico e confere os bytes de entrada de P1 em um filme curto.

Ainda faltam serviços do Xbox 360, temporização por quadro, renderização 3D e áudio do jogo. Não há validação de teclado, controle físico ou determinismo no TAStudio em corrida. Mantenha imagens, estados, código gerado e arquivos do jogo fora do Git.

No diagnóstico com 181 lotes de 1.048.576 passos e entradas neutras, o core chegou a 189.778.255 instruções sem falha da CPU. O domínio Media registrou duas aberturas e zero bytes lidos pelas chamadas de arquivo do jogo. A execução terminou pelo limite do teste, ainda sem menu ou corrida.
