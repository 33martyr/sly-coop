# SDL2.dll — Bandwidth of Thieves, investigação estática com Zword 0.2.6

**Conclusão principal:** este DLL é a fachada SDL e um adaptador de arranque/transporte. Não é o controlador cooperativo das personagens. Os seus pontos de interesse são a separação da SDL real, ativação da DLL do co-op, interoperabilidade de chamadas de rede e entrega/diagnóstico de mensagens grandes. Não encontrei suporte positivo para a tese de que este componente intercepta teclas, eixos, física, escolhas de personagens ou o ciclo do jogo para implementar esse multiplayer.

## Identificação e método

- Amostra local fornecida pelo utilizador, `SafeHouse-Sly2-Coop-Mods-v3/bin/SDL2.dll`, 278 016 bytes, PE32+ AMD64.
- SHA-256 `92021c15ca7adf8e76d3de270d1dd00270be2cd8a78a8c437e58f4333963b3da`.
- Utilize a ferramenta Zword v0.2.6 já verificada no relatório [zword-evidence.md](zword-evidence.md). Fiz `inspect`, `sweep-prepare`, `sweep-run`, `pe-imports`, `pe-exports`, pesquisas textuais direcionadas, referências e análise estática focalizada das funções relevantes. Não carreguei o DLL, não executei o instalador, não usei emulação/depuração dinâmica, não acedi a servidores externos e não alterei a instalação.
- A primeira varredura concluiu os **545 candidatos** conhecidos em 2,078 s reportados pelo Zword (uma thread de trabalho): **327 completas**, **218 parciais**, zero falhas, zero por processar. Há **10 255 bytes em 627 intervalos** não explorados; as chamadas indiretas e os sucessores de controlo não resolvidos tornam a cobertura global parcial. As tabelas PE, analisadas separadamente, ficaram completas. Uma listagem da função marcada `complete` não garante que o grafo global ou todos os alvos sejam completos.
- A informação abaixo descreve apenas comportamento/interface, sem publicar pseudocódigo proprietário, endereços de patch, instruções, formatos de pacotes, dados de jogo ou chaves. A saída bruta e o índice temporário ficaram fora do projeto público.

## 1. Contrato SDL

O Zword percorreu todas as páginas da tabela de exports, e confirmou a contagem inicial:

| Dado | Resultado |
|---|---:|
| Exports totais | 845 |
| Nomes com prefixo SDL_ | 845 |
| Encaminhados para SDL2_real.SDL_* | 845 |
| Exports de implementação própria | 0 |

Isto inclui explicitamente `SDL_Init`, `SDL_PollEvent`, `SDL_GetKeyboardState`, `SDL_GameControllerGetAxis`, `SDL_GameControllerGetButton`, `SDL_GL_SwapWindow` e `SDL_Quit`: são encaminhamentos nominais para a biblioteca real, não rotinas de jogo do wrapper. Entre os 845 exports não há uma função própria de frame, posse de personagem, salto ou input.

A tabela de imports ordinários tem 42 funções em sete bibliotecas: Kernel32 (24), Winsock (2), e cinco módulos CRT (16). Entre as relevantes: `LoadLibraryW`, `GetProcAddress`, módulo/caminho do executável, leitura de variáveis de ambiente e configuração local, operação de proteção de memória, relógio monotónico de sistema, criação/escrita/fecho de ficheiro e `WSASetLastError`/`ntohl`. A tabela não importa os módulos de input, render, gestão de missões ou um serviço online específico como API própria. Imports nomeados não abrangem todos os possíveis vínculos dinâmicos.

**Consequência prática:** o nosso port nativo não precisa reaproveitar um SDL proxy nem substituir o SDL da instalação. O input tem de continuar a ser capturado e reconciliado na atualização do jogo, usando os seus próprios atores e comandos autorizados. Preservar SDL e backend gráfico normais.

## 2. Grafo funcional de arranque e fecho

As correlações seguintes foram obtidas por nomes de funções importadas, referências textuais com indicação de função e análise da função de arranque. A função de arranque é alcançada pela entrada PE via infraestrutura de runtime. O seu decompilado é parcial; por isso distinguem-se os factos positivos das conclusões:

1. **Entrada/runtime -> inicialização do wrapper.** A própria rotina consulta o nome/caminho do módulo corrente e usa o nome `Sly2-Release.exe`. Refere o DLL `sly2coop.dll` e uma chamada de carregamento de biblioteca junto dessa referência. Isto é consistente com arranque condicionado ao jogo e carregamento do plug-in a partir do conjunto local. Não prova que o motor esteja pronto quando o DLL carrega.
2. **Configuração e sessão local.** A mesma rotina acede a configuração e ambiente local. As referências a `sly2coop.ini` e `SLY2COOP_WINDOW`, e nomes de logs relativos à janela, ligam-se à fase que seleciona configuração/diagnóstico por instância. Isto explica uma infraestrutura de testes com múltiplas janelas; não demonstra isolamento de saves ou identidades de jogadores. O nosso lançamento de instâncias precisa de perfis próprios, portas/room separados e configuração explícita.
3. **Vínculo de transporte.** A mesma rotina referencia o módulo de sockets e resolve dinamicamente os nomes Windows `sendto` e `recvfrom`. A análise do corpo estabelece esta ordem geral: carregamento do DLL do mod, consulta de configuração, resolução das duas funções de rede, procura/alteração de pontos de chamada protegidos, diagnóstico de quantas das duas chamadas foram redirecionadas. As referências a `VirtualProtect` na fase de interposição e os diagnósticos de sucesso/desativação reforçam a conclusão de uma camada de interposição de chamadas de rede. Não é necessário nem desejável imitar essa técnica de patch no nosso código-fonte.
4. **Entrega e receção.** Duas rotinas internas distintas estão ligadas a pequenos wrappers de chamadas e partilham auxiliares. Ambas têm referências positivas à conversão de ordem de bytes de rede. A análise estática textual confirma diagnósticos de divisão de mensagens grandes, reconstrução e contagem das mensagens/peças. Não deduzo nem exporto o esquema dos cabeçalhos, bytes em trânsito, limites ou algoritmo exacto.
5. **Diagnóstico e estado temporal.** A cadeia de inicialização e outras rotinas referenciam relógio de sistema, contadores periódicos e totais por sessão, resolução de nomes e escrita de logs. Existe uma função auxiliar diretamente ligada a `WSASetLastError`. A presença desta API e dos diagnósticos de desligar o adaptador são evidências de preocupação com o estado do caminho de rede. Não estabelecem os códigos de erro completos, política de retransmissão, latência ou garantias de fiabilidade. A rotina de arranque/fecho tem referências positivas a fechar os identificadores de ficheiros.

Grafo conceptual (não é um mapa de endereços nem um guia de injeção):

```
carregamento do jogo
  -> fachada SDL / runtime
     -> encaminhamento normal da SDL real
     -> entrada de inicialização do mod (configuração, carregamento, diagnóstico)
        -> fronteira de transporte com duas operações interpostas
           -> envio de mensagens / divisão quando necessário
           -> receção / reconstrução de mensagens
        -> contadores temporizados e logs da sessão
     -> tratamento de fecho / diagnóstico
```

As pesquisas por `UpdateSw`, `SetPoCurrent`, `EnablePo`, `BroadcastTaskEvent`, `Sly8Frame`, `GetAsyncKeyState`, nome textual de `sly2link.dll` e nome de `slyeos_transport.dll` não devolveram resultados neste DLL. Os termos genéricos de controlo SDL aparecem no catálogo de exports encaminhados (incluindo os de gamepad). O índice de referências reporta estado parcial; a ausência de texto **não prova ausência de chamadas indirectas**. Nenhuma evidência desta análise permite atribuir aqui a autoridade do salto, a física remota, a morte, o revive, o movimento ou a ordem dos objetivos.

## 3. Paridade por comportamento (implementação independente)

| Comportamento que interessa ao co-op | Estado no novo projeto e próximo teste |
|---|---|
| O jogo continua a usar input e render SDL normais | A nossa integração é dentro do motor e não troca o SDL. Não instalar um proxy. Testar teclado, comando, foco e menu Esc a par de dois jogadores. |
| Entrada e saída do modo sessão sem estragar o arranque | Configuração explícita, bibliotecas locais, estado separado por sessão e invariantes de perfil. Testar arranque off, anfitrião, dois convidados, código inválido, encerramento/reentrada, mudança de mundo, reinício no mesmo mapa. |
| Mensagens grandes não são entregues ao motor parcialmente | O nosso transporte TCP envia frames com comprimento verificado e limite próprio de 16 KiB, com filas finitas. Não copiar o protocolo de fragmentação UDP do original. Testar fragmentação/coalescência do fluxo, as duas direções, mensagem no limite e uma acima do limite, bit inválido e encerramento durante frame incompleto. O teste atual já cobre frames de comprimento máximo, ordenação, limite, lotação, pressão de fila, recuperação e substituição de jogador. |
| Proteger a simulação de atrasos/rede lenta | Manter a atualização de rede não bloqueante. Provar que uma fila cheia não bloqueia input nem impede outros jogadores de continuar; podem reportar backpressure e recuperar. Medir jitter e perda/atraso numa rede privada simulada, sem serviços do original. |
| Reconstrução/duplicação de eventos | A semântica de fiabilidade do original é desconhecida. No nosso motor, distinguir stream ordenado de eventos de jogo aceites, validar geração/época/revisão, confirmar objetivos uma vez, desinvalidar slots ao sair e comparar snapshots. Testar tentativa de uso de epoch antiga após wipe. |
| Diagnóstico por sessão | Logs sem segredos, com contadores de frames/messages, fila, reconexões e perda de contexto por papel e sessão; nunca logs de credenciais nem carregamento de dados de outros perfis. |
| Movimento e animação coerentes | A fachada SDL não oferece uma solução para o sintoma observado em R8. Continuar testes com posições reais do motor, estado do jogador, input por frame, chão/colisão, transições de salto e aterragem, replicação por slot e câmera local; distinguir avatar visual de ator realmente controlador. |

O nosso modelo de aparência confirmado usa contexto e geração na mesma sessão de autoridade. A escolha de personagem/cores não deve ser recebida como comando nativo arbitrário. Cada visual precisa de um rig permitido, e cada personagem jogável, de capacidades de movimento/colisão testadas. O catálogo de debug do Recomp não se torna multiplayer por carregarmos um proxy SDL.

## 4. Limites

Sem execução controlada do original, não se demonstra se a interposição é ativada em todas as partidas, qual a configuração padrão, o que acontece quando só uma chamada é interposta, quais as condições normais de bypass, se a divisão de mensagens vale para todos os modos de rede, como a retransmissão é feita ou que latência se consegue. A finalidade do novo projeto é alcançar os mesmos comportamentos legítimos que o jogador quer **sem usar o código, pacotes, serviços ou assets proprietários**. A investigação identifica o limite da camada de transporte e orienta critérios de aceitação; não fornece uma implementação binariamente compatível.

