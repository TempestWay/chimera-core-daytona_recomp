# Daytona USA XBLA para Chimera 414da0c9

Não ofereço suporte nem me responsabilizo pelo uso do código.

## Abrir pelo menu do Chimera de 12/12

Use o **chimera.exe da cópia isolada Chimera-Daytona-12-12**. Selecione **File → Recent Projects → Daytona USA.chimeraProject**. Também é possível usar **File → Open Project** e selecionar o projeto em Movies. Para criar outro projeto, use File → New Chimera Project → Games → daytona_recomp e adicione o arquivo LIVE World 58410B1D. Se o projeto começar pausado, pressione Pause e clique no jogo.

O Chimera carrega o ReXGlue dentro de `chimera.exe` por meio de `lib/Daytona12.dll`. O jogo dispensa inicializador, Lua e daytona.exe. Use uma sessão por processo. Feche a janela inteira antes de iniciar outra sessão. Com a biblioteca original do Chimera, o core mostra apenas o inspetor de pacote.

Com a janela principal em foco, pressione Enter na tela de título e J para confirmar. Use A e D para virar, W para acelerar, S para frear e Enter para pausar. C alterna a aceleração contínua. Frear também cancela esse modo.

## Salvar a corrida e voltar depois de fechar o Chimera

1. Entre em Arcade → Normal → Beginner → 8 voltas → Automatic. Espere a largada.
2. Pressione **F5** com a corrida em andamento. A barra verde indica gravação. Cada gravação substitui o único estado em `Data/Daytona/Daytona-World.state`. O Windows protege o arquivo com DPAPI. Use a mesma conta e a mesma máquina.
3. Feche o Chimera. Reabra o projeto pelo menu, entre na mesma corrida e espere a largada. Pressione **F8**. A barra azul indica restauração. Vermelho indica indisponibilidade ou falha. Reserve F5 e F8 se usar branches do TAStudio.

O carregamento exige uma corrida ativa. A detecção de atividade não identifica a pista. Não carregue em outra pista, no título ou na demonstração. Só a configuração acima foi testada.

O adaptador usa `ce_session_save_state` e `ce_session_load_state` do Chimera e restaura 72 KiB da área Race na thread do jogo. A música e o mixer continuam ao vivo. A GPU, as threads do sistema e o cursor do TAStudio não retrocedem. As teclas adicionais do adaptador não ficam no filme. Não há garantia de reprodução determinística.

No teste local, o carro estava a 217 km/h com 41 segundos restantes ao salvar. Após frear, a primeira carga voltou à curva salva. Depois de fechar e reabrir pelo menu, o novo processo leu 3.321.310 bytes do disco. Nas duas cargas, `Data/Daytona/session.log` registrou `restore 4922 ack 1 result 1 video 4923`. A corrida prosseguiu até a tela de resultados.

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
