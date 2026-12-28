# R10 SessionBus - integração do movimento, candidato separado

**Estado:** código de integração original com compilação nativa e ensaios reais de rede exclusivamente localhost. Não substitui R9 Sync, não instala nem executa o jogo. O motor jogável ainda requer teste real de regressão em dois jogos.

## Contrato

- Um só `HostBus`/`ClientBus`, um único roster de identidade admitida: sessão, slot 0–7, geração, mapa e epoch. Os canais visual e input usam o mesmo transporte. A configuração anuncia **apenas native_roots + controls**. Nada de world, mission, native_clone, solid_contact, appearance, combat, editor, minigame ou chat anunciado.
- Helpers do motor R9 Sync estão copiados neste diretório para uma revisão independente, sem editar a versão entregue. `motor.hpp` acrescenta apenas neutralização local da fila de intenção/edge do corpo simulado; o singleton nativo continua intocado.
- Observações reais do root são visuais, com sequência por identidade, lease real 750 ms e exclusão do próprio jogador. Nesta primeira integração Bus não se corrige o corpo canónico com coordenadas de cliente. O corpo de proxy permanece resultado de comandos aceites e geometria/colisões locais do anfitrião. Sem contacto/dano/coleções por esse canal.
- Snapshot canónico `BCS1` fica no canal input: sessão + epoch + mapa + gerações de cada vaga no envelope além do snapshot legado. Ausências usam geração zero. Rejeita snapshot antigo de uma vaga reutilizada, mesmo se os booleanos connected coincidirem. O mapeamento entre geração/contexto legados e a identidade Bus é explícito; ACK da sequência de aplicação é separado e só após aplicação pelo motor.
- `BCF1` é barreira do próprio menu. Ao abrir, o convidado solicita neutralização da sua fila/estado; anfitrião cancela edge pendente e confirma/controla em neutro sem dar dano ao resto do mundo. Ao fechar, o anfitrião continua a descartar entradas não neutras até uma amostra neutra real. Suspensão global também descarta/ACK em neutro; retry usa relógio monotónico real, não o tick de simulação congelado. O native pad/UI release fence completo fica no módulo separado esc-native-v05469 e precisa do teste real.
- `AuthorityHost.begin(world,serial)` só em cena nativa confirmada; suspender e retomar a mesma instância não incrementa epoch. O convidado bloqueia um reload do mesmo mapa até comprovar nova instância local: tanto quando o host carrega primeiro como quando o guest carrega primeiro. Nunca aplicar mapa/epoch antigo a uma nova cena local.
- Transporte restrito a 127.0.0.1. Sem LAN pública, EOS, relay, credenciais, contas, upload ou conteúdo do jogo. O stage usa a extensão própria net_transport.hpp/.cpp do Bus em substituição de (não em adição a) transporte original do projeto.

## Native Runtime

`Runtime::pump()` no thread do jogo também durante loops de menu/early return (não toca em atores), `step()` após UpdateSw com dt nativo, `peers()` só para visuais. `context()`, `admitted()`, `native_ready(world,serial)` para hook local de UI; `local_menu(bool)` apenas do hook de pause raiz aprovado. `puppet_root(slot)`, `visual_tick()` são leitura do root observado; `canonical_body(slot)` e `host_tick()` são host-only, separados. Todos os contactos ficam OFF por defeito, sem inventar capacidade nativa.

## Evidência

- GCC C++20 estrito `-Wall -Wextra -Werror`: 96 428 verificações; 8 sockets TCP locais reais (host + 7 guests), 30 segundos sustentados/909 ticks de motor; 50 904 verificações exatas de roots por origem+sample e 6 363 enqueues de input no período sustentado. Nunca renderizar o próprio slot. Teste de geração adulterada em snapshot, menu próprio neutraliza salto pendente, barreira de libertação, suspensão/retoma da mesma época, ambos os sentidos de reload do mesmo mapa, ligação encerrada e vaga readmitida com geração diferente.
- LLVM/MinGW Clang 22.1.8: `native_compile.cpp` compilado contra os headers exatos do SafeHouse v0.5.469 (`41f2b459de3a3154715b363acc5fa35119e57ddb`), objeto Windows 241 741 bytes.
- O ensaio usa geometria sintética plana; não valida a física do SafeHouse, UI visível, colisão sólida entre atores, progressão, missões, roupa, vários heróis ou Internet. Nenhum jogo foi iniciado nesta etapa.
- R9 Sync entregue permanece imutável. A próxima porta é link isolado com sockets legados desativados e regressão nativa real em duas instâncias, run longo com entrada tardia e inputs distintos, ambos os ecrãs e identidade exata. Não declarar paridade antes dos ensaios nativos.

## Reproduzir

`verify.ps1` exige Node.js e compilador C++20 MinGW/LLVM. Saída em diretório novo temporário, sem jogo/dados/cópia de disco. O argumento opcional -SafeHouseSource indica o checkout público exato para compile-only.
