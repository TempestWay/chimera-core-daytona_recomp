# Daytona USA XBLA para Chimera 12/12 (414da0c9)

Não ofereço suporte nem me responsabilizo pelo uso do código.

**Experimental. A corrida Beginner inicia no core nativo. A execução ainda é lenta e há falhas de iluminação, geometria e texturas.**

O projeto anterior com bridge foi descontinuado. A tela do menu podia reaparecer por um quadro e a partida prosseguia da posição anterior. Os arquivos antigos permanecem para referência. Não instale o core antigo nem substitua a libchimera.dll.

## Execução no miniBox

O código em `native/guest.c` interpreta um subconjunto de PowerPC dentro de core.wbx. O miniBox guarda registradores, imagem em memória, pilha, dados do kernel e heap. O escalonador intercala as threads do Xbox 360, inclusive a de áudio. Uma operação desconhecida interrompe a CPU e registra o endereço e a causa. Não há processo auxiliar, DLL do jogo, Lua ou leitura da partida anterior.

O pacote de diagnóstico se chama `daytona_cpu_test.chimeraCore` para evitar confusão com projetos antigos. O core monta o pacote LIVE em modo de leitura, usa uma imagem de inicialização local e processa os primeiros comandos PM4 da GPU. Cada avanço usa 1/60 de segundo do relógio virtual e entrega 800 amostras estéreo a 48 kHz. O relógio e a fila de áudio fazem parte do estado do miniBox. Quando há de 256 a 799 amostras disponíveis, a saída repete um trecho com transição gradual de 64 amostras sincronizada entre os canais. A compensação pode causar artefatos e preserva o tempo de execução do Movie. Ainda não há decodificador XMA completo. A velocidade real depende do custo da interpretação. A temporização da GPU é aproximada e considera um ciclo por amostra em limpezas e cópias de superfície.

## Teste local de restauração

O teste depende da árvore local de desenvolvimento em Windows x64 com PowerShell 7, LLVM do VS 2022 Build Tools, miniBox em `../lp-kit` e o checkout de springah/daytona_recomp em `../daytona-source` na revisão d7288bb540ec604c62392ad9ced70b6e73408ab9. Requer as bibliotecas estáticas do SDK e o build.ninja de win-amd64-release já configurado. A imagem de teste depende desse build específico.

1. Com o default.xex original em extracted, execute `./native/fixture.ps1` para preparar os dados locais de teste. O SDK em modo ferramenta carrega a imagem durante a preparação. Nenhum código do SDK é vinculado ao core.
2. Execute `./native/test.ps1 -Package "caminho-do-pacote-LIVE"`. Ele compila o core e usa o chimera-run oficial de 12/12 em diretórios isolados em build/native.
3. O teste salva após 14 avanços e recarrega em processos novos. Compara CPU, GPU, imagem, áudio, contadores de mídia e conteúdo comprimido do estado com execuções desde o início após 23 e 66 avanços. Também confere os bytes de entrada de P1 em um filme curto. O Greenzone fica desligado por padrão. A verificação opcional do histórico exige o parâmetro explícito `-GreenzoneSeek`.
4. Use `-InstructionBatches` para depurar a primeira leitura de mídia. Essa opção salva após 139 lotes de 1.048.576 passos e compara os lotes 142 e 143. O teste exige que a leitura acumulada chegue a 41.674 bytes e que o driver tenha enviado blocos de áudio.
5. Use `-ReplayTo 230` para comparar a execução contínua com a restauração após 115 avanços durante os logotipos. Para outros valores, o trecho repetido corresponde à metade dos avanços, limitado a 150. Por padrão o filme é neutro. Com `-Movie arquivo.txt`, o teste usa uma linha por quadro no formato de entrada do chimera-run, por exemplo `||16384,....A........R|`. Depois da restauração, o segundo processo recebe apenas as linhas restantes. O teste compara os mesmos seis resultados da etapa 3. Se o core parar, a mensagem identifica o endereço, o comando PM4 mais recente e a pasta de diagnóstico.

## Projeto de teste no TAStudio

Execute `./native/build.ps1 -Interactive` para gerar `build/native/daytona_recomp.chimeraCore`. Use uma cópia isolada do Chimera 12/12 com a biblioteca original e a pasta Data própria. Coloque o core em `cores` e crie um projeto com o pacote LIVE original e o arquivo local `boot.img`. Não reutilize os projetos da bridge. Mantenha o mesmo binário do core ao comparar estados.

Em Config > Controllers, associe os botões de P1 e o eixo LX e salve. No TAStudio, crie um branch no quadro 194 durante a transição da SEGA, avance até CRIWARE e carregue o branch. Avance um quadro e confira se a transição continua. Salve o projeto, feche o Chimera, reabra pelos projetos recentes e carregue o branch novamente. Este teste cobre apenas a abertura.

Os primeiros blocos de áudio ainda são silenciosos. O teste padrão cobre a abertura dos arquivos gráficos comprimidos, a leitura de mídia, o aparecimento do primeiro logotipo e a manutenção dos botões e da direção ao carregar um estado. P1 usa um perfil local fixo chamado Player 1. Os contextos do jogador permanecem no estado do miniBox. O core não acessa uma conta Xbox real. O perfil emulado não tem licenças de compra verificadas nem dispositivo de gravação de conteúdo XBLA. A máscara de licenças é zero. O SaveState do Chimera guarda o estado da emulação, inclusive os contextos locais de P1. Os arquivos de progresso gerados pelo jogo exigem suporte separado. A GPU interpreta um subconjunto dos comandos de cópia, limpeza, sprites e quadriláteros 3D. O renderizador reconhece alguns formatos de shader do jogo. Quando o descritor pede filtragem linear para ampliação e redução, interpola a intensidade e a transparência de quatro texels antes de consultar a paleta. O cálculo de profundidade separa o recorte geométrico do valor exportado pelo shader. A cobertura é aproximada pelo centro do pixel, mesmo em superfícies com várias amostras. Os testes incluem recorte, profundidade, disposição de texturas de 16 bits e cópias de superfície de 32 bits. Ainda falta validar o teclado e o controle físico durante a corrida. Mantenha imagens, estados, código gerado e arquivos do jogo fora do Git.

## Reprodução na pista Beginner

O teste usa o pacote World em modo de avaliação, com P1 local e câmbio automático. Os índices começam em zero. Para gerar as entradas no diretório do repositório, use PowerShell 7.

```powershell
$movie = for ($i=0; $i -lt 3870; $i++) {
    if ($i -ge 2212 -and $i -le 2221) { '||    0,..........S...|' }
    elseif ($i -ge 2950) { '||    0,.............R|' }
    elseif ($i -ge 2240 -and $i%60 -lt 9) { '||    0,....A.........|' }
    else { '||    0,..............|' }
}
$movie | Set-Content -Encoding ascii build/native/beginner.txt
./native/test.ps1 -Package $Package -Movie build/native/beginner.txt -ReplayTo 3870
```

Defina `$Package` com o caminho local do pacote LIVE. O teste acima repete os últimos 150 avanços em outro processo do Chimera. Uma divergência ou falha do interpretador invalida o resultado.

No teste interativo de 12/12, salvei branches nos quadros 3649 e 3679. Depois de fechar o Chimera, reabri o projeto em File > Recent Projects e carreguei o primeiro branch. A reprodução voltou a mostrar 264 km/h junto ao muro no quadro 3679. Em um teste independente com o core interativo, os 170 avanços após o estado salvo no índice 3699 reproduziram o conteúdo do estado, CPU, GPU, imagem, áudio e contadores de mídia da execução contínua. Isso cobre um trecho da primeira volta. O manifesto mantém `deterministic=false` até haver cobertura mais ampla.

Para reproduzir a demonstração da curva, mantenha as entradas neutras após o índice 2260. A versão anterior falhava no índice 2701 ao exigir uma textura em uma passagem que usa apenas as cores dos vértices. A versão corrigida avançou até o índice 2743 sem falha.

## Vulkan experimental no Chimera 12/12

O pacote compilado com `-Vulkan` oferece `vulkan-hw` e `software` na configuração do projeto. Mantenha um projeto por modo. Uma atualização do core pode invalidar estados anteriores. Para comparar versões, preserve o projeto antigo e importe uma cópia das entradas em um novo projeto.

O caminho Vulkan usa `SetVulkanBridge`, a interface do miniBox com o driver. Não há processo de jogo externo. Um shader de computação processa os triângulos com quatro amostras por pixel. O interpretador PowerPC, a transformação dos vértices, os sprites e a composição continuam na CPU. Cada bloco de triângulos termina antes da leitura da memória gráfica. Após uma restauração, `StateLoaded` invalida o contexto anterior e o core recria os recursos na próxima passagem 3D.

A compilação requer Python 3 e DXC com geração de SPIR-V. Passe caminhos absolutos para os executáveis. A compilação usa o registro Vulkan e o gerador do kit miniBox local.

```powershell
./native/build.ps1 -Interactive -Vulkan -Python $Python -Dxc $Dxc
./native/race-test.ps1 -Package $Package -Boot $Boot -Movie $Movie -Core ./build/native/daytona_recomp.chimeraCore -Resume 4500 -End 4676 -Vulkan
```

Use um arquivo de texto com uma linha de entrada do Chimera por quadro em `$Movie`. O intervalo começa após 4500 avanços e termina após 4676. A segunda execução começa em outro processo do Chimera. O teste compara até 60 imagens finais, CPU, GPU, áudio, controle, mídia, escalonador e o conteúdo comprimido do estado, excluindo o rótulo relativo de quadro. Omita `-Vulkan` para testar em software.

Na RTX 4060 Ti, a repetição dos mesmos 176 quadros levou 56,99 s em software e 93,71 s em Vulkan, incluindo a abertura e a restauração pelo runner. O tempo varia conforme a máquina. O custo de sincronização com a CPU ainda limita o modo Vulkan. Os estados finais coincidiram com os respectivos testes contínuos em cada modo. Isso não garante determinismo entre drivers ou em outros trechos do jogo.

### Medição de Vulkan e teste no TAStudio

Mantenha o Greenzone em Off. Crie um branch manual durante a corrida, salve o projeto, feche o Chimera e abra o projeto pelo menu de recentes. Carregue o branch e avance um quadro. Com o Movie de 4.676 quadros, o Branch 1 restaurou o quadro 3672 e a corrida avançou para 3673 a 282 km/h.

Use `-Benchmark` com `race-test.ps1` para cronometrar uma terceira sessão com somente a captura final e o registro da CPU. A medição inclui abertura e restauração. O teste interrompe se o resultado divergir da execução contínua. Para comparar versões, use o mesmo Movie e gere um estado separado com cada binário.

O caminho compacto exige profundidade inicial máxima, quatro amostras de fundo idênticas em cada pixel, superfícies conhecidas e limpeza completa após a resolução. A CPU envia uma cor de fundo por pixel. O shader mantém a profundidade local, mistura as transparências e devolve os pixels na disposição de memória esperada pelo Xenos. A CPU aguarda a conclusão da GPU antes de ler a imagem. Nos demais casos o core sincroniza a memória gráfica completa.

Na comparação anterior à correção das transparências, com dois testes alternados por versão na RTX 4060 Ti, o tempo médio dos últimos 176 quadros caiu de 85,54 s para 78,51 s. As 60 imagens finais após a restauração e o estado descompactado completo coincidiram com a execução contínua na versão nova. Os tempos variam com a carga da máquina.

### Verificação de profundidade, cor e transparência

No teste Vulkan com o Movie local de 4.676 quadros, a restauração após 4.500 avanços reproduziu as últimas 60 imagens e os 363.437.456 bytes descompactados do estado final. O mesmo teste terminou na segunda volta, em 32º lugar a 260 km/h. A repetição com captura levou 67,96 segundos nesta máquina. A medição inclui a abertura, a restauração, as cópias de imagem e a gravação do estado.

Na chegada, a cópia compacta e a cópia integral da memória gráfica produziram a mesma imagem em Vulkan. A imagem de referência por software apresentou pequenas diferenças de arredondamento e de cobertura. Evite trocar o renderizador no meio do Movie.

Para observar a demonstração, preserve as primeiras 2.212 entradas da volta local e envie entradas neutras em seguida. A sequência testada passou pela curva de Beginner, pelo ranking e pela demonstração das quatro câmeras. Uma execução neutra desde o primeiro quadro ainda mostrava PRESS START após 7.500 avanços. A posição de início depende das entradas da abertura.

### Cenário e demonstrações

No teste com a versão de transparência anterior à mudança de profundidade, as entradas neutras depois de 2.212 avanços levaram às demonstrações Beginner, Advanced e Expert. O jogo intercala o título entre as pistas. Na Expert, a restauração 9.200 avanços depois desse ponto reproduziu os 200 avanços seguintes, incluindo duas imagens, CPU, GPU, áudio e o estado final.

No TAStudio com a correção de profundidade, o Branch 1 foi criado na Beginner no quadro 3.785. Depois de fechar e reabrir pelo menu de recentes, o branch restaurou a corrida a 293 km/h e o avanço para 3.786 mostrou 294 km/h. O hash das entradas do branch coincidiu com o do Movie original.

O caminho de fundo BC3 para retângulos alinhados aos eixos calcula as coordenadas horizontais uma vez por retângulo e reutiliza a paleta de blocos opacos na linha. No teste alternado de 70 quadros, a média passou de 27,11 s para 21,49 s. Na reprodução da volta, as 60 capturas finais coincidiram com as anteriores à otimização. Os 176 avanços após a restauração levaram 56,06 s incluindo as capturas. O estado completo coincidiu dentro da mesma compilação. Os tempos são locais e variam com a carga do sistema.
A cobertura dos retângulos do cenário agora usa as bordas originais em coordenadas de tela. Na demonstração Expert, a comparação Vulkan do quinto quadro de um trecho isolado encontrou 985 pixels alterados, todos na linha 44 ou na coluna 752 da imagem de 960 × 540. As duas linhas escuras desapareceram. CPU, GPU e áudio coincidiram com os registros anteriores. Ao restaurar o segundo quadro e avançar três, a imagem e os 42.573.202 bytes do estado descompactado coincidiram com a execução contínua do trecho.

### Otimização opcional da CPU por perfil local

Use o mesmo boot.img e o mesmo pacote em todas as etapas. O script de coleta compila o core de diagnóstico e usa o chimera-run de 12/12. O exemplo considera um arquivo de entradas em texto, com uma linha por quadro, e as ferramentas Python e DXC no PATH.

```powershell
./native/profile.ps1 -Package $package -Movie $movie -Skip 3001 -Frames 24
# Substitua $profile pelo caminho de race.bin impresso na etapa anterior.
./native/build.ps1 -Interactive -Vulkan -Profile $profile -Sites 2400
./native/race-test.ps1 -Package $package -Boot build/native/boot.img -Movie $movie -Core build/native/daytona_recomp.chimeraCore -Vulkan
```

A coleta salva um estado no início do trecho e calcula a diferença entre os contadores de execução antes e depois dele. Escolha um intervalo representativo do seu Movie. Cada compilação exige seu próprio projeto e seus próprios estados. Preserve o core usado na gravação. Mantenha o Greenzone desligado.

O gerador agrupa instruções consecutivas e usa o mesmo código de execução do interpretador. A CPU verifica a instrução em memória antes de cada operação e volta ao interpretador se ela mudar ou faltar tempo antes de um evento. O uso de perfil é opcional. Sem o parâmetro `-Profile`, a compilação dispensa o arquivo de contadores. O cabeçalho gerado e o binário especializado contêm constantes do executável local. Mantenha esses arquivos em build/native e não os distribua.

Com o perfil local de corrida, 396 blocos cobriram 68,95% das instruções contadas. No teste alternado de 70 avanços a média passou de 21,60 para 18,03 segundos. Na versão anterior à correção das bordas, a volta de 4.676 quadros terminou com os mesmos dados de CPU, GPU, P1 e áudio da versão sem especialização. A restauração após 4.500 avanços reproduziu as últimas 60 imagens e os 363.437.674 bytes do estado final. O trecho de 176 quadros levou 41,62 segundos com abertura, capturas e gravação. O ganho depende do perfil e da carga da máquina.

### Comparar branches reais no TAStudio

Na cópia isolada de 12/12, com Greenzone em Off e gravação desligada, criei o Branch 1 no quadro 3.930 e o Branch 2 em 4.675. Fechei o Chimera, reabri o projeto pelo menu de recentes e carreguei o Branch 1 pelo estado. Avancei um quadro antes da busca para que o TAStudio partisse de 3.931. Após mais 744 avanços, gravei o Branch 3 no mesmo quadro do Branch 2. Os dois mostraram a segunda volta, posição 32, 260 km/h e melhor volta de 19,64 s.

O projeto contém as entradas dos branches. Os arquivos de estado ficam no cache local do projeto. Preserve os dois estados e o core correspondente. Para comparar os resultados, use dois arquivos .state do mesmo quadro e um log em texto com as entradas seguintes. O parâmetro Start indica o índice da primeira entrada a aplicar nesse log, a partir de zero.

```powershell
./native/branch-test.ps1 -Package $package -Boot build/native/boot.img -Core $core -First $branch2 -Second $branch3 -Movie $following -Start 0 -Frames 60
```

Usei a última entrada da volta e mais 59 neutras. As 60 imagens e os 12 domínios de memória finais coincidiram. Os arquivos de estado completos diferiram. A restauração recria o contexto Vulkan e pode acrescentar páginas à lista de memória modificada. Depois de restaurar ambos e avançar 60 quadros, os dez bytes diferentes nos estados descompactados correspondiam ao ordinal do contexto na marca do SDK, nos oito identificadores da GPU e no mapeamento da memória. O teste relata separadamente a igualdade dos arquivos e a das saídas. Esses resultados se limitam ao trecho e à configuração testados.

### Cobertura de triângulos e áudio

A versão Vulkan testa quatro pontos por pixel. Quando o centro fica fora do triângulo, usa o centro das amostras cobertas para calcular a cor. A profundidade e a cor são atualizadas apenas nas amostras aprovadas. A captura da chegada coincidiu entre o caminho compacto e a cópia integral da eDRAM. A cobertura do renderizador por software continua diferente.

Na amostra local de 144 quadros de corrida, o jogo entregou 768 amostras estéreo por avanço. A busca pela transição de 64 amostras agora avalia todos os deslocamentos. A soma dos erros quadráticos caiu 1,83% e as extremidades dos pacotes ficaram intactas. Esse valor mede a diferença na região de sobreposição. A qualidade perceptiva precisa de avaliação separada.

Com Vulkan e 8.192 posições selecionadas no perfil, os 1.499 blocos cobriram 87,31% das instruções contadas no trecho de corrida. O Movie local completou 4.676 avanços. A restauração em outro processo do chimera-run após 4.500 avanços reproduziu as 60 imagens finais e os 363.438.046 bytes do estado descompactado. As capturas da grade, da largada, da corrida e da chegada coincidiram com as da versão anterior com quatro amostras e perfil menor. A nova transição alterou a saída de áudio.

### Verificação da VkMix após fechar e reabrir

No TAStudio, o Branch 1 no quadro 4.136 mostrou 33º lugar a 310 km/h. Depois de salvar, fechar e abrir o projeto pelo menu de recentes, carreguei o Branch 1, avancei um quadro e busquei 4.675. O Branch 2 registrou 32º a 260 km/h na segunda volta. As entradas dos dois branches coincidiram com o Movie. O Greenzone ficou desligado.

Também carreguei o estado do Branch 1 no chimera-run de 12/12 e apliquei as 540 entradas restantes. CPU, GPU, controles, áudio e as 60 imagens finais coincidiram com a volta contínua. Nos estados descompactados, só o número do contexto Vulkan diferiu.

Para inspecionar os estados finais gerados pelo teste de branches, use Python 3.14 com suporte a Zstandard. Na pasta de resultados, execute o comando abaixo, apontando para o script e o core local.

```powershell
python $scriptStateCompare $core 0.state 1.state
```

O script state_compare.py verifica o hash do core e lê a tabela de símbolos de core.wbx. Se os estados não forem idênticos, aceita somente uma troca consistente do número de contexto nos dez campos conhecidos da compilação Vulkan de 12/12. Qualquer outra alteração gera erro. Os estados de entrada podem ter mapas de páginas diferentes. Nesse caso, compare os estados de saída após o mesmo número de avanços no teste de branches. O script lê os arquivos sem alterá-los.

### Agrupamento de comandos Vulkan na VkBatch

O core reúne os comandos de malhas de uma mesma faixa enviados pelo jogo em escritas sucessivas. Os dados de cada escrita são copiados antes de devolver o controle ao jogo. A fila é processada antes de uma operação da CPU na superfície, da resolução da faixa ou do fim do quadro. Na amostra da chegada, os envios passaram de 14 para 7 e os dados enviados de aproximadamente 158 MB para 28,4 MB por quadro.

No teste alternado de 176 avanços a partir do estado de 4.500, a VkMix levou 44,89 e 45,70 segundos. A VkBatch levou 31,58 e 32,55 segundos. O tempo médio caiu 29,2%, com abertura, restauração, captura final e leitura da CPU na RTX 4060 Ti. Ainda são cerca de 5,49 quadros por segundo nesse trecho. As 60 capturas finais coincidiram entre as versões. Na VkBatch, a restauração pelo chimera-run reproduziu os 364.609.502 bytes do estado final descompactado.

Com Greenzone em Off, salvei o Branch 1 no quadro 3.652 da corrida a 280 km/h. Fechei o Chimera, reabri o projeto pelo menu de recentes e carreguei o branch. O Branch 2 no quadro 4.675 mostrou 32º lugar, segunda volta a 260 km/h e melhor volta de 19,64 segundos. Os dois branches preservaram o log de entradas original. O teste separado com as 1.024 entradas restantes a partir do Branch 1 reproduziu CPU, GPU, áudio, controles e as 60 imagens finais da execução contínua.

Nas demonstrações, usei as primeiras 2.212 entradas do Movie e mais 9.400 neutras. As 47 capturas a cada 200 avanços e os dados finais de CPU, GPU e áudio coincidiram com a VkMix. Na Expert, a restauração após 7.400 entradas neutras reproduziu as dez capturas dos 2.000 avanços seguintes e os mesmos dados finais. Tanto nesse teste quanto no do Branch 1, state_compare.py encontrou diferenças apenas nos números de contexto Vulkan.
