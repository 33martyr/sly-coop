# Sly 2 — roteiro de implementação e dependências da paridade

## Base preservada

A revisão **R9 Sync** continua a ser a versão entregue de exploração livre. Não editar o executável, launcher, perfis, ficheiros do jogo instalado ou saves. Todas as novas frentes têm código independente e pastas específicas. A análise estática do mod original é uma especificação de comportamentos; não copiar código proprietário, binários, credenciais, protocolos ou conteúdo do jogo.

### Evidência medida da sincronização atual

- Dois jogos OpenGL reais e visíveis, relógio nativo variável, perfil normal isolado, convidado entrou 8,639 s mais tarde; 38,866 s simultâneos, 2 850 / 2 160 frames, movimentos independentes. 1 069 / 1 076 amostras nativas exatas recebidas e colocadas pela identidade correta, 102 / 96 auditorias do modelo, zero mismatches; 438 correções canónicas limitadas e validadas pelo anfitrião.
- Uma sessão posterior dos atalhos normais, sem argumentos de comandos automáticos no Guest (entrada humana), teve 710 / 712 amostras exatas, 58 / 70 auditorias, zero mismatches, separação inicial 456,68 / 456,63 e mínima observada 157,19 / 146 unidades. O convidado tardio já afastado manteve a posição física própria, sem deslocação. Anfitrião encerrou normalmente, convidado foi interrompido. Esta sessão não exerceu correção canónica. Os testes confirmam sincronização visual de roots reais, não provas de combate, contactos sólidos entre dois atores nativos, todas as transições de safehouse, campanha ou WAN.
- Logs ficam locais sob `local/nr-profiles/`, não distribuir. A ferramenta `tools/merged-v05469/verify-native-root-logs.mjs` analisa apenas dois ficheiros indicados. Não usa correspondência por proximidade numa trajetória: compara o identificador exato de cada amostra.

## Contrato de interface comum (primeira entrega)

Implementação original independente, namespace `slycoop::bus05469`:

```cpp
struct Identity { uint64_t session; uint8_t slot = 255; uint32_t generation, world_epoch; };
struct Message { Identity from; uint32_t world; Channel channel; uint64_t sequence; std::vector<uint8_t> data; };
struct Peer { Identity identity; uint64_t capabilities; };
struct SessionContext { Identity self; uint32_t world; std::array<Peer,8> peers; };
```

- Slot 0 é anfitrião, 1–7 ligações admitidas; geração muda ao reutilizar a vaga. Sessão/epoch e identidade do remetente são atribuídos pelo anfitrião, nunca selecionados por uma mensagem do convidado.
- `world` é o mapa nativo `iwrec+1` (0 desconhecido/lobby); `world_epoch` muda **só** no carregamento/recarregamento/transição confirmada do anfitrião, mesmo que o mapa seja igual; não muda por Esc/menu/pausa normal. O serial da instância nativa é local. Um convidado num mapa diferente não aplica eventos. O epoch de trabalho/checkpoint pertence ao módulo de missão.
- Canais: pose=1, input=2, world=3, mission=4, appearance=5, combat=6, objects=7, lobby=8, chat=9, mode=10. Mensagens de handshake/controlo são internas; cada família de payload tem versão explícita. Sequências monotónicas por identidade/canal, limites de filas e reenvios, rejeitar duplicados, épocas antigas e peers fora da roster.
- Capacidade uint64 com bits de native_roots, controls, native_clone, solid_contact, world, mission, appearance, combat, editor, minigame, native_hero, chat. Por omissão sem capacidades comprovadas; o menu só ativa funções suportadas realmente por anfitrião e membros relevantes.
- Rede local/privada autorizada apenas neste estágio, sem relay público nem autenticação/credenciais do mod original. Uma fachada de rota simulada pode testar perda direcional, reordenação e fallback sem contactar servidores.

## Frentes em paralelo (sem editar fontes partilhadas)

| Frente | Dono técnico | Entrega independente e teste de aceitação |
|---|---|---|
| Session Bus / transporte | Transporte | Identidade/roster e versionamento único, multiplexação, liveness por direção, filas limitadas e reconexão/reutilização de geração. Testar oito vagas (9.ª recusada), reconexão, atraso/replay/duplicação/perda simulada numa direção, cliente incompatível e cleanup. |
| Link / ator nativo | Representação | Criar e destruir representação nativa por peer/geração; própria instância LO, partes, bones, controller e input edge; nunca substituir o singleton jogador local. Expor handle local validado para contactos; primeiro provar ownership e ciclo de vida, depois colisão sólida entre dois atores que se aproximam em ambas as direções. |
| Coop / mundo | Gameplay | Registo autoritativo no anfitrião por contexto+OID+geração de spawn; objetos, guardas, bolsos, recolhas, contactos e dano, um único owner por entidade. Pedido do cliente nunca fornece prova/posição/dano autoritativo; ações só após validação nativa do anfitrião e resultado once-only. Testar stale/duplicados/spawn/reentrada e recompensas sem repetir. |
| Ciclo nativo / missão (equivalente à fachada SDL) | Lifecycle | Não instalar proxy SDL. Sessão e rede não bloqueantes no loop do jogo, pausa real e menu, world/door/wipe, mesma cena recarregada, checkpoint/trabalho, revive 15 s / 3 s, espectador e derrota do grupo. Congelar por pausa/cinemática apenas os timers adequados; manter identidade e estado válidos quando volta o controlo. Provar epoch/mission gates e estados transitórios. |
| EXE / funções visíveis | UI e modos | Menu sala/código, estado roster/capacidades, opções gating PvP, herói/aparência; modo Cops n Robbers e editor/objetos em modelos puros originais. Ativar no jogo só depois do backend real apropriado. Cops n Robbers puro: 262 verificações independentes já aprovadas; não equivale a modo jogável no motor. |

O coordenador gere interfaces, validação, integração e correção de bugs, mantém a revisão de ações/salto separada, e detém o único slot de ensaio real. Cada frente envia código isolado, instruções, testes reproduzíveis, hash e limites. Compilar adapters contra os headers exatos do SafeHouse v0.5.469. Nenhuma frente pode correr jogos em paralelo, tocar nos saves, ou alterar a versão entregue durante a sessão do utilizador.

## Portas de integração e aceitação por ordem

1. **Bus único e regressão:** transportar roots e inputs R9 existentes sem regressão. Identidade e ordem de amostras exatas nos dois ecrãs; testar 2/3/8 processos, entrada tardia e reconexão. Nunca usar IDs de canais independentes para render/ações.
2. **Ator nativo sólido:** visual e corpo reais separados, mesma personagem em duas instâncias, diferentes heróis só quando suportados; dois corpos aproximam-se parados e em movimento com contacto físico real; animação própria e cleanup na saída/reload. Sem offset visual nem ocultar peer válido só por estar próximo.
3. **Mundo e combate:** contactos em host autoritativo, recolhas e bolsos once-only, guardas com ownership e identidade estável, vida/dano/imunidade e efeitos locais devidamente isolados. Testar ambos os sentidos, atraso, late join e carga. Enquanto não for provado, PvP off e pedidos não produzem dano.
4. **Lifecycle e campanha:** portas/wipes/mapas diferentes e mesmo reload, Esc não bloqueia o mundo dos outros, job/checkpoint/parties e revive/espectador. Provar tarefas reais e progressão sem copiar gravações nem transições falsas.
5. **UI, heróis, modos e edição:** ligar funções comprovadas à UI. Verificar os modos em cenas reais, objetos físicos e lasers apenas quando autorizados e com dados próprios; não importar conteúdo proprietário.
6. **Sessão entre máquinas:** só depois de identidade, lifecycle e segurança, teste real em dois PCs de confiança, depois múltiplos. Qualquer relay externo deve ser explicitamente autorizado e ter autenticação/segurança adequada; não expor portas públicas como atalho. Medir jitter/latência e reconexão em sessão prolongada.

Paridade completa só é declarada após estes critérios efetivamente comprovados. A análise estática do original dá direção e testes, não implementação pronta.
