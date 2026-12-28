# Missão cooperativa de teste: Satellite Sabotage

Adaptador C++ original para o **SafeHouse 0.5.469**, edição **europeia PS2 v2.01 (SCES-52529)**. Sincroniza as três antenas do primeiro trabalho de Paris. Não é uma campanha cooperativa completa nem um plugin binário compatível com outros mods.

## O que já foi verificado no jogo

- Um anfitrião e um convidado tardio correram em **dois processos Windows do jogo real**, em localhost, com perfis descartáveis diferentes. Só o anfitrião recebeu um estímulo de teste local em cada antena. O convidado passou de **0/3 para 1/3, 2/3 e 3/3** pela rede. No fim, **os dois gestores de missões confirmaram a conclusão do trabalho**, não apenas a contagem das antenas.
- No sentido inverso, um percurso de teste local colocou a personagem do **convidado** junto ao primeiro objetivo. O anfitrião aceitou a contribuição, o seu gestor de tarefas passou a 1/3 e devolveu o resultado. O anfitrião não recebeu um comando de teste local nessa execução.
- Os quatro perfis descartáveis dos dois cenários ficaram sem ficheiros de gravação. Os testes usam ações nativas automatizadas; não são um ensaio manual com duas pessoas, dois PCs ou uma campanha inteira.
- **138 verificações C++** sobre formato do protocolo, validação de origem, ordem de objetivos, proximidade, revisão, recarregamento, entrada tardia, isolamento de mapas e endereços/portas permitidos.

## Como iniciar um ensaio

É preciso o **executável experimental que inclua estes três headers**, não o executável oficial nem a primeira demonstração de marcadores. Cada pessoa fornece os seus próprios ficheiros de jogo. No anfitrião e no convidado:

1. Usar dois diretórios de perfil de teste separados e o mesmo cenário: `--world 2:1761 --map-state save`. Este nome interno **bloqueia a escrita** de gravações e não força repetidamente um estado de mapa; não significa «guardar a partida». Nunca apontar `--user-dir` para o perfil de jogo habitual.
2. Escolher o mesmo código de sala, endereço e portas. Exemplo: `S2COOP_ROOM=PARIS-42`, `S2COOP_PORT=42642` (presença), `S2COOP_WORLD_PORT=42643` (recolhas, quando ativas), `S2COOP_MPORT=42644` (missão), `S2COOP_MISSION=1`. O anfitrião tem `S2COOP_ROLE=host`; o colega, `S2COOP_ROLE=guest`.
3. No mesmo PC, usar `S2COOP_ADDRESS=127.0.0.1`. **A rede local é opcional**: ambos têm de definir `S2COOP_MISSION_LAN=1` e o mesmo IPv4 privado concreto do **anfitrião** (por exemplo, o endereço da sua placa Wi-Fi). O anfitrião arranca primeiro. O adaptador não abre portas no router, não altera a firewall e não aceita 0.0.0.0 ou servidores públicos. O código de sala não é autenticação: usar só com pessoas e rede de confiança. A LAN entre PCs ainda não foi ensaiada.
4. Cada jogador controla a sua própria personagem. Um dispositivo não controla o outro. O canal de missão transporta o estado das antenas; não adiciona por si animação, câmaras partilhadas, cooperação em combate ou reanimações.

## Contrato de integração e isolamento

`mission.hpp` contém o protocolo SCM1 e a máquina de estados. `native.hpp` resolve o trabalho/autênticos objetivos a partir do motor. `session.hpp` integra-os no transporte TCP original deste projeto. Numa cópia de compilação privada, incluir `session.hpp` após o adaptador de presença, manter uma instância de `slycoop::mission05469::Session` por execução e chamar `step(psw.get())` na thread principal após a atualização nativa. Não guardar apontadores do jogo numa fila de rede.

A rede transmite apenas três índices de objetivo possíveis, não OIDs, endereços, caminhos, estados de gravação nem scripts. O anfitrião exige o próximo objetivo disponível localmente e uma posição recente do mesmo participante perto do único ponto de interação que a missão local atribui àquela antena. Isto evita avanços acidentais ou fora de ordem; **não transforma um cliente modificado num cliente de confiança**. Depois de pedir uma transição ao gestor de tarefas normal, o resultado só é publicado quando o motor confirmar a mudança.

Uma entrada tardia recebe a fotografia atual do anfitrião e recupera um objetivo de cada vez. A instância verifica edição, mundo, episódio, trabalho, grafo local dos cinco objetivos do trabalho, ausência de pacotes de mapa adicionais, proteção contra gravação e o estado das restantes tarefas no mesmo mapa. Revisões repetidas, mensagens de outras ligações e épocas antigas não fazem andar o jogo. O número de série nativo de um mundo é **local ao processo**: nunca é comparado diretamente com o de outro PC. Mudanças de contexto invalidam os pedidos pendentes. Se o jogador local já está à frente de um novo checkpoint, não se reverte o seu estado à força. No fim desta missão o motor faz a transição normal; não se presume compatibilidade com o trabalho seguinte.

## Compilação e testes de reprodução

- Compilar `test.cpp` como C++20 e executar: 138 verificações, sem dados do jogo.
- Na máquina de desenvolvimento Windows, `node stage-candidate.mjs LOCAL_SOURCE CMAKE_BUILD NEW_SCRATCH_SUBDIRECTORY` recompila só a unidade de integração e liga contra os objetos já presentes usando o utilitário de teste do projeto. Requer a árvore 0.5.469 preparada com a ponte de presença. A pasta de saída tem de ser nova e exterior ao projeto/árvore/build. A versão testada é a da revisão upstream `41f2b459de3a3154715b363acc5fa35119e57ddb`; os ficheiros upstream não fazem parte deste módulo.
- `node verify-pair.mjs CANDIDATE_EXE SAFEHOUSE_BIN GAME_DATA NEW_LOG_DIR all`: entrada tardia, três antenas, conclusão nativa verificada nos dois processos.
- Repetir com outra pasta nova e `guest` no fim: valida a primeira contribuição enviada pelo convidado. Sem o último argumento, testa só a recuperação das duas primeiras antenas. O código da missão distribuível não contém movimento simulado nem completa objetivos por si; só o teste usa os controlos de diagnóstico locais do jogo.
- Os testes usam ficheiros públicos locais e a instalação legal do utilizador. Não distribuir executáveis recompilados, imagens de disco, dados de jogo ou conteúdos de perfis como parte deste diretório.

## Pontos nativos relevantes e o que ainda falta

Na revisão identificada, `task.h/cpp` expõe o trabalho, objetivo e checkpoint atuais em `SW::tasks`. O pedido normal de transição valida o estado existente e executa as consequências nativas (incluindo os objetos e sinais locais). `RequestTaskStart` começa um trabalho; `RestartJobAtCheckpoint` corre o checkpoint autorizado. Nenhuma destas duas operações é chamada pela rede nesta versão. `transition.h/cpp` identifica mundo/episódio, carregamentos e wipes; `mapstates.cpp` e `savedata.h` expõem o modo sem escrita.

Em `damage.cpp` e, noutro contexto, `hack.cpp`, o evento local de morte 0x10 pode provocar imediatamente um recarregamento do mundo ou uma reação específica do trabalho em `task.cpp`. Um wipe não é apenas uma mensagem visual: os dados do mundo deixam de ser válidos. Não se replica este evento cegamente. Fazer down/revive e reinício de equipa nas missões reais ainda exige um coordenador de ciclo de vida, validação com dois jogadores genuinamente controláveis e novos testes. O modelo genérico de revive existente não substitui estas ligações.
