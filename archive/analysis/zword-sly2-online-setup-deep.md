# Sly2-Online-Setup.exe: análise estática independente (Zword)

**Conclusão:** o EXE que o utilizador apontou é de facto relevante para a instalação, mas não é o executável que implementa a simulação co-op. É um instalador gráfico criado para empacotar e colocar uma compilação modificada de SafeHouse e os módulos do co-op numa pasta existente. Os mecanismos de jogador remoto, física/mission state, rendering e transporte continuam nos executáveis/DLLs do payload. A análise estática confirma o comportamento de instalação sem o executar.

## Identificação e fronteiras do ficheiro

- Nome: Sly2-Online-Setup.exe. Descrição de recurso: Sly 2 Online Co-op Setup, produto Sly 2 Online Co-op; versão do instalador 1.0.0 (não confundir com versão SafeHouse nem do mod).
- SHA-256: 41a1e42140979745b5fa8cde6191ac608f9352ba2abacc80be7c5fd72e853a2e. 264 621 209 bytes.
- PE nativo x64, GUI Windows, base 0x140000000, entry 0x1400013e0, 11 secções, tamanho de imagem 909 312 bytes. .text 248 208 bytes. Sem CLR/.NET, sem PDB/RSDS, sem tabela Authenticode. Manifesto Common Controls 6, DPI PerMonitorV2, asInvoker (não exige elevação no manifesto). Checksum PE não corresponde após inclusão do overlay; isso sozinho não prova adulteração ou segurança.
- Zword inspect confirmou overlay a 879 616, 263 741 593 bytes (99,67% do ficheiro), SHA-256 edd3ee8d1435a73f314f1af283a4454d5caff54210dc23ad61a84d227f75297b. O início do overlay é assinatura ZIP; os últimos 16 bytes são metadados finais próprios, cujo offset de 64 bits coincide precisamente com o início do ZIP e cujo marcador identifica o bootstrap.
- Metadados do diretório central validados sem extrair: base 879 616, EOCD a 264 621 171, diretório central de 55 553 bytes, fim do ZIP 264 621 193, trailer de 16 bytes. 530 entradas; todas método 8 (Deflate), nenhuma bit de encriptação marcado; total descomprimido declarado 456 961 194 bytes. Esta listagem não confirma integridade de cada conteúdo. Strings de miniz/CRC/decompressão no bootstrap e licença miniz no payload são compatíveis com o mecanismo de extração.
- Importado em Zword localmente por digest exato, não executado. Não foi extraído novo conteúdo do payload, nem analisado material gráfico/áudio, chaves, credenciais, protocolos de serviço ou conectado a qualquer servidor.

## Layout declarado do payload

Uma única raiz de arquivo SafeHouse-Sly2-Coop-Mods-v3. 500 entradas bin/, 26 licenses/, uma entrada de instrução DJ Music e três documentos na raiz. Há uma compilação Sly2-Release.exe separada do instalador, de 62 390 272 bytes descomprimidos. O EXE analisado não contém necessariamente o código de jogo nas suas funções PE: o binário do jogo está **comprimido no ZIP**.

| Bloco | Metadados confirmados do diretório central |
|---|---|
| Jogo | bin/Sly2-Release.exe |
| Integração | bin/SDL2.dll, SDL2_real.dll, SDL2_v049.dll e SDL2_v050.dll; sly2coop.dll; sly2coop_v049.dll; sly2link.dll; sete DLLs numeradas sob sly2coop_links/l1…l7 |
| Transporte | slyeos_transport.dll e EOSSDK-Win64-Shipping.dll |
| Dependências de runtime | FFmpeg avcodec-63, avdevice-63, avfilter-12, avformat-63, avutil-61, swresample-7, swscale-10; libc++, libunwind, libwinpthread-1; phonon e xaudio2 |
| Extras | qjs.exe, slytvflash.dll, yt-dlp.exe, catálogos e conteúdo extra; não são necessários para provar o núcleo de movimento |
| Config/documentação | sly2coop.ini (56 bytes declarados), sly2coop_version.txt (5 bytes), sly2coop_update.txt (53 bytes), README/release notes e notices/licenças |

O facto de existirem variantes 0.49/0.50 **não prova a compatibilidade** com o SafeHouse 0.5.469 instalado. A versão de cada DLL/executável e respetivas dependências precisam de validação à parte. Os próprios ficheiros do jogo, dependências e conteúdo original não devem ser incluídos automaticamente no GitHub.

## Fluxo e evidência Zword

Foram consultadas a tabela de imports (157 registos em 7 bibliotecas), strings e xrefs de funções específicas e quatro decompilações delimitadas. As quatro representações recuperadas têm texto completo dentro do limite solicitado (238, 94, 395 e 1131 linhas), mas o estado de análise e índice de referências permanece parcial. As descrições abaixo distinguem referências verificadas e interpretação, não reproduzem pseudocódigo.

| Zona / endereço virtual | Evidência | Interpretação |
|---|---|---|
| 0x140001960 | Duas chamadas reconhecidas GetFileAttributesW na decompilação e referência a bin/Sly2-Release.exe; referência adicional a Sly2-Release.exe sem bin no site 0x140001cb0 | Resolução/validação da pasta do SafeHouse existente; não demonstra verificação exata de versão nem instalação de um disco. |
| 0x140001f10 | Chamada à função anterior, GetWindowTextW 0x140001f51, CreateFileW 0x14000205b, CloseHandle 0x14000208d; referências a erros de pasta inválida e Sly/SafeHouse aberto | Ação da interface ao iniciar instalação. Verificação manual do código de chamada confirma GENERIC_READ \| GENERIC_WRITE e share mode zero na abertura de preflight. É um teste de acesso exclusivo ao ficheiro, não evidência de enumerar ou terminar processos. O utilizador recebe instrução para fechar o jogo. |
| 0x1400022f0 | Referência a LOCALAPPDATA 0x1400027d7 e GetEnvironmentVariableW 0x1400027de; referência a sufixo Programs/SafeHouse 0x140002807; CoCreateInstance 0x1400024b2; GetModuleFileNameW 0x14000315a, UI GDI e MessageBoxW | Interface nativa, sugere pasta de instalação em perfil local e mecanismo de browse/COM. Não é uma UI de gameplay. |
| 0x1400034d0 | GetModuleFileNameW 0x14000351e, fread em 0x140003615/0x1400036d7/0x140004286, fclose, referências a payload em falta e ZIP inválido | Worker lê o próprio executável e valida/abre o ZIP anexado. A listagem do ZIP e o trailer confirmam de forma independente a embalagem. |
| 0x1400034d0 | Referência ao nome bin/Sly2-Release.exe.original-before-coop no site 0x1400037f3 e CopyFileW 0x14000471e | Caminho de backup da instalação existente. Verificação dos argumentos de máquina confirma bFailIfExists=1 na chamada CopyFileW (não substituir backup existente). Relação do nome e da chamada no worker é evidência forte do backup antes da substituição; não se afirma rollback transacional completo. |
| 0x1400034d0 | CreateFileW 0x140003d8c com acesso GENERIC_WRITE exclusivo, WriteFile 0x140003dcd, CloseHandle, GetFileAttributesW, DeleteFileW 0x14000466b; árvore ZIP inclui jogo/DLLs | Worker escreve ficheiros na instalação. O conjunto de jogo e dependências fornecidos indica substituição/adição de binários, não que o instalador reconstrua dinamicamente as funções internas do co-op. O destino preciso de cada operação/falha e condição de rollback não foram provados. |
| 0x1400034d0 | Referência a bin/sly2coop_name.txt em 0x140004131; string bin/sly2coop.ini em .rdata e ficheiro ini no arquivo | Configuração específica do co-op é parte do layout. Não se exportam valores; o índice não estabeleceu todas as referências/semântica de preservação do ini. |
| 0x1400022f0 | Diagnóstico de instalação concluída 0x14000303b, referência a README 0x140003054, ShellExecuteW 0x140003127, PostQuitMessage 0x140002722 | Interface de conclusão e oferta de abrir README; após isso o utilizador lança SafeHouse normalmente e usa o menu de co-op. Não é o processo do jogo. |
| 0x1400134c0 | Referência a erro CRC-32 0x140013620 | Evidência de código de verificação de arquivo; não prova validação criptográfica ou assinatura de todo o pacote. |

Imports estáticos: COMCTL32, GDI32, KERNEL32, msvcrt, ole32, SHELL32, USER32. Não há imports estáticos EOS/WS2_32/WinHTTP/SDL2 na tabela do **instalador**. Existem LoadLibraryW/GetProcAddress (resolução dinâmica), por isso a ausência de imports não é uma prova absoluta de ausência de qualquer função dinâmica. O pacote traz EOS e integração SDL em binários separados. Não houve execução para confirmar chamadas.

## O que interessa para o nosso co-op e GitHub

O bootstrap atual é sobretudo instalador: resolve pasta, impede conflito com jogo que está aberto, lê ZIP, coloca executável/dependências, conserva uma cópia anterior e orienta o utilizador. Não explica sozinho o bug visual de Sly duplicado ou sincronização incorreta. Para isso, a evidência principal permanece nos binários analisados por outros agentes e no nosso código nativo/SessionBus, com teste real de anfitrião e convidado.

Uma distribuição original nossa deve ter um instalador/launcher próprio menor e auditável, com:

1. Verificação explícita da versão SafeHouse e do caminho dos ficheiros reais; rejeitar versão desconhecida.
2. Não executar, terminar ou substituir o jogo que estiver a correr. Trabalhar primeiro numa pasta/distribuição separada e perfil próprio; confirmar estado antes de instalar.
3. Manifesto de ficheiros **do nosso build**, hashes e dependências oficiais compatíveis; nunca reutilizar os binários/ZIP/assets/SDK/config do pacote analisado. Só o utilizador fornece a sua cópia legítima do jogo; não publicar jogo/ficheiros de conteúdo.
4. Backup e rollback verificável, sem alteração da instalação/perfis originais por omissão; opção de teste separado e instruções para remover apenas os nossos ficheiros.
5. Guia de lançamento claro com host/guest, versão/capacidades e estado do lobby. Instalação concluída não significa multiplayer funcional; teste de jogo nativo continua um gate distinto.

## Limites

Zword encontrou funções declaradas pela runtime table e referências de strings concretas, mas a tabela de funções/referências é parcial e no índice de strings o limite de um milhão de linhas restringiu a parte do overlay scan. Nenhuma afirmação de reverse engineering total de 264 MB, comportamento dinâmico, descarregamento conhecido, compatibilidade completa ou recuperação do código-fonte original. Esta entrega é uma descrição independente da estrutura e do comportamento verificável do instalador; nenhum instalador, DLL ou conteúdo do jogo foi executado, redistribuído ou alterado.
