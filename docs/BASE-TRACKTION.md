# Base da Forja DAW — Tracktion Engine + JUCE

Decisão de Pablo em 01/01/2027: puxar para o Forja-Daw o que precisar do
Tracktion para começarmos, com base forte primeiro.

## Como entra

- **Tracktion Engine v3.2.0** e o **JUCE** no commit exato que essa versão
  fixa como submódulo (`19edd538429c93d277bf95b55aaa7e3eb545f951`) são
  baixados na configuração do build (CMake FetchContent), direto das origens
  oficiais, em versão fixada e reproduzível.
- Nenhum código do Tracktion/JUCE é copiado para este repositório. Só os
  módulos (`tracktion_core`, `tracktion_engine`, `tracktion_graph`) entram
  no build; exemplos e testes deles ficam fora.
- O JUCE entra separado por HTTPS porque o submódulo original do Tracktion
  usa SSH, que quebra o build de quem não tem chave no GitHub.

## Licenças — ler antes de distribuir

- Tracktion Engine: dual **GPLv3 ou comercial**.
- JUCE: dual **GPLv3 ou comercial**, licença separada da do Tracktion.
- A Forja DAW é **aberta, leve e funcional** (Pablo, 01/01/2027), então
  seguimos pela via GPLv3: código aberto, créditos mantidos. Distribuir
  binário fechado exigiria as duas licenças comerciais.
- Bibliotecas de time-stretch (Elastique, Rubber Band, SoundTouch) têm
  licenças próprias; verificar uma a uma antes de distribuir.

## Seguro arquitetural

O pacote da música é nosso e aberto (manifesto, seções, marcadores do
Holyrics, estados da Forja). O Tracktion lê esse pacote para tocar. Se a
prova de fogo reprovar o motor, troca-se o motor e projeto, plugins e
interface sobrevivem.

## Prova de fogo (antes de fechar a base)

1. Multitrack com várias pistas sincronizadas no Android.
2. Pulo/repetição de seção sem engasgar, no compasso certo.
3. Um plugin Forja rodando como módulo interno.
4. Timbre ao vivo por MIDI com latência baixa.
5. Marcador disparando comando ao Holyrics pela rede local.
6. Mesmo projeto abrindo no desktop.
7. Desktop hospedando VST3 externo.
8. Salvar/carregar projeto sem perder estado.
9. Medir peso: tamanho do APK, CPU e bateria durante um culto inteiro.

Passo 0 já no repo: `ForjaProva`, console que liga o motor, cria uma edição
com 8 trilhas e imprime o estado.
