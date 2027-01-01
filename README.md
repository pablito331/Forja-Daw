# Forja DAW

> **Estado atual: objetivo e estudo.** Este repositório marca o início do
> projeto. A Forja DAW ainda não existe como produto utilizável — o que está
> descrito aqui é a meta que estamos perseguindo, não uma lista de recursos
> já entregues.

## O objetivo

Construir uma DAW **aberta, leve e funcional**, pensada primeiro para o uso
ao vivo no culto: disparar multitracks com seções que pulam e repetem sem
engasgar, tocar timbres ao vivo, manter pads contínuos e automatizar a troca
das letras no Holyrics pela rede local.

A ideia nasce como evolução do Músicas e Pads e reaproveita o que já existe
no ecossistema Forja: ritmos, pads, drumkits e os plugins da
[Forja Suite](https://github.com/pablito331/forja-suite).

## Metas do projeto

- Multitracks com seções (intro, verso, refrão...) que repetem e pulam no
  compasso, sem parar a música.
- Timbres ao vivo por MIDI e pads contínuos entre uma música e outra.
- Integração com o Holyrics para automatizar as letras a partir dos
  marcadores da música, com pausa manual para o operador de projeção.
- Plugins da Forja Suite integrados como módulos internos da DAW.
- Multiplataforma: Android, Windows, macOS e Linux; iOS depois, na mesma base.
- Conversão do projeto do PC para um pacote compacto e leve no celular,
  sem arquivos gigantes.
- Interface própria, com a meta de aceitar temas no formato do Reaper.

## Duas frentes de trabalho

1. **Forja Suite** — melhorar a interface e as funcionalidades dos plugins.
2. **Forja DAW** — construir a DAW com os plugins integrados.

Um núcleo só: cada melhoria num plugin vale para a versão VST3 e para a
versão integrada na DAW.

## Como estamos trabalhando

Base forte primeiro. Antes de construir a DAW inteira sobre um motor,
vamos validar a base candidata (Tracktion Engine + JUCE) com uma prova
prática: multitrack sincronizado no Android, pulo de seção sem engasgar,
plugin Forja interno, timbre por MIDI com latência baixa e marcador
disparando o Holyrics.

O formato do pacote da música será nosso e aberto, para o projeto não
ficar preso a um motor específico.

## Licença

Projeto aberto. A licença final será definida junto com a base, respeitando
as licenças das bibliotecas utilizadas e mantendo os créditos de origem.
