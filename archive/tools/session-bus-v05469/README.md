# SessionBus independente — SafeHouse 0.5.469

**Estado:** código-fonte e provas exclusivamente locais; não integrado no R9 Sync, nem testado no motor nativo. Não substitui os launchers entregues. O protocolo é original e não comunica com EOS, serviços do mod anterior ou a Internet. Não contém ficheiros do jogo, segredos ou código do mod anterior.

## Contrato de identidade

Namespace C++20 slycoop::bus05469 (session_bus.hpp).

- Identity = session:uint64, slot:uint8 (0 anfitrião; 1–7 convidados), generation:uint32, world_epoch:uint32. Session é uma nova encarnação aleatória do anfitrião, não uma credencial. A geração incrementa por readmissão, mesmo que o slot seja reutilizado.
- SessionContext = self, world:uint32, peers[8]. world é o iwrec+1 real compartilhado, zero = lobby/desconhecido. set_world() é chamado pelo integrador **apenas após load/reload confirmado do anfitrião**, inclusive do mesmo mapa, nunca por Esc, menu ou pausa. O integrador rejeita dados se o próprio mapa nativo ainda não coincide; missão/checkpoint constitui subépoca separada.
- Message = from (identidade admitida), world, channel, sequence:uint64, data. O anfitrião valida a identidade contra o slot recebido do seu próprio socket; convidados validam remetentes contra o roster do anfitrião. Não se pode escolher outro remetente com um campo do pacote. A identidade do próprio jogador nunca é um par remoto.
- Channel: pose=1, input=2, world=3, mission=4, appearance=5, combat=6, objects=7, lobby=8, chat=9, mode=10. A versão do payload de cada módulo continua separada.
- Config.supported/required são máscaras uint64 dos recursos realmente compilados e habilitados: native_roots, controls, native_clone, solid_contact, world, mission, appearance, combat, editor, minigame, native_hero, chat. Não anunciar recursos ainda não validados. O host aceita apenas após compatibilidade de versão (protocolo 1, build semântico 0.5.469) e requisitos mútuos; capabilities por Peer são a intersecção negociada.
- HostBus::listen(room,cfg,world,port), ClientBus::connect(room,port,cfg); ambos restringem endereço a 127.0.0.1. poll() devolve PollResult{messages,events}; context(), identity(), peers(), ready(), stats() mostram estado atual. Chamadas no thread proprietário, relógio monotónico real (steady_ms), mesmo durante menu quando a simulação de jogo está parada.
- HostBus::send_to(slot,channel,data), broadcast(channel,data), ClientBus::send(channel,data). HostBus::relay(Message) é decisão explícita do anfitrião; nunca automática. A contagem de broadcast/relay indica filas aceites, não ACKs. Eventos joined/left/world_changed indicam quando o módulo deve enviar/remover/resincronizar o seu snapshot absoluto. resync_required indica que deve reconstruir a sua visão a partir de context(). O Bus distribui roster/época/capacidades, não inventa snapshots de missões ou objetos.

## Robustez

Envelope versionado, serialização explícita, 8 KiB máximo por payload; 128 mensagens/256 KiB na caixa de entrada e fila física 128 KiB por socket. Rejeita sequência de canal repetida ou regressiva (TCP é ordenado; a injeção de teste simula duplicação/reordenação). Não confundir sequência do Bus com a sequência de evento fiável da jogabilidade: missões/objetos/input preservam ID/ACK próprios, e um enqueue falhado precisa de ação do módulo. A contagem parcial de broadcast é visível.

Heartbeat bilateral de 250 ms e prazo de 3 s para receção **e ACK**; tráfego recebido de uma direção não mascara perda da outra. A expiração invalida o slot e fecha o socket, convidado tenta novamente com backoff 250–2000 ms; sessão/geração/época obsoleta não reconcilia dados. Sem autenticação criptográfica, NAT traversal, relay público, descoberta online ou transporte de produção. Só loopback. Não substituir serviço público por isto.

O stage-transport.mjs verifica SHA-256 exato dos dois ficheiros originais **deste projeto** e escreve cópias em diretório novo. A pequena extensão adiciona Host::disconnect(slot,drain) + prazo de fecho; não altera os originais. Ao integrar, compilar apenas uma implementação net_transport.cpp (a cópia estendida), nunca duas. O diretório novo recebe net_transport.hpp/.cpp; incluir a sua versão antes de qualquer include original. Nenhuma alteração ao SafeHouse instalado.

## Seam para R9 Sync: native_root_bus.hpp

Separação explícita:
1. Observer gera sample monotónico por Identity a partir da posição nativa lida na máquina local. Guest envia Observation (sample + Pose) em Channel::pose, sem identidade ou geração declarada pelo payload. HostRoots::accept recebe **apenas** Message do HostBus após verificação de mapa local. HostRoots::local usa a raiz nativa real do anfitrião. Host publica a RootFrame completa com encode_roster via host.broadcast; torna-se snapshot do remetente slot0. GuestRoots::accept só aceita este remetente, verifica geração/roster e devolve a observação remota exata (source, sample, pose). O método remote nunca devolve o próprio slot. Lease visual 750 ms, ausência retira o par, mesmo sample repetido não renova a lease. Não renderizar se a cena/mapa local ainda não estiver pronta.
2. ControlsHost::bind junta a Identity do Bus à geração/contexto reais da instância HostState já admitida pelo integrador. Input tem sequência própria e Controls; no host, process traduz para legacy.last_sequence+1 e geração/contexto **lidos**, não assumidos iguais aos do Bus. A callback tem de aplicar pelo motor autoritativo real; Receipt só após resultado applied e releitura pós-aplicação. Repetir input idêntico já confirmado devolve ACK idempotente; alterado/futuro/obsoleto rejeitado. Ao load confirmado, rebind; sequência legacy pode continuar enquanto a sequência do novo epoch reinicia. Cliente mantém a sua fila física de edges/ACK e neutralização em pausa (a fixture não implementa o teclado ou o motor).
3. Raízes observadas são somente visuais, não autorização de colisão, dano, missões, inventário ou contacto. A fixture limita ação A011–A015 e control bits jump/sprint, tal como R9 Sync entregue; não ativa capacidades de heróis, swing ou double-jump ainda não validadas.

Recomendação de integração: primeiro o Bus como única admissão; depois encaminhar visual/inputs, e só posteriormente world/mission/appearance/combat, mantendo as gates específicas. Não misturar roster antigo de sockets independentes com slots do Bus. Não integrar por cima de build do utilizador sem candidato separado e teste real de movimento prolongado, entrada tardia e ambos ângulos. Esta prova não valida o renderer ou a física nativa.

## Reprodução

Windows: Node.js + compilador C++20 MinGW/LLVM. No PowerShell, na pasta deste módulo, a partir de diretório de saída ainda inexistente:

    powershell -NoProfile -ExecutionPolicy RemoteSigned -File .\verify.ps1 -Cxx <caminho-do-g++-ou-clang++> -OutDir <novo-diretório-temporário>

Sem Sly2, ficheiros do jogo, servidor exterior ou saves. Os executáveis de teste ficam no diretório temporário. SafeHouse alvo 0.5.469, tag 41f2b459de3a3154715b363acc5fa35119e57ddb. SHA dos dois ficheiros de transporte usados no stage: AA5ED2E3E8422744AF28ACC4AD0761B80815D26787350CB5A22A37BB1287493F (header) e 4C5B906E3FB6E21DC848DBCB76AF7144E90DA09BBF85DC70482821C96097321B (source).

## Evidência obtida

- GCC 16.2.0 e LLVM-mingw/Clang 22.1.8 (o mesmo toolchain da compilação nativa): PASS 485 asserções de protocolo + TCP localhost. Anfitrião e sete convidados, 42 relays exatos com fonte admitida, nono jogador bloqueado e slot reutilizado, late join do epoch + snapshot adaptador, heartbeat com perda simulada das duas direções, expiração real de consumidor parado + reconexão automática com geração nova, fila de envio física limitada, limites de inbox, capacidades opcionais/obrigatórias, versão/código inválidos, dado antigo, spoof e mundo/época errados.
- LLVM-mingw/Clang 22.1.8: PASS 132 asserções de bridge com três sockets reais, root/sample/pose cruzados exatos, nunca autorender, lease retirada, geração/época/reload/rejoin, legacy generation/context deliberadamente diferentes, seq legacy persistente após reload, input duplicado idempotente e retries alterados rejeitados. Não invocou motor nativo.
- Pendente: stress sustentado de 7 convidados a 30 Hz com snapshots máximos simultâneos; migração/execução real no motor, sincronização de missões completas e LAN real. Não anunciar como co-op completo.
