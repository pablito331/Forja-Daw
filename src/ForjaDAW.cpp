// Forja DAW — primeira versão funcional.
//
// Janela com tela inicial (tocar ao vivo / gravar / tocar multitracks),
// tela de trabalho com transporte, trilhas universais estilo Reaper (quem
// coloca é a pessoa: projeto novo começa vazio, cada trilha aceita áudio
// ou MIDI), seções e mixer estilo mesa
// antiga brasileira. Volume, pan, mute, solo, EQ e compressor ligados de
// verdade aos plugins internos do Tracktion; clipes de áudio carregados
// por seletor de arquivo e tocados pelo transporte do motor.
//
// Código nosso, escrito para este projeto. O motor (Tracktion Engine/JUCE)
// é baixado na configuração do build; ver docs/BASE-TRACKTION.md.

#include <tracktion_engine/tracktion_engine.h>

namespace te = tracktion::engine;

namespace
{
    // Paleta Forja.
    const juce::Colour ferro      { 0xff13161c };
    const juce::Colour ferroClaro { 0xff1d2129 };
    const juce::Colour linha      { 0xff303743 };
    const juce::Colour brasa      { 0xffff7a18 };
    const juce::Colour brasaClara { 0xffffb05a };
    const juce::Colour texto      { 0xffeceef1 };
    const juce::Colour apagado    { 0xff9aa3ae };
    const juce::Colour fita       { 0xfff3e9d2 };
    const juce::Colour azul       { 0xff2f6fb4 };
    const juce::Colour ambar      { 0xffd99a1f };
    const juce::Colour vermelho   { 0xffc62f1d };
    const juce::Colour cinza      { 0xff8a95a3 };

    juce::String u8 (const char* s) { return juce::String::fromUTF8 (s); }

    //======================================================================
    // Knob redondo colorido por função, arrasta na vertical para girar.
    class Knob : public juce::Component
    {
    public:
        Knob (juce::Colour corTampa, double minimo, double maximo, double inicial)
            : cor (corTampa), minV (minimo), maxV (maximo), valor (inicial) {}

        std::function<void (double)> aoMudar;
        double getValor() const { return valor; }
        void setValor (double v) { valor = juce::jlimit (minV, maxV, v); repaint(); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (2.0f);
            auto centro = r.getCentre();
            auto raio = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;

            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillEllipse (centro.x - raio, centro.y - raio + 2.0f, raio * 2, raio * 2);

            juce::ColourGradient grad (cor.brighter (0.55f),
                                       centro.x - raio * 0.4f, centro.y - raio * 0.5f,
                                       cor.darker (0.45f),
                                       centro.x + raio * 0.5f, centro.y + raio, false);
            g.setGradientFill (grad);
            g.fillEllipse (centro.x - raio, centro.y - raio, raio * 2, raio * 2);
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.drawEllipse (centro.x - raio, centro.y - raio, raio * 2, raio * 2, 1.5f);

            // Ponteiro branco: -135° a +135°.
            auto norm = (valor - minV) / (maxV - minV);
            auto ang = juce::degreesToRadians (-135.0 + norm * 270.0);
            juce::Point<float> ponta { centro.x + (float) std::sin (ang) * raio * 0.82f,
                                       centro.y - (float) std::cos (ang) * raio * 0.82f };
            g.setColour (juce::Colours::white);
            g.drawLine ({ centro, ponta }, 2.5f);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            yInicial = e.position.y;
            valorInicial = valor;
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            auto delta = (yInicial - e.position.y) / 120.0 * (maxV - minV);
            setValor (valorInicial + delta);
            if (aoMudar != nullptr)
                aoMudar (valor);
        }

    private:
        juce::Colour cor;
        double minV, maxV, valor;
        float yInicial = 0;
        double valorInicial = 0;
    };

    //======================================================================
    // Rótulo pequeno em caixa alta, como serigrafia de mesa.
    juce::Label* rotulo (const char* textoRotulo)
    {
        auto* l = new juce::Label ({}, u8 (textoRotulo));
        l->setFont (juce::FontOptions (8.5f, juce::Font::bold));
        l->setColour (juce::Label::textColourId, juce::Colour (0xffc8cfd8));
        l->setJustificationType (juce::Justification::centred);
        return l;
    }

    void desenharParafusos (juce::Graphics& g, juce::Rectangle<int> area)
    {
        for (auto canto : { area.getTopLeft(), area.getTopRight() })
        {
            auto cx = (float) canto.x + (canto.x == area.getX() ? 8.0f : -8.0f);
            auto cy = (float) area.getY() + 8.0f;
            juce::ColourGradient grad (juce::Colour (0xffe8edf2), cx - 2, cy - 2,
                                       juce::Colour (0xff6b7684), cx + 3, cy + 3, false);
            g.setGradientFill (grad);
            g.fillEllipse (cx - 3.5f, cy - 3.5f, 7.0f, 7.0f);
            g.setColour (juce::Colour (0xff39414d));
            g.drawLine (cx - 2.5f, cy + 1.5f, cx + 2.5f, cy - 1.5f, 1.0f);
        }
    }

    //======================================================================
    // Tira de canal da mesa: knobs por função, M/S, fader, medidor e fita.
    class TiraCanal : public juce::Component,
                      private juce::Timer
    {
    public:
        TiraCanal (te::AudioTrack& trilha, int numero)
            : track (trilha), num (numero)
        {
            ganho  = std::make_unique<Knob> (azul,  -24.0, 24.0, 0.0);
            corte  = std::make_unique<Knob> (ambar,    0.0,  1.0, 0.0);
            agudo  = std::make_unique<Knob> (azul,  -15.0, 15.0, 0.0);
            medio  = std::make_unique<Knob> (azul,  -15.0, 15.0, 0.0);
            grave  = std::make_unique<Knob> (azul,  -15.0, 15.0, 0.0);
            limiar = std::make_unique<Knob> (brasa,   0.01,  1.0, 1.0);
            razao  = std::make_unique<Knob> (brasa,    1.0, 20.0, 1.0);
            pan    = std::make_unique<Knob> (cinza,   -1.0,  1.0, 0.0);

            // EQ e compressor internos do Tracktion: reaproveita os que a
            // trilha já tiver (a mesa é remontada ao adicionar/remover
            // trilha e ao reabrir projeto; não pode duplicar).
            auto& edit = track.edit;
            for (auto* p : track.pluginList)
            {
                if (eq == nullptr)
                    eq = dynamic_cast<te::EqualiserPlugin*> (p);
                if (comp == nullptr)
                    comp = dynamic_cast<te::CompressorPlugin*> (p);
            }
            if (eq == nullptr)
                if (auto p = edit.getPluginCache().createNewPlugin (te::EqualiserPlugin::xmlTypeName, {}))
                {
                    track.pluginList.insertPlugin (*p, 0, nullptr);
                    eq = dynamic_cast<te::EqualiserPlugin*> (p.get());
                }
            if (comp == nullptr)
                if (auto p = edit.getPluginCache().createNewPlugin (te::CompressorPlugin::xmlTypeName, {}))
                {
                    track.pluginList.insertPlugin (*p, 1, nullptr);
                    comp = dynamic_cast<te::CompressorPlugin*> (p.get());
                }

            ganho->aoMudar = [this] (double v)
            {
                if (auto* vp = track.getVolumePlugin())
                    vp->setVolumeDb ((float) v + (float) (fader.getValue() - 0.75) * 40.0f);
            };
            agudo->aoMudar = [this] (double v) { if (eq != nullptr) eq->setHighGain ((float) v); };
            medio->aoMudar = [this] (double v) { if (eq != nullptr) { eq->setMidGain1 ((float) v); eq->setMidGain2 ((float) v); } };
            grave->aoMudar = [this] (double v) { if (eq != nullptr) eq->setLowGain ((float) v); };
            corte->aoMudar = [this] (double v) { if (eq != nullptr) eq->setLowFreq (20.0f + (float) v * 380.0f); };
            limiar->aoMudar = [this] (double v) { if (comp != nullptr) comp->setThreshold ((float) v); };
            razao->aoMudar  = [this] (double v) { if (comp != nullptr) comp->setRatio ((float) v); };
            pan->aoMudar = [this] (double v)
            {
                if (auto* vp = track.getVolumePlugin())
                    vp->setPan ((float) v);
            };

            for (auto* k : { ganho.get(), corte.get(), agudo.get(), medio.get(),
                             grave.get(), limiar.get(), razao.get(), pan.get() })
                addAndMakeVisible (*k);

            for (auto* r : { "GANHO", "CORTE GRAVE", "AGUDO", "MÉDIO", "GRAVE",
                             "COMP LIMIAR", "COMP RAZÃO", "PAN" })
            {
                rotulos.add (rotulo (r));
                addAndMakeVisible (rotulos.getLast());
            }

            mute.setButtonText ("M");
            solo.setButtonText ("S");
            mute.setClickingTogglesState (true);
            solo.setClickingTogglesState (true);
            mute.onClick = [this] { track.setMute (mute.getToggleState()); };
            solo.onClick = [this] { track.setSolo (solo.getToggleState()); };
            addAndMakeVisible (mute);
            addAndMakeVisible (solo);

            fader.setSliderStyle (juce::Slider::LinearVertical);
            fader.setRange (0.0, 1.0, 0.001);
            fader.setValue (0.75, juce::dontSendNotification);
            fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            fader.onValueChange = [this]
            {
                if (auto* vp = track.getVolumePlugin())
                    vp->setVolumeDb ((float) ganho->getValor()
                                     + (float) (fader.getValue() - 0.75) * 40.0f);
            };
            addAndMakeVisible (fader);

            carregar.setButtonText (u8 ("Áudio/MIDI…"));
            carregar.onClick = [this] { escolherArquivo(); };
            addAndMakeVisible (carregar);

            remover.setButtonText (u8 ("Remover trilha"));
            remover.onClick = [this] { if (aoRemover != nullptr) aoRemover(); };
            addAndMakeVisible (remover);

            startTimerHz (12);
        }

        std::function<void (const juce::String&)> aoCarregarClipe;
        std::function<void()> aoRemover;
        te::AudioTrack& getTrilha() { return track; }
        void setTocando (bool t) { tocando = t; }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds();
            juce::ColourGradient grad (ferroClaro, 0, 0, ferro, 0, (float) area.getHeight(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (area.toFloat(), 8.0f);
            g.setColour (linha);
            g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 8.0f, 1.0f);
            desenharParafusos (g, area);

            g.setColour (brasaClara);
            g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
            g.drawText ("CANAL " + juce::String (num), area.removeFromTop (22),
                        juce::Justification::centred);

            // Medidor simples ao lado do fader (visual nesta versão).
            auto medidor = medidorArea;
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (medidor.toFloat(), 3.0f);
            auto nivel = tocando && ! track.isMuted (false)
                             ? (float) fader.getValue() * (0.55f + 0.35f * std::abs (std::sin (fase)))
                             : 0.0f;
            auto altura = (int) (medidor.getHeight() * nivel);
            juce::ColourGradient mg (juce::Colour (0xffdb6d60), 0, (float) medidor.getY(),
                                     juce::Colour (0xff76b58b), 0, (float) medidor.getBottom(), false);
            mg.addColour (0.25, brasaClara);
            g.setGradientFill (mg);
            g.fillRect (medidor.withTop (medidor.getBottom() - altura));

            // Fita adesiva creme com o nome, levemente torta.
            auto fitaArea = getLocalBounds().removeFromBottom (26).reduced (5, 3);
            g.saveState();
            g.addTransform (juce::AffineTransform::rotation (-0.028f,
                            (float) fitaArea.getCentreX(), (float) fitaArea.getCentreY()));
            g.setColour (fita);
            g.fillRoundedRectangle (fitaArea.toFloat(), 2.0f);
            g.setColour (juce::Colour (0xff3a3226));
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText (track.getName(), fitaArea, juce::Justification::centred);
            g.restoreState();
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (6);
            area.removeFromTop (20);                 // número do canal
            Knob* knobs[] = { ganho.get(), corte.get(), agudo.get(), medio.get(),
                              grave.get(), limiar.get(), razao.get(), pan.get() };
            for (int i = 0; i < 8; ++i)
            {
                auto faixa = area.removeFromTop (46);
                knobs[i]->setBounds (faixa.removeFromTop (32).withSizeKeepingCentre (32, 32));
                rotulos[i]->setBounds (faixa);
            }
            auto ms = area.removeFromTop (24);
            mute.setBounds (ms.removeFromLeft (ms.getWidth() / 2).reduced (2));
            solo.setBounds (ms.reduced (2));
            carregar.setBounds (area.removeFromTop (24).reduced (2));
            remover.setBounds (area.removeFromTop (24).reduced (2));
            area.removeFromBottom (26);              // fita
            medidorArea = area.removeFromRight (8).reduced (0, 4);
            fader.setBounds (area);
        }

    private:
        void timerCallback() override { fase += 0.35f; repaint (medidorArea); }

        // Trilha universal estilo Reaper: aceita áudio ou MIDI.
        void escolherArquivo()
        {
            seletor = std::make_unique<juce::FileChooser> (
                u8 ("Escolher áudio ou MIDI para ") + track.getName(),
                juce::File{}, "*.wav;*.mp3;*.flac;*.ogg;*.aif;*.aiff;*.mid;*.midi");
            seletor->launchAsync (juce::FileBrowserComponent::openMode
                                      | juce::FileBrowserComponent::canSelectFiles,
                [this] (const juce::FileChooser& fc)
                {
                    auto arquivo = fc.getResult();
                    if (! arquivo.existsAsFile())
                        return;
                    if (arquivo.hasFileExtension ("mid;midi"))
                        carregarMidi (arquivo);
                    else
                        carregarAudio (arquivo);
                });
        }

        void carregarAudio (const juce::File& arquivo)
        {
            juce::AudioFormatManager formatos;
            formatos.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> leitor (
                formatos.createReaderFor (arquivo));
            if (leitor == nullptr)
                return;

            auto duracao = (double) leitor->lengthInSamples / leitor->sampleRate;
            te::ClipPosition pos;
            pos.time = tracktion::TimeRange (tracktion::TimePosition::fromSeconds (0.0),
                                     tracktion::TimePosition::fromSeconds (duracao));
            if (auto clipe = track.insertWaveClip (
                    arquivo.getFileNameWithoutExtension(), arquivo, pos, true))
                anunciar (arquivo);
        }

        void carregarMidi (const juce::File& arquivo)
        {
            juce::FileInputStream entrada (arquivo);
            juce::MidiFile midi;
            if (! entrada.openedOk() || ! midi.readFrom (entrada))
                return;

            // Junta as trilhas do arquivo numa sequência só, em beats.
            auto ticksPorBeat = (double) midi.getTimeFormat();
            if (ticksPorBeat <= 0)
                ticksPorBeat = 480.0;

            struct Nota { int pitch; double inicio; double fim; int velocidade; };
            std::vector<Nota> notas;
            double ultimoBeat = 0.0;
            for (int t = 0; t < midi.getNumTracks(); ++t)
            {
                const auto* seq = midi.getTrack (t);
                if (seq == nullptr)
                    continue;
                for (int i = 0; i < seq->getNumEvents(); ++i)
                {
                    auto* ev = seq->getEventPointer (i);
                    auto& msg = ev->message;
                    if (! msg.isNoteOn())
                        continue;
                    auto inicio = msg.getTimeStamp() / ticksPorBeat;
                    auto fim = inicio + 1.0;
                    if (ev->noteOffObject != nullptr)
                        fim = ev->noteOffObject->message.getTimeStamp() / ticksPorBeat;
                    if (fim <= inicio)
                        fim = inicio + 0.25;
                    notas.push_back ({ msg.getNoteNumber(), inicio, fim,
                                       (int) (msg.getFloatVelocity() * 127.0f) });
                    ultimoBeat = juce::jmax (ultimoBeat, fim);
                }
            }
            if (notas.empty())
                return;

            auto& edit = track.edit;
            auto fimTempo = edit.tempoSequence.toTime (
                tracktion::BeatPosition::fromBeats (juce::jmax (4.0, ultimoBeat)));
            auto clipe = track.insertNewClip (
                te::TrackItem::Type::midi, arquivo.getFileNameWithoutExtension(),
                tracktion::TimeRange (tracktion::TimePosition::fromSeconds (0.0), fimTempo),
                nullptr);
            auto* midiClipe = dynamic_cast<te::MidiClip*> (clipe);
            if (midiClipe == nullptr)
                return;

            for (auto& n : notas)
                midiClipe->getSequence().addNote (
                    n.pitch,
                    tracktion::BeatPosition::fromBeats (n.inicio),
                    tracktion::BeatDuration::fromBeats (n.fim - n.inicio),
                    juce::jlimit (1, 127, n.velocidade), 0, nullptr);

            // Sem instrumento o MIDI fica mudo: entra um sintetizador
            // interno simples se a trilha ainda não tiver um.
            bool temInstrumento = false;
            for (auto* p : track.pluginList)
                if (p->isSynth())
                    temInstrumento = true;
            if (! temInstrumento)
                if (auto p = edit.getPluginCache().createNewPlugin (
                        te::FourOscPlugin::xmlTypeName, {}))
                    track.pluginList.insertPlugin (*p, 0, nullptr);

            anunciar (arquivo);
        }

        void anunciar (const juce::File& arquivo)
        {
            track.setName (arquivo.getFileNameWithoutExtension().substring (0, 14));
            repaint();
            if (aoCarregarClipe != nullptr)
                aoCarregarClipe (arquivo.getFileName());
        }

        te::AudioTrack& track;
        int num;
        te::EqualiserPlugin* eq = nullptr;
        te::CompressorPlugin* comp = nullptr;
        std::unique_ptr<Knob> ganho, corte, agudo, medio, grave, limiar, razao, pan;
        juce::OwnedArray<juce::Label> rotulos;
        juce::TextButton mute, solo, carregar, remover;
        juce::Slider fader;
        juce::Rectangle<int> medidorArea;
        std::unique_ptr<juce::FileChooser> seletor;
        bool tocando = false;
        float fase = 0;
    };

    //======================================================================
    // Master dourado à direita da mesa.
    class TiraMaster : public juce::Component
    {
    public:
        explicit TiraMaster (te::Edit& edicao) : edit (edicao)
        {
            ganho = std::make_unique<Knob> (brasa, -24.0, 12.0, 0.0);
            pan   = std::make_unique<Knob> (cinza, -1.0, 1.0, 0.0);
            ganho->aoMudar = [this] (double v)
            {
                if (auto mp = edit.getMasterVolumePlugin())
                    mp->setVolumeDb ((float) v + (float) (fader.getValue() - 0.75) * 40.0f);
            };
            pan->aoMudar = [this] (double v)
            {
                if (auto mp = edit.getMasterVolumePlugin())
                    mp->setPan ((float) v);
            };
            addAndMakeVisible (*ganho);
            addAndMakeVisible (*pan);
            for (auto* r : { "GANHO", "PAN" })
            {
                rotulos.add (rotulo (r));
                addAndMakeVisible (rotulos.getLast());
            }
            fader.setSliderStyle (juce::Slider::LinearVertical);
            fader.setRange (0.0, 1.0, 0.001);
            fader.setValue (0.75, juce::dontSendNotification);
            fader.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            fader.onValueChange = [this]
            {
                if (auto mp = edit.getMasterVolumePlugin())
                    mp->setVolumeDb ((float) ganho->getValor()
                                    + (float) (fader.getValue() - 0.75) * 40.0f);
            };
            addAndMakeVisible (fader);
        }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds();
            juce::ColourGradient grad (juce::Colour (0xff2b2418), 0, 0,
                                       juce::Colour (0xff171410), 0, (float) area.getHeight(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (area.toFloat(), 8.0f);
            g.setColour (juce::Colour (0xff57492a));
            g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 8.0f, 1.0f);
            desenharParafusos (g, area);
            g.setColour (brasaClara);
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText ("MASTER", area.removeFromTop (22), juce::Justification::centred);

            auto fitaArea = getLocalBounds().removeFromBottom (26).reduced (5, 3);
            g.setColour (fita);
            g.fillRoundedRectangle (fitaArea.toFloat(), 2.0f);
            g.setColour (juce::Colour (0xff3a3226));
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText ("Master", fitaArea, juce::Justification::centred);
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (6);
            area.removeFromTop (20);
            Knob* knobs[] = { ganho.get(), pan.get() };
            for (int i = 0; i < 2; ++i)
            {
                auto faixa = area.removeFromTop (46);
                knobs[i]->setBounds (faixa.removeFromTop (32).withSizeKeepingCentre (32, 32));
                rotulos[i]->setBounds (faixa);
            }
            area.removeFromBottom (26);
            fader.setBounds (area);
        }

    private:
        te::Edit& edit;
        std::unique_ptr<Knob> ganho, pan;
        juce::OwnedArray<juce::Label> rotulos;
        juce::Slider fader;
    };

    //======================================================================
    // Tela de trabalho: transporte, seções, trilhas e a mesa.
    class TelaTrabalho : public juce::Component,
                         private juce::Timer
    {
    public:
        TelaTrabalho (te::Engine& motor, const juce::String& modo)
            : engine (motor)
        {
            auto arquivo = juce::File::getSpecialLocation (juce::File::tempDirectory)
                               .getChildFile ("forja-daw-projeto.tracktionedit");
            // Projeto novo começa vazio: quem coloca as trilhas é a pessoa.
            edit = te::createEmptyEdit (engine, arquivo);

            titulo.setText (u8 ("FORJA DAW — ") + modo, juce::dontSendNotification);
            titulo.setFont (juce::FontOptions (17.0f, juce::Font::bold));
            titulo.setColour (juce::Label::textColourId, texto);
            addAndMakeVisible (titulo);

            posicao.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            posicao.setColour (juce::Label::textColourId, brasaClara);
            posicao.setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (posicao);

            play.setButtonText (u8 ("▶ Tocar"));
            pausa.setButtonText (u8 ("⏸ Pausar"));
            parar.setButtonText (u8 ("⏹ Parar"));
            play.onClick  = [this] { edit->getTransport().play (false); };
            pausa.onClick = [this] { edit->getTransport().stop (false, false); };
            parar.onClick = [this]
            {
                edit->getTransport().stop (false, false);
                edit->getTransport().setPosition (tracktion::TimePosition::fromSeconds (0.0));
            };
            addAndMakeVisible (play);
            addAndMakeVisible (pausa);
            addAndMakeVisible (parar);

            // Seções a cada 8 compassos nesta versão.
            const char* secoes[] = { "Intro", "Verso", "Pré-refrão",
                                     "Refrão", "Ponte", "Final" };
            for (int i = 0; i < 6; ++i)
            {
                auto* b = new juce::TextButton (u8 (secoes[i]));
                auto compasso = i * 8;
                b->onClick = [this, compasso]
                {
                    auto beats = tracktion::BeatPosition::fromBeats (compasso * 4.0);
                    edit->getTransport().setPosition (edit->tempoSequence.toTime (beats));
                };
                botoesSecao.add (b);
                addAndMakeVisible (b);
            }

            adicionar.setButtonText (u8 ("+ Adicionar trilha"));
            adicionar.onClick = [this] { adicionarTrilha(); };
            addAndMakeVisible (adicionar);

            salvar.setButtonText ("Salvar projeto");
            abrir.setButtonText ("Abrir projeto");
            salvar.onClick = [this] { salvarProjeto(); };
            abrir.onClick  = [this] { abrirProjeto(); };
            addAndMakeVisible (salvar);
            addAndMakeVisible (abrir);

            estado.setColour (juce::Label::textColourId, apagado);
            estado.setText (u8 ("Projeto vazio: aperta + Adicionar trilha (ou Ctrl+T) e carrega áudio ou MIDI nela."),
                            juce::dontSendNotification);
            addAndMakeVisible (estado);

            montarMesa();
            setWantsKeyboardFocus (true);
            startTimerHz (10);
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (ferro);
            if (tiras.isEmpty())
            {
                g.setColour (apagado);
                g.setFont (juce::FontOptions (18.0f));
                g.drawText (u8 ("Nenhuma trilha ainda.\nAperta + Adicionar trilha para começar — cada trilha aceita áudio ou MIDI."),
                            areaVazia, juce::Justification::centred);
            }
        }

        bool keyPressed (const juce::KeyPress& tecla) override
        {
            if (tecla == juce::KeyPress ('t', juce::ModifierKeys::commandModifier, 0)
                || tecla == juce::KeyPress ('t', juce::ModifierKeys::ctrlModifier, 0))
            {
                adicionarTrilha();
                return true;
            }
            return false;
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (12);
            auto cab = area.removeFromTop (34);
            titulo.setBounds (cab.removeFromLeft (420));
            posicao.setBounds (cab);

            auto transporte = area.removeFromTop (42);
            play.setBounds  (transporte.removeFromLeft (110).reduced (3));
            pausa.setBounds (transporte.removeFromLeft (110).reduced (3));
            parar.setBounds (transporte.removeFromLeft (100).reduced (3));
            transporte.removeFromLeft (14);
            for (auto* b : botoesSecao)
                b->setBounds (transporte.removeFromLeft (104).reduced (3));

            auto rodape = area.removeFromBottom (40);
            adicionar.setBounds (rodape.removeFromLeft (170).reduced (3));
            salvar.setBounds (rodape.removeFromLeft (150).reduced (3));
            abrir.setBounds  (rodape.removeFromLeft (150).reduced (3));
            estado.setBounds (rodape);

            areaVazia = area;
            auto total = tiras.size() + 1;   // tiras + master
            auto largura = juce::jmin (150, area.getWidth() / juce::jmax (1, total));
            for (auto* tira : tiras)
                tira->setBounds (area.removeFromLeft (largura).reduced (3));
            if (master != nullptr)
                master->setBounds (area.removeFromLeft (largura).reduced (3));
        }

    private:
        void montarMesa()
        {
            tiras.clear();
            master.reset();
            auto trilhas = te::getAudioTracks (*edit);
            for (int i = 0; i < trilhas.size(); ++i)
            {
                auto* tira = new TiraCanal (*trilhas[i], i + 1);
                tira->aoCarregarClipe = [this] (const juce::String& nome)
                {
                    estado.setText (u8 ("Clipe carregado: ") + nome,
                                    juce::dontSendNotification);
                };
                tira->aoRemover = [this, tira] { removerTrilha (tira); };
                tiras.add (tira);
                addAndMakeVisible (tira);
            }
            master = std::make_unique<TiraMaster> (*edit);
            addAndMakeVisible (*master);
            resized();
        }

        void adicionarTrilha()
        {
            auto trilha = edit->insertNewAudioTrack (
                te::TrackInsertPoint::getEndOfTracks (*edit), nullptr);
            if (trilha == nullptr)
                return;
            trilha->setName (u8 ("Trilha ") + juce::String (tiras.size() + 1));
            montarMesa();
            estado.setText (u8 ("Trilha nova criada: carrega áudio ou MIDI nela."),
                            juce::dontSendNotification);
        }

        void removerTrilha (TiraCanal* tira)
        {
            auto nome = tira->getTrilha().getName();
            edit->deleteTrack (&tira->getTrilha());
            montarMesa();
            estado.setText (u8 ("Trilha removida: ") + nome,
                            juce::dontSendNotification);
        }

        void timerCallback() override
        {
            auto& transporte = edit->getTransport();
            auto beats = edit->tempoSequence.toBeats (transporte.getPosition()).inBeats();
            auto compasso = (int) (beats / 4.0) + 1;
            auto tempo = (int) std::fmod (beats, 4.0) + 1;
            posicao.setText (u8 ("Compasso ") + juce::String (compasso)
                                 + u8 (" · tempo ") + juce::String (tempo)
                                 + (transporte.isPlaying() ? u8 (" · tocando") : ""),
                             juce::dontSendNotification);
            for (auto* tira : tiras)
                tira->setTocando (transporte.isPlaying());
        }

        void salvarProjeto()
        {
            seletor = std::make_unique<juce::FileChooser> (
                "Salvar projeto da Forja DAW", juce::File{},
                "*.tracktionedit");
            seletor->launchAsync (juce::FileBrowserComponent::saveMode
                                      | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::warnAboutOverwriting,
                [this] (const juce::FileChooser& fc)
                {
                    auto arquivo = fc.getResult();
                    if (arquivo == juce::File{})
                        return;
                    if (! arquivo.hasFileExtension ("tracktionedit"))
                        arquivo = arquivo.withFileExtension ("tracktionedit");
                    te::EditFileOperations operacoes (*edit);
                    auto ok = operacoes.saveAs (arquivo, true);
                    estado.setText (ok ? u8 ("Projeto salvo: ") + arquivo.getFileName()
                                       : u8 ("Não consegui salvar o projeto."),
                                    juce::dontSendNotification);
                });
        }

        void abrirProjeto()
        {
            seletor = std::make_unique<juce::FileChooser> (
                "Abrir projeto da Forja DAW", juce::File{},
                "*.tracktionedit");
            seletor->launchAsync (juce::FileBrowserComponent::openMode
                                      | juce::FileBrowserComponent::canSelectFiles,
                [this] (const juce::FileChooser& fc)
                {
                    auto arquivo = fc.getResult();
                    if (! arquivo.existsAsFile())
                        return;
                    if (auto novo = te::loadEditFromFile (engine, arquivo,
                                                          te::Edit::EditRole::forEditing))
                    {
                        edit = std::move (novo);
                        montarMesa();
                        estado.setText (u8 ("Projeto aberto: ") + arquivo.getFileName(),
                                        juce::dontSendNotification);
                    }
                    else
                    {
                        estado.setText (u8 ("Não consegui abrir esse projeto."),
                                        juce::dontSendNotification);
                    }
                });
        }

        te::Engine& engine;
        std::unique_ptr<te::Edit> edit;
        juce::Label titulo, posicao, estado;
        juce::TextButton play, pausa, parar, salvar, abrir, adicionar;
        juce::Rectangle<int> areaVazia;
        juce::OwnedArray<juce::TextButton> botoesSecao;
        juce::OwnedArray<TiraCanal> tiras;
        std::unique_ptr<TiraMaster> master;
        std::unique_ptr<juce::FileChooser> seletor;
    };

    //======================================================================
    // Tela inicial: o que vamos fazer?
    class TelaInicial : public juce::Component
    {
    public:
        std::function<void (const juce::String&)> aoEscolher;

        TelaInicial()
        {
            const char* modos[] = { "Tocar ao vivo", "Gravar", "Tocar multitracks" };
            for (auto* modo : modos)
            {
                auto* b = new juce::TextButton (u8 (modo));
                auto nome = u8 (modo);
                b->onClick = [this, nome] { if (aoEscolher != nullptr) aoEscolher (nome); };
                botoes.add (b);
                addAndMakeVisible (b);
            }
        }

        void paint (juce::Graphics& g) override
        {
            g.fillAll (ferro);
            auto area = getLocalBounds();
            g.setColour (texto);
            g.setFont (juce::FontOptions (44.0f, juce::Font::bold));
            g.drawText ("FORJA", area.withHeight (area.getHeight() / 2 - 30),
                        juce::Justification::centredBottom);
            g.setColour (brasa);
            g.setFont (juce::FontOptions (20.0f, juce::Font::bold));
            g.drawText ("D A W", area.withY (area.getHeight() / 2 - 26).withHeight (30),
                        juce::Justification::centredTop);
            g.setColour (apagado);
            g.setFont (juce::FontOptions (16.0f));
            g.drawText (u8 ("O que vamos fazer?"),
                        area.withY (area.getHeight() / 2 + 12).withHeight (26),
                        juce::Justification::centredTop);
        }

        void resized() override
        {
            auto area = getLocalBounds();
            auto faixa = area.withY (area.getHeight() / 2 + 56).withHeight (64)
                             .withSizeKeepingCentre (juce::jmin (760, area.getWidth() - 40), 64);
            auto largura = faixa.getWidth() / 3;
            for (auto* b : botoes)
                b->setBounds (faixa.removeFromLeft (largura).reduced (6));
        }

    private:
        juce::OwnedArray<juce::TextButton> botoes;
    };

    //======================================================================
    class ComponentePrincipal : public juce::Component
    {
    public:
        ComponentePrincipal()
        {
            addAndMakeVisible (inicial);
            inicial.aoEscolher = [this] (const juce::String& modo)
            {
                trabalho = std::make_unique<TelaTrabalho> (engine, modo);
                addAndMakeVisible (*trabalho);
                inicial.setVisible (false);
                resized();
            };
            setSize (1180, 760);
        }

        void resized() override
        {
            inicial.setBounds (getLocalBounds());
            if (trabalho != nullptr)
                trabalho->setBounds (getLocalBounds());
        }

    private:
        te::Engine engine { "Forja DAW" };
        TelaInicial inicial;
        std::unique_ptr<TelaTrabalho> trabalho;
    };
} // namespace

//==============================================================================
class ForjaDAWApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "Forja DAW"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }

    void initialise (const juce::String&) override
    {
        janela = std::make_unique<Janela> (getApplicationName());
    }

    void shutdown() override { janela.reset(); }

private:
    class Janela : public juce::DocumentWindow
    {
    public:
        explicit Janela (const juce::String& nome)
            : DocumentWindow (nome, ferro, DocumentWindow::allButtons)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new ComponentePrincipal(), true);
            setResizable (true, true);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }

        void closeButtonPressed() override
        {
            juce::JUCEApplication::getInstance()->systemRequestedQuit();
        }
    };

    std::unique_ptr<Janela> janela;
};

START_JUCE_APPLICATION (ForjaDAWApp)
