# Esc normal em sessão admitida — integração nativa 0.5.469

Patch de integração original e **isolado**, para a revisão `41f2b459de3a3154715b363acc5fa35119e57ddb`. Não substitui SDL, não escreve os ficheiros oficiais do jogo e não altera as builds R8/R9. Não executei o jogo neste trabalho.

## Resultado

- **84 verificações** C++ aprovadas: prova de admissão/roster e serial nativo confirmado, root tag, fallback de menus/locks/ligação, bloqueio até libertar controlos e deduplicação do pump por relógio monotónico.
- Compilação das unidades **menu.cpp, po.cpp, game.cpp, moviegl.cpp** com flags/includes da revisão nativa preparada. Link privado concluído substituindo só estes 4 objetos entre os 249 objetos/recursos da build. O produto mantém a versão 0.5.469.
- O candidato compilado **não abre nenhuma porta, não ativa nenhum co-op e preserva o Esc original até um Runtime válido se registar**. O coordenador deve fundir os hooks com o novo motor/SessionBus, confirmar os testes nativos no jogo e testar duas instâncias reais. Não é uma alegação de correção do executável de que o utilizador está a jogar.

## Integração

O Game Runtime, na thread do jogo, é dono de um único SessionBus. Ao ativar o adaptador real, chamar:

```cpp
// O Runtime deve implementar os métodos descritos abaixo.
slycoop::esc05469::bind(slycoop::esc05469::runtime_callbacks(runtime));
// no fim, ANTES de destruir Runtime:
slycoop::esc05469::unbind();
```

O adaptador genérico tipado tem contrato em `runtime_binding.hpp`:

- `admitted()` e `context()` devolvem estado da sessão real. O contexto anuncia o próprio slot, geração, sessão, world e world_epoch. Não aceitamos o simples facto de `S2COOP_ROLE` estar configurado, endereços de rede, nomes de salas ou um script como prova de ligação. Tem de existir outro participante já admitido com capacidades de movimento / roots.
- `confirmed_world()` devolve `ConfirmedWorld{world, local_serial, world_epoch}` já reconciliado pelo verdadeiro coordenador de transições (NativeLoadObserver + SessionBus), não se preenche fabricando uma prova a partir do serial recebido agora. Um reload real do mesmo mapa não pode obter autorização com um epoch anterior. `verified_admitted_lease` rejeita essa situação.
- `local_menu(bool open)` devolve true quando a transição de input local foi aceite/retida pelo Runtime e o mover próprio foi neutralizado. A intenção de menu SCL1 sub3 é enviada pela sessão existente; deve ser retentada em caso de backpressure até ser aceite, sem pausar outros jogadores. Se abrir o menu sem conseguir neutralizar o mover, o adaptador mantém o comportamento hard do jogo. Nenhum pacote de convidado decide o relógio do host.
- `pump_transport_only(PumpPoint) noexcept` deve **só** servir o socket/roster/heartbeat/inbox, armazenando mensagens para a fase segura da simulação. Não escrever atores, triggers, mundo ou save; não fazer tick de missão; não avançar world_epoch por Esc; não abrir segunda ligação. Este deve ser o mesmo pump deduplicado do Runtime real, não um segundo consumidor de eventos. O Runtime trata falhas e invalida a admissão. A Callback nativa aplica uma cadência mínima de 16 ms de wall time, e o pump não volta a entrar em si.
- O wrapper de conveniência requer esses métodos explícitos. Se a interface do Runtime usa outras assinaturas, construir manualmente a estrutura `Callbacks`, com as mesmas garantias, em vez de adaptar o resultado de forma enganadora.

O seletor completo de vida/mission epoch está em `tools/lifecycle-v05469`. O normal menu é um **estado de input do próprio jogador**, não um novo contexto. O avatar continua a ser atualizado pelo motor quando a UI detém os botões e, por exemplo, pode continuar a cair/aterrar quando o menu abre em pleno salto. `can_drive` e `can_simulate_body` são gates separados. O patch não força colisões, transformações, animações ou poses.

## Seams nativas exatas

| Unidade | Alteração isolada |
|---|---|
| `menu.cpp::FOpenPauseMenu` | Marca uma tentativa root apenas nesta função nativa. Não confunde qualquer ShowMenuWidget com o Esc normal. |
| `menu.cpp::ShowMenuWidget` | Com root tag, primeira página de pausa verificada (depth 1, tabela do próprio menu de pausa, sem replaced), lease real e engine segura, limpa o pad local e notifica o Runtime antes de permitir que o fator 0 fique a 1. Caso contrário mantém o comportamento stock, fator 0 a zero. |
| `PushPage`, `ReplacePage`, `SelectEntry` (exceto Keep Playing), `ShowCardMessage`, `UpdateMenu`, remap | Revoga a suavização antes da mudança para outra UI ou ação perigosa. Fallback hard no mesmo menu. Voltar da página de opções não readquire tag; tem de fechar e abrir um novo Esc. |
| `HideMenuWidget`, `InitMenu` | A primeira fecha e comunica o estado do menu local; a segunda invalida a tag e fence ao trocar de SW. A reposição normal do relógio continua no código nativo. |
| `po.cpp::UpdateAllPadctls` | Depois de o pad real atualizar e antes de o ator avançar, neutraliza **apenas** o PADCTL da personagem local verificada. `ClearPadctl` nativo esquece pressões; resets da defleção/estado anterior impedem drift e ação pendente. O fence lê botões/sticks físicos de JOY/JOYPS2 antes da máscara de botões handled e exige um frame neutro antes de retomar. Não mexe no pad de outros atores, não desbloqueia scripts, não intercepta input global de menus. |
| `game.cpp::stepSim` | Pump monotónico antes da etapa, no return antecipado do debug menu e após a atualização normal. Verifica perda de lease/mudança de contexto antes de o relógio avançar. |
| `moviegl.cpp::PresentMovieGl` | Pump também nos callbacks de filme/entre frames, sem contar esses momentos como gameplay. |

A lease é guardada por valores (session, slot/generation, world/world_epoch e serial local), nunca por um ponteiro remoto ou endereço arbitrário de jogo. Cada frame verifica se ainda há o mesmo jogador e mapa. A suavização só se aplica enquanto a raiz normal continua mostrada, com herói canónico realmente apto, no perfil experimental stock EU201 de escrita bloqueada. Wipes, filmes, cutscenes, debug/free camera, VR, RC/puppets, diálogos, guarda/menu de save/card, shop, job help, outra UI, bloqueio de joy, controlos forçados pelo guião ou qualquer outro fator nativo de relógio inválido mantêm a sua semântica stock. Perder a sessão ou mudar o serial invalida a suavização. O único fator alterado é o 0 do próprio menu; nunca se põem outros fatores/locks a 1 para forçar a física.

## Testar/reproduzir

- `test_esc.cpp`: compilar/executar como C++20. Usa o SessionBus verdadeiro apenas como estruturas de roster em testes de política, sem rede necessária.
- `native_binding_compile.cpp`: verificação de tipos da ligação ao Runtime com os headers nativos; Runtime fictício retorna sempre não admitido.
- `node stage.mjs SAFEHOUSE_SOURCE CMAKE_BUILD NEW_SCRATCH_SUBDIRECTORY`: cria cópias temporárias das quatro unidades, confirma âncoras de texto únicas, recompila com flags/includes do build preparado e liga num candidato privado. A fonte e o build original continuam só para leitura. Requer a árvore 0.5.469 e os objetos CMake/Ninja já preparados (com a ponte de presença base). Não publicar as cópias de fontes upstream, objetos ou binários.
- No jogo real, a próxima etapa é um **teste com dois jogadores admitidos**, primeiro ambos no chão, depois um a meio de salto enquanto abre/fecha Esc; o seu avatar tem de continuar a gravidade/aterragem sem receber o botão de menu como ação de jogo, o outro jogador continua a mover-se, e o world epoch não muda. Repetir com tecla mantida até depois do menu; confirmar que a próxima ação requer nova pressão. Testar opções/card/help/quit, perda da ligação durante Esc, filme/cutscene e mudança de mapa/porta, com logs de heartbeat e fases. Um loading síncrono muito longo pode ainda exceder o timeout do Bus: os hooks mantêm heartbeat nas fronteiras e callbacks disponíveis, mas não prometem rede contínua durante I/O bloqueante que não fornece callbacks.

A integração ainda não está no R8/R9 que o utilizador está a usar. Não modificar o executável oficial nem as gravações.


O Runtime R10 efetivamente produzido em tools/session-runtime-v05469 já tem uma ligação concreta compilada (r10_binding_compile.cpp) com headers nativos e o transporte temporário dessa versão. Em vez do exemplo genérico, usar:

```cpp
#include "r10_binding.hpp"
// Depois de construir o Runtime na thread do jogo:
slycoop::esc05469::R10Binding<slycoop::motor05469::Runtime> escBinding(motor);
escBinding.activate();
// O destrutor chama unbind antes de destruir motor (ordem de construção).
```

O R10Binding usa o context() real, admitted() e native_ready(world,serial), o par local_world/local_serial já confirmado, pump() e local_menu(). Preservámos a condição de gate do motor (g_grfjoyLock exactamente 0 e máscara de input de jogo disponível). Fechar o menu envia sempre local_menu(false) após uma abertura soft anunciada, MESMO se o menu passou a hard ou se o Runtime perdeu admissão/serial enquanto estava aberto: isto limpa localMenu_ local sem fingir uma nova autorização de rede. Também se limpa na inicialização do mundo. Não pode ficar um jogador permanentemente neutralizado por essa troca.

O coordenador deve usar uma única deduplicação de pump: o Runtime R10 possui pump() dentro de step(); enquanto estes hooks externos estão ativos, evitar polling redundante nas etapas rápidas ou fazer step reutilizar a mesma deduplicação de wall time. Não alterar o gate de pausa/lock do motor para "passar" os ensaios.