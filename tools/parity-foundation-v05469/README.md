# Contrato de integração entre módulos v0.5.469

`test_contract.cpp` usa o SessionBus Core real em memória e as interfaces públicas do root observado, lifecycle, menu e shared-world. Inclui os headers dos modos/editor para corresponder ao contrato comum. **47 verificações estritas GCC C++20 passaram**, sem sockets ou execução do jogo: admissão, contexto e capabilities comuns, pausa local não bloqueia o host, pose real recebida por sample exato/self filter, pedido de recolha negado sem prova nativa, reload mesmo mapa invalida dados antigos e exige serial de cena local novo. É um teste de contrato, não implementação nativa de mundo/missão.

Reprodução (Windows, a partir da raiz do projeto; usar compilador MinGW C++20 e novo ficheiro de saída temporário):
```powershell
& $Cxx -std=c++20 -Wall -Wextra -Werror -O1 -I include tools/parity-foundation-v05469/test_contract.cpp -o $TempExe
& $TempExe
```

Não contém ficheiros de jogo, contas ou dados de saves. Não modifica R9 Sync.