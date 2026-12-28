# Evidência REA / Ghidra: Bandwidth of Thieves 2.20

## Proveniência e execução

Análise solicitada pelo utilizador, efetuada em 27 de dezembro de 2026 no PC Windows x64, exclusivamente sobre os ficheiros locais que forneceu. Utilizámos o projeto [morluto/rea](https://github.com/morluto/rea), pacote oficial [rea-agents 7.2.0](https://www.npmjs.com/package/rea-agents/v/7.2.0), tag [rea-agents-7.2.0](https://github.com/morluto/rea/tree/rea-agents-7.2.0), commit `b945c9c83362fc49e12082378d09f77b2a386544`.

- Node.js já instalado: 26.15.1.
- Instalação npm do pacote de versão fixa num diretório temporário separado, com scripts de instalação e dependências opcionais desativados. A integridade e o endereço do pacote no lockfile coincidiram com os do registo oficial. Integridade publicada: `sha512-cI5q3PhNHIhvpKtY3tqkIDcdfo79S2gcM3xtzzkkz1YYqEyfk7uvu20niLCqvMqyS4Eel03cEfxzg3xj8Ku4pg==`.
- [Ghidra 12.2](https://github.com/NationalSecurityAgency/ghidra/releases/tag/Ghidra_12.2_build), ZIP oficial (569 712 708 bytes): SHA-256 `2c2cd776db3c1f6a097ba418922378ac3649cadd5e844a6f5f088ae628a7be67` verificado.
- [OpenJDK Temurin 25.0.5.1+2](https://github.com/adoptium/temurin25-binaries/releases/tag/jdk-25.0.5.1%2B2), ZIP oficial x64: SHA-256 `849d380ab0a64d9098e7d3a2de28beb73841c3b255c8284f019ccd8748c5eb5b` verificado. `java -version` confirmou a JVM x64.
- `rea --version` devolveu 7.2.0. A verificação `rea doctor --provider ghidra --json` marcou o âmbito explícito como saudável, incluindo os componentes de análise nativa x64. Outros providers e integrações globais não foram configurados nem são necessários aqui.
- O método `batch` descrito na documentação consultada não foi reconhecido pelo CLI instalado. Em vez disso, utilizámos o **servidor MCP oficial local por stdio** (`node .../rea.mjs --mcp`), sem alterar a configuração do Codex ou outros agentes. A inicialização devolveu nome `rea`, versão 7.2.0 e 288 ferramentas. Cada sessão abriu um alvo por `open_binary` com `provider_id: ghidra`, seguido de `binary_overview`, `trace_feature` e `close_binary`.

A [configuração suportada pela versão escolhida](https://github.com/morluto/rea/blob/rea-agents-7.2.0/docs/providers/windows-ghidra-p0.md) é análise estática Windows x64, experimental, só de leitura. As sessões foram locais, com o fornecedor Ghidra explícito, pedidos de análise limitados aos nomes de gameplay, e análise PDB desativada. Não executámos nem carregámos as DLLs originais como código, nem decompilámos o seu corpo. Não foram efetuadas chamadas ao serviço do mod. Não publicamos dados proprietários, endereços de rede, chaves, dados de proteção de acessos, wire protocol ou arte/media.

## Resultados reais: sly2coop.dll

SHA-256 `fcfec037d12fc5fcf4b5e3833b50137e6491d5208fa7b268f0144be274612bc8`. O REA identificou o mesmo digest, PE e x86_64. O primeiro `binary_overview` concluiu sem erro em 130,206 s, incluindo o arranque local do motor Java/bridge/importação. Abrir o alvo antes do overview levou 2,053 s. As consultas seguintes aproveitaram a mesma sessão, sem repetir o arranque. Tempos observados de parede, não benchmark universal.

| Nome pesquisado | Referência ASCII encontrada pelo REA | Referência de código confirmada pelo REA | Consulta na sessão já aberta |
|---|---:|---:|---:|
| FCollectPickup | nenhuma correspondência | nenhuma na consulta | 75 ms |
| SetPickupState | 0x18012bb62 | 0x18000e671 | 55 ms |
| RestartJobAtCheckpoint | 0x18012bbad | 0x18000e87b | 40 ms |
| UpdateGuard | 0x18007858c | 0x18000e410 | 36 ms |
| SetMurrayState | 0x180078497 | 0x18000de80 | 38 ms |
| SetBentleyState | 0x180078487 | 0x18000de29 | 31 ms |

Cada uma das cinco últimas consultas encontrou duas cadeias: nome legível e nome de símbolo C++ decorado. Cada nome legível tem uma referência de código observada nessa consulta, e os nomes decorados não acrescentaram referências. A primeira consulta ficou sem resultados, o que **não prova ausência da ação de recolha**. As cinco referências coincidem com o intervalo único que a análise PE/LLVM anterior identificou; a segunda implementação pode pesquisar e confirmar as operações do motor nas interfaces públicas da versão 0.5.469. Ver [guião de paridade](functional-replacement-roadmap.md) para os testes que demonstram o comportamento real.

### Comparação limitada com Zword

Sobre a mesma impressão digital, o ensaio independente de Zword 0.2.6 x64 encontrou exatamente os mesmos endereços de referência para SetPickupState e RestartJobAtCheckpoint e também nenhuma cadeia FCollectPickup. O Zword delimitou a função que contém os dois primeiros xrefs no início 0x18000d3b0, com 10 229 bytes declarados. Isto confirma convergência para estes dois exemplos, não classifica nenhum fornecedor como mais correto em geral. O tempo de um inventário rápido ou preparação de sweep não corresponde à análise fria do Ghidra, e as latências de consulta REA acima são de uma sessão já analisada.

## Resultado real: sly2link.dll

SHA-256 `331180a94420f62dcd67c3866ca71899d4ae41ab17e0f9d3693671239cb68f62`. A importação e o inventário terminaram sem erro (overview 98,586 s; abertura 0,179 s; consultas com sessão inicializada 44–92 ms). O REA encontrou em cada consulta uma cadeia da tabela de nomes e uma função reconhecida:

| Pesquisa | Endereço de função reconhecida | Referências observadas (nome + função) |
|---|---:|---:|
| Sly8Frame | 0x10003990 | 4 |
| Sly8HostOptions | 0x10008e40 | 3 |
| Sly8PeerGone | 0x10009160 | 3 |

Para Sly8Frame, uma referência à função vem de 0x10003940, na região de código. Não classificamos as restantes referências como chamadas efetivas: algumas pertencem a tabelas/metadata. Estes nomes apoiam a separação de ciclo de atualização, opções e limpeza de participantes documentada no [inventário anterior](binary-architecture.md). Para o novo código, testar que a saída de um jogador limpa a sua réplica, que um convidado não muda opções globais e que a atualização não para nos menus. O significado exato de cada função e a sequência de chamadas original não foram reproduzidos.

## Resultado real: slyeos_transport.dll

SHA-256 `1d96ed350089aaf734bcd8277ec37e6457b04523e60e0156bcb3b7501dcdee00`. PE x86_64 identificado pelo REA. Overview 56,704 s; abertura 0,194 s; consultas 35–75 ms. Por cada nome abaixo, uma cadeia da tabela de nomes e uma função reconhecida:

| Pesquisa | Endereço de função reconhecida | Referências observadas (nome + função) |
|---|---:|---:|
| SlyEosCopyLobbyRows | 0x1000a290 | 3 |
| SlyEosHostPublicNamed | 0x1000a9b0 | 3 |
| SlyEosLeaveLobby | 0x1000a150 | 4 |

SlyEosLeaveLobby possui uma referência à função proveniente de 0x10008b87, na região de código. As referências a nomes e entradas de exportações não determinam fluxo em execução. As três operações confirmam a separação da descoberta, criação de sala e saída como interfaces independentes. Para o substituto, implementar esses três resultados na rede nova com descoberta autorizada e testar a limpeza dos participantes em caso de saída. Não ligar às salas do mod original.

## Resultado real: SDL2.dll

SHA-256 `92021c15ca7adf8e76d3de270d1dd00270be2cd8a78a8c437e58f4333963b3da`. PE x86_64 identificado pelo REA. Overview 36,898 s; abertura 0,140 s. As consultas `SDL_Init` e `SDL_PollEvent` demoraram 88 ms e 42 ms, já com a sessão de análise aberta. Encontraram respetivamente 8 e 4 correspondências, e 6 e 3 referências observadas. Em particular, o REA encontrou tanto os nomes de SDL como as cadeias que encaminham as operações a SDL2_real; SDL_PollEvent também apareceu como função externa identificada pelo fornecedor. Estes resultados corroboram a inspeção anterior da tabela PE, que encontrou 845 nomes de exportação SDL encaminhados para SDL2_real. Não demonstram a ordem de inicialização interna. Na implementação nova, preferir os pontos de integração a nível de código do próprio SafeHouse 0.5.469, sem substituir a SDL instalada.

## Fecho

As quatro operações de inventário nativo e as 14 pesquisas de relações selecionadas concluíram sem erros. A sessão MCP fechou cada alvo e terminou com código de saída 0. Não há evidência nesta análise de que os quatro módulos tenham sido carregados como código do jogo. Os resultados são referências estáticas a operações de alto nível, não equivalência 1:1, compatibilidade com as salas do mod original nem demonstração de que todos os comportamentos foram implementados.

**Instalação local:** a cópia portátil atualmente está no diretório `%LOCALAPPDATA%\Temp\sly2-rea-7.2.0-portable`. Não foi adicionada ao PATH permanente nem ao MCP global; se o Windows limpar a pasta temporária, será necessário reinstalar para repetir os testes. Para testar o ambiente via PowerShell numa sessão própria:

```powershell
$reaRoot = Join-Path $env:LOCALAPPDATA 'Temp\sly2-rea-7.2.0-portable'
$env:GHIDRA_INSTALL_DIR = Join-Path $reaRoot 'ghidra\ghidra_12.2_PUBLIC'
$env:JAVA_HOME = Join-Path $reaRoot 'jdk\jdk-25.0.5.1+2'
$rea = Join-Path $reaRoot 'rea-cli\node_modules\rea-agents\scripts\rea.mjs'
& "$env:ProgramFiles\nodejs\node.exe" $rea --version
& "$env:ProgramFiles\nodejs\node.exe" $rea doctor --provider ghidra --json
```

Estas instruções reproduzem o diagnóstico de configuração; os valores observados acima resultaram da sessão MCP local. Não executar o instalador do mod para repetir a análise.
