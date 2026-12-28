# Zword — análise estática aprofundada de slyeos_transport.dll

**Âmbito:** apenas a DLL de transporte da versão fornecida do Bandwidth of Thieves. O objetivo é identificar comportamentos funcionais e escrever uma arquitetura/testes C++ independentes para o nosso mod. Não é uma implementação compatível com o serviço original; não reconstruí o protocolo de bytes, código do autor, credenciais, identificadores privados, mecanismos de autenticação/entitlement nem parâmetros de serviços externos. Nenhum binário original foi executado, não houve contactos de rede com serviços do original, e não há pseudocódigo proprietário ou dados do jogo neste relatório.

## 1. Amostra e limites da evidência

- `slyeos_transport.dll`, PE32+ AMD64, 2 335 744 bytes; SHA256 `1d96ed350089aaf734bcd8277ec37e6457b04523e60e0156bcb3b7501dcdee00`. Zword 0.2.6 importou a cópia local fornecida num índice privado, retornando o mesmo digest.
- 50 entradas de exportação nomeadas; 59 imports do EOSSDK; módulos também incluem WS2_32 (20 nomes importados). A existência de um import não prova que seja usado em todas as sessões.
- 17 funções exportadas de lobby/transport foram inspecionadas por `callees`, 18 imports públicos por `callers`, 15 rotinas internas por `callees` + `callers`, 7 alvos por `xrefs`, e 10 funções por descompilação estrutural local. Os resultados de grafo/referências são **parciais**; a presença de uma aresta detetada é evidência, a ausência não prova que uma função não seja chamada.
- 9/10 funções focadas devolveram pseudocódigo completo no âmbito da função; a análise subjacente continuou parcial e a rotina de receção ficou classificada parcial. Só registei metadados, chamadas de APIs públicas, relações entre funções e semântica de diagnósticos; não foram copiados corpos de funções, layouts de memória ou mensagens de protocolo.
- A DLL é a camada adaptadora personalizada entre o jogo/mod e o SDK, não o próprio SDK, e não a lógica de missão ou renderização. Não analisei `sly2coop.dll`, `sly2link.dll`, instalador ou SDK Epic nesta tarefa.

## 2. Mapa funcional do transporte

| Papel | Símbolo/endereço observado | Evidência independente Zword |
| --- | --- | --- |
| Acoplamento ao jogo | `SlyEosAttach` `0x10002bf0` | Referências de endereço de dados a envio `0x10003200`, receção `0x100039d0`, pedido P2P `0x10006d00`, ligação estabelecida `0x10006e80`. Importa socket/bind e regista notificações públicas de pedido/estabelecimento P2P. Isto corrobora instalação de callbacks, não uma chamada direta em todos os frames. |
| Envio de gameplay | `0x10003200` | Zword xrefs lê a entrada de `EOS_P2P_SendPacket` em dois sítios (`0x10003688`, `0x1000383a`); descompilação estrutural confirma presença de `EOS_P2P_SendPacket` **e** `sendto` na rotina. Diagnóstico de destino ausente da roster e primeira mensagem de gameplay aceite pelo envio. |
| Receção de gameplay | `0x100039d0` | Chama `EOS_P2P_ReceivePacket` e `recvfrom`; chama helper `0x10001130` (consulta pública `EOS_P2P_GetPacketQueueInfo`), helpers UDP `0x10001770`/`0x10006530` e primeira mensagem de peer `0x10006580`. Diagnóstico de pacote de remetente fora da roster. |
| Caminho direto e fallback | `0x10001770` | `sendto` + conversão de endereço IPv4; diagnósticos de ausência de tráfego direto, cópia suplementar por Epic, retorno ao caminho direto e ausência de resposta STUN. |
| Pedido de conexão | `0x10006d00` | Chama `EOS_P2P_AcceptConnection`, associado ao diagnóstico de peer de lobby recebido; callback ligado em `SlyEosAttach`. |
| Conexão estabelecida | `0x10006e80` | Diagnósticos do tipo de rede estabelecido e pertença/não pertença à roster. Referência em `SlyEosAttach`. |
| Roster e rotas dos peers | `SlyEosSyncLobby` `0x10004d90` | Consulta owner, contagem e atributos de membros, aceita/fecha conexões P2P, converte endereços de rede; diagnósticos de saída de membro e atribuição de porta virtual ao novo peer. |
| Serviço por frame | `SlyEosGameTestFrame` `0x10008530` | Chama `EOS_Platform_Tick`, pesquisa/procura lobbies, refresca detalhes e contagem de membros, liga-se a `SlyEosStartLobby`/`SlyEosSyncLobby` e operação de atualização. O nome sugere harness de teste; a cadência exata de gameplay não decorre deste símbolo. |

Referências concretas de montagem de callbacks em `SlyEosAttach`: `0x10002c47` → envio, `0x10002c4e` → receção, `0x10002cb1` → pedido P2P, `0x10002d05` → conexão estabelecida. O índice de `callers` não encontrou uma chamada direta a SendPacket, mas os dois `data_read` e o thunk da importação foram verificados por `xrefs`, e a descompilação estrutural confirmou a API no dispatcher. Assim, **não** confundir um `callers` vazio com ausência de envio P2P.

## 3. Comportamentos concretos e implicações para o novo transporte

### 3.1 Roster antes de gameplay

- A nova admissão é identificada pela membership do lobby; a função de sincronização atribui um identificador de porta virtual a cada peer adicionado e aceita a conexão P2P dessa roster. A saída fecha/suprime a conexão. A conexão estabelecida distingue presença e ausência na roster.
- O dispatcher de envio não aceita o destino de gameplay fora da roster (diagnóstico associado a `0x10003200`). A receção identifica o remetente e tem diagnóstico de remetente não inscrito no lobby (`0x100039d0`). O primeiro envio aceite e o primeiro datagrama recebido são acontecimentos diferentes: um ACK de socket/lobby não prova que um ator esteja criado ou sincronizado.
- **Consequência para R8/R9:** uma reunião/lobby tem de atribuir **uma identidade lógica estável de ligação + geração**, partilhada pelo transporte, motor, aparência, missão e mundo. Número de posição, slot de TCP escolhido independentemente e pointer/OID local não podem substituir essa identidade. Encerrar/incrementar geração no leave, reconnect ou mudança de contexto; nenhum pacote antigo pode recriar a representação de si mesmo como remota.

### 3.2 Transporte híbrido por peer e direção

- O dispatcher aceita tráfego de gameplay através de dois meios (UDP direto e EOS P2P) e a rotina de receção drena ambos. O caminho direto não é apenas um alternador global de conectado/desconectado.
- Os diagnósticos na rotina `0x10001770` distinguem (a) falta de receção pela via direta durante cerca de **1,2 s**, que pede cópia adicional via Epic, (b) o outro lado indicar que não recebe nossa via direta, que ativa cópia adicional, e (c) restauração do tráfego direto em ambas as direções, que desativa a duplicação quando possível. Isto prova as duas direções de vivacidade e a ideia de fallback redundante; o número vem da mensagem observada e não é uma especificação completa dos temporizadores internos.
- A descoberta de caminho externo usa STUN (diagnósticos e helper de envio/receção), e a ausência de resposta é tratada como disponibilidade de rotas apenas na rede local. Não recolhi nem testei hosts/endereços, e não implementaremos o protocolo/dependência de serviços do autor. Existe um cenário de teste diagnosticado como somente Epic, sem caminho direto, e chamada pública `EOS_P2P_SetRelayControl` na inicialização do teste.
- O original consulta a fila de pacotes P2P (`0x10001130`) durante a receção e via outro helper de atualização. A receção é uma bomba combinada, não uma garantia de atualização instantânea ou ordenação de gameplay.
- **Desconhecido:** embalagem exata dos bytes, canais/fiabilidade específicos, ordenação, garantias de ACK, mecanismo de deduplicação, backlog/limites exatos, intervalo de envio, proteção criptográfica. Não os inferir a partir de nomes ou strings. Não reconstruir o wire da versão original.
- **Consequência:** para a nossa rede independente, separar endpoint, ligação lógica e gameplay. Se vier a existir via relayed própria/autorizada, assinalar `lastSend`, `lastReceive`, RTT estimado e perda por direção e por caminho; fallback deve preservar a mesma identidade/geração. Escolher nossos próprios formatos e tempos configuráveis. Deduplicar por `(session, generation, sender, sequence, messageKind)` antes de aplicar ações/snapshots, para cópias em caminhos diferentes não duplicarem um jogador, golpe, garrafa ou missão.

## 4. Fluxo de lobby e estado

| Operação | Exportações/auxiliares | Evidência |
| --- | --- | --- |
| Criação | `SlyEosHostPublicNamed` `0x1000a9b0`, `SlyEosHostPrivateNamed` `0x1000c0c0`, `SlyEosHostUnlisted` `0x1000af60` → `0x1000ac00` | Convergência de chamada direta num helper que chama `EOS_Lobby_CreateLobby`. Diagnósticos indicam categorias public/private/unlisted, não o formato dos códigos. |
| Configuração/publicação | callback `0x1000e7c0` referenciado em `0x1000ac00` | `EOS_Lobby_UpdateLobbyModification`, `EOS_LobbyModification_SetPermissionLevel`, AddAttribute, UpdateLobby e libertação da modificação. A criação e publicação são etapas próprias, com diagnósticos de falha. |
| Descoberta/listagem | `SlyEosGameTestFrame` `0x10008530`, `SlyEosCopyLobbyRows` `0x1000a290` | Tick chama CreateLobbySearch, SetParameter, Find e Release; CopyLobbyRows acede a helper de cópia/cached rows. Importa CopySearchResultByIndex/GetSearchResultCount, não implica que todas as queries sejam públicas. |
| Entrada por linha | `SlyEosJoinLobbyRow` `0x1000a330` → `0x1000a3a0` | Consulta owner e atributo, chama `EOS_Lobby_JoinLobby`; mensagem diagnóstica indica rejeição quando a versão de lobby difere da versão local. |
| Entrada por código não listado | `SlyEosJoinUnlisted` `0x1000af80` | Cria pesquisa, define ID da sala e procura; existe feedback de verificação do código. Não inferir formato do código/IDs. |
| Iniciar/sincronizar lobby | `SlyEosStartLobby` `0x10006180` → `SlyEosSyncLobby` | Obtém owner e chama rotina de roster/rotas. |
| Estado e membros | `SlyEosLobbyStatus` `0x1000af00`, `SlyEosIsHosting` `0x1000b380`, `SlyEosCopyMembers` `0x1000b3d0` | CopyMembers copia detalhe/contagem/membro por índice e atributos de membro com libertação explícita do handle; status/host aparentam acessores sem chamadas resolvidas. A UI tem diagnóstico de ocupação `/8`. |
| Atualização | `0x10008ee0` chamado pelo frame | UpdateLobbyModification, UpdateLobby e Release; outros helpers de frame iteram membros. A UI e membros mudam sem reconstruir o mundo. |
| Saída / fechar | `SlyEosLeaveLobby` `0x1000a150` | Tem `EOS_Lobby_DestroyLobby` e `EOS_Lobby_LeaveLobby` conforme contexto. Callback `0x1000d2a0`, referenciado em `SlyEosBeginGameTest`, usado para estados distintos de host fechou sala, removido e desligado. |
| Remover membro | `SlyEosKickMember` `0x1000b8b0`, `SlyEosBanMember` `0x1000ba80` → `0x1000b980` | Helper comum chama `EOS_Lobby_KickMember`; ban tem lógica adicional, sem inferir formato/lista persistente. |

Estado funcional sugerido, **novo código**, não enum/layout do original:

```text
IDLE -> CREATING/SEARCHING -> JOINING -> LOBBY_READY
LOBBY_READY -> MEMBER_ADMITTED -> ROUTE_PENDING -> ROUTE_READY
ROUTE_READY -> GAMEPLAY_READY (snapshot + identidade/contexto/rig válidos)
ROUTE_READY <-> DIRECT_DEGRADED / FALLBACK_ACTIVE
ANY_ADMITTED -> LEAVING / PEER_LEFT / HOST_CLOSED / REJECTED
PEER_LEFT -> INVALIDATE_GENERATION -> RELEASE_VISUAL_MOTOR_OBJECT_MISSION
```

O fluxo diferencia o estado da sala, transporte efetivamente pronto, estado de gameplay e ownership. A runtime atual do nosso protótipo já confirma que `Ready` de socket, posição de spawn, pose independente e correção contínua são verificações diferentes. A compatibilidade de versão precisa de validação antes de admitir snapshots, e o limite oito é um limite a testar localmente, não evidência de oito PCs/Internet.

## 5. Especificação de paridade independente e checklist testável

| Teste | Critério de aceitação da nossa implementação |
| --- | --- |
| T1 — criação/descoberta | Sala local criada, aparece na lista própria, modos pública/privada/código não listado distinguíveis; erros/timeout sem ficar estado pendurado. Sem serviço externo do autor. |
| T2 — versão/capacidade | Recusar cliente incompatível antes de admitir estado gameplay; 8 slots incluindo host, 9.º rejeitado, slot libertado reutilizável com nova geração, sem reaproveitar estado de entidade antiga. |
| T3 — identidade única | Cada conexão lógica recebe ID+geração central. Presença, motor, aparência, missão e objeto correspondem à mesma identidade, mesmo com canais iniciados em ordens diferentes; nunca desenhar o próprio slot remoto. |
| T4 — bootstrap | Separar criação de sala, trigger de membro, transport ready, primeiro envio, primeira receção e primeiro snapshot aplicado. Evitar ator fantasma antes de estar pronto. |
| T5 — envio/receção | Em localhost privado, mover host e convidados com dados reais de pose/nativo; verificar remetente autêntico pela conexão admitida, recusar destinatário/remetente inexistente e mensagens de geração/contexto inválidos. |
| T6 — vivacidade direcional | Com fixture local que perde tráfego numa direção apenas, detectar degradado nessa direção sem confundir a outra. Se fallback próprio existir, duplicação temporária preserva mesma identidade e desliga depois de recuperação confirmada. Não contactar Epic/original. |
| T7 — duplicados/reordenação | Injetar cópias das nossas *próprias* mensagens de teste por dois transportes simulados e fora de ordem. Aplicar ação/coleta/objetivo no máximo uma vez; snapshot velho não sobrepõe novo. |
| T8 — fila limitada | Burst local de snapshots/input válidos + entradas inválidas; drenar por orçamento fixo, coalescer pose atual, sem bloquear game thread, sem crash/unbounded allocation e sem perder estado crítico. |
| T9 — saída e reconnect | Host close, guest leave, kick autorizado e segundo guest tardio. Atualizar roster/GUI, remover entidade antiga, limpar fila e iniciar nova geração. Tráfego atrasado nunca recria peer removido. |
| T10 — camada visual | Ambos os jogos com input real independente e posições diferentes antes/depois de longa movimento; comparar root local do emissor e root remoto recebido/renderizado ao mesmo evento/sequence; erro de transformação pequeno e controlado, nunca ocultar peer válido só por estar próximo. |
| T11 — mundo e missão | Convidado tardio recebe snapshot autorizado de mundo/missão mesmo se runtime iniciou mais tarde. Roster correta precede qualquer alteração; não permitir que posição não validada do convidado dispare objetos/objetivos/dano. |
| T12 — compatibilidade e segurança | Testar apenas em interfaces locais/privadas autorizadas, sem credenciais, SDK original, endpoints ou protocolo original. Encerrar todos os sockets, timers, callbacks, perfis, handles de jogo no fim; separação de mundos/gerações. |

Não prometer online via Internet até existir transporte próprio/autorizado, privacidade e validação real entre máquinas. O fallback original sugere a categoria funcional que um projeto pode construir, não autorização para reutilizar credenciais ou SDK do mod.

## 6. Reprodução local e forma de reporte

Usar o Zword oficial 0.2.6, esta amostra local pelo SHA acima, novo store privado. Exemplo sem copiar código:

```powershell
zword import <local-slyeos_transport.dll> --store <private-store>
zword pe-exports <sample-sha256> --store <private-store> --limit 80
zword pe-imports <sample-sha256> --store <private-store> --limit 128
zword callees <sample-sha256> SlyEosSyncLobby --store <private-store> --detail brief --no-debug-info
zword xrefs <sample-sha256> EOS_P2P_SendPacket --store <private-store> --detail brief --no-debug-info
zword callees <sample-sha256> 0x100039d0 --store <private-store> --detail brief --no-debug-info
```

Para verificar diagnósticos, procurar termos relevantes (direto, relay, roster, versão, ligado/desligado), filtrar autenticação, URLs, valores privados e IDs e reportar **semântica**, não strings ou pseudocódigo. O índice é parcial: chamadas dinâmicas/indiretas precisam de confirmação por xrefs e diagnóstico ou descompilação estrutural. O relatório acima distingue diretamente observado de inferido e do teste novo que falta executar.

**Conclusão prática:** o original não trata multiplayer como duplicação de um Sly local. O transporte possui uma roster de peers com rotas próprias, callbacks de envio/receção, estados de sala e fallback bidirecional. Para resolver a sobreposição/posições divergentes no projeto C++, primeiro unificar identidade e geração entre canais, e medir continuamente o root remoto real contra o snapshot do mesmo evento; depois adicionar reconciliação/funcionalidade de mundo em módulos separados, sem depender de inventar a rede do original.
