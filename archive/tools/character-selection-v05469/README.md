# Seleção de personagens — SafeHouse 0.5.469

Módulo C++ original para validar e encaminhar escolhas locais para **as APIs nativas** da versão exata `41f2b459de3a3154715b363acc5fa35119e57ddb`. Não substitui o controlador cooperativo R8 e não reinterpreta identificadores recebidos da rede.

## Catálogo

A edição europeia PS2 v2.01 tem três heróis (Sly, Bentley e Murray). O menu de debug **Extras** do código da versão 0.5.469 define ainda três versões de Carmelita, um fato de Sly, 27 entradas de guardas por episódios e quatro bosses. Algumas entradas são a mesma personagem ou modelo em capítulos diferentes. O catálogo não contém Neyla nem Clock-La. Nem todas as personagens têm todas as ações (p. ex., o porco polícia e a cria de urso não têm ataques próprios). Não se promete que estas 38 opções sejam 38 modelos únicos ou jogáveis em todas as missões.

IDs lógicos decimais estáveis, definidos localmente. **Não são OIDs nem códigos do executável de outra mod.**

| IDs | Escolhas |
|---|---|
| 1–3 | Sly, Bentley, Murray |
| 4–6 | Carmelita do prólogo, da neve e do tango |
| 7 | Sly de tango |
| 256 | Porco polícia, prólogo |
| 257–259 | Rato, rato com espingarda, guarda de lanterna, episódio 1 |
| 260–262 | Macaco, guarda de lanterna, cobra, episódio 2 |
| 263–265 | As três variantes equivalentes, episódio 3 |
| 266–268 | Aranha, guarda de maça, guarda de lanterna, episódio 4 |
| 269–272 | Aranha, guarda de maça, guarda de lanterna, verme, episódio 5 |
| 273–276 | Lenhador, urso, cria de urso, guarda de lanterna, episódio 6 |
| 277–279 | Lenhador, urso, guarda de lanterna, episódio 7 |
| 280–282 | Guarda de martelo, guarda voador, guarda de lanterna, episódio 8 |
| 283–286 | Dimitri, Rajan, The Contessa, Jean Bison |

A entrada de herói só estará disponível quando o objeto canónico desse herói existir no mundo carregado. Os extras exigem catálogo local compatível, mundo do modelo instalado e objeto 3D presente. O motor trata as variantes de Carmelita/guardas/bosses como um controlador/apresentação **singular sobre a personagem local**, com capacidades específicas do personagem. Por isso, nunca se usa a operação de seleção para controlar o herói de outro jogador ou para criar o avatar remoto.

## Estado desta implementação

- Compila e liga a unidade de integração contra os objetos e bibliotecas da versão exata. 120 verificações C++ passaram, percorrendo todo o domínio de IDs de 16 bits, incluindo ausência de efeitos de rede, IDs inválidos e mudança da geração do mundo.
- O adaptador está **limitado a pré-visualização local/offline**, numa instância nova e descartável do mundo 2 (Paris), modo de debug ativo e gravações bloqueadas. Não é ativado por omissão nem no jogo cooperativo em uso.
- O código não escreve scripts nem gravações, não altera os ficheiros oficiais do jogo e não aceita ordens de convidados ou um ID de modelo arbitrário. É conservador durante um carregamento, morte, cinematografia, trabalho ativo, troca de mapa ou quando existe uma escolha nativa anterior.
- Cores e acessórios cooperativos: o modelo de dados independente está no módulo de personalização. Ainda falta aplicar as cores a materiais reais por instância e carregar/animar os modelos remotos separados. Uma escolha lógica válida não constitui prova de renderização multiplayer ou de movimentos/colisão por classe.

## Teste de integração

`node stage.mjs SAFEHOUSE_SOURCE CMAKE_BUILD NEW_SCRATCH_SUBDIRECTORY` recompila o debugmenu.cpp apenas numa pasta temporária externa e liga o candidato privado. Requer a árvore preparada 0.5.469 com ponte de presença, os objetos CMake/Ninja e o utilitário de ligação deste projeto. Não usar os ficheiros gerados como parte de uma publicação.

`node verify-preview.mjs CANDIDATE_EXE SAFEHOUSE_BIN GAME_DATA NEW_SCRATCH_LOGDIR list 4` faz dois ensaios sequenciais headless: lista o catálogo nativo e tenta Carmelita. Recusa arrancar se houver um processo do jogo em execução. Cada ensaio tem perfil vazio, modo `--map-state save` (escrita bloqueada; não significa gravar) e diretório de trabalho novo. O resultado de `list` valida as 38 linhas do catálogo nativo; o de uma escolha individual só passa com confirmação do motor. Pode acrescentar outros IDs, p. ex. 2, 3, 5, 6, 7, 257, 283, para ensaios separados. Não utilizar enquanto estiver em curso uma partida normal ou outro ensaio.

Para quem usa só a versão oficial do jogo, as seleções locais já existem em Settings > Advanced > Debug mode, depois F10 no jogo > Extras > Characters > Carmelita; o debug menu também expõe os guardas e bosses. **Isto é independente do co-op e não prova personalização visível nos dois PCs.**

O nosso módulo experimental só usa a escolha quando `S2COOP_LOCAL_SELECTION=1`, `S2COOP_LOCAL_CHARACTER` é um dos IDs da tabela (ou `list`), `S2COOP_ROLE=off`, mundo stock EU201 Paris, perfil protegido, sem subsistemas de missão/recolhas ativados. O modo `SLY2N_PCOPT=debugkeys=1` é a opção de testes nativa, utilizada pelo verificador. A chamada normal é uma única seleção no início de um processo próprio, não uma mensagem de rede nem uma alteração de uma partida atual. O código de produção não contém um teleport de teste ou controlo simulado.

