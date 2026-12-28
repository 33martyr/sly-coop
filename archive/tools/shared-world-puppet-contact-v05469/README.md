# Ligação do puppet nativo ao contacto autoritativo das garrafas

Módulo C++20 original, isolado em `tools/shared-world-puppet-contact-v05469`. **Não integrado no binário R9 e não foi executado no jogo.** Nenhuma alteração à instalação, saves ou executável do utilizador.

Este adaptador resolve a diferença entre uma personagem visível e um contacto autorizado. O puppet atual **não fornece uma prova de contacto sólido**: `NativePuppet::contact_stamp` retorna vazio até haver validação nativa real, e o `PeerHandle` não anuncia essa capacidade. Logo, um convidado ainda **não recolhe garrafas pelo puppet** através deste adaptador. O objetivo aqui é impedir que uma representação visual seja confundida com autorização de jogo.

## Fluxo e limites

- Integra diretamente os tipos reais `slycoop::bus05469::SessionContext`, `slycoop::puppet05469::Roster`, `PeerHandle`, `ContactStamp` e `opensly::sharedworld::NativeHost`. Não cria nova sessão, não envia coordenadas, não descodifica provas locais recebidas.
- Só o anfitrião, no mundo nativo atual, em perfil de gravações só de leitura e tick de jogo válido. A SessionBus tem de anunciar `world`, `native_clone`, `solid_contact` para anfitrião e convidado, com o peer atribuído pela ligação, sessão, epoch e generation exatos.
- Consulta **somente** `Roster::find` (read-only), `handle`, `contact_stamp`. Nunca usa `ensure`, nunca cria um ator por pedido, nunca troca o controlador local, nunca trata `candidate_status` como prova.
- Exige handle e stamp coincidentes no mundo, serial local, identidade, tick e sequência da pose; dados finitos, prova de contacto sólido de ambos, contacto de candidato registado, raiz validada pelo host e no chão. Revalida o LO* que realmente pertence ao mundo, OID, classe, atividade e controlador separado; rejeita o player local como se fosse remoto. Compara raiz nativa e stamp no mesmo tick. Não há fallback a uma pose recebida ou à cápsula canónica.
- Para uma garrafa authored, a ocasião do contacto é o tick físico real do anfitrião, não a sequência de requests nem o counter de pose recebido. `NativeHost` ainda precisa confirmar a colisão exata com o alvo usando o jogo nativo (`FPickupTouched`), repetir a validação antes de commit e verificar o bit nativo após `SetPickupState`. Só `HostRegistry` autoriza o commit e deduplica por alvo e ocorrência.
- Dano de guarda, roubo de bolsa, mecanismos e outras ações estão expressamente recusados: exigem recibos nativos próprios por ocorrência e confirmação dos respetivos efeitos, não um stamp de raiz.
- Se faltar stamp, capacidade, ponteiro, identidade, época, serial ou tick, a função devolve false, zera todo `ContactWitness` e não executa efeito.

## Integração futura

Adicionar esta pasta e as pastas `session-bus-v05469`, `native-puppet-v05469`, `shared-world-v05469` e os headers nativos fixados ao include path da compilação privada. Incluir `puppet_contact.hpp`. A instância de Resolver, NativeHost, Roster e SessionBus pertence ao ciclo real do jogo e vive no thread de simulação.

```cpp
// Pseudocódigo de integração da NOSSA implementação: depois de poll da SessionBus,
// da simulação nativa e do update dos puppets para este tick.
using namespace opensly::sharedworld;
puppet_contact::Resolver resolver; // manter vivo com o jogo; não criar numa stack temporária
// hostTick é fornecido pelo relógio de simulação autoritativo, não pelo request.
if (resolver.bind(sw, hostBus.context(), roster, hostTick)) {
    if (native.bind(sw, registry.snapshot().context, sw->serial, hostTick,
                    &resolver, &puppet_contact::Resolver::callback)) {
        // NativeHost.capture e pedidos aprovados pelo registo existente.
    }
}
```

Antes de substituir o mundo ou destruir SessionBus/Roster, chamar `resolver.reset()` e descartar vínculos nativos do contexto anterior. Durante pausa/janela sem mundo válido, nenhuma witness. **Não** anunciar `solid_contact` antes de o teste real de contacto do ator passar.

## Testes

- **65 verificações C++20** com o verdadeiro `SessionBus::Core` e o verdadeiro `ContactStamp`, transportes em memória e dois convidados: handshake/roster, capacidade simulada, falta de stamp, stamp de candidato sem validação sólida, NaN, tick/serial/pose/peer/contexto incorretos, host vs guest, leave/rejoin e nova epoch. A condição positiva usa um handle/stamp **sintético apenas no teste**; a implementação nativa nunca tem acesso a ele.
- Compilação real de `native_compile.cpp` como objecto Windows GCC C++20 contra os headers exatos do SafeHouse 0.5.469 e dos módulos NativePuppet, SessionBus e SharedWorld. O teste chama a API real de Roster/PeerHandle e configura a callback tipada. Nenhum jogo foi iniciado.
- O CMake do pacote permite repetir as 65 verificações. Para o check nativo, seguir `native-puppet-v05469/README.md` com os includes acima. Usar apenas fontes locais da revisão fixada 41f2b459, não copiar binários do jogo.

A investigação de paridade do mod anterior sustenta separar identidade, root, controller, skin e contacto; não foi copiado o seu protocolo, código ou lógica proprietária.
