# daytona_recomp para Chimera

Não ofereço suporte nem me responsabilizo pelo uso do código.

**Em desenvolvimento. Esta versão inspeciona o pacote XBLA e ainda não executa o jogo.** O core carrega o executável no domínio de memória XEX, em modo de leitura. Faltam a recompilação PowerPC, os serviços do ReXGlue, o renderizador, o áudio e os controles de corrida.

## Como testar

Use o Chimera Windows x64 de 12/12/2026 (414da0c9). Coloque `daytona_recomp.chimeraCore` em `cores`. Em **New Project**, escolha **Daytona USA XBLA (package inspector)** e informe o arquivo LIVE original de Daytona USA World (58410B1D, 240058368 bytes). O arquivo pode estar sem extensão. Use cima e baixo para selecionar uma entrada e esquerda e direita para mudar de página.

O leitor segue as cadeias STFS do pacote original. A lista mostra 175 entradas, incluindo diretórios. OK indica que o conteúdo coincide com a referência do projeto original. READ indica leitura sem verificação de conteúdo. A validação é estrita para o SHA-1 de `default.xex` e os tamanhos e somas dos 79 arquivos da tabela de mídia. Pacotes modificados podem falhar.

Execute `./test.ps1 -Package "caminho do arquivo LIVE" -Core "caminho do core"` no PowerShell para criar um projeto isolado e testar a leitura e a navegação. O teste grava capturas e uma cópia do XEX em `build`. Não publique essa pasta.

## Compilação

O GitHub Actions usa Ubuntu 24.04, o kit miniBox d6750696 e [springah/daytona_recomp d7288bb5](https://github.com/springah/daytona_recomp/tree/d7288bb540ec604c62392ad9ced70b6e73408ab9). Baixe o artefato daytona_recomp-x86_64 e extraia o core. O pacote XBLA fica fora do repositório e da compilação.

A integração usa GPLv3 ou posterior. O layout STFS foi adaptado de scripts/extract_game.py. A tabela e a soma vêm de src/dt_game_files.cpp e o SHA-1 usa src/launcher/sha1.h do projeto de springah. Os avisos e licenças estão em LICENSES.md no core.

## Resultado local

O [build 9e6c669](https://github.com/TempestWay/chimera-core-daytona_recomp/actions/runs/52669041388) passou duas vezes no runner 414da0c9 com o pacote World. O domínio XEX devolveu 2379776 bytes com SHA-1 dc1542a916016138980df77bf6ae84aca94f2d58. As capturas dos quadros 0 e 3 diferiram após os comandos e coincidiram entre as duas execuções. Este teste cobre somente o leitor e a tela de diagnóstico.

O manifesto do upstream usa ReXGlue 0.9.3 para gerar as funções de `assets/default.xex`. O projeto nativo espera memória e serviços do kernel do Xbox 360 fornecidos pelo SDK. A integração atual termina antes da entrada PowerPC 0x82210E98. Ainda não há suporte a TAS de corridas.
