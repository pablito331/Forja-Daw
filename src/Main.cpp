// Forja DAW — prova de fogo da base, passo 0.
//
// Liga o Tracktion Engine, cria uma edição vazia com trilhas de áudio e
// imprime o estado. Não toca som nem abre janela: é só para validar que a
// base compila, liga e o modelo de edição responde, antes de construir a
// interface e o disparo de multitracks em cima dela.
//
// Código nosso, escrito para este projeto. O motor (Tracktion Engine/JUCE)
// é baixado na configuração do build; ver docs/BASE-TRACKTION.md.

#include <tracktion_engine/tracktion_engine.h>

#include <iostream>

namespace te = tracktion::engine;

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInitialiser;

    te::Engine engine { "Forja DAW" };

    auto editFile = juce::File::getSpecialLocation (juce::File::tempDirectory)
                        .getChildFile ("forja-prova.tracktionedit");
    auto edit = te::createEmptyEdit (engine, editFile);

    if (edit == nullptr)
    {
        std::cerr << "FALHOU: nao criou a edicao\n";
        return 1;
    }

    edit->ensureNumberOfAudioTracks (8);

    const auto tracks = te::getAudioTracks (*edit);
    std::cout << "Forja DAW - prova da base\n";
    std::cout << "Motor: Tracktion Engine ligado\n";
    std::cout << "Trilhas de audio criadas: " << tracks.size() << "\n";

    for (auto* track : tracks)
        std::cout << "  - " << track->getName() << "\n";

    std::cout << "OK: base respondeu. Proximo passo e a prova de fogo "
                 "completa (multitrack, secoes, Forja interna, MIDI, "
                 "Holyrics, Android).\n";
    return 0;
}
