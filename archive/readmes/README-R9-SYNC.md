# Sly 2 Co-op Mod — R9 Sync (Paris experimental)

Usar **Launch R9 Sync Host.cmd** primeiro, depois **Launch R9 Sync Guest.cmd**. São duas janelas nativas do Sly 2, com perfis de teste separados e o mesmo código de sala. Não usar os atalhos R8/R7 nesta sessão.

A versão nova corrige a diferença estrutural encontrada no R8: antes, a personagem real do convidado andava no jogo dele, mas o anfitrião desenhava uma aproximação separada. Agora o modelo remoto usa continuamente a posição real observada no jogo nativo do colega, com o ID da mesma ligação, geração, contexto e número de amostra verificados. Não desenha uma cópia do próprio jogador. O motor de gameplay continua separado e só permite correção proporcional limitada quando a geometria valida o trajeto; não faz saltos de posição grandes. Recolhas/combate não são permitidos por um pacote de posição visual. A separação inicial por posicionamento nativo continua apenas no perfil de teste quando necessária e com todo o percurso validado. Um convidado tardio já afastado do anfitrião mantém a sua posição real.

**Verificação real:** dois jogos OpenGL visíveis, relogio nativo normal, entrada do convidado 8,639 s mais tarde, 38,866 s de jogo em simultâneo, comandos nativos de teste diferentes e 2 850 / 2 160 frames. Movimento nativo de ambos (706 / 976 unidades), 1 069 / 1 076 posições remotas verificadas pela amostra exata da posição real do colega, sem diferenças de coordenadas/identidade; 102 / 96 verificações positivas do modelo e dos ossos nos dois pontos de vista. Correção canónica autorizada 438 vezes, sem saltos, e 1 069 observações aceites. Todas as 10 verificações do ensaio passaram. Não é uma confirmação de duas máquinas físicas, campanha completa, transições de todos os safehouses ou combate nativo completo.

Os dois perfis ignoram o comando quando a janela não está focada. O registo local `coop-sync.log` na pasta `local/nr-profiles/<host ou guest>` guarda apenas eventos/identidade/coordenadas de co-op e auditorias do modelo, **não** teclas, voz, texto do jogo, ou saves. Se houver outro problema no teste manual, manter esse ficheiro permite localizar a divergência real sem adivinhar.

Produto SafeHouse v0.5.469. Exige o jogo próprio já instalado/conversão PS2. O binário e os perfis originais, e as versões R8/R7/R4, não são alterados. Portas locais 42942–42945; sala padrão PARIS-R9SYNC. Ligação local de loopback; LAN privada só com opção explícita; Internet pública não suportada.

SHA256 do executável de teste: 3237D3738E8162E9EBC04DE832D86BF7B69722507F41A6A714A5BCF884B5173E.

Para testar sem abrir jogo: `Launch R9 Sync Host.cmd --dry-run` ou o equivalente Guest.

## Verificação adicional do arranque normal

Sessão real posterior nos atalhos normais, sem comandos automáticos no Guest: 710 / 712 posições do colega comparadas pelo identificador exato de amostra, 58 / 70 auditorias da colocação do modelo; zero divergências e zero IDs próprios desenhados. Os jogadores começaram separados por 456,68 / 456,63 unidades e todas as auditorias registadas mantiveram separação de pelo menos 157,19 / 146 unidades. O convidado tardio conservou a sua posição nativa, sem deslocação. O anfitrião encerrou normalmente; a janela convidada foi interrompida. Não houve correções canónicas nessa sessão; não é validação de combate/contactos sólidos, todas as portas/safehouses, campanha nem LAN física.