cmake_minimum_required(VERSION 3.22)

project(ForjaDAW VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---------------------------------------------------------------------------
# Base: Tracktion Engine (que traz o JUCE como submódulo dele).
#
# O código do Tracktion/JUCE NÃO é copiado para este repositório: ele é
# baixado na configuração do build, em versão fixada, direto da origem.
# Licenças: Tracktion Engine e JUCE são dual GPLv3/comercial. Como a Forja
# DAW é aberta (decisão do Pablo em 01/01/2027), seguimos pela via GPLv3;
# ver docs/BASE-TRACKTION.md antes de distribuir qualquer binário.
# ---------------------------------------------------------------------------
include(FetchContent)

FetchContent_Declare(tracktion_engine
    GIT_REPOSITORY https://github.com/Tracktion/tracktion_engine.git
    GIT_TAG v3.2.0
    GIT_SUBMODULES ""
    GIT_SHALLOW TRUE)

# O JUCE entra separado, por HTTPS, no commit exato que o Tracktion v3.2.0
# fixa como submódulo dele (o submódulo original usa SSH, que quebra o build
# de quem não tem chave no GitHub).
FetchContent_Declare(juce
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 19edd538429c93d277bf95b55aaa7e3eb545f951)

# Só os módulos entram no build — exemplos e testes do Tracktion ficam fora.
FetchContent_GetProperties(tracktion_engine)
if (NOT tracktion_engine_POPULATED)
    FetchContent_Populate(tracktion_engine)
endif()
FetchContent_GetProperties(juce)
if (NOT juce_POPULATED)
    FetchContent_Populate(juce)
endif()
add_subdirectory(${juce_SOURCE_DIR} ${CMAKE_BINARY_DIR}/juce)
# Plugins Airwindows internos (MIT, Chris Johnson): saturação Drive e
# cortes HP/LP da tira/EQ. Precisa valer para a biblioteca do motor e
# para o app, por isso a definição é global antes dos módulos.
add_compile_definitions(TRACKTION_AIR_WINDOWS=1)
# Os fontes Airwindows usam M_PI; no MSVC isso só aparece com
# _USE_MATH_DEFINES antes do <cmath>. Global para cobrir a biblioteca
# do motor, onde esses fontes compilam.
if (MSVC)
    add_compile_definitions(_USE_MATH_DEFINES)
endif()
add_subdirectory(${tracktion_engine_SOURCE_DIR}/modules
                 ${CMAKE_BINARY_DIR}/tracktion_modules)

# ---------------------------------------------------------------------------
# Prova de fogo, passo 0: console que liga o motor, cria uma edição com
# trilhas e imprime o estado. Sem interface ainda — é para validar a base
# (compila, liga, modelo de edição responde) antes de construir em cima.
# ---------------------------------------------------------------------------
juce_add_console_app(ForjaProva
    PRODUCT_NAME "ForjaProva")

juce_generate_juce_header(ForjaProva)

target_sources(ForjaProva PRIVATE
    src/Main.cpp)

target_compile_definitions(ForjaProva PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(ForjaProva PRIVATE
    tracktion::tracktion_core
    tracktion::tracktion_engine
    tracktion::tracktion_graph
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)

# ---------------------------------------------------------------------------
# Forja DAW — primeira versão funcional: janela, tela inicial, transporte,
# seções e mixer estilo mesa antiga sobre o motor Tracktion.
# ---------------------------------------------------------------------------
juce_add_gui_app(ForjaDAW
    PRODUCT_NAME "Forja DAW")

juce_generate_juce_header(ForjaDAW)

target_sources(ForjaDAW PRIVATE
    src/ForjaDAW.cpp)

target_compile_definitions(ForjaDAW PRIVATE
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_DISPLAY_SPLASH_SCREEN=0)

target_link_libraries(ForjaDAW PRIVATE
    tracktion::tracktion_core
    tracktion::tracktion_engine
    tracktion::tracktion_graph
    juce::juce_audio_utils
    juce::juce_recommended_config_flags
    juce::juce_recommended_warning_flags)
