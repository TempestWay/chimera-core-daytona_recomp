# Daytona USA XBLA para Chimera 414da0c9

Não ofereço suporte nem me responsabilizo pelo uso do código.

Versão experimental para Windows x64. Para jogar, abra o inicializador com o Chimera de 12/12/2026 fechado. Mantenha o terminal aberto durante a partida.

```powershell
pwsh -NoProfile -File ./Play.ps1 -Package "caminho do pacote LIVE original"
```

O inicializador usa a instalação de 12/12 em H:, cria um projeto próprio em `build/live/play`, prepara os arquivos do pacote e inicia o auxiliar local e o Chimera com `bridge.lua`. Em uma instalação nova, compile o auxiliar primeiro. O arquivo World 58410B1D tem 240058368 bytes e pode estar sem extensão. A inicialização valida o pacote inteiro, o SHA-1 do XEX e a tabela de 79 arquivos de mídia do projeto de springah.

## Jogar

Com a janela principal do Chimera em foco, use Enter para iniciar, J para confirmar e L para voltar. No menu, selecione Arcade e confirme as opções de pista, carro e câmbio. Os controles do projeto também podem ser configurados no Chimera.

| Ação | Teclado pelo Lua | Controle no core |
|---|---|---|
| Iniciar ou pausar | Enter | Start |
| Confirmar ou voltar | J / L | A / B |
| Subir ou descer no menu | I / K | Up / Down |
| Virar | A / D | Left / Right ou Steering |
| Acelerar ou frear | W / S | RT / LT |
| Reduzir ou subir marcha | Q / E | LB / RB |
| Outros botões | U / O / H | X / Y / Back |

Feche a janela do Chimera ao terminar. Use uma sessão por vez. Os arquivos de progresso do auxiliar ficam em `build/live/play/runtime/saves`. Preserve essa pasta ao limpar artefatos.

## Como funciona

O core `daytona_recomp.chimeraCore` recebe o vídeo e o áudio do auxiliar ReXGlue por memória compartilhada local usando as funções comm.mmf do Lua. A leitura da GPU ocorre ao fim da composição do painel. O quadro transportado em BGRA mede 640 × 360 e o core exibe 960 × 540. A saída é PCM estéreo de 48 kHz. O auxiliar recebe os botões e a direção do core na consulta do controle do Xbox 360. Abrir só o core mostra o leitor do pacote.

O auxiliar executa o jogo em tempo real fora do miniBox. Pausar o emulador, avançar quadro a quadro, retroceder ou reproduzir um filme não sincroniza o auxiliar. Use Start para pausar o jogo. Não há garantia de determinismo para TAS. O Lua coloca o projeto em modo de gravação para aceitar comandos.

## Compilação e testes

O [build do core](https://github.com/TempestWay/chimera-core-daytona_recomp/actions/runs/52674792237) usa o kit miniBox d6750696. Extraia o artefato daytona_recomp-x86_64 em cores. O auxiliar é compilado localmente com o [código de springah](https://github.com/springah/daytona_recomp/tree/d7288bb540ec604c62392ad9ced70b6e73408ab9). Use PowerShell 7.3+, Git, Python 3, Visual Studio 2022 Build Tools com LLVM x64, Windows SDK, CMake e Ninja. O script usa um checkout dedicado em ../daytona-source e aplica as adaptações nele.

```powershell
./BuildRuntime.ps1 -Package $pacote
./Play.ps1 -Package $pacote -RaceTest
./CheckRace.ps1
```

O teste envia comandos de teclado simulados ao mesmo mapeamento Lua usado na partida, com o piloto automático original desligado. Os registros e as capturas ficam em `build/live/test`. O verificador compara comandos recebidos, progresso da imagem e amostras PCM. Confira visualmente as capturas para distinguir uma corrida do modo de demonstração. O utilitário opcional meter.cpp mede o pico de saída do processo Chimera pelo Windows, sem gravar áudio. O teste de leitura isolada `test.ps1` usa o runner e grava uma cópia local do XEX em build.

O pacote, os arquivos de mídia, o código gerado e o executável recompilado permanecem locais. A integração usa GPLv3 ou posterior. O layout STFS, a tabela de mídia e o verificador do XEX derivam de springah/daytona_recomp. Veja LICENSES.md no core e os avisos dos projetos originais.

## Teste local no Chimera 414da0c9

Na execução de 30/12/2026 com o core 1c87863 e GeForce RTX 4060 Ti, o roteiro entrou no Arcade, escolheu as opções padrão e iniciou uma corrida de oito voltas. As capturas do Chimera mostraram o painel completo na primeira volta, 210 km/h aos 70 segundos do roteiro e 0 km/h após a frenagem aos 95 segundos. O auxiliar recebeu Start, A, RT, esquerda, direita e LT. A contagem dos quadros produzidos pelo jogo indicou 60 fps durante 25,97 segundos de aceleração. O medidor da sessão do Chimera no Windows registrou sinal nas 100 leituras de 20 ms e pico de 0,193. O teste não avalia a fidelidade do som, um controle físico, uma corrida completa ou as outras pistas.

## SaveState em corrida

Com a janela do Chimera em foco, pressione **F5** durante a corrida para salvar em memória e **F8** para voltar ao ponto salvo. Aguarde a mensagem de confirmação. Há um único espaço, substituído ao salvar novamente. Use o inicializador com a versão do core que possui o domínio Race.

O Lua usa memorysavestate.savecorestate e memorysavestate.loadcorestate. O domínio Race contém 72 KiB da memória de trabalho do jogo no ReXGlue, sincronizados com o vídeo. Ao carregar, a thread do jogo verifica a sessão e a atividade da corrida, repõe a memória e confirma a operação ao Chimera. O áudio continua ao vivo. As filas do mixer, a música, a GPU e as threads do sistema não voltam no tempo.

Use na mesma corrida e sessão. A detecção de atividade é experimental. Uma pausa prolongada ou a saída da pista pode invalidar o ponto salvo. Nesse caso, retome a corrida e salve novamente. Não há restauração após fechar o jogo, garantia de reprodução quadro a quadro ou validação dos estados em disco.

Para repetir o teste, execute `./Play.ps1 -Package $pacote -StateTest` com o Chimera fechado. O Lua simula F5 e duas vezes F8 no mesmo mapeamento usado pelo teclado. A primeira carga é seguida de frenagem e a segunda de aceleração. O jogo fica no menu de pausa com os controles liberados. Use J para retomar. A opção `-FinishTest` fecha a sessão ao fim do teste.

Execute `./CheckState.ps1` para conferir os contadores e as duas confirmações. Compare o painel e a posição do carro nas capturas de `build/live/state`. As imagens 04 e 08 mostram o primeiro quadro exibido após cada carga. As capturas settled1 e settled2 mostram a pista seis quadros após os comandos.

No teste de 30/12/2026 com o core 955702e, o carro estava a 221 km/h com 42 segundos no relógio ao salvar. Após frear até parar, restavam 35 segundos. Nas duas cargas o painel voltou a 221 km/h e 42 segundos. Um segundo depois o painel indicava 116 km/h freando e 211 km/h acelerando. A pista pode exibir a posição anterior no primeiro quadro enquanto o renderizador atualiza a cena.
