# Daytona USA XBLA para Chimera 414da0c9

Não ofereço suporte nem me responsabilizo pelo uso do código.

## Abrir pelo menu do Chimera de 12/12

Use o **chimera.exe da cópia isolada Chimera-Daytona-12-12**. Selecione **File → Recent Projects → Daytona USA.chimeraProject**. Também é possível usar **File → Open Project** e selecionar o projeto em Movies. Para criar outro projeto, use File → New Chimera Project → Games → daytona_recomp e adicione o arquivo LIVE World 58410B1D. Se o projeto começar pausado, pressione Pause e clique no jogo.

O Chimera carrega o ReXGlue dentro de `chimera.exe` por meio de `lib/Daytona12.dll`. O jogo dispensa inicializador, Lua e daytona.exe. Use uma sessão por processo. Feche a janela inteira antes de iniciar outra sessão. Com a biblioteca original do Chimera, o core mostra apenas o inspetor de pacote.

Configure o P1 em Config no Chimera. A DLL usa exclusivamente o que o core recebe do Chimera. No projeto local de teste, Z é Start, G confirma, H volta, W/S navegam, A/D viram, K acelera (RT) e I freia (LT). As associações dependem das preferências da instalação. No TAStudio, ative Recording mode para gravar entradas ao vivo. Em reprodução, os comandos vêm do filme. O atalho de aceleração contínua C foi removido.

## Salvar a corrida e voltar depois de fechar o Chimera

1. Entre em Arcade → Normal → Beginner → 8 voltas → Automatic. Espere a largada.
2. Pressione **F5** com a corrida em andamento. A barra verde indica gravação. Cada gravação substitui o único estado em `Data/Daytona/Daytona-World-v3.state`. O Windows protege o arquivo com DPAPI. Use a mesma conta e a mesma máquina.
3. Feche o Chimera. Reabra o projeto pelo menu, entre na mesma corrida e espere a largada. Pressione **F8**. A barra azul indica restauração. Vermelho indica indisponibilidade ou falha. Reserve F5 e F8 se usar branches do TAStudio.

O carregamento exige uma corrida ativa. A detecção de atividade não identifica a pista. Não carregue em outra pista, no título ou na demonstração. Só a configuração acima foi testada.

O adaptador usa `ce_session_save_state` e `ce_session_load_state` do Chimera e restaura 1 MiB da memória de trabalho do jogo e os campos numéricos e de texto de 252 registros do painel na thread do jogo. Durante a primeira troca de imagem após a carga, mantém a imagem salva para descartar a cena antiga na fila da GPU. A música e o mixer continuam ao vivo. O estado interno da GPU e das threads do sistema não é restaurado. Não há garantia de reprodução determinística.

Ao pausar no Chimera o jogo aguarda o próximo avanço. Para voltar também o cursor do filme, use um branch do TAStudio dentro da mesma sessão de corrida. F5 e F8 controlam um ponto de corrida independente do cursor. Os arquivos anteriores ficam separados e não são carregados pela v3. O formato agrupa a memória em blocos de 64 bytes e armazena apenas os blocos não vazios. Se a representação não couber em 512 KiB, o estado fica indisponível e a última gravação é preservada.

**Limite observado no TAStudio.** No teste da v3, o branch do quadro 4151 voltou à primeira volta a 182 km/h, com 38 segundos restantes. A comparação detectou divergência no quadro seguinte com RT pressionado nas duas execuções. A primeira volta levou 29,45 s e 29,87 s ao repetir o mesmo filme. Evite depender desta versão para sincronizar um TAS. O log compara os dados capturados com o histórico recente de até 4096 quadros. Uma diferença após editar entradas pode ser intencional.

## Repetir o teste de entradas

Com o Chimera fechado, gere um projeto novo a partir de uma cópia local do projeto Daytona USA. O script recusa sobrescrever o destino.

```powershell
python RaceMovie.py "Daytona USA.chimeraProject" DaytonaTest.chimeraProject
```

Abra DaytonaTest pelo menu e localize o pacote LIVE se solicitado. Deixe o TAStudio em reprodução até o quadro 5612. Confira a pista e a frenagem na tela. Use `python CheckMovie.py CAMINHO_DO_SESSION.LOG PID` com o identificador da linha `embedded` dessa execução. O script compara Start, A, RT, esquerda, direita, LT e RB com os valores registrados pelo ReXGlue. Ele não verifica a imagem nem o controle físico.

## Montar outra cópia isolada

O fluxo host12.yml compila libchimera.dll a partir do commit 414da0c9 do Chimera com host12.py e host12.hpp. O adaptador aceita o [artefato exato do core](https://github.com/TempestWay/chimera-core-daytona_recomp/actions/runs/52674792237) e o pacote World identificados pelos hashes em host12.hpp. Compilar um novo core exige atualizar a identificação e recompilar o motor. Preserve a instalação original.

Use Windows x64, PowerShell 7.3+, Git, Python 3, Visual Studio 2022 Build Tools com LLVM x64, Windows SDK, CMake e Ninja. O script usa um checkout dedicado de [springah/daytona_recomp](https://github.com/springah/daytona_recomp/tree/d7288bb540ec604c62392ad9ced70b6e73408ab9) em `../daytona-source`. Informe o caminho do pacote original World 58410B1D.

```powershell
./BuildRuntime.ps1 -Package "caminho do arquivo LIVE original"
```

1. Copie o executável, bibliotecas, temas, licenças e binários de 12/12 para outra pasta, sem copiar Data ou settings.json. Instale o artefato do core em cores e o motor modificado em lib dessa nova pasta.
2. Copie `../daytona-source/out/build/win-amd64-release/Daytona12.dll` para `lib` da cópia isolada.
3. Crie `Data/Daytona/daytona.ini` na cópia com `resolution = 640x360` e `startup_hint = false` em linhas separadas. Abra o projeto pelo menu. O adaptador prepara os dados locais no primeiro uso.

Play.ps1, bridge.lua, CheckRace.ps1 e CheckState.ps1 pertencem ao protótipo externo anterior. Não use esses scripts com a integração atual.

O pacote, os arquivos de mídia, o código gerado e a DLL recompilada permanecem locais. A integração usa GPLv3 ou posterior. O layout STFS, a tabela de mídia e o verificador do XEX derivam de springah/daytona_recomp. Veja LICENSES.md no core e os avisos dos projetos originais.
