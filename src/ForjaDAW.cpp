// Forja DAW — DAW funcional: transporte, trilhas, gravação e mesa.
//
// Layout de DAW de verdade: transporte no topo, visão de trilhas
// (timeline) no meio com cabeçalho por trilha e botão de armar para
// gravação, mixer estilo mesa antiga brasileira embaixo, denso como a
// referência aprovada. Trilhas universais estilo Reaper (quem coloca é a
// pessoa; cada trilha aceita áudio ou MIDI). Volume, pan, mute, solo, EQ
// e compressor ligados aos plugins internos do Tracktion; gravação pela
// entrada de áudio do sistema nas trilhas armadas.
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

    // O UIBehaviour padrão do Tracktion não executa tarefas com barra de
    // progresso (é só um jassertfalse): sem isto, o Renderer monta a
    // tarefa de exportação e ela nunca roda. O nosso roda o job até o fim
    // na thread que chamou (a exportação já roda fora da thread da tela).
    struct ComportamentoUI : public te::UIBehaviour
    {
        void runTaskWithProgressBar (te::ThreadPoolJobWithProgress& tarefa) override
        {
            while (tarefa.runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain)
            {}
        }
    };

    void estiloBotao (juce::TextButton& b, bool destaque = false)
    {
        b.setColour (juce::TextButton::buttonColourId,
                     destaque ? brasa : juce::Colour (0xff232833));
        b.setColour (juce::TextButton::buttonOnColourId, brasaClara);
        b.setColour (juce::TextButton::textColourOffId,
                     destaque ? juce::Colour (0xff1a1005) : texto);
        b.setColour (juce::TextButton::textColourOnId, juce::Colour (0xff1a1005));
    }

    //======================================================================
    // Knob redondo colorido por função, arrasta na vertical para girar.
    class Knob : public juce::Component,
                 public juce::SettableTooltipClient
    {
    public:
        Knob (juce::Colour corTampa, double minimo, double maximo, double inicial)
            : cor (corTampa), minV (minimo), maxV (maximo), valor (inicial), valorPadrao (inicial) {}

        std::function<void (double)> aoMudar;
        double getValor() const { return valor; }
        void setValor (double v) { valor = juce::jlimit (minV, maxV, v); repaint(); }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (1.5f);
            auto centro = r.getCentre();
            auto raio = juce::jmin (r.getWidth(), r.getHeight()) * 0.5f;

            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.fillEllipse (centro.x - raio, centro.y - raio + 2.0f, raio * 2.0f, raio * 2.0f);

            juce::ColourGradient grad (cor.brighter (0.55f),
                                       centro.x - raio * 0.4f, centro.y - raio * 0.5f,
                                       cor.darker (0.45f),
                                       centro.x + raio * 0.5f, centro.y + raio, false);
            g.setGradientFill (grad);
            g.fillEllipse (centro.x - raio, centro.y - raio, raio * 2.0f, raio * 2.0f);
            g.setColour (juce::Colours::black.withAlpha (0.45f));
            g.drawEllipse (centro.x - raio, centro.y - raio, raio * 2.0f, raio * 2.0f, 1.2f);

            g.setColour (juce::Colour (0xffc9a24b).withAlpha (0.75f));
            for (int i = 0; i <= 10; ++i)
            {
                auto a = juce::degreesToRadians (-135.0 + i * 27.0);
                juce::Point<float> p1 { centro.x + (float) std::sin (a) * raio * 1.02f,
                                        centro.y - (float) std::cos (a) * raio * 1.02f };
                juce::Point<float> p2 { centro.x + (float) std::sin (a) * raio * 1.14f,
                                        centro.y - (float) std::cos (a) * raio * 1.14f };
                g.drawLine ({ p1, p2 }, 1.0f);
            }
            auto norm = (valor - minV) / (maxV - minV);
            auto ang = juce::degreesToRadians (-135.0 + norm * 270.0);
            juce::Point<float> ponta { centro.x + (float) std::sin (ang) * raio * 0.82f,
                                       centro.y - (float) std::cos (ang) * raio * 0.82f };
            g.setColour (juce::Colours::white);
            g.drawLine ({ centro, ponta }, 2.2f);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            yInicial = e.position.y;
            valorInicial = valor;
        }

        // Duplo clique volta à posição inicial, como mesa de verdade.
        void mouseWheelMove (const juce::MouseEvent& e,
                             const juce::MouseWheelDetails& roda) override
        {
            setValor (valor + (maxV - minV) * 0.04 * (double) roda.deltaY
                      * (e.mods.isShiftDown() ? 0.2 : 1.0));
            if (aoMudar != nullptr) aoMudar (valor);
            repaint();
        }
        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            setValor (valorPadrao);
            if (aoMudar != nullptr)
                aoMudar (valor);
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            auto delta = (double) (yInicial - e.position.y) / 110.0 * (maxV - minV) * (e.mods.isShiftDown() ? 0.15 : 1.0); // Shift = fino
            setValor (valorInicial + delta);
            if (aoMudar != nullptr)
                aoMudar (valor);
        }

    private:
        juce::Colour cor;
        double minV, maxV, valor, valorPadrao;
        float yInicial = 0.0f;
        double valorInicial = 0.0;
    };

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
            auto cx = (float) canto.x + (canto.x == area.getX() ? 7.0f : -7.0f);
            auto cy = (float) area.getY() + 7.0f;
            juce::ColourGradient grad (juce::Colour (0xffe8edf2), cx - 2.0f, cy - 2.0f,
                                       juce::Colour (0xff6b7684), cx + 3.0f, cy + 3.0f, false);
            g.setGradientFill (grad);
            g.fillEllipse (cx - 3.0f, cy - 3.0f, 6.0f, 6.0f);
            g.setColour (juce::Colour (0xff39414d));
            g.drawLine (cx - 2.0f, cy + 1.2f, cx + 2.0f, cy - 1.2f, 1.0f);
        }
    }

    // Fader vertical desenhado como o da mesa: trilho escuro, capa branca.
    class FaderMesa : public juce::Slider
    {
    public:
        FaderMesa()
        {
            setSliderStyle (juce::Slider::LinearVertical);
            setRange (0.0, 1.0, 0.001);
            setValue (0.75, juce::dontSendNotification);
            setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            setDoubleClickReturnValue (true, 0.75);
        }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds().toFloat();
            auto trilho = area.withSizeKeepingCentre (5.0f, area.getHeight() - 14.0f);
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (trilho, 2.5f);
            g.setColour (juce::Colour (0xff3b4451));
            for (int i = 0; i <= 10; ++i)
            {
                auto y = trilho.getY() + trilho.getHeight() * (float) i / 10.0f;
                g.drawLine (trilho.getX() - 4.0f, y, trilho.getX() - 1.0f, y, 1.0f);
                g.drawLine (trilho.getRight() + 1.0f, y, trilho.getRight() + 4.0f, y, 1.0f);
            }
            auto norm = (float) ((getValue() - getMinimum()) / (getMaximum() - getMinimum()));
            auto cy = trilho.getBottom() - norm * trilho.getHeight();
            auto capa = juce::Rectangle<float> (area.getCentreX() - 11.0f, cy - 7.0f, 22.0f, 14.0f);
            juce::ColourGradient grad (juce::Colours::white, capa.getX(), capa.getY(),
                                       juce::Colour (0xffb9c2cc), capa.getX(), capa.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (capa, 3.0f);
            g.setColour (juce::Colour (0xff39414d));
            g.drawRoundedRectangle (capa, 3.0f, 1.0f);
            g.setColour (vermelho);
            g.drawLine (capa.getX() + 2.0f, cy, capa.getRight() - 2.0f, cy, 1.6f);
        }
    };

    void desenharMedidor (juce::Graphics& g, juce::Rectangle<int> medidor, float nivel)
    {
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (medidor.toFloat(), 2.0f);
        auto altura = (int) ((float) medidor.getHeight() * juce::jlimit (0.0f, 1.0f, nivel));
        if (altura <= 0)
            return;
        juce::ColourGradient mg (juce::Colour (0xffdb6d60), 0.0f, (float) medidor.getY(),
                                 juce::Colour (0xff76b58b), 0.0f, (float) medidor.getBottom(), false);
        mg.addColour (0.18, brasa);
        mg.addColour (0.38, brasaClara);
        g.setGradientFill (mg);
        g.fillRect (medidor.withTop (medidor.getBottom() - altura));
    }

    // Medição REAL do motor: cliente do LevelMeasurer do Tracktion
    // (ponte atômica alimentada na thread de áudio). Nada de animação
    // simulada: sem sinal, o medidor fica no chão.
    struct LeitorNivel
    {
        te::LevelMeasurer::Client cliente;
        te::LevelMeasurer* fonte = nullptr;
        float db[2] = { -60.0f, -60.0f };
        float pico[2] = { -60.0f, -60.0f };

        ~LeitorNivel() { desligar(); }
        void ligar (te::LevelMeasurer& m)
        {
            desligar();
            fonte = &m;
            fonte->addClient (cliente);
        }
        void desligar()
        {
            if (fonte != nullptr)
                fonte->removeClient (cliente);
            fonte = nullptr;
        }
        void atualizar()
        {
            for (int c = 0; c < 2; ++c)
            {
                auto novo = fonte != nullptr
                                ? cliente.getAndClearAudioLevel (c).dB
                                : -60.0f;
                if (novo > db[c])
                    db[c] = novo;
                else
                    db[c] = juce::jmax (-60.0f, db[c] - 1.8f); // queda ~22 dB/s
                pico[c] = juce::jmax (db[c], pico[c] - 0.12f);
            }
        }
        float nivel (int c) const
        {
            return juce::jlimit (0.0f, 1.0f, (db[c] + 60.0f) / 60.0f);
        }
    };

    // Ponte Forja na tira (decisão do Pablo): EQ = TRACO (HP/LP de
    // esquina 12/24, bandas, nós arrastáveis), saturação = MINISAT
    // (um knob DRIVE 0-1 sobre o BRASA/Tube2), comp = compressor da
    // suíte (limiar/razão). Nesta rodada o DSP interno do motor
    // (Equaliser/Compressor/Airwindows Drive+Highpass/Lowpass, MIT)
    // faz a ponte com os mesmos controles e parâmetros; a próxima
    // rodada troca o miolo pelo núcleo DSP Forja compartilhado
    // (TracoEngine, BrasaDSP) sem mudar a tira.
    //
    // Acha ou cria plugin interno da tira, antes do volume (meter vai
    // depois do volume, para refletir o fader).
    template <typename Tipo>
    Tipo* garantirPlugin (te::AudioTrack& track, bool depoisDoVolume)
    {
        for (auto* p : track.pluginList)
            if (auto* achado = dynamic_cast<Tipo*> (p))
                return achado;
        auto& edit = track.edit;
        if (auto p = edit.getPluginCache().createNewPlugin (Tipo::xmlTypeName, {}))
        {
            int indice = (int) track.pluginList.size();
            if (! depoisDoVolume)
            {
                indice = 0;
                for (auto* plug : track.pluginList)
                {
                    if (dynamic_cast<te::VolumeAndPanPlugin*> (plug) != nullptr)
                        break;
                    ++indice;
                }
            }
            track.pluginList.insertPlugin (*p, indice, nullptr);
            return dynamic_cast<Tipo*> (p.get());
        }
        return nullptr;
    }

    //======================================================================
    // Tira de canal da mesa, densa como a referência: fileiras completas
    // de knobs, M/S/Ø, SAÍDA MAIN, fader comprido com medidor, fita.
    class TiraCanal : public juce::Component,
                      private juce::Timer
    {
    public:
        static constexpr int larguraIdeal = 78;

        TiraCanal (te::AudioTrack& trilha, int numero)
            : track (trilha), num (numero)
        {
            struct Fila { const char* nome; juce::Colour cor; double min, max, ini; };
            const Fila filas[] = {
                { "GANHO",       azul,     -24.0, 24.0, 0.0 },
                { "C.GRAVE", ambar,      0.0,  1.0, 0.0 },
                { "AGUDO",       azul,     -15.0, 15.0, 0.0 },
                { "MÉDIO",       azul,     -15.0, 15.0, 0.0 },
                { "GRAVE",       azul,     -15.0, 15.0, 0.0 },
                { "LIMIAR", brasa,     0.01,  1.0, 1.0 },
                { "RAZÃO",  brasa,      1.0, 20.0, 1.0 },
                { "MINISAT",     vermelho,   0.0,  1.0, 0.0 },
                { "PAN",         cinza,     -1.0,  1.0, 0.0 },
            };
            for (auto& f : filas)
            {
                knobs.add (new Knob (f.cor, f.min, f.max, f.ini));
                addAndMakeVisible (knobs.getLast());
                rotulos.add (rotulo (f.nome));
                addAndMakeVisible (rotulos.getLast());
            }
            ganho = knobs[0]; corte = knobs[1]; agudo = knobs[2]; medio = knobs[3];
            grave = knobs[4]; limiar = knobs[5]; razao = knobs[6];
            saturacao = knobs[7]; pan = knobs[8];

            // EQ, compressor e saturação (Drive Airwindows) internos,
            // ligados de verdade e antes do volume; medidor real depois
            // do volume, refletindo o fader.
            eq   = garantirPlugin<te::EqualiserPlugin> (track, false);
            comp = garantirPlugin<te::CompressorPlugin> (track, false);
            sat  = garantirPlugin<te::AirWindowsDrive> (track, false);
            // Cortes de esquina HP/LP como no TRACO (EQ oficial futuro
            // da DAW): dois estágios em cascata = 12 ou 24 dB/oitava.
            hp1 = garantirPlugin<te::AirWindowsHighpass> (track, false);
            hp2 = garantirPlugin<te::AirWindowsHighpass2> (track, false);
            lp1 = garantirPlugin<te::AirWindowsLowpass> (track, false);
            lp2 = garantirPlugin<te::AirWindowsLowpass2> (track, false);
            meter = garantirPlugin<te::LevelMeterPlugin> (track, true);
            // Track pelada: se o módulo da tira foi desligado, remontar
            // não religa por cima da decisão da pessoa.
            bool moduloLigado = track.state.getProperty ("forjaModuloTira", true);
            if (eq != nullptr)   eq->setEnabled (moduloLigado);
            if (comp != nullptr) comp->setEnabled (moduloLigado);
            if (sat != nullptr)  sat->setEnabled (false);
            if (meter != nullptr)
            {
                meter->setEnabled (true);
                leitor.ligar (meter->measurer);
            }

            // GANHO = trim pré-EQ/comp (não soma com o fader): plugin de
            // volume próprio no início da cadeia fixa da tira:
            // trim -> HP/LP -> TRACO -> de-esser -> comp -> MINISAT ->
            // fader/pan -> medidor.
            trim = garantirPlugin<te::VolumeAndPanPlugin> (track, false);
            ganho->aoMudar = [this] (double v)
            {
                if (trim != nullptr && track.pluginList.contains (trim))
                    trim->setVolumeDb ((float) v);
            };
            agudo->aoMudar = [this] (double v) { if (eq != nullptr && track.pluginList.contains (eq)) eq->setHighGain ((float) v); };
            medio->aoMudar = [this] (double v) { if (eq != nullptr && track.pluginList.contains (eq)) { eq->setMidGain1 ((float) v); eq->setMidGain2 ((float) v); } };
            grave->aoMudar = [this] (double v) { if (eq != nullptr && track.pluginList.contains (eq)) eq->setLowGain ((float) v); };
            corte->aoMudar = [this] (double v)
            {
                // CORTE GRAVE = HP de esquina (TRACO): 0 desliga,
                // girando sobe a frequência de 20 a 400 Hz (log).
                bool ligado = v > 0.001;
                double freq = 20.0 * std::pow (20.0, v);
                double norm = std::log (freq / 20.0) / std::log (1000.0);
                for (auto* hp : { hp1, hp2 })
                    if (hp != nullptr && track.pluginList.contains (hp))
                    {
                        hp->setEnabled (ligado);
                        if (! hp->parameters.isEmpty())
                            hp->parameters[0]->setParameter ((float) norm,
                                                             juce::sendNotification);
                    }
            };
            limiar->aoMudar = [this] (double v) { if (comp != nullptr && track.pluginList.contains (comp)) comp->setThreshold ((float) v); };
            razao->aoMudar  = [this] (double v) { if (comp != nullptr && track.pluginList.contains (comp)) comp->setRatio ((float) v); };
            pan->aoMudar = [this] (double v)
            {
                if (auto* vp = track.getVolumePlugin())
                    vp->setPan ((float) v);
            };
            // Sem sends na tira da DAW. No lugar, saturação de verdade:
            // Drive (Airwindows, MIT) interno; zero = desligado.
            saturacao->aoMudar = [this] (double v)
            {
                if (sat == nullptr || ! track.pluginList.contains (sat))
                    return;
                sat->setEnabled (v > 0.001);
                if (! sat->parameters.isEmpty())
                    sat->parameters[0]->setParameter ((float) v,
                                                      juce::sendNotification);
            };

            // Knobs nascem com o valor que já está no plugin, para o
            // gráfico do EQ e a tira nunca contarem histórias diferentes.
            if (eq != nullptr)
            {
                agudo->setValor (eq->hiGainValue.get());
                medio->setValor ((eq->midGainValue1.get() + eq->midGainValue2.get()) * 0.5);
                grave->setValor (eq->loGainValue.get());
                corte->setValor (hp1 != nullptr && hp1->isEnabled()
                                     && ! hp1->parameters.isEmpty()
                                 ? juce::jlimit (0.0, 1.0,
                                       (double) hp1->parameters[0]->getCurrentValue()
                                           * std::log (1000.0) / std::log (20.0))
                                 : 0.0);
            }
            if (auto* vp = track.getVolumePlugin())
            {
                pan->setValor (vp->getPan());
                // Tira lembra o volume ao remontar.
                double db = vp->getVolumeDb();
                fader.setValue (db <= -90.0 ? 0.0
                                             : juce::jlimit (0.0, 1.0, 0.75 + db / 40.0),
                                juce::dontSendNotification);
            }
            if (trim != nullptr)
                ganho->setValor (trim->getVolumeDb());
            if (comp != nullptr)
            {
                limiar->setValor (comp->getThreshold());
                razao->setValor (comp->getRatio());
            }

            mute.setButtonText ("M");
            solo.setButtonText ("S");
            fase.setButtonText (u8 ("Ø"));
            fase.setTooltip (u8 ("Inverter fase"));
            for (auto* b : { &mute, &solo, &fase })
            {
                b->setClickingTogglesState (true);
                estiloBotao (*b);
                addAndMakeVisible (*b);
            }
            mute.setToggleState (track.isMuted (false), juce::dontSendNotification);
            solo.setToggleState (track.isSolo (false), juce::dontSendNotification);
            fase.setToggleState (eq != nullptr && eq->phaseInvert.get(),
                                 juce::dontSendNotification);
            mute.onClick = [this] { track.setMute (mute.getToggleState()); };
            solo.onClick = [this] { track.setSolo (solo.getToggleState()); };
            fase.onClick = [this]
            {
                if (eq != nullptr && track.pluginList.contains (eq))
                    eq->phaseInvert = fase.getToggleState();
                if (aoFase != nullptr)
                    aoFase (fase.getToggleState());
            };

            // Armar e EQ gráfico visíveis na tira (no conceito não tinha;
            // na nossa tem que ter). Sends continuam fora da tira.
            armar.setButtonText (u8 ("● ARM"));
            armar.setClickingTogglesState (true);
            armar.setTooltip (u8 ("Armar para gravação"));
            armar.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a1512));
            armar.setColour (juce::TextButton::buttonOnColourId, vermelho);
            armar.setColour (juce::TextButton::textColourOffId, juce::Colour (0xffffb3a3));
            armar.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
            armar.onClick = [this]
            {
                if (aoArmar != nullptr && ! aoArmar (armar.getToggleState()))
                    armar.setToggleState (false, juce::dontSendNotification);
            };
            addAndMakeVisible (armar);

            eqGrafico.setButtonText (u8 ("TRACO ▸"));
            eqGrafico.setTooltip (u8 ("Abrir o TRACO completo (HP/LP, 5 bandas, de-esser)"));
            estiloBotao (eqGrafico);
            eqGrafico.onClick = [this] { if (aoEQ != nullptr) aoEQ(); };
            addAndMakeVisible (eqGrafico);

            saida.setButtonText (u8 ("SAÍDA MAIN ▾"));
            saida.setColour (juce::TextButton::buttonColourId, juce::Colours::black);
            saida.setColour (juce::TextButton::textColourOffId, brasaClara);
            saida.onClick = [this] { if (aoRota != nullptr) aoRota(); };
            addAndMakeVisible (saida);

            fader.onValueChange = [this] { aplicarVolume(); };
            addAndMakeVisible (fader);
            startTimerHz (12);
        }

        te::AudioTrack& getTrilha() { return track; }
        void setTocando (bool t) { tocando = t; }
        std::function<void()> aoRota;
        std::function<void()> aoEQ;
        std::function<bool (bool)> aoArmar;
        std::function<void (bool)> aoFase;
        void setArmadaVisual (bool a) { armar.setToggleState (a, juce::dontSendNotification); }
        void setFaseVisual (bool f) { fase.setToggleState (f, juce::dontSendNotification); }
        // Modo compacto (gravar sem distração): só nome, M/S, fader e
        // medidor; os knobs recolhem.
        void setCompacta (bool c)
        {
            compacta = c;
            for (auto* k : knobs)    k->setVisible (! c);
            for (auto* r : rotulos)  r->setVisible (! c);
            // Armar e Ø ficam visíveis mesmo compacta: gravar pede os dois.
            eqGrafico.setVisible (! c);
            saida.setVisible (! c);
            resized();
            repaint();
        }
        bool estaCompacta() const { return compacta; }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds();
            juce::ColourGradient grad (ferroClaro, 0.0f, 0.0f, ferro, 0.0f,
                                       (float) area.getHeight(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (area.toFloat(), 7.0f);
            g.setColour (linha);
            g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 7.0f, 1.0f);
            desenharParafusos (g, area);

            g.setColour (brasaClara);
            g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
            g.drawText ("CANAL " + juce::String (num),
                        area.withHeight (18), juce::Justification::centred);


            if (! compacta)
            {
                // Linhas separando os grupos de função, como na mesa.
                g.setColour (linha.withAlpha (0.8f));
                for (int grupo : { 1, 2, 3, 4 })
                {
                    auto y = 20 + grupo * 34;
                    g.drawHorizontalLine (y, 8.0f, (float) area.getWidth() - 8.0f);
                }
            }
            desenharMedidor (g, medidorArea,
                             juce::jmax (leitor.nivel (0), leitor.nivel (1)));

            // Fita adesiva creme com o nome, levemente torta.
            auto fitaArea = getLocalBounds().removeFromBottom (22).reduced (4, 2);
            g.saveState();
            g.addTransform (juce::AffineTransform::rotation (-0.028f,
                            (float) fitaArea.getCentreX(), (float) fitaArea.getCentreY()));
            g.setColour (fita);
            g.fillRoundedRectangle (fitaArea.toFloat(), 2.0f);
            g.setColour (juce::Colour (0xff3a3226));
            g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
            g.drawText (track.getName(), fitaArea, juce::Justification::centred);
            g.restoreState();
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (4);
            area.removeFromTop (16);
            if (! compacta)
            {
                // 2 colunas seguindo o fluxo do sinal (desenho Gemini):
                // GANHO|C.GRAVE, AGUDO|MÉDIO, GRAVE|TRACO, LIMIAR|RAZÃO,
                // MINISAT|PAN. Knobs da tira = básico de 3 bandas; o
                // TRACO completo abre no botão.
                const int pares[5][2] = { {0,1}, {2,3}, {4,-1}, {5,6}, {7,8} };
                for (auto& par : pares)
                {
                    auto faixa = area.removeFromTop (34);
                    auto metade = faixa.getWidth() / 2;
                    for (int lado = 0; lado < 2; ++lado)
                    {
                        auto celula = lado == 0 ? faixa.removeFromLeft (metade) : faixa;
                        int idx = par[lado];
                        if (idx < 0)
                        {
                            eqGrafico.setBounds (celula.reduced (1, 6));
                        }
                        else
                        {
                            knobs[idx]->setBounds (celula.removeFromTop (23)
                                                       .withSizeKeepingCentre (23, 23));
                            rotulos[idx]->setBounds (celula);
                        }
                    }
                }
            }
            auto ms = area.removeFromTop (20);
            auto terco = ms.getWidth() / 3;
            mute.setBounds (ms.removeFromLeft (terco).reduced (1));
            solo.setBounds (ms.removeFromLeft (terco).reduced (1));
            fase.setBounds (ms.reduced (1));
            auto linhaArm = area.removeFromTop (20);
            armar.setBounds (linhaArm.reduced (1));
            if (! compacta)
                saida.setBounds (area.removeFromTop (16).reduced (1));
            area.removeFromBottom (22);              // fita
            medidorArea = area.removeFromRight (7).reduced (0, 6);
            fader.setBounds (area);
        }

    private:
        void aplicarVolume()
        {
            if (auto* vp = track.getVolumePlugin())
            {
                double f = fader.getValue();
                // Fundo do fader = silêncio de verdade, não -30 dB.
                vp->setVolumeDb (f <= 0.001 ? -100.0f
                                            : (float) ((f - 0.75) * 40.0));
            }
        }

        void timerCallback() override { leitor.atualizar(); repaint (medidorArea); }

        te::AudioTrack& track;
        int num;
        te::EqualiserPlugin* eq = nullptr;
        te::VolumeAndPanPlugin* trim = nullptr;
        te::CompressorPlugin* comp = nullptr;
        te::AirWindowsDrive* sat = nullptr;
        te::AirWindowsPlugin *hp1 = nullptr, *hp2 = nullptr, *lp1 = nullptr, *lp2 = nullptr;
        te::LevelMeterPlugin* meter = nullptr;
        LeitorNivel leitor;
        juce::OwnedArray<Knob> knobs;
        Knob *ganho = nullptr, *corte = nullptr, *agudo = nullptr, *medio = nullptr,
             *grave = nullptr, *limiar = nullptr, *razao = nullptr,
             *saturacao = nullptr, *pan = nullptr;
        juce::OwnedArray<juce::Label> rotulos;
        juce::TextButton mute, solo, fase, saida, armar, eqGrafico;
        FaderMesa fader;
        juce::Rectangle<int> medidorArea;
        bool tocando = false;
        bool compacta = false;
    };

    //======================================================================
    // Master dourado fixo à direita da mesa, com limiter visual.
    class TiraMaster : public juce::Component,
                       private juce::Timer
    {
    public:
        static constexpr int larguraIdeal = 108;

        explicit TiraMaster (te::Edit& edicao) : edit (edicao)
        {
            struct Fila { const char* nome; juce::Colour cor; double min, max, ini; };
            const Fila filas[] = {
                { "GANHO",       brasa,    -24.0, 12.0, 0.0 },
                { "COMP",        brasa,      0.0,  1.0, 0.0 },
                { "SALÃO REGEN", ambar,      0.0,  1.0, 0.5 },
                { "SALÃO POS",   ambar,      0.0,  1.0, 0.5 },
                { "LIXA DRIVE",  vermelho,   0.0,  1.0, 0.0 },
                { "PAN",         cinza,     -1.0,  1.0, 0.0 },
            };
            for (auto& f : filas)
            {
                knobs.add (new Knob (f.cor, f.min, f.max, f.ini));
                addAndMakeVisible (knobs.getLast());
                rotulos.add (rotulo (f.nome));
                addAndMakeVisible (rotulos.getLast());
            }
            // Medidor real do master, depois do volume master.
            for (auto* plug : edit.getMasterPluginList())
                if (auto* m = dynamic_cast<te::LevelMeterPlugin*> (plug))
                    meter = m;
            if (meter == nullptr)
                if (auto plug = edit.getPluginCache().createNewPlugin (
                        te::LevelMeterPlugin::xmlTypeName, {}))
                {
                    edit.getMasterPluginList().insertPlugin (
                        *plug, (int) edit.getMasterPluginList().size(), nullptr);
                    meter = dynamic_cast<te::LevelMeterPlugin*> (plug.get());
                }
            if (meter != nullptr)
            {
                meter->setEnabled (true);
                leitor.ligar (meter->measurer);
            }
            // Limiter de verdade (ADClip, Airwindows MIT), não desenho.
            for (auto* plug : edit.getMasterPluginList())
                if (auto* l = dynamic_cast<te::AirWindowsADClip7*> (plug))
                    limiter = l;
            if (limiter == nullptr)
                if (auto plug = edit.getPluginCache().createNewPlugin (
                        te::AirWindowsADClip7::xmlTypeName, {}))
                {
                    edit.getMasterPluginList().insertPlugin (
                        *plug, (int) edit.getMasterPluginList().size() - 1, nullptr);
                    limiter = dynamic_cast<te::AirWindowsADClip7*> (plug.get());
                }
            if (limiter != nullptr)
                limiter->setEnabled (edit.state.getProperty ("forjaLimiter", true));
            knobs[0]->aoMudar = [this] (double) { aplicarVolume(); };
            knobs[5]->aoMudar = [this] (double v)
            {
                if (auto mp = edit.getMasterVolumePlugin())
                    mp->setPan ((float) v);
            };
            fader.onValueChange = [this] { aplicarVolume(); };
            addAndMakeVisible (fader);
            startTimerHz (12);
        }

        void setTocando (bool t) { tocando = t; }
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (limiterArea.contains (e.getPosition()) && limiter != nullptr)
            {
                bool novo = ! limiter->isEnabled();
                limiter->setEnabled (novo);
                edit.state.setProperty ("forjaLimiter", novo, nullptr);
                repaint (limiterArea);
            }
        }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds();
            juce::ColourGradient grad (juce::Colour (0xff2b2418), 0.0f, 0.0f,
                                       juce::Colour (0xff171410), 0.0f,
                                       (float) area.getHeight(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (area.toFloat(), 7.0f);
            g.setColour (juce::Colour (0xff57492a));
            g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 7.0f, 1.0f);
            desenharParafusos (g, area);
            g.setColour (brasaClara);
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText ("MASTER", area.withHeight (18), juce::Justification::centred);

            bool limLigado = limiter != nullptr && limiter->isEnabled();
            g.setColour (limLigado ? brasaClara : juce::Colour (0xff4a4234));
            g.fillRoundedRectangle (limiterArea.toFloat(), 2.0f);
            g.setColour (juce::Colour (0xff1a1005));
            g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
            g.drawText (u8 ("LIMITER −0,3 dB"), limiterArea, juce::Justification::centred);

            desenharMedidor (g, medidorArea, leitor.nivel (0));
            desenharMedidor (g, medidorArea2, leitor.nivel (1));

            auto fitaArea = getLocalBounds().removeFromBottom (22).reduced (4, 2);
            g.setColour (fita);
            g.fillRoundedRectangle (fitaArea.toFloat(), 2.0f);
            g.setColour (juce::Colour (0xff3a3226));
            g.setFont (juce::FontOptions (10.5f, juce::Font::bold));
            g.drawText ("Master", fitaArea, juce::Justification::centred);
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (4);
            area.removeFromTop (16);
            for (int i = 0; i < knobs.size(); ++i)
            {
                auto faixa = area.removeFromTop (32);
                knobs[i]->setBounds (faixa.removeFromTop (23).withSizeKeepingCentre (26, 23));
                rotulos[i]->setBounds (faixa);
            }
            limiterArea = area.removeFromTop (16).reduced (1, 1);
            area.removeFromBottom (22);
            medidorArea2 = area.removeFromRight (7).reduced (0, 6);
            medidorArea  = area.removeFromRight (7).reduced (0, 6);
            fader.setBounds (area);
        }

    private:
        void aplicarVolume()
        {
            if (auto mp = edit.getMasterVolumePlugin())
                mp->setVolumeDb ((float) knobs[0]->getValor()
                                 + (float) (fader.getValue() - 0.75) * 40.0f);
        }

        void timerCallback() override
        {
            leitor.atualizar();
            repaint (medidorArea);
            repaint (medidorArea2);
        }

        te::Edit& edit;
        te::LevelMeterPlugin* meter = nullptr;
        te::AirWindowsADClip7* limiter = nullptr;
        LeitorNivel leitor;
        juce::OwnedArray<Knob> knobs;
        juce::OwnedArray<juce::Label> rotulos;
        FaderMesa fader;
        juce::Rectangle<int> medidorArea, medidorArea2, limiterArea;
        bool tocando = false;
    };

    // Fader horizontal para o mixer compacto estilo conceito de gravação:
    // trilho escuro, capa branca com linha vermelha, como o da mesa.
    class FaderHorizontal : public juce::Slider
    {
    public:
        FaderHorizontal()
        {
            setSliderStyle (juce::Slider::LinearHorizontal);
            setRange (0.0, 1.0, 0.001);
            setValue (0.75, juce::dontSendNotification);
            setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            setDoubleClickReturnValue (true, 0.75);
        }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds().toFloat();
            auto trilho = area.withSizeKeepingCentre (area.getWidth() - 16.0f, 5.0f);
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (trilho, 2.5f);
            g.setColour (juce::Colour (0xff3b4451));
            for (int i = 0; i <= 10; ++i)
            {
                auto x = trilho.getX() + trilho.getWidth() * (float) i / 10.0f;
                g.drawLine (x, trilho.getY() - 4.0f, x, trilho.getY() - 1.0f, 1.0f);
                g.drawLine (x, trilho.getBottom() + 1.0f, x, trilho.getBottom() + 4.0f, 1.0f);
            }
            auto norm = (float) ((getValue() - getMinimum()) / (getMaximum() - getMinimum()));
            auto cx = trilho.getX() + norm * trilho.getWidth();
            auto capa = juce::Rectangle<float> (cx - 7.0f, area.getCentreY() - 11.0f, 14.0f, 22.0f);
            juce::ColourGradient grad (juce::Colours::white, capa.getX(), capa.getY(),
                                       juce::Colour (0xffb9c2cc), capa.getX(), capa.getBottom(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (capa, 3.0f);
            g.setColour (juce::Colour (0xff39414d));
            g.drawRoundedRectangle (capa, 3.0f, 1.0f);
            g.setColour (vermelho);
            g.drawLine (cx, capa.getY() + 2.0f, cx, capa.getBottom() - 2.0f, 1.6f);
        }
    };

    void desenharMedidorHorizontal (juce::Graphics& g, juce::Rectangle<int> medidor, float nivel)
    {
        g.setColour (juce::Colours::black);
        g.fillRoundedRectangle (medidor.toFloat(), 2.0f);
        auto largura = (int) ((float) medidor.getWidth() * juce::jlimit (0.0f, 1.0f, nivel));
        if (largura <= 0)
            return;
        juce::ColourGradient mg (juce::Colour (0xff76b58b), (float) medidor.getX(), 0.0f,
                                 juce::Colour (0xffdb6d60), (float) medidor.getRight(), 0.0f, false);
        mg.addColour (0.62, brasaClara);
        mg.addColour (0.82, brasa);
        g.setGradientFill (mg);
        g.fillRect (medidor.withWidth (largura));
    }

    // Fita adesiva creme com o nome da trilha, bem visível: é assim que se
    // sabe de quem é cada canal, em qualquer modo do mixer. O nome vem
    // direto da track a cada pintura; renomear remonta e atualiza na hora.
    void desenharFitaNome (juce::Graphics& g, juce::Rectangle<int> fitaArea,
                           const juce::String& nome, float tamanhoFonte = 11.0f)
    {
        g.saveState();
        g.addTransform (juce::AffineTransform::rotation (-0.012f,
                        (float) fitaArea.getCentreX(), (float) fitaArea.getCentreY()));
        g.setColour (fita);
        g.fillRoundedRectangle (fitaArea.toFloat(), 2.0f);
        g.setColour (juce::Colour (0xffd8c9a3));
        g.drawRoundedRectangle (fitaArea.toFloat().reduced (0.5f), 2.0f, 1.0f);
        g.setColour (juce::Colour (0xff2e281c));
        g.setFont (juce::FontOptions (tamanhoFonte, juce::Font::bold));
        g.drawText (nome, fitaArea.reduced (4, 0), juce::Justification::centredLeft, true);
        g.restoreState();
    }

    //======================================================================
    // Tira horizontal do mixer compacto (conceito de gravação): fita com
    // nome, volume em fader horizontal, pan, mute e solo por canal.
    class TiraHorizontal : public juce::Component,
                           private juce::Timer
    {
    public:
        static constexpr int alturaIdeal = 38;

        TiraHorizontal (te::AudioTrack& trilha, int numero)
            : track (trilha), num (numero),
              panKnob (cinza, -1.0, 1.0, 0.0)
        {
            if (auto* vp = track.getVolumePlugin())
            {
                fader.setValue (juce::jlimit (0.0, 1.0,
                    0.75 + (double) vp->getVolumeDb() / 40.0),
                    juce::dontSendNotification);
                panKnob.setValor (vp->getPan());
            }
            fader.onValueChange = [this]
            {
                if (auto* vp = track.getVolumePlugin())
                    vp->setVolumeDb ((float) (fader.getValue() - 0.75) * 40.0f);
            };
            addAndMakeVisible (fader);

            panKnob.setTooltip (u8 ("Pan"));
            panKnob.aoMudar = [this] (double v)
            {
                if (auto* vp = track.getVolumePlugin())
                    vp->setPan ((float) v);
            };
            addAndMakeVisible (panKnob);
            panRotulo = rotulo ("PAN");
            addAndMakeVisible (panRotulo);

            mute.setButtonText ("M");
            solo.setButtonText ("S");
            for (auto* b : { &mute, &solo })
            {
                b->setClickingTogglesState (true);
                estiloBotao (*b);
                addAndMakeVisible (*b);
            }
            mute.setToggleState (track.isMuted (false), juce::dontSendNotification);
            solo.setToggleState (track.isSolo (false), juce::dontSendNotification);
            mute.onClick = [this] { track.setMute (mute.getToggleState()); };
            solo.onClick = [this] { track.setSolo (solo.getToggleState()); };
            if (auto* m = garantirPlugin<te::LevelMeterPlugin> (track, true))
                leitor.ligar (m->measurer);
            startTimerHz (12);
        }

        ~TiraHorizontal() override { delete panRotulo; }

        te::AudioTrack& getTrilha() { return track; }
        void setTocando (bool t) { tocando = t; }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds();
            juce::ColourGradient grad (ferroClaro, 0.0f, 0.0f, ferro, 0.0f,
                                       (float) area.getHeight(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (area.toFloat(), 6.0f);
            g.setColour (linha);
            g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 6.0f, 1.0f);

            g.setColour (brasaClara);
            g.setFont (juce::FontOptions (9.0f, juce::Font::bold));
            g.drawText (juce::String (num), numeroArea, juce::Justification::centred);

            // Nome da trilha na fita, sincronizado com a track.
            desenharFitaNome (g, fitaArea, track.getName(), 12.0f);

            desenharMedidorHorizontal (g, medidorArea,
                juce::jmax (leitor.nivel (0), leitor.nivel (1)));
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (5, 4);
            numeroArea = area.removeFromLeft (24);
            fitaArea = area.removeFromLeft (150).reduced (0, 3);
            area.removeFromLeft (6);
            solo.setBounds (area.removeFromRight (34).reduced (1, 3));
            mute.setBounds (area.removeFromRight (34).reduced (1, 3));
            auto panArea = area.removeFromRight (44);
            panKnob.setBounds (panArea.removeFromTop (22)
                                   .withSizeKeepingCentre (20, 20));
            panRotulo->setBounds (panArea);
            medidorArea = area.removeFromBottom (7).reduced (8, 1);
            fader.setBounds (area);
        }

    private:
        void timerCallback() override { leitor.atualizar(); repaint (medidorArea); }

        te::AudioTrack& track;
        LeitorNivel leitor;
        int num;
        FaderHorizontal fader;
        Knob panKnob;
        juce::Label* panRotulo = nullptr;
        juce::TextButton mute, solo;
        juce::Rectangle<int> numeroArea, fitaArea, medidorArea;
        bool tocando = false;
    };

    // Master compacto dourado à direita do mixer horizontal.
    class MasterHorizontal : public juce::Component,
                             private juce::Timer
    {
    public:
        explicit MasterHorizontal (te::Edit& edicao)
            : edit (edicao), panKnob (cinza, -1.0, 1.0, 0.0)
        {
            if (auto mp = edit.getMasterVolumePlugin())
            {
                fader.setValue (juce::jlimit (0.0, 1.0,
                    0.75 + (double) mp->getVolumeDb() / 40.0),
                    juce::dontSendNotification);
                panKnob.setValor (mp->getPan());
            }
            fader.onValueChange = [this]
            {
                if (auto mp = edit.getMasterVolumePlugin())
                    mp->setVolumeDb ((float) (fader.getValue() - 0.75) * 40.0f);
            };
            addAndMakeVisible (fader);
            panKnob.setTooltip (u8 ("Pan do master"));
            panKnob.aoMudar = [this] (double v)
            {
                if (auto mp = edit.getMasterVolumePlugin())
                    mp->setPan ((float) v);
            };
            addAndMakeVisible (panKnob);
            panRotulo = rotulo ("PAN");
            addAndMakeVisible (panRotulo);
            for (auto* plug : edit.getMasterPluginList())
                if (auto* m = dynamic_cast<te::LevelMeterPlugin*> (plug))
                    leitor.ligar (m->measurer);
            startTimerHz (12);
        }

        ~MasterHorizontal() override { delete panRotulo; }
        void setTocando (bool t) { tocando = t; }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds();
            juce::ColourGradient grad (juce::Colour (0xff2b2418), 0.0f, 0.0f,
                                       juce::Colour (0xff171410), 0.0f,
                                       (float) area.getHeight(), false);
            g.setGradientFill (grad);
            g.fillRoundedRectangle (area.toFloat(), 6.0f);
            g.setColour (juce::Colour (0xffc9a24b));
            g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 6.0f, 1.2f);
            desenharFitaNome (g, fitaArea, "MASTER", 12.0f);
            desenharMedidorHorizontal (g, medidorArea, leitor.nivel (0));
            desenharMedidorHorizontal (g, medidorArea2, leitor.nivel (1));
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (6, 5);
            fitaArea = area.removeFromTop (24).reduced (0, 2);
            auto panArea = area.removeFromRight (44);
            panKnob.setBounds (panArea.removeFromTop (22)
                                   .withSizeKeepingCentre (20, 20));
            panRotulo->setBounds (panArea.removeFromTop (12));
            medidorArea2 = area.removeFromBottom (7).reduced (8, 1);
            medidorArea  = area.removeFromBottom (7).reduced (8, 1);
            fader.setBounds (area);
        }

    private:
        void timerCallback() override
        {
            leitor.atualizar();
            repaint (medidorArea);
            repaint (medidorArea2);
        }

        te::Edit& edit;
        LeitorNivel leitor;
        FaderHorizontal fader;
        Knob panKnob;
        juce::Label* panRotulo = nullptr;
        juce::Rectangle<int> fitaArea, medidorArea, medidorArea2;
        bool tocando = false;
    };

    //======================================================================
    // Cabeçalho de trilha na timeline: nome, armar, M/S, entrada, arquivo.
    class CabecalhoTrilha : public juce::Component
    {
    public:
        CabecalhoTrilha (te::AudioTrack& trilha, int numero,
                         const juce::StringArray& entradas)
            : track (trilha), num (numero)
        {
            nome.setText (track.getName(), juce::dontSendNotification);
            nome.setFont (juce::FontOptions (13.0f, juce::Font::bold));
            nome.setColour (juce::Label::textColourId, texto);
            nome.setEditable (false, true, false);
            nome.onEditorHide = [this]
            {
                auto novo = nome.getText().trim();
                if (novo.isNotEmpty() && novo != track.getName())
                {
                    track.setName (novo.substring (0, 24));
                    if (aoRenomear != nullptr)
                        aoRenomear();
                }
                atualizarNome();
            };
            addAndMakeVisible (nome);

            armar.setButtonText (u8 ("● ARMAR"));
            armar.setClickingTogglesState (true);
            armar.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a1512));
            armar.setColour (juce::TextButton::buttonOnColourId, vermelho);
            armar.setColour (juce::TextButton::textColourOffId, juce::Colour (0xffffb3a3));
            armar.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
            armar.onClick = [this]
            {
                if (aoArmar != nullptr
                    && ! aoArmar (armar.getToggleState(), entrada.getSelectedId() - 1))
                    armar.setToggleState (false, juce::dontSendNotification);
                repaint();
            };
            addAndMakeVisible (armar);

            mute.setButtonText ("M");
            solo.setButtonText ("S");
            fase.setButtonText (u8 ("Ø"));
            fase.setTooltip (u8 ("Inverter fase"));
            fase.setClickingTogglesState (true);
            estiloBotao (fase);
            for (auto* p : track.pluginList)
                if (auto* eq = dynamic_cast<te::EqualiserPlugin*> (p))
                {
                    fase.setToggleState (eq->phaseInvert.get(),
                                         juce::dontSendNotification);
                    break;
                }
            fase.onClick = [this]
            {
                for (auto* p : track.pluginList)
                    if (auto* eq = dynamic_cast<te::EqualiserPlugin*> (p))
                    {
                        eq->phaseInvert = fase.getToggleState();
                        break;
                    }
                if (aoFase != nullptr)
                    aoFase (fase.getToggleState());
            };
            addAndMakeVisible (fase);
            for (auto* b : { &mute, &solo })
            {
                b->setClickingTogglesState (true);
                estiloBotao (*b);
                addAndMakeVisible (*b);
            }
            mute.setToggleState (track.isMuted (false), juce::dontSendNotification);
            solo.setToggleState (track.isSolo (false), juce::dontSendNotification);
            mute.onClick = [this] { track.setMute (mute.getToggleState()); };
            solo.onClick = [this] { track.setSolo (solo.getToggleState()); };

            entrada.addItemList (entradas.isEmpty()
                                     ? juce::StringArray { u8 ("Sem entrada") }
                                     : entradas, 1);
            entrada.setSelectedId (1, juce::dontSendNotification);
            entrada.setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff232833));
            entrada.setColour (juce::ComboBox::textColourId, texto);
            entrada.onChange = [this]
            {
                if (armar.getToggleState() && aoArmar != nullptr
                    && ! aoArmar (true, entrada.getSelectedId() - 1))
                    armar.setToggleState (false, juce::dontSendNotification);
            };
            addAndMakeVisible (entrada);

            arquivo.setButtonText (u8 ("Áudio/MIDI…"));
            estiloBotao (arquivo);
            arquivo.onClick = [this] { escolherArquivo(); };
            addAndMakeVisible (arquivo);

            // FX e roteamento por faixa, estilo Reaper.
            fx.setButtonText ("FX");
            rota.setButtonText (u8 ("Rota"));
            for (auto* b : { &fx, &rota })
            {
                estiloBotao (*b);
                addAndMakeVisible (*b);
            }
            fx.onClick   = [this] { if (aoFX != nullptr) aoFX(); };
            rota.onClick = [this] { if (aoRota != nullptr) aoRota(); };

            menuTrilha.setButtonText (u8 ("⋯"));
            menuTrilha.setTooltip (u8 ("Menu da trilha: entrada, sends, armar…"));
            estiloBotao (menuTrilha);
            menuTrilha.onClick = [this] { if (aoMenu != nullptr) aoMenu(); };
            addAndMakeVisible (menuTrilha);
            remover.setButtonText (u8 ("✕"));
            estiloBotao (remover);
            remover.onClick = [this] { if (aoRemover != nullptr) aoRemover(); };
            addAndMakeVisible (remover);
        }

        std::function<bool (bool, int)> aoArmar;
        std::function<void (bool)> aoFase;
        void setArmadaVisual (bool a)
        {
            armar.setToggleState (a, juce::dontSendNotification);
            repaint();
        }
        void setFaseVisual (bool f) { fase.setToggleState (f, juce::dontSendNotification); }
        std::function<void()> aoRenomear;
        void iniciarRenomear() { nome.showEditor(); }
        void setEntrada (int indice)
        {
            entrada.setSelectedId (indice + 1, juce::dontSendNotification);
            if (armar.getToggleState() && aoArmar != nullptr
                && ! aoArmar (true, indice))
                armar.setToggleState (false, juce::dontSendNotification);
        }
        std::function<void()> aoFX;
        std::function<void()> aoMenu;
        std::function<void()> aoRota;
        std::function<void()> aoSelecionar;
        bool selecionada = false;
        void importarArquivo (const juce::File& arq)
        {
            if (arq.hasFileExtension ("mid;midi"))
                carregarMidi (arq);
            else
                carregarAudio (arq);
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu() && aoSelecionar != nullptr)
                aoSelecionar();
        }
        std::function<void()> aoRemover;
        std::function<void (const juce::String&)> aoCarregarClipe;
        te::AudioTrack& getTrilha() { return track; }
        bool estaArmada() const { return armar.getToggleState(); }
        int getEntrada() const { return entrada.getSelectedId() - 1; }
        void atualizarNome() { nome.setText (track.getName(), juce::dontSendNotification); }

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds();
            g.setColour (armar.getToggleState() ? juce::Colour (0xff2b1a17) : ferroClaro);
            g.fillRoundedRectangle (area.toFloat(), 6.0f);
            g.setColour (armar.getToggleState() ? vermelho
                         : selecionada ? brasa : linha);
            g.drawRoundedRectangle (area.toFloat().reduced (0.5f), 6.0f, 1.0f);
            g.setColour (brasaClara);
            g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
            g.drawText (juce::String (num), area.removeFromLeft (18),
                        juce::Justification::centredTop);
        }

        void resized() override
        {
            auto area = getLocalBounds().reduced (6, 4);
            area.removeFromLeft (14);
            auto linha1 = area.removeFromTop (24);
            nome.setBounds (linha1.removeFromLeft (linha1.getWidth() - 190));
            fx.setBounds (linha1.removeFromLeft (30).reduced (1));
            rota.setBounds (linha1.removeFromLeft (38).reduced (1));
            fase.setBounds (linha1.removeFromLeft (24).reduced (1));
            mute.setBounds (linha1.removeFromLeft (24).reduced (1));
            solo.setBounds (linha1.removeFromLeft (24).reduced (1));
            menuTrilha.setBounds (linha1.removeFromLeft (26).reduced (1));
            remover.setBounds (linha1.reduced (1));
            auto linha2 = area.removeFromTop (26);
            armar.setBounds (linha2.removeFromLeft (86).reduced (1));
            entrada.setBounds (linha2.reduced (1));
            arquivo.setBounds (area.removeFromTop (24).reduced (1));
        }

    private:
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
                    auto arq = fc.getResult();
                    if (! arq.existsAsFile())
                        return;
                    if (arq.hasFileExtension ("mid;midi"))
                        carregarMidi (arq);
                    else
                        carregarAudio (arq);
                });
        }

        void carregarAudio (const juce::File& arq)
        {
            juce::AudioFormatManager formatos;
            formatos.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> leitor (formatos.createReaderFor (arq));
            if (leitor == nullptr || leitor->sampleRate <= 0)
                return;
            auto duracao = (double) leitor->lengthInSamples / leitor->sampleRate;
            auto inicio = track.edit.getTransport().getPosition();
            te::ClipPosition pos;
            pos.time = tracktion::TimeRange (inicio,
                        tracktion::TimePosition::fromSeconds (inicio.inSeconds() + duracao));
            if (track.insertWaveClip (arq.getFileNameWithoutExtension(), arq, pos, true) != nullptr)
                anunciar (arq);
        }

        void carregarMidi (const juce::File& arq)
        {
            juce::FileInputStream entradaArquivo (arq);
            juce::MidiFile midi;
            if (! entradaArquivo.openedOk() || ! midi.readFrom (entradaArquivo))
                return;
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
                te::TrackItem::Type::midi, arq.getFileNameWithoutExtension(),
                tracktion::TimeRange (tracktion::TimePosition::fromSeconds (0.0), fimTempo),
                nullptr);
            auto* midiClipe = dynamic_cast<te::MidiClip*> (clipe);
            if (midiClipe == nullptr)
                return;
            for (auto& n : notas)
                midiClipe->getSequence().addNote (
                    n.pitch, tracktion::BeatPosition::fromBeats (n.inicio),
                    tracktion::BeatDuration::fromBeats (n.fim - n.inicio),
                    juce::jlimit (1, 127, n.velocidade), 0, nullptr);
            bool temInstrumento = false;
            for (auto* p : track.pluginList)
                if (p->isSynth())
                    temInstrumento = true;
            if (! temInstrumento)
                if (auto p = edit.getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {}))
                    track.pluginList.insertPlugin (*p, 0, nullptr);
            anunciar (arq);
        }

        void anunciar (const juce::File& arq)
        {
            track.setName (arq.getFileNameWithoutExtension().substring (0, 20));
            atualizarNome();
            if (aoCarregarClipe != nullptr)
                aoCarregarClipe (arq.getFileName());
        }

        te::AudioTrack& track;
        int num;
        juce::Label nome;
        juce::TextButton armar, mute, solo, arquivo, remover, fx, rota, fase, menuTrilha;
        juce::ComboBox entrada;
        std::unique_ptr<juce::FileChooser> seletor;
    };

    //======================================================================
    // Timeline: régua de compassos, faixas com clipes e playhead.
    class LinhaTempo : public juce::Component
    {
    public:
        static constexpr int alturaFaixa = 64;
        static constexpr int alturaRegua = 24;

        explicit LinhaTempo (te::Edit& edicao) : edit (edicao) {}

        std::function<void (double)> aoClicarRegua;   // segundos

        void paint (juce::Graphics& g) override
        {
            auto area = getLocalBounds();
            g.setColour (juce::Colour (0xff101318));
            g.fillRoundedRectangle (area.toFloat(), 6.0f);

            auto trilhas = te::getAudioTracks (edit);
            auto segundosVisiveis = juce::jmax (16.0, duracaoProjeto() * 1.15);
            auto pxPorSegundo = (double) area.getWidth() / segundosVisiveis;
            auto bpm = edit.tempoSequence.getBpmAt (tracktion::TimePosition::fromSeconds (0.0));
            if (bpm <= 0)
                bpm = 120.0;
            auto segundosPorCompasso = 240.0 / bpm;

            // Régua de compassos.
            auto regua = area.removeFromTop (alturaRegua);
            g.setColour (ferroClaro);
            g.fillRect (regua);
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            for (int c = 0;; ++c)
            {
                auto x = (int) ((double) c * segundosPorCompasso * pxPorSegundo);
                if (x > area.getWidth())
                    break;
                g.setColour (linha);
                g.drawVerticalLine (x, (float) regua.getY(), (float) area.getBottom());
                g.setColour (apagado);
                g.drawText (juce::String (c + 1), x + 4, regua.getY() + 4, 40, 14,
                            juce::Justification::centredLeft);
            }

            // Faixas e clipes.
            for (int i = 0; i < trilhas.size(); ++i)
            {
                auto faixa = juce::Rectangle<int> (area.getX(),
                                                   area.getY() + i * alturaFaixa,
                                                   area.getWidth(), alturaFaixa);
                g.setColour (i % 2 == 0 ? juce::Colour (0xff14181f)
                                        : juce::Colour (0xff11151b));
                g.fillRect (faixa);
                g.setColour (linha);
                g.drawHorizontalLine (faixa.getBottom() - 1, (float) faixa.getX(),
                                      (float) faixa.getRight());

                for (auto* clipe : trilhas[i]->getClips())
                {
                    auto intervalo = clipe->getEditTimeRange();
                    auto x1 = (int) (intervalo.getStart().inSeconds() * pxPorSegundo);
                    auto x2 = (int) (intervalo.getEnd().inSeconds() * pxPorSegundo);
                    auto bloco = juce::Rectangle<int> (faixa.getX() + x1, faixa.getY() + 5,
                                                       juce::jmax (14, x2 - x1),
                                                       alturaFaixa - 10);
                    bool midi = dynamic_cast<te::MidiClip*> (clipe) != nullptr;
                    g.setColour (midi ? juce::Colour (0xff274b63) : juce::Colour (0xff5a3418));
                    g.fillRoundedRectangle (bloco.toFloat(), 5.0f);
                    bool selecionado = clipe->itemID.getRawID() == clipeSelecionado;
                    g.setColour (selecionado ? juce::Colours::white
                                 : midi ? juce::Colour (0xff7fb2e8) : brasaClara);
                    g.drawRoundedRectangle (bloco.toFloat().reduced (0.5f), 5.0f,
                                            selecionado ? 2.4f : 1.0f);

                    if (! midi)
                        desenharOnda (g, clipe, bloco.reduced (3, 16));

                    g.setColour (texto);
                    g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
                    g.drawText (clipe->getName(), bloco.reduced (6, 3).withHeight (16),
                                juce::Justification::centredLeft);
                }
            }

            if (trilhas.isEmpty())
            {
                g.setColour (apagado);
                g.setFont (juce::FontOptions (16.0f));
                g.drawText (u8 ("Nenhuma trilha ainda — aperta + Adicionar trilha.\nCada trilha aceita áudio ou MIDI, e arma para gravar."),
                            area, juce::Justification::centred);
            }

            // Playhead.
            auto pos = edit.getTransport().getPosition().inSeconds();
            auto px = area.getX() + (int) (pos * pxPorSegundo);
            g.setColour (brasa);
            g.drawVerticalLine (px, (float) getLocalBounds().getY(),
                                (float) getLocalBounds().getBottom());
            juce::Path triangulo;
            triangulo.addTriangle ((float) px - 6.0f, 0.0f, (float) px + 6.0f, 0.0f,
                                   (float) px, 10.0f);
            g.fillPath (triangulo);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            auto pxPorSegundo = pixelsPorSegundo();
            if (e.y <= alturaRegua)
            {
                if (aoClicarRegua != nullptr)
                    aoClicarRegua (juce::jmax (0.0, (double) e.x / pxPorSegundo));
                return;
            }
            // Acha o clipe sob o mouse: seleciona e começa a arrastar.
            arrastando = nullptr;
            clipeSelecionado = 0;
            auto trilhas = te::getAudioTracks (edit);
            int faixaIdx = (e.y - alturaRegua) / alturaFaixa;
            if (juce::isPositiveAndBelow (faixaIdx, trilhas.size()))
                for (auto* clipe : trilhas[faixaIdx]->getClips())
                {
                    auto intervalo = clipe->getEditTimeRange();
                    auto x1 = intervalo.getStart().inSeconds() * pxPorSegundo;
                    auto x2 = intervalo.getEnd().inSeconds() * pxPorSegundo;
                    if ((double) e.x >= x1 && (double) e.x <= juce::jmax (x2, x1 + 14.0))
                    {
                        arrastando = clipe;
                        clipeSelecionado = clipe->itemID.getRawID();
                        xArrasto = e.x;
                        inicioOriginal = intervalo.getStart().inSeconds();
                        fimOriginal = intervalo.getEnd().inSeconds();
                        // Borda = aparar; Alt+borda = esticar (time-stretch).
                        bool bordaInicio = (double) e.x - x1 < 9.0;
                        bool bordaFim = x2 - (double) e.x < 9.0;
                        modoArrasto = e.mods.isAltDown() && bordaFim ? esticarFim
                                    : e.mods.isAltDown() && bordaInicio ? esticarInicio
                                    : bordaInicio ? apararInicio
                                    : bordaFim ? apararFim : mover;
                    }
                }
            repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (arrastando == nullptr)
                return;
            auto delta = (double) (e.x - xArrasto) / pixelsPorSegundo();
            auto novoInicio = juce::jmax (0.0, inicioOriginal + delta);
            if (! e.mods.isShiftDown())
            {
                // Snap no tempo (beat); Shift arrasta livre.
                auto bpm = edit.tempoSequence.getBpmAt (
                    tracktion::TimePosition::fromSeconds (0.0));
                if (bpm > 0)
                {
                    auto segPorBeat = 60.0 / bpm;
                    novoInicio = std::round (novoInicio / segPorBeat) * segPorBeat;
                }
            }
            auto fimAtual = arrastando->getEditTimeRange().getEnd().inSeconds();
            auto inicioAtual = arrastando->getEditTimeRange().getStart().inSeconds();
            if (modoArrasto == mover)
                arrastando->setStart (tracktion::TimePosition::fromSeconds (novoInicio),
                                      true, true);
            else if (modoArrasto == apararInicio)
                arrastando->setStart (tracktion::TimePosition::fromSeconds (
                                          juce::jmin (novoInicio, fimAtual - 0.05)),
                                      true, false);
            else if (modoArrasto == apararFim)
                arrastando->setEnd (tracktion::TimePosition::fromSeconds (
                                        juce::jmax (inicioOriginal + delta,
                                                    inicioAtual + 0.05)),
                                    true);
            else
            {
                // Esticar/encolher com time-stretch, mantendo o tom.
                if (auto* audio = dynamic_cast<te::AudioClipBase*> (arrastando))
                    audio->setTimeStretchMode (te::TimeStretcher::defaultMode);
                double desejado = modoArrasto == esticarFim
                    ? juce::jmax (0.1, (fimOriginal - inicioOriginal) + delta)
                    : juce::jmax (0.1, (fimOriginal - inicioOriginal) - delta);
                double atual = juce::jmax (0.01, fimAtual - inicioAtual);
                auto pivo = modoArrasto == esticarFim
                    ? tracktion::TimePosition::fromSeconds (inicioAtual)
                    : tracktion::TimePosition::fromSeconds (fimAtual);
                arrastando->rescale (pivo, desejado / atual);
            }
            repaint();
        }

        void mouseUp (const juce::MouseEvent&) override { arrastando = nullptr; }

        // Duplo clique no clipe corta na posição clicada.
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (e.y <= alturaRegua)
                return;
            cortarEm ((double) e.x / pixelsPorSegundo());
        }

        bool cortarEm (double segundos)
        {
            for (auto* trilha : te::getAudioTracks (edit))
                for (auto* clipe : trilha->getClips())
                {
                    auto intervalo = clipe->getEditTimeRange();
                    if (segundos > intervalo.getStart().inSeconds() + 0.01
                        && segundos < intervalo.getEnd().inSeconds() - 0.01
                        && (clipeSelecionado == 0
                            || clipe->itemID.getRawID() == clipeSelecionado))
                    {
                        trilha->splitClip (*clipe,
                            tracktion::TimePosition::fromSeconds (segundos));
                        repaint();
                        return true;
                    }
                }
            return false;
        }

        te::Clip* clipeSelecionadoPtr()
        {
            for (auto* trilha : te::getAudioTracks (edit))
                for (auto* clipe : trilha->getClips())
                    if (clipe->itemID.getRawID() == clipeSelecionado)
                        return clipe;
            return nullptr;
        }

    private:
        double duracaoProjeto()
        {
            double fim = 0.0;
            for (auto* t : te::getAudioTracks (edit))
                for (auto* c : t->getClips())
                    fim = juce::jmax (fim, c->getEditTimeRange().getEnd().inSeconds());
            return fim;
        }

        // Forma de onda simples: picos lidos do arquivo, com cache.
        void desenharOnda (juce::Graphics& g, te::Clip* clipe,
                           juce::Rectangle<int> area)
        {
            auto* onda = dynamic_cast<te::WaveAudioClip*> (clipe);
            if (onda == nullptr || area.getWidth() < 8 || area.getHeight() < 6)
                return;
            auto arquivo = onda->getCurrentSourceFile();
            auto chave = arquivo.getFullPathName();
            auto it = cachePicos.find (chave);
            if (it == cachePicos.end())
            {
                std::vector<float> picos;
                juce::AudioFormatManager formatos;
                formatos.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> leitor (
                    formatos.createReaderFor (arquivo));
                if (leitor != nullptr && leitor->lengthInSamples > 0)
                {
                    const int numPicos = 600;
                    juce::AudioBuffer<float> buffer (1, 4096);
                    for (int i = 0; i < numPicos; ++i)
                    {
                        auto inicio = leitor->lengthInSamples * i / numPicos;
                        auto quantos = (int) std::min<long long> (
                            4096LL, (long long) (leitor->lengthInSamples / numPicos + 1));
                        leitor->read (&buffer, 0, quantos, inicio, true, false);
                        float pico = 0.0f;
                        for (int s = 0; s < quantos; ++s)
                            pico = juce::jmax (pico, std::abs (buffer.getSample (0, s)));
                        picos.push_back (pico);
                    }
                }
                it = cachePicos.emplace (chave, std::move (picos)).first;
            }
            auto& picos = it->second;
            if (picos.empty())
                return;
            g.setColour (brasaClara.withAlpha (0.85f));
            auto meio = (float) area.getCentreY();
            auto metade = (float) area.getHeight() * 0.5f;
            for (int x = 0; x < area.getWidth(); ++x)
            {
                auto idx = (size_t) juce::jlimit (0, (int) picos.size() - 1,
                                x * (int) picos.size() / juce::jmax (1, area.getWidth()));
                auto h = juce::jmax (1.0f, picos[idx] * metade);
                g.drawVerticalLine (area.getX() + x, meio - h, meio + h);
            }
        }

        double pixelsPorSegundo()
        {
            auto segundosVisiveis = juce::jmax (16.0, duracaoProjeto() * 1.15);
            return (double) juce::jmax (1, getWidth()) / segundosVisiveis;
        }

        te::Edit& edit;
        te::Clip* arrastando = nullptr;
        uint64_t clipeSelecionado = 0;
        int xArrasto = 0;
        double inicioOriginal = 0.0, fimOriginal = 0.0;
        enum ModoArrasto { mover, apararInicio, apararFim, esticarInicio, esticarFim };
        ModoArrasto modoArrasto = mover;
        std::map<juce::String, std::vector<float>> cachePicos;
    };


    //======================================================================
    // Configurações de áudio e MIDI: driver, interface, taxa, buffer,
    // entradas MIDI liga/desliga e saídas MIDI listadas.
    class TelaConfiguracoes : public juce::Component
    {
    public:
        std::function<void()> aoAplicar;

        explicit TelaConfiguracoes (te::Engine& motor) : engine (motor)
        {
            setSize (560, 560);
            auto& adm = engine.getDeviceManager().deviceManager;
            auto setup = adm.getAudioDeviceSetup();

            auto rotulo = [this] (juce::Label& l, const char* textoRotulo)
            {
                l.setText (u8 (textoRotulo), juce::dontSendNotification);
                l.setColour (juce::Label::textColourId, apagado);
                l.setFont (juce::FontOptions (12.0f, juce::Font::bold));
                addAndMakeVisible (l);
            };
            rotulo (rotTipo, "Driver de áudio");
            rotulo (rotEntrada, "Interface de entrada");
            rotulo (rotSaida, "Interface de saída");
            rotulo (rotTaxa, "Taxa de amostragem");
            rotulo (rotBuffer, "Tamanho do buffer");
            rotulo (rotMidiIn, "Entradas MIDI");
            rotulo (rotMidiOut, "Saídas MIDI");

            for (auto* tipo : adm.getAvailableDeviceTypes())
                tipoCombo.addItem (tipo->getTypeName(),
                                   tipoCombo.getNumItems() + 1);
            selecionarTexto (tipoCombo, adm.getCurrentAudioDeviceType());
            tipoCombo.onChange = [this] { preencherInterfaces(); };
            addAndMakeVisible (tipoCombo);

            for (auto* combo : { &entradaCombo, &saidaCombo, &taxaCombo, &bufferCombo })
            {
                combo->setColour (juce::ComboBox::backgroundColourId,
                                  juce::Colour (0xff232833));
                combo->setColour (juce::ComboBox::textColourId, texto);
                addAndMakeVisible (*combo);
            }
            tipoCombo.setColour (juce::ComboBox::backgroundColourId,
                                 juce::Colour (0xff232833));
            tipoCombo.setColour (juce::ComboBox::textColourId, texto);
            preencherInterfaces();
            selecionarTexto (entradaCombo, setup.inputDeviceName);
            selecionarTexto (saidaCombo, setup.outputDeviceName);
            preencherTaxasBuffers (setup.sampleRate, setup.bufferSize);

            auto& dm = engine.getDeviceManager();
            for (auto& midi : dm.getMidiInDevices())
                if (midi != nullptr)
                {
                    auto* b = new juce::ToggleButton (midi->getName());
                    b->setToggleState (midi->isEnabled(), juce::dontSendNotification);
                    b->setColour (juce::ToggleButton::textColourId, texto);
                    auto disp = midi;
                    b->onClick = [disp, b] { disp->setEnabled (b->getToggleState()); };
                    midiIns.add (b);
                    addAndMakeVisible (b);
                }
            if (midiIns.isEmpty())
            {
                auto* b = new juce::ToggleButton (u8 ("Nenhuma entrada MIDI encontrada"));
                b->setEnabled (false);
                b->setColour (juce::ToggleButton::textColourId, apagado);
                midiIns.add (b);
                addAndMakeVisible (b);
            }
            for (int i = 0; i < dm.getNumMidiOutDevices(); ++i)
                if (auto* saida = dm.getMidiOutDevice (i))
                {
                    auto* b = new juce::ToggleButton (saida->getName());
                    b->setToggleState (saida->isEnabled(), juce::dontSendNotification);
                    b->setColour (juce::ToggleButton::textColourId, texto);
                    b->onClick = [saida, b] { saida->setEnabled (b->getToggleState()); };
                    midiOuts.add (b);
                    addAndMakeVisible (b);
                }
            if (midiOuts.isEmpty())
            {
                auto* b = new juce::ToggleButton (u8 ("Nenhuma saída MIDI encontrada"));
                b->setEnabled (false);
                b->setColour (juce::ToggleButton::textColourId, apagado);
                midiOuts.add (b);
                addAndMakeVisible (b);
            }

            aplicar.setButtonText ("Aplicar");
            estiloBotao (aplicar, true);
            aplicar.onClick = [this] { aplicarConfiguracao(); };
            addAndMakeVisible (aplicar);
            mensagem.setColour (juce::Label::textColourId, brasaClara);
            addAndMakeVisible (mensagem);
        }

        void paint (juce::Graphics& g) override { g.fillAll (ferro); }

        void resized() override
        {
            auto area = getLocalBounds().reduced (16);
            auto linhaCombo = [&area] (juce::Label& r, juce::ComboBox& c)
            {
                r.setBounds (area.removeFromTop (18));
                c.setBounds (area.removeFromTop (30).reduced (0, 2));
                area.removeFromTop (6);
            };
            linhaCombo (rotTipo, tipoCombo);
            linhaCombo (rotEntrada, entradaCombo);
            linhaCombo (rotSaida, saidaCombo);
            auto metade = area.removeFromTop (54);
            auto esq = metade.removeFromLeft (metade.getWidth() / 2);
            rotTaxa.setBounds (esq.removeFromTop (18));
            taxaCombo.setBounds (esq.reduced (0, 2));
            rotBuffer.setBounds (metade.removeFromTop (18));
            bufferCombo.setBounds (metade.reduced (0, 2));
            rotMidiIn.setBounds (area.removeFromTop (18));
            for (auto* b : midiIns)
                b->setBounds (area.removeFromTop (24));
            area.removeFromTop (6);
            rotMidiOut.setBounds (area.removeFromTop (18));
            for (auto* b : midiOuts)
                b->setBounds (area.removeFromTop (24));
            auto rodape = area.removeFromBottom (40);
            aplicar.setBounds (rodape.removeFromRight (120).reduced (2));
            mensagem.setBounds (rodape);
        }

    private:
        static void selecionarTexto (juce::ComboBox& combo, const juce::String& valor)
        {
            for (int i = 0; i < combo.getNumItems(); ++i)
                if (combo.getItemText (i) == valor)
                {
                    combo.setSelectedItemIndex (i, juce::dontSendNotification);
                    return;
                }
            if (combo.getNumItems() > 0)
                combo.setSelectedItemIndex (0, juce::dontSendNotification);
        }

        juce::AudioIODeviceType* tipoAtual()
        {
            auto& adm = engine.getDeviceManager().deviceManager;
            for (auto* tipo : adm.getAvailableDeviceTypes())
                if (tipo->getTypeName() == tipoCombo.getText())
                    return tipo;
            return nullptr;
        }

        void preencherInterfaces()
        {
            entradaCombo.clear (juce::dontSendNotification);
            saidaCombo.clear (juce::dontSendNotification);
            if (auto* tipo = tipoAtual())
            {
                tipo->scanForDevices();
                entradaCombo.addItemList (tipo->getDeviceNames (true), 1);
                saidaCombo.addItemList (tipo->getDeviceNames (false), 1);
            }
            if (entradaCombo.getNumItems() > 0)
                entradaCombo.setSelectedItemIndex (0, juce::dontSendNotification);
            if (saidaCombo.getNumItems() > 0)
                saidaCombo.setSelectedItemIndex (0, juce::dontSendNotification);
            auto setup = engine.getDeviceManager().deviceManager.getAudioDeviceSetup();
            preencherTaxasBuffers (setup.sampleRate, setup.bufferSize);
        }

        void preencherTaxasBuffers (double taxaAtual, int bufferAtual)
        {
            taxaCombo.clear (juce::dontSendNotification);
            bufferCombo.clear (juce::dontSendNotification);
            juce::Array<double> taxas { 44100.0, 48000.0, 88200.0, 96000.0 };
            juce::Array<int> buffers { 64, 128, 256, 512, 1024, 2048 };
            if (auto* disp = engine.getDeviceManager().deviceManager.getCurrentAudioDevice())
            {
                auto disponiveis = disp->getAvailableSampleRates();
                if (! disponiveis.isEmpty())
                    taxas = disponiveis;
                auto tamanhos = disp->getAvailableBufferSizes();
                if (! tamanhos.isEmpty())
                    buffers = tamanhos;
            }
            for (auto taxa : taxas)
                taxaCombo.addItem (juce::String ((int) taxa) + " Hz",
                                   taxaCombo.getNumItems() + 1);
            for (auto buffer : buffers)
                bufferCombo.addItem (juce::String (buffer),
                                     bufferCombo.getNumItems() + 1);
            selecionarTexto (taxaCombo, juce::String ((int) taxaAtual) + " Hz");
            selecionarTexto (bufferCombo, juce::String (bufferAtual));
        }

        void aplicarConfiguracao()
        {
            auto& adm = engine.getDeviceManager().deviceManager;
            if (tipoCombo.getText().isNotEmpty()
                && tipoCombo.getText() != adm.getCurrentAudioDeviceType())
                adm.setCurrentAudioDeviceType (tipoCombo.getText(), true);
            auto setup = adm.getAudioDeviceSetup();
            setup.inputDeviceName = entradaCombo.getText();
            setup.outputDeviceName = saidaCombo.getText();
            setup.sampleRate = taxaCombo.getText().getDoubleValue();
            setup.bufferSize = bufferCombo.getText().getIntValue();
            // Todos os canais físicos de entrada habilitados: é assim
            // que o Canal 1/2 da placa aparece de verdade na trilha.
            setup.useDefaultInputChannels = false;
            setup.useDefaultOutputChannels = false;
            setup.inputChannels.clear();
            setup.outputChannels.clear();
            int numEntradas = 2, numSaidas = 2;
            if (auto* tipo = tipoAtual())
                if (auto temp = std::unique_ptr<juce::AudioIODevice> (
                        tipo->createDevice (saidaCombo.getText(),
                                            entradaCombo.getText())))
                {
                    numEntradas = juce::jmax (1, temp->getInputChannelNames().size());
                    numSaidas = juce::jmax (1, temp->getOutputChannelNames().size());
                }
            for (int c = 0; c < numEntradas; ++c)
                setup.inputChannels.setBit (c);
            for (int c = 0; c < juce::jmin (2, numSaidas); ++c)
                setup.outputChannels.setBit (c);
            auto erro = adm.setAudioDeviceSetup (setup, true);
            engine.getDeviceManager().saveSettings();
            mensagem.setText (erro.isEmpty() ? u8 ("Aplicado.")
                                             : u8 ("Erro: ") + erro,
                              juce::dontSendNotification);
            if (aoAplicar != nullptr)
                aoAplicar();
        }

        te::Engine& engine;
        juce::Label rotTipo, rotEntrada, rotSaida, rotTaxa, rotBuffer;
        juce::Label rotMidiIn, rotMidiOut, mensagem;
        juce::ComboBox tipoCombo, entradaCombo, saidaCombo, taxaCombo, bufferCombo;
        juce::OwnedArray<juce::ToggleButton> midiIns, midiOuts;
        juce::TextButton aplicar;
    };

    //======================================================================
    // Tela de trabalho: transporte, timeline, mesa.
    //======================================================================
    // Cadeia de plugins da faixa, estilo Reaper: lista, liga/desliga,
    // remove e adiciona internos. VST3 externo entra na rodada de
    // plugins; o lugar já está reservado na lista de adicionar.
    int indiceAntesDoVolume (te::AudioTrack& trilha)
    {
        int i = 0;
        for (auto* plug : trilha.pluginList)
        {
            if (dynamic_cast<te::VolumeAndPanPlugin*> (plug) != nullptr)
                return i;
            ++i;
        }
        return i;
    }

    class JanelaFX : public juce::Component
    {
    public:
        explicit JanelaFX (te::AudioTrack& trilha) : track (trilha)
        {
            titulo.setText (u8 ("FX — ") + track.getName(), juce::dontSendNotification);
            titulo.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            titulo.setColour (juce::Label::textColourId, texto);
            addAndMakeVisible (titulo);
            nota.setText (u8 ("EQ e compressor da tira são fixos (dá para desligar). "
                              "VST3 externo chega na rodada de plugins."),
                          juce::dontSendNotification);
            nota.setColour (juce::Label::textColourId, apagado);
            nota.setFont (juce::FontOptions (11.0f));
            addAndMakeVisible (nota);

            struct Novo { const char* rotulo; const char* tipo; };
            const Novo novos[] = {
                { "+ EQ",      te::EqualiserPlugin::xmlTypeName },
                { "+ Comp",    te::CompressorPlugin::xmlTypeName },
                { "+ Salão",   te::ReverbPlugin::xmlTypeName },
                { "+ Eco",     te::DelayPlugin::xmlTypeName },
                { "+ Chorus",  te::ChorusPlugin::xmlTypeName },
                { "+ Phaser",  te::PhaserPlugin::xmlTypeName },
                { "+ Salão",   te::ReverbPlugin::xmlTypeName },
                { "+ Eco",     te::DelayPlugin::xmlTypeName },
                { "+ Chorus",  te::ChorusPlugin::xmlTypeName },
            };
            for (auto& n : novos)
            {
                auto* b = new juce::TextButton (u8 (n.rotulo));
                estiloBotao (*b);
                auto tipo = juce::String (n.tipo);
                b->onClick = [this, tipo] { adicionar (tipo); };
                botoesNovos.add (b);
                addAndMakeVisible (b);
            }
            auto* vst = new juce::TextButton (u8 ("+ VST3 externo…"));
            estiloBotao (*vst);
            vst->setEnabled (false);
            botoesNovos.add (vst);
            addAndMakeVisible (vst);

            fechar.setButtonText ("Fechar");
            estiloBotao (fechar, true);
            fechar.onClick = [this]
            {
                if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (0);
                if (aoFechar != nullptr)
                    aoFechar();
            };
            addAndMakeVisible (fechar);
            reconstruir();
            setSize (460, 420);
        }

        std::function<void()> aoFechar;

        void paint (juce::Graphics& g) override { g.fillAll (ferro); }

        void resized() override
        {
            auto area = getLocalBounds().reduced (12);
            titulo.setBounds (area.removeFromTop (26));
            nota.setBounds (area.removeFromTop (30));
            auto rodape = area.removeFromBottom (36);
            fechar.setBounds (rodape.removeFromRight (110).reduced (2));
            auto novosArea = area.removeFromBottom (40);
            for (auto* b : botoesNovos)
                b->setBounds (novosArea.removeFromLeft (novosArea.getWidth()
                                  / juce::jmax (1, botoesNovos.size())).reduced (2));
            for (auto& itemFx : linhas)
                itemFx->setBounds (area.removeFromTop (34).reduced (0, 2));
        }

    private:
        struct Linha : public juce::Component
        {
            juce::ToggleButton ligado;
            juce::Label nome;
            juce::TextButton remover;
            Linha (const juce::String& n, bool on, bool podeRemover)
            {
                ligado.setToggleState (on, juce::dontSendNotification);
                addAndMakeVisible (ligado);
                nome.setText (n, juce::dontSendNotification);
                nome.setColour (juce::Label::textColourId, texto);
                addAndMakeVisible (nome);
                remover.setButtonText (u8 ("Remover"));
                estiloBotao (remover);
                remover.setEnabled (podeRemover);
                addAndMakeVisible (remover);
            }
            void resized() override
            {
                auto area = getLocalBounds();
                ligado.setBounds (area.removeFromLeft (30));
                remover.setBounds (area.removeFromRight (96).reduced (2));
                nome.setBounds (area);
            }
        };

        void adicionar (const juce::String& tipo)
        {
            if (auto plug = track.edit.getPluginCache().createNewPlugin (tipo, {}))
                track.pluginList.insertPlugin (*plug, indiceAntesDoVolume (track), nullptr);
            reconstruir();
        }

        void reconstruir()
        {
            linhas.clear();
            bool viuEq = false, viuComp = false, viuSat = false;
            for (auto* plug : track.pluginList)
            {
                if (dynamic_cast<te::VolumeAndPanPlugin*> (plug) != nullptr
                    || dynamic_cast<te::LevelMeterPlugin*> (plug) != nullptr
                    || dynamic_cast<te::AirWindowsHighpass*> (plug) != nullptr
                    || dynamic_cast<te::AirWindowsHighpass2*> (plug) != nullptr
                    || dynamic_cast<te::AirWindowsLowpass*> (plug) != nullptr
                    || dynamic_cast<te::AirWindowsLowpass2*> (plug) != nullptr)
                    continue;
                bool daTira = false;
                if (dynamic_cast<te::EqualiserPlugin*> (plug) != nullptr && ! viuEq)
                { viuEq = true; daTira = true; }
                if (dynamic_cast<te::CompressorPlugin*> (plug) != nullptr && ! viuComp)
                { viuComp = true; daTira = true; }
                if (dynamic_cast<te::AirWindowsDrive*> (plug) != nullptr && ! viuSat)
                { viuSat = true; daTira = true; }
                auto* itemFx = new Linha (plug->getName() + (daTira ? u8 (" (da tira)") : ""),
                                         plug->isEnabled(), ! daTira);
                itemFx->ligado.onClick = [plug, itemFx]
                { plug->setEnabled (itemFx->ligado.getToggleState()); };
                itemFx->remover.onClick = [this, plug]
                {
                    plug->deleteFromParent();
                    reconstruir();
                };
                linhas.add (itemFx);
                addAndMakeVisible (itemFx);
            }
            resized();
            repaint();
        }

        te::AudioTrack& track;
        juce::Label titulo, nota;
        juce::OwnedArray<Linha> linhas;
        juce::OwnedArray<juce::TextButton> botoesNovos;
        juce::TextButton fechar;
    };

    //======================================================================
    // Roteamento da faixa, estilo Reaper/Ardour: saída principal, sends
    // para barramentos auxiliares (AuxSend de verdade) com nível, e
    // retorno de barramento nesta faixa (AuxReturn) para ela virar a
    // faixa do efeito compartilhado.
    class JanelaRota : public juce::Component
    {
    public:
        JanelaRota (te::AudioTrack& trilha, const juce::StringArray& barramentos)
            : track (trilha), buses (barramentos)
        {
            titulo.setText (u8 ("Roteamento — ") + track.getName(),
                            juce::dontSendNotification);
            titulo.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            titulo.setColour (juce::Label::textColourId, texto);
            addAndMakeVisible (titulo);
            nota.setText (u8 ("Saída principal: Master. Send manda uma cópia para o "
                              "barramento; a faixa que tiver o retorno dele recebe "
                              "(ponha o Salão/Eco nela pelo botão FX)."),
                          juce::dontSendNotification);
            nota.setColour (juce::Label::textColourId, apagado);
            nota.setFont (juce::FontOptions (11.0f));
            addAndMakeVisible (nota);

            for (int i = 0; i < buses.size(); ++i)
            {
                auto* itemBus = new LinhaBus (buses[i]);
                auto bus = i;
                auto* send = acharSend (bus);
                itemBus->send.setToggleState (send != nullptr, juce::dontSendNotification);
                itemBus->nivel.setValue (send != nullptr ? send->getGainDb() : -12.0,
                                       juce::dontSendNotification);
                itemBus->nivel.setEnabled (send != nullptr);
                itemBus->retorno.setToggleState (acharRetorno (bus) != nullptr,
                                               juce::dontSendNotification);
                itemBus->send.onClick = [this, itemBus, bus]
                {
                    if (itemBus->send.getToggleState())
                    {
                        if (auto plug = track.edit.getPluginCache().createNewPlugin (
                                te::AuxSendPlugin::xmlTypeName, {}))
                        {
                            track.pluginList.insertPlugin (
                                *plug, indiceAntesDoVolume (track), nullptr);
                            if (auto* s = dynamic_cast<te::AuxSendPlugin*> (plug.get()))
                            {
                                s->busNumber = bus;
                                s->setGainDb ((float) itemBus->nivel.getValue());
                            }
                        }
                    }
                    else if (auto* s = acharSend (bus))
                        s->deleteFromParent();
                    itemBus->nivel.setEnabled (itemBus->send.getToggleState());
                };
                itemBus->nivel.onValueChange = [this, itemBus, bus]
                {
                    if (auto* s = acharSend (bus))
                        s->setGainDb ((float) itemBus->nivel.getValue());
                };
                itemBus->retorno.onClick = [this, itemBus, bus]
                {
                    if (itemBus->retorno.getToggleState())
                    {
                        if (auto plug = track.edit.getPluginCache().createNewPlugin (
                                te::AuxReturnPlugin::xmlTypeName, {}))
                        {
                            track.pluginList.insertPlugin (*plug, 0, nullptr);
                            if (auto* r = dynamic_cast<te::AuxReturnPlugin*> (plug.get()))
                                r->busNumber = bus;
                        }
                    }
                    else if (auto* r = acharRetorno (bus))
                        r->deleteFromParent();
                };
                linhas.add (itemBus);
                addAndMakeVisible (itemBus);
            }

            fechar.setButtonText ("Fechar");
            estiloBotao (fechar, true);
            fechar.onClick = [this]
            {
                if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (0);
            };
            addAndMakeVisible (fechar);
            setSize (520, 360);
        }

        void paint (juce::Graphics& g) override { g.fillAll (ferro); }

        void resized() override
        {
            auto area = getLocalBounds().reduced (12);
            titulo.setBounds (area.removeFromTop (26));
            nota.setBounds (area.removeFromTop (44));
            auto cab = area.removeFromTop (20);
            cab.removeFromLeft (150);
            auto fonte = juce::FontOptions (10.0f, juce::Font::bold);
            (void) fonte;
            for (auto* itemBus : linhas)
                itemBus->setBounds (area.removeFromTop (40).reduced (0, 3));
            fechar.setBounds (area.removeFromBottom (36)
                                   .removeFromRight (110).reduced (2));
        }

    private:
        struct LinhaBus : public juce::Component
        {
            juce::Label nome;
            juce::ToggleButton send, retorno;
            juce::Slider nivel;
            explicit LinhaBus (const juce::String& n)
            {
                nome.setText (n, juce::dontSendNotification);
                nome.setFont (juce::FontOptions (13.0f, juce::Font::bold));
                nome.setColour (juce::Label::textColourId, brasaClara);
                addAndMakeVisible (nome);
                send.setButtonText ("Send");
                retorno.setButtonText ("Retorno aqui");
                addAndMakeVisible (send);
                addAndMakeVisible (retorno);
                nivel.setSliderStyle (juce::Slider::LinearHorizontal);
                nivel.setRange (-40.0, 6.0, 0.5);
                nivel.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20);
                nivel.setTextValueSuffix (" dB");
                addAndMakeVisible (nivel);
            }
            void resized() override
            {
                auto area = getLocalBounds();
                nome.setBounds (area.removeFromLeft (110));
                send.setBounds (area.removeFromLeft (70));
                nivel.setBounds (area.removeFromLeft (200));
                retorno.setBounds (area);
            }
        };

        te::AuxSendPlugin* acharSend (int bus)
        {
            for (auto* plug : track.pluginList)
                if (auto* s = dynamic_cast<te::AuxSendPlugin*> (plug))
                    if (s->getBusNumber() == bus)
                        return s;
            return nullptr;
        }

        te::AuxReturnPlugin* acharRetorno (int bus)
        {
            for (auto* plug : track.pluginList)
                if (auto* r = dynamic_cast<te::AuxReturnPlugin*> (plug))
                    if (r->busNumber.get() == bus)
                        return r;
            return nullptr;
        }

        te::AudioTrack& track;
        juce::StringArray buses;
        juce::Label titulo, nota;
        juce::OwnedArray<LinhaBus> linhas;
        juce::TextButton fechar;
    };


    //======================================================================
    // EQ em modo gráfico: curva desenhada a partir do próprio
    // EqualiserPlugin (getDBGainAtFrequency) e controles por banda
    // (frequência, ganho, Q). São os mesmos parâmetros dos knobs da
    // tira: mexer num lado aparece no outro.
    class JanelaEQ : public juce::Component,
                     private juce::Timer
    {
    public:
        explicit JanelaEQ (te::AudioTrack& trilha) : track (trilha)
        {
            // Desenho do TRACO (EQ oficial futuro): HP/LP de esquina nas
            // pontas, nós arrastáveis, Shift = Q, duplo clique reseta.
            for (auto* plug : track.pluginList)
            {
                if (eq == nullptr)
                    eq = dynamic_cast<te::EqualiserPlugin*> (plug);
                if (hp1 == nullptr) hp1 = dynamic_cast<te::AirWindowsHighpass*> (plug);
                if (hp2 == nullptr) hp2 = dynamic_cast<te::AirWindowsHighpass2*> (plug);
                if (lp1 == nullptr) lp1 = dynamic_cast<te::AirWindowsLowpass*> (plug);
                if (lp2 == nullptr) lp2 = dynamic_cast<te::AirWindowsLowpass2*> (plug);
                if (deess == nullptr) deess = dynamic_cast<te::AirWindowsDeEss*> (plug);
                if (auto* e = dynamic_cast<te::EqualiserPlugin*> (plug))
                    if (e != eq && eq2 == nullptr)
                        eq2 = e;
            }
            if (eq2 == nullptr)
                if (auto plug = track.edit.getPluginCache().createNewPlugin (
                        te::EqualiserPlugin::xmlTypeName, {}))
                {
                    track.pluginList.insertPlugin (*plug,
                        indiceAntesDoVolume (track), nullptr);
                    eq2 = dynamic_cast<te::EqualiserPlugin*> (plug.get());
                    if (eq2 != nullptr)
                    {
                        eq2->setEnabled (true);
                        eq2->setMidFreq1 (4000.0f);
                        eq2->setMidGain1 (0.0f);
                    }
                }
            if (deess == nullptr)
                if (auto plug = track.edit.getPluginCache().createNewPlugin (
                        te::AirWindowsDeEss::xmlTypeName, {}))
                {
                    track.pluginList.insertPlugin (*plug,
                        indiceAntesDoVolume (track), nullptr);
                    deess = dynamic_cast<te::AirWindowsDeEss*> (plug.get());
                    if (deess != nullptr)
                        deess->setEnabled (false);
                }

            titulo.setText (u8 ("TRACO — ") + track.getName(),
                            juce::dontSendNotification);
            titulo.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            titulo.setColour (juce::Label::textColourId, texto);
            addAndMakeVisible (titulo);
            nota.setText (u8 ("Arrasta os nós (HP · bandas · LP). Shift-arrasto muda o Q; "
                              "duplo clique reseta o nó. HP/LP 12 ou 24 dB/oitava."),
                          juce::dontSendNotification);
            nota.setColour (juce::Label::textColourId, apagado);
            nota.setFont (juce::FontOptions (11.0f));
            addAndMakeVisible (nota);
            addAndMakeVisible (curva);

            struct Def { const char* nome; };
            const Def defs[] = { { "Grave" }, { "Médio 1" }, { "Médio 2" },
                                 { "Presença" }, { "Agudo" } };
            for (int i = 0; i < 5; ++i)
            {
                auto* b = new Banda();
                b->nome.setText (u8 (defs[i].nome), juce::dontSendNotification);
                b->nome.setFont (juce::FontOptions (12.0f, juce::Font::bold));
                b->nome.setColour (juce::Label::textColourId, brasaClara);
                addAndMakeVisible (b->nome);
                preparar (b->freq, 20.0, 20000.0, " Hz");
                b->freq.setSkewFactorFromMidPoint (1000.0);
                preparar (b->ganho, -18.0, 18.0, " dB");
                preparar (b->q, 0.1, 4.0, "");
                b->q.setSkewFactorFromMidPoint (0.7);
                for (auto* sl : { &b->freq, &b->ganho, &b->q })
                {
                    addAndMakeVisible (*sl);
                    sl->onValueChange = [this, i] { aplicar (i); };
                }
                bandas.add (b);
            }
            auto prepararCorte = [this] (juce::Label& nome, const char* textoNome,
                                         juce::ToggleButton& liga,
                                         juce::Slider& freq,
                                         juce::TextButton& inclinacao,
                                         double freqPadrao)
            {
                nome.setText (u8 (textoNome), juce::dontSendNotification);
                nome.setFont (juce::FontOptions (12.0f, juce::Font::bold));
                nome.setColour (juce::Label::textColourId, brasaClara);
                addAndMakeVisible (nome);
                liga.setButtonText (u8 ("liga"));
                liga.setColour (juce::ToggleButton::textColourId, texto);
                liga.onClick = [this] { aplicarCortes(); };
                addAndMakeVisible (liga);
                preparar (freq, 20.0, 20000.0, " Hz");
                freq.setSkewFactorFromMidPoint (1000.0);
                freq.setValue (freqPadrao, juce::dontSendNotification);
                freq.setDoubleClickReturnValue (true, freqPadrao);
                freq.onValueChange = [this] { aplicarCortes(); };
                addAndMakeVisible (freq);
                inclinacao.setButtonText ("12 dB/oct");
                inclinacao.setClickingTogglesState (true);
                estiloBotao (inclinacao);
                inclinacao.onClick = [this, &inclinacao]
                {
                    inclinacao.setButtonText (inclinacao.getToggleState()
                                                  ? "24 dB/oct" : "12 dB/oct");
                    aplicarCortes();
                };
                addAndMakeVisible (inclinacao);
            };
            prepararCorte (hpNome, "HP passa-alta", hpLiga, hpFreq, hpInclinacao, 80.0);
            prepararCorte (lpNome, "LP passa-baixa", lpLiga, lpFreq, lpInclinacao, 14000.0);
            curva.aoMudarNo = [this] (int no, double freq, double ganho, double deltaQ)
            {
                if (no == 0)
                {
                    hpLiga.setToggleState (true, juce::dontSendNotification);
                    hpFreq.setValue (freq, juce::dontSendNotification);
                    aplicarCortes();
                }
                else if (no == 6)
                {
                    lpLiga.setToggleState (true, juce::dontSendNotification);
                    lpFreq.setValue (freq, juce::dontSendNotification);
                    aplicarCortes();
                }
                else
                {
                    auto* b = bandas[no - 1];
                    b->freq.setValue (freq, juce::dontSendNotification);
                    if (deltaQ != 0.0)
                        b->q.setValue (juce::jlimit (0.1, 4.0,
                            b->q.getValue() * std::pow (2.0, deltaQ)),
                            juce::dontSendNotification);
                    else
                        b->ganho.setValue (ganho, juce::dontSendNotification);
                    aplicar (no - 1);
                }
            };
            curva.aoResetarNo = [this] (int no)
            {
                if (no == 0)      { hpLiga.setToggleState (false, juce::dontSendNotification); aplicarCortes(); }
                else if (no == 6) { lpLiga.setToggleState (false, juce::dontSendNotification); aplicarCortes(); }
                else { bandas[no - 1]->ganho.setValue (0.0, juce::dontSendNotification); aplicar (no - 1); }
            };
            deessNome.setText (u8 ("De-esser"), juce::dontSendNotification);
            deessNome.setFont (juce::FontOptions (12.0f, juce::Font::bold));
            deessNome.setColour (juce::Label::textColourId, brasaClara);
            addAndMakeVisible (deessNome);
            deessLiga.setButtonText (u8 ("liga"));
            deessLiga.setColour (juce::ToggleButton::textColourId, texto);
            deessLiga.setToggleState (deess != nullptr && deess->isEnabled(),
                                      juce::dontSendNotification);
            deessLiga.onClick = [this] { aplicarDeess(); };
            addAndMakeVisible (deessLiga);
            preparar (deessAlcance, 0.0, 1.0, "");
            deessAlcance.setValue (0.5, juce::dontSendNotification);
            deessAlcance.onValueChange = [this] { aplicarDeess(); };
            addAndMakeVisible (deessAlcance);
            preset.addItem (u8 ("Preset: Plano"), 1);
            preset.addItem (u8 ("Preset: Voz"), 2);
            preset.addItem (u8 ("Preset: Violão"), 3);
            preset.setSelectedId (1, juce::dontSendNotification);
            preset.onChange = [this] { aplicarPreset (preset.getSelectedId()); };
            addAndMakeVisible (preset);
            bypass.setButtonText (u8 ("Bypass TRACO"));
            bypass.setClickingTogglesState (true);
            estiloBotao (bypass);
            bypass.onClick = [this]
            {
                bool ligado = ! bypass.getToggleState();
                for (te::Plugin* plug : { (te::Plugin*) eq, (te::Plugin*) eq2,
                                          (te::Plugin*) hp1, (te::Plugin*) lp1 })
                    if (plug != nullptr && track.pluginList.contains (plug))
                        plug->setEnabled (ligado);
                if (deess != nullptr && track.pluginList.contains (deess))
                    deess->setEnabled (ligado && deessLiga.getToggleState());
            };
            addAndMakeVisible (bypass);
            fechar.setButtonText ("Fechar");
            estiloBotao (fechar, true);
            fechar.onClick = [this]
            {
                if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                    dw->exitModalState (0);
                if (aoFechar != nullptr)
                    aoFechar();
            };
            addAndMakeVisible (fechar);
            atualizarSliders();
            startTimer (60);
            setSize (680, 740);
        }

        std::function<void()> aoFechar;
        void paint (juce::Graphics& g) override { g.fillAll (ferro); }

        void resized() override
        {
            auto area = getLocalBounds().reduced (12);
            titulo.setBounds (area.removeFromTop (26));
            nota.setBounds (area.removeFromTop (30));
            curva.setBounds (area.removeFromTop (230).reduced (0, 4));
            auto linhaCorte = [&area] (juce::Label& nome, juce::ToggleButton& liga,
                                       juce::Slider& freq, juce::TextButton& inc)
            {
                auto faixa = area.removeFromTop (38).reduced (0, 3);
                nome.setBounds (faixa.removeFromLeft (110));
                liga.setBounds (faixa.removeFromLeft (64));
                inc.setBounds (faixa.removeFromRight (96).reduced (2, 2));
                freq.setBounds (faixa.reduced (2, 0));
            };
            linhaCorte (hpNome, hpLiga, hpFreq, hpInclinacao);
            for (auto* b : bandas)
            {
                auto faixaBanda = area.removeFromTop (40).reduced (0, 3);
                b->nome.setBounds (faixaBanda.removeFromLeft (86));
                auto terco = faixaBanda.getWidth() / 3;
                b->freq.setBounds (faixaBanda.removeFromLeft (terco).reduced (2, 0));
                b->ganho.setBounds (faixaBanda.removeFromLeft (terco).reduced (2, 0));
                b->q.setBounds (faixaBanda.reduced (2, 0));
            }
            linhaCorte (lpNome, lpLiga, lpFreq, lpInclinacao);
            {
                auto faixa = area.removeFromTop (38).reduced (0, 3);
                deessNome.setBounds (faixa.removeFromLeft (110));
                deessLiga.setBounds (faixa.removeFromLeft (64));
                deessAlcance.setBounds (faixa.reduced (2, 0));
            }
            {
                auto faixa = area.removeFromTop (38).reduced (0, 3);
                preset.setBounds (faixa.removeFromLeft (200).reduced (2));
                bypass.setBounds (faixa.removeFromLeft (140).reduced (2));
            }
            fechar.setBounds (area.removeFromBottom (36)
                                  .removeFromRight (110).reduced (2));
        }

    private:
        struct Curva : public juce::Component
        {
            te::EqualiserPlugin* eq = nullptr;
            bool hpOn = false, lpOn = false, hp24 = false, lp24 = false;
            double hpFreq = 80.0, lpFreq = 14000.0;
            double presencaFreq = 4000.0, presencaGanho = 0.0;
            int selecionado = -1;
            int arrastandoNo = -1;
            std::function<void (int, double, double, double)> aoMudarNo;
            std::function<void (int)> aoResetarNo;

            juce::Rectangle<float> areaGrafico() const
            { return getLocalBounds().toFloat().reduced (8.0f, 10.0f); }
            float xDe (double freq) const
            {
                auto area = areaGrafico();
                auto t = (std::log10 (freq) - std::log10 (20.0))
                         / (std::log10 (20000.0) - std::log10 (20.0));
                return area.getX() + (float) t * area.getWidth();
            }
            float yDe (double db) const
            {
                auto area = areaGrafico();
                auto t = (18.0 - juce::jlimit (-18.0, 18.0, db)) / 36.0;
                return area.getY() + (float) t * area.getHeight();
            }
            double freqDeX (float x) const
            {
                auto area = areaGrafico();
                auto t = juce::jlimit (0.0, 1.0,
                    (double) (x - area.getX()) / (double) area.getWidth());
                return std::pow (10.0, std::log10 (20.0)
                    + t * (std::log10 (20000.0) - std::log10 (20.0)));
            }
            double ganhoDeY (float y) const
            {
                auto area = areaGrafico();
                auto t = juce::jlimit (0.0, 1.0,
                    (double) (y - area.getY()) / (double) area.getHeight());
                return 18.0 - t * 36.0;
            }
            double dbCortes (double freq) const
            {
                double db = 0.0;
                if (hpOn)
                    db += -10.0 * std::log10 (1.0 + std::pow (hpFreq / freq,
                                                  hp24 ? 8.0 : 4.0));
                if (lpOn)
                    db += -10.0 * std::log10 (1.0 + std::pow (freq / lpFreq,
                                                  lp24 ? 8.0 : 4.0));
                return db;
            }
            std::array<juce::Point<float>, 7> posicoesNos() const
            {
                std::array<juce::Point<float>, 7> pos {};
                pos[0] = { xDe (hpFreq), yDe (hpOn ? -3.0 : 0.0) };
                pos[6] = { xDe (lpFreq), yDe (lpOn ? -3.0 : 0.0) };
                pos[4] = { xDe (presencaFreq), yDe (presencaGanho) };
                if (eq != nullptr)
                {
                    const float f[] = { eq->loFreqValue.get(), eq->midFreqValue1.get(),
                                        eq->midFreqValue2.get(), eq->hiFreqValue.get() };
                    const float g[] = { eq->loGainValue.get(), eq->midGainValue1.get(),
                                        eq->midGainValue2.get(), eq->hiGainValue.get() };
                    for (int i = 0; i < 4; ++i)
                        pos[(size_t) i + 1] = { xDe (f[i]), yDe (g[i]) };
                }
                return pos;
            }
            int noPerto (juce::Point<float> p) const
            {
                auto pos = posicoesNos();
                int melhor = -1;
                float menor = 22.0f;
                for (int i = 0; i < 7; ++i)
                {
                    auto d = p.getDistanceFrom (pos[(size_t) i]);
                    if (d < menor) { menor = d; melhor = i; }
                }
                return melhor;
            }
            void mouseDown (const juce::MouseEvent& e) override
            {
                arrastandoNo = noPerto (e.position);
                selecionado = arrastandoNo;
                repaint();
            }
            void mouseDrag (const juce::MouseEvent& e) override
            {
                if (arrastandoNo < 0 || aoMudarNo == nullptr)
                    return;
                double deltaQ = e.mods.isShiftDown()
                                    ? -(double) e.getDistanceFromDragStartY() / 60.0
                                    : 0.0;
                aoMudarNo (arrastandoNo, freqDeX (e.position.x),
                           ganhoDeY (e.position.y), deltaQ);
            }
            void mouseUp (const juce::MouseEvent&) override { arrastandoNo = -1; }
            void mouseDoubleClick (const juce::MouseEvent& e) override
            {
                int no = noPerto (e.position);
                if (no >= 0 && aoResetarNo != nullptr)
                    aoResetarNo (no);
            }
            void paint (juce::Graphics& g) override
            {
                auto area = getLocalBounds().toFloat().reduced (8.0f, 10.0f);
                g.setColour (juce::Colour (0xff10131a));
                g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);
                g.setColour (linha);
                g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (0.5f), 6.0f, 1.0f);
                auto xDe = [&area] (double freq)
                {
                    auto t = (std::log10 (freq) - std::log10 (20.0))
                             / (std::log10 (20000.0) - std::log10 (20.0));
                    return area.getX() + (float) t * area.getWidth();
                };
                auto yDe = [&area] (double db)
                {
                    auto t = (18.0 - juce::jlimit (-18.0, 18.0, db)) / 36.0;
                    return area.getY() + (float) t * area.getHeight();
                };
                g.setFont (juce::FontOptions (9.0f));
                for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
                {
                    g.setColour (juce::Colour (0xff262d3a));
                    g.drawVerticalLine ((int) xDe (f), area.getY(), area.getBottom());
                    g.setColour (apagado);
                    g.drawText (f >= 1000.0 ? juce::String (f / 1000.0, 0) + "k"
                                            : juce::String ((int) f),
                                (int) xDe (f) - 14, (int) area.getBottom() - 12, 28, 11,
                                juce::Justification::centred);
                }
                for (double db : { -12.0, -6.0, 0.0, 6.0, 12.0 })
                {
                    g.setColour (db > -0.1 && db < 0.1 ? juce::Colour (0xff46536a)
                                           : juce::Colour (0xff262d3a));
                    g.drawHorizontalLine ((int) yDe (db), area.getX(), area.getRight());
                    g.setColour (apagado);
                    g.drawText (juce::String ((int) db), (int) area.getX() + 2,
                                (int) yDe (db) - 12, 30, 11,
                                juce::Justification::centredLeft);
                }
                if (eq == nullptr)
                    return;
                juce::Path caminho;
                for (int px = 0; px <= (int) area.getWidth(); px += 3)
                {
                    auto t = (double) px / (double) area.getWidth();
                    auto freq = std::pow (10.0, std::log10 (20.0)
                        + t * (std::log10 (20000.0) - std::log10 (20.0)));
                    auto db = (double) eq->getDBGainAtFrequency ((float) freq) + dbCortes (freq);
                    auto ponto = juce::Point<float> (area.getX() + (float) px,
                                                     yDe (db));
                    if (px == 0) caminho.startNewSubPath (ponto);
                    else         caminho.lineTo (ponto);
                }
                g.setColour (brasa.withAlpha (0.22f));
                auto preenchido = caminho;
                preenchido.lineTo (area.getRight(), yDe (0.0));
                preenchido.lineTo (area.getX(), yDe (0.0));
                preenchido.closeSubPath();
                g.fillPath (preenchido);
                g.setColour (brasa);
                g.strokePath (caminho, juce::PathStrokeType (2.2f));
                // Nós estilo TRACO: HP, bandas, LP.
                auto pos = posicoesNos();
                const char* rotulos[] = { "HP", "1", "2", "3", "4", "5", "LP" };
                for (int i = 0; i < 7; ++i)
                {
                    auto centro = pos[(size_t) i];
                    bool ativo = i == 0 ? hpOn : i == 6 ? lpOn : true;
                    g.setColour (i == selecionado ? brasa
                                 : ativo ? brasaClara : apagado);
                    g.fillEllipse (centro.x - 9.0f, centro.y - 9.0f, 18.0f, 18.0f);
                    g.setColour (juce::Colour (0xff1a1005));
                    g.setFont (juce::FontOptions (8.5f, juce::Font::bold));
                    g.drawText (rotulos[i], (int) centro.x - 9, (int) centro.y - 6,
                                18, 12, juce::Justification::centred);
                }
            }
        };

        struct Banda : public juce::Component
        {
            juce::Label nome;
            juce::Slider freq, ganho, q;
        };

        void preparar (juce::Slider& sl, double min, double max, const char* sufixo)
        {
            sl.setSliderStyle (juce::Slider::LinearHorizontal);
            sl.setRange (min, max, 0.01);
            sl.setTextBoxStyle (juce::Slider::TextBoxRight, false, 64, 20);
            sl.setTextValueSuffix (sufixo);
            sl.setDoubleClickReturnValue (true, (min + max) * 0.5);
        }

        void aplicar (int i)
        {
            if (eq == nullptr || ! track.pluginList.contains (eq))
                return;
            auto* b = bandas[i];
            auto f = (float) b->freq.getValue();
            auto g = (float) b->ganho.getValue();
            auto q = (float) b->q.getValue();
            if (i == 0)      { eq->setLowFreq (f);  eq->setLowGain (g);  eq->setLowQ (q); }
            else if (i == 1) { eq->setMidFreq1 (f); eq->setMidGain1 (g); eq->setMidQ1 (q); }
            else if (i == 2) { eq->setMidFreq2 (f); eq->setMidGain2 (g); eq->setMidQ2 (q); }
            else if (i == 4) { eq->setHighFreq (f); eq->setHighGain (g); eq->setHighQ (q); }
            else
            {
                // Banda extra do TRACO (Presença): segundo EQ interno
                // como ponte até o núcleo Forja entrar.
                curva.presencaFreq = f;
                curva.presencaGanho = g;
                if (eq2 != nullptr && track.pluginList.contains (eq2))
                { eq2->setMidFreq1 (f); eq2->setMidGain1 (g); eq2->setMidQ1 (q); }
            }
            curva.repaint();
        }

        void aplicarCortes()
        {
            auto aplicarUm = [this] (te::AirWindowsPlugin* plug, bool ligado,
                                     double freq)
            {
                if (plug == nullptr || ! track.pluginList.contains (plug))
                    return;
                plug->setEnabled (ligado);
                if (! plug->parameters.isEmpty())
                {
                    double norm = std::log (juce::jlimit (20.0, 20000.0, freq) / 20.0)
                                  / std::log (1000.0);
                    plug->parameters[0]->setParameter ((float) norm,
                                                       juce::sendNotification);
                }
            };
            aplicarUm (hp1, hpLiga.getToggleState(), hpFreq.getValue());
            aplicarUm (hp2, hpLiga.getToggleState()
                            && hpInclinacao.getToggleState(), hpFreq.getValue());
            aplicarUm (lp1, lpLiga.getToggleState(), lpFreq.getValue());
            aplicarUm (lp2, lpLiga.getToggleState()
                            && lpInclinacao.getToggleState(), lpFreq.getValue());
            sincronizarCurva();
            curva.repaint();
        }

        void aplicarDeess()
        {
            if (deess == nullptr || ! track.pluginList.contains (deess))
                return;
            deess->setEnabled (deessLiga.getToggleState());
            if (! deess->parameters.isEmpty())
                deess->parameters[0]->setParameter (
                    (float) deessAlcance.getValue(), juce::sendNotification);
        }
        void aplicarPreset (int id)
        {
            // Presets de partida do TRACO (ajustes nossos, editáveis).
            struct P { double hp; bool hpOn; double g[5]; bool deessOn; };
            const P presets[] = {
                { 80.0, false, { 0, 0, 0, 0, 0 }, false },
                { 90.0, true,  { -2, -1, 2, 3, 2 }, true },
                { 70.0, true,  { 2, -2, 1, 2, 3 }, false },
            };
            auto& pr = presets[juce::jlimit (0, 2, id - 1)];
            hpLiga.setToggleState (pr.hpOn, juce::dontSendNotification);
            hpFreq.setValue (pr.hp, juce::dontSendNotification);
            for (int i = 0; i < 5; ++i)
            {
                bandas[i]->ganho.setValue (pr.g[i], juce::dontSendNotification);
                aplicar (i);
            }
            deessLiga.setToggleState (pr.deessOn, juce::dontSendNotification);
            aplicarCortes();
            aplicarDeess();
            atualizarSliders();
        }
        void sincronizarCurva()
        {
            curva.hpOn = hpLiga.getToggleState();
            curva.lpOn = lpLiga.getToggleState();
            curva.hp24 = hpInclinacao.getToggleState();
            curva.lp24 = lpInclinacao.getToggleState();
            curva.hpFreq = hpFreq.getValue();
            curva.lpFreq = lpFreq.getValue();
        }

        void atualizarSliders()
        {
            curva.eq = eq;
            sincronizarCurva();
            if (eq == nullptr)
                return;
            const float freqs[]  = { eq->loFreqValue.get(), eq->midFreqValue1.get(),
                                     eq->midFreqValue2.get(),
                                     eq2 != nullptr ? eq2->midFreqValue1.get() : 4000.0f,
                                     eq->hiFreqValue.get() };
            const float ganhos[] = { eq->loGainValue.get(), eq->midGainValue1.get(),
                                     eq->midGainValue2.get(),
                                     eq2 != nullptr ? eq2->midGainValue1.get() : 0.0f,
                                     eq->hiGainValue.get() };
            const float qs[]     = { eq->loQValue.get(), eq->midQValue1.get(),
                                     eq->midQValue2.get(),
                                     eq2 != nullptr ? eq2->midQValue1.get() : 0.7f,
                                     eq->hiQValue.get() };
            curva.presencaFreq = freqs[3];
            curva.presencaGanho = ganhos[3];
            for (int i = 0; i < 5; ++i)
            {
                bandas[i]->freq.setValue (freqs[i], juce::dontSendNotification);
                bandas[i]->ganho.setValue (ganhos[i], juce::dontSendNotification);
                bandas[i]->q.setValue (qs[i], juce::dontSendNotification);
            }
        }

        void timerCallback() override
        {
            // Knob da tira mexido com o gráfico aberto aparece aqui.
            bool arrastando = false;
            for (auto* b : bandas)
                arrastando = arrastando || b->freq.isMouseButtonDown()
                             || b->ganho.isMouseButtonDown() || b->q.isMouseButtonDown();
            if (! arrastando)
                atualizarSliders();
            curva.repaint();
        }

        te::AudioTrack& track;
        te::EqualiserPlugin *eq = nullptr, *eq2 = nullptr;
        te::AirWindowsPlugin *hp1 = nullptr, *hp2 = nullptr,
                             *lp1 = nullptr, *lp2 = nullptr;
        te::AirWindowsDeEss* deess = nullptr;
        juce::Label titulo, nota, hpNome, lpNome, deessNome;
        juce::ToggleButton deessLiga;
        juce::Slider deessAlcance;
        juce::ComboBox preset;
        juce::TextButton bypass;
        juce::ToggleButton hpLiga, lpLiga;
        juce::Slider hpFreq, lpFreq;
        juce::TextButton hpInclinacao, lpInclinacao;
        Curva curva;
        juce::OwnedArray<Banda> bandas;
        juce::TextButton fechar;
    };

    //======================================================================
    // Divisor arrastável entre a visão de trilhas e o mixer.
    class Divisor : public juce::Component
    {
    public:
        std::function<void (int)> aoArrastar;
        Divisor() { setMouseCursor (juce::MouseCursor::UpDownResizeCursor); }
        void paint (juce::Graphics& g) override
        {
            g.fillAll (juce::Colour (0xff232833));
            g.setColour (apagado);
            auto centro = getLocalBounds().getCentre();
            for (int i = -1; i <= 1; ++i)
                g.fillEllipse ((float) (centro.x + i * 14) - 2.0f,
                               (float) centro.y - 2.0f, 4.0f, 4.0f);
        }
        void mouseDown (const juce::MouseEvent& e) override { yInicial = e.getScreenY(); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (aoArrastar != nullptr)
                aoArrastar (e.getScreenY() - yInicial);
            yInicial = e.getScreenY();
        }
    private:
        int yInicial = 0;
    };

    class TelaTrabalho : public juce::Component,
                         public juce::MenuBarModel,
                         private juce::Timer
    {
    public:
        enum class ModoMixer { completo, compactoHorizontal, oculto };

        TelaTrabalho (te::Engine& motor, const juce::String& modo)
            : engine (motor)
        {
            // Seções são do multitracks/ao vivo; no Gravar não aparecem.
            mostrarSecoes = (modo != "Gravar");
            auto arquivo = juce::File::getSpecialLocation (juce::File::tempDirectory)
                               .getChildFile ("forja-daw-projeto.tracktionedit");
            edit = te::createEmptyEdit (engine, arquivo);
            edit->playInStopEnabled = true;
            // Projeto novo comeca vazio de verdade: nem a trilha padrao.
            for (auto* t : te::getAudioTracks (*edit))
                edit->deleteTrack (t);
            prepararEntradas();

            titulo.setText (u8 ("FORJA DAW — ") + modo, juce::dontSendNotification);
            titulo.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            titulo.setColour (juce::Label::textColourId, texto);
            addAndMakeVisible (titulo);
            barraMenus.setModel (this);
            addAndMakeVisible (barraMenus);

            // Transporte completo.
            inicio.setButtonText (u8 ("⏮"));
            play.setButtonText (u8 ("▶ Tocar"));
            pausa.setButtonText (u8 ("⏸"));
            parar.setButtonText (u8 ("⏹ Parar"));
            gravar.setButtonText (u8 ("● Gravar"));
            loop.setButtonText (u8 ("↻ LOOP"));
            metronomo.setButtonText (u8 ("Metrônomo"));
            for (auto* b : { &inicio, &play, &pausa, &parar, &loop, &metronomo })
            {
                estiloBotao (*b);
                addAndMakeVisible (*b);
            }
            gravar.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a1512));
            gravar.setColour (juce::TextButton::textColourOffId, juce::Colour (0xffffb3a3));
            addAndMakeVisible (gravar);
            loop.setClickingTogglesState (true);
            // Loop bem visível no transporte: apagado em brasa sobre o
            // ferro, aceso em brasa cheia quando ativo.
            loop.setTooltip (u8 ("Repetir os 4 primeiros compassos"));
            loop.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff2b1c0d));
            loop.setColour (juce::TextButton::buttonOnColourId, brasa);
            loop.setColour (juce::TextButton::textColourOffId, brasaClara);
            loop.setColour (juce::TextButton::textColourOnId, juce::Colour (0xff1a1005));
            metronomo.setClickingTogglesState (true);
            metronomo.setToggleState (edit->clickTrackEnabled.get(), juce::dontSendNotification);

            inicio.onClick = [this]
            { edit->getTransport().setPosition (tracktion::TimePosition::fromSeconds (0.0)); };
            play.onClick = [this] { edit->getTransport().play (false); };
            pausa.onClick = [this] { edit->getTransport().stop (false, false); };
            parar.onClick = [this] { pararTransporte(); };
            gravar.onClick = [this] { alternarGravacao(); };
            loop.onClick = [this]
            {
                auto& t = edit->getTransport();
                if (loop.getToggleState())
                {
                    auto fim = edit->tempoSequence.toTime (
                        tracktion::BeatPosition::fromBeats (16.0));
                    t.setLoopRange (tracktion::TimeRange (
                        tracktion::TimePosition::fromSeconds (0.0), fim));
                    t.looping = true;
                }
                else
                    t.looping = false;
                dizer (loop.getToggleState()
                           ? u8 ("Loop ligado: repete os 4 primeiros compassos.")
                           : u8 ("Loop desligado."));
            };
            metronomo.onClick = [this]
            { edit->clickTrackEnabled = metronomo.getToggleState(); };

            bpmRotulo.setText ("BPM", juce::dontSendNotification);
            bpmRotulo.setColour (juce::Label::textColourId, apagado);
            bpmRotulo.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            addAndMakeVisible (bpmRotulo);
            bpm.setText ("120", juce::dontSendNotification);
            bpm.setEditable (true);
            bpm.setColour (juce::Label::backgroundColourId, juce::Colour (0xff0d0f13));
            bpm.setColour (juce::Label::textColourId, brasaClara);
            bpm.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            bpm.setJustificationType (juce::Justification::centred);
            bpm.onTextChange = [this]
            {
                auto valor = bpm.getText().getDoubleValue();
                if (valor >= 30.0 && valor <= 300.0)
                {
                    edit->tempoSequence.insertTempo (
                        tracktion::BeatPosition::fromBeats (0.0), valor, 0.0f);
                    dizer (u8 ("Andamento: ") + juce::String (valor, 0) + " BPM");
                }
            };
            addAndMakeVisible (bpm);

            posicao.setFont (juce::FontOptions (20.0f, juce::Font::bold));
            posicao.setColour (juce::Label::backgroundColourId, juce::Colour (0xff0d0f13));
            posicao.setColour (juce::Label::outlineColourId, linha);
            posicao.setColour (juce::Label::textColourId, brasaClara);
            posicao.setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (posicao);

            // Seções discretas, sem roubar a tela.
            const char* secoes[] = { "Intro", "Verso", "Pré-refrão",
                                     "Refrão", "Ponte", "Final" };
            for (int i = 0; i < 6; ++i)
            {
                auto* b = new juce::TextButton (u8 (secoes[i]));
                estiloBotao (*b);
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
            salvar.setButtonText ("Salvar projeto");
            abrir.setButtonText ("Abrir projeto");
            desfazer.setButtonText (u8 ("Desfazer"));
            refazer.setButtonText (u8 ("Refazer"));
            for (auto* b : { &adicionar, &salvar, &abrir, &desfazer, &refazer })
            {
                estiloBotao (*b);
                addAndMakeVisible (*b);
            }
            adicionar.onClick = [this] { adicionarTrilha(); };
            salvar.onClick = [this] { salvarProjeto (false); };
            abrir.onClick  = [this] { abrirProjeto(); };

            menuArquivo.setButtonText ("Arquivo");
            configAudio.setButtonText (u8 ("Áudio/MIDI…"));
            for (auto* b : { &menuArquivo, &configAudio })
            {
                estiloBotao (*b);
                addAndMakeVisible (*b);
            }
            menuArquivo.onClick = [this] { mostrarMenuArquivo(); };
            ocultarMixer.setButtonText (u8 ("Ocultar mixer"));
            compactas.setButtonText (u8 ("Tiras compactas"));
            compactas.setClickingTogglesState (true);
            for (auto* b : { &ocultarMixer, &compactas })
            {
                estiloBotao (*b);
                addAndMakeVisible (*b);
            }
            ocultarMixer.onClick = [this] { alternarMixer(); };
            compactas.onClick = [this] { alternarCompactas (compactas.getToggleState()); };
            divisor.aoArrastar = [this] (int deltaY)
            {
                // Arrastar para cima aumenta as trilhas e encolhe o mixer.
                fracaoMesa = juce::jlimit (0.22f, 0.78f,
                    fracaoMesa - (float) deltaY / (float) juce::jmax (200, getHeight()));
                resized();
            };
            addAndMakeVisible (divisor);
            configAudio.onClick = [this] { mostrarConfiguracoes(); };
            dispositivo.setColour (juce::Label::textColourId, apagado);
            dispositivo.setFont (juce::FontOptions (11.0f));
            dispositivo.setJustificationType (juce::Justification::centredRight);
            addAndMakeVisible (dispositivo);
            atualizarDispositivo();
            desfazer.onClick = [this] { edit->getUndoManager().undo(); remontarTudo(); };
            refazer.onClick  = [this] { edit->getUndoManager().redo(); remontarTudo(); };

            estado.setColour (juce::Label::textColourId, apagado);
            addAndMakeVisible (estado);
            dizer (u8 ("Projeto vazio: + Adicionar trilha (Ctrl+T), arma para gravar ou carrega áudio/MIDI."));

            trilhasViewport.setViewedComponent (&trilhasConteudo, false);
            trilhasViewport.setScrollBarsShown (true, false);
            addAndMakeVisible (trilhasViewport);

            mesaViewport.setViewedComponent (&mesaConteudo, false);
            mesaViewport.setScrollBarsShown (false, true);
            addAndMakeVisible (mesaViewport);

            remontarTudo();
            setWantsKeyboardFocus (true);
            startTimerHz (15);
        }

        std::function<void()> aoVoltarInicio;

        // Barra de menus estilo DAW, chamando as mesmas ações dos botões.
        juce::StringArray getMenuBarNames() override
        {
            return { "Arquivo", "Editar", "Exibir",
                     u8 ("Configurações"), "Ajuda" };
        }

        juce::PopupMenu getMenuForIndex (int indice, const juce::String&) override
        {
            juce::PopupMenu menu;
            switch (indice)
            {
                case 0:
                    menu.addItem (1, "Novo projeto");
                    menu.addItem (2, "Abrir projeto…");
                    menu.addItem (3, "Salvar");
                    menu.addItem (4, "Salvar como…");
                    menu.addSeparator();
                    menu.addItem (5, u8 ("Importar áudio/MIDI…"));
                    menu.addSeparator();
                    menu.addItem (6, u8 ("Exportar mixagem (WAV)…"));
                    menu.addItem (7, u8 ("Exportar MIDI…"));
                    break;
                case 1:
                    menu.addItem (11, "Desfazer");
                    menu.addItem (12, "Refazer");
                    menu.addSeparator();
                    menu.addItem (13, "Adicionar trilha");
                    menu.addItem (14, "Remover trilha selecionada",
                                  ! cabecalhos.isEmpty());
                    menu.addSeparator();
                    menu.addItem (15, u8 ("Cortar clipe no cursor (S)"));
                    menu.addItem (16, u8 ("Fade in no clipe selecionado"));
                    menu.addItem (17, u8 ("Fade out no clipe selecionado"));
                    menu.addItem (18, u8 ("Tom do clipe +1 semitom"));
                    menu.addItem (19, u8 ("Tom do clipe −1 semitom"));
                    menu.addItem (20, u8 ("Quantizar MIDI (1/16)"));
                    menu.addSeparator();
                    menu.addItem (21, u8 ("Loop nos 4 compassos do cursor"));
                    break;
                case 2:
                {
                    juce::PopupMenu menuMixer;
                    menuMixer.addItem (25, "Mixer completo", true,
                                       modoMixer == ModoMixer::completo);
                    menuMixer.addItem (26, "Mixer compacto horizontal", true,
                                       modoMixer == ModoMixer::compactoHorizontal);
                    menuMixer.addItem (27, "Mixer oculto (Ctrl+M)", true,
                                       modoMixer == ModoMixer::oculto);
                    menu.addSubMenu ("Mixer", menuMixer);
                    menu.addItem (22, "Linha do tempo", true, mostrarTimeline);
                    menu.addItem (28, u8 ("Botões de seção"), true, mostrarSecoes);
                    menu.addItem (24, "Tiras compactas (Ctrl+K)",
                                  modoMixer == ModoMixer::completo, tirasCompactas);
                    menu.addSeparator();
                    menu.addItem (23, "Tela inicial");
                    break;
                }
                case 3:
                    menu.addItem (31, u8 ("Áudio…"));
                    menu.addItem (32, "MIDI…");
                    break;
                case 4:
                    menu.addItem (41, "Sobre a Forja DAW");
                    break;
                default:
                    break;
            }
            return menu;
        }

        void menuItemSelected (int id, int) override
        {
            switch (id)
            {
                case 1: novoProjeto(); break;
                case 2: abrirProjeto(); break;
                case 3: salvarProjeto (false); break;
                case 4: salvarProjeto (true); break;
                case 5: importarArquivo(); break;
                case 6: exportar (false); break;
                case 7: exportar (true); break;
                case 11: edit->getUndoManager().undo(); remontarTudo(); break;
                case 12: edit->getUndoManager().redo(); remontarTudo(); break;
                case 13: adicionarTrilha(); break;
                case 15:
                    if (linhaTempo != nullptr
                        && linhaTempo->cortarEm (
                               edit->getTransport().getPosition().inSeconds()))
                        dizer (u8 ("Clipe cortado no cursor."));
                    else
                        dizer (u8 ("Nenhum clipe sob o cursor para cortar."));
                    break;
                case 16: case 17:
                    if (linhaTempo != nullptr)
                        if (auto* audio = dynamic_cast<te::AudioClipBase*> (
                                linhaTempo->clipeSelecionadoPtr()))
                        {
                            auto dur = tracktion::TimeDuration::fromSeconds (0.5);
                            if (id == 16) audio->setFadeIn (dur);
                            else          audio->setFadeOut (dur);
                            linhaTempo->repaint();
                            dizer (id == 16 ? u8 ("Fade in de 0,5 s no clipe.")
                                            : u8 ("Fade out de 0,5 s no clipe."));
                        }
                        else
                            dizer (u8 ("Seleciona um clipe de áudio primeiro."));
                    break;
                case 18: case 19:
                    if (linhaTempo != nullptr)
                        if (auto* audio = dynamic_cast<te::AudioClipBase*> (
                                linhaTempo->clipeSelecionadoPtr()))
                        {
                            audio->setTimeStretchMode (
                                te::TimeStretcher::defaultMode);
                            audio->setTranspose (audio->getTransposeSemiTones (false)
                                                 + (id == 18 ? 1 : -1));
                            dizer (u8 ("Tom do clipe: ")
                                   + juce::String (audio->getTransposeSemiTones (false))
                                   + u8 (" semitons."));
                        }
                        else
                            dizer (u8 ("Seleciona um clipe de áudio primeiro."));
                    break;
                case 20:
                {
                    int notas = 0;
                    for (auto* trilha : te::getAudioTracks (*edit))
                        for (auto* clipe : trilha->getClips())
                            if (auto* midi = dynamic_cast<te::MidiClip*> (clipe))
                            {
                                auto& seq = midi->getSequence();
                                for (int i = 0; i < seq.getNumNotes(); ++i)
                                    if (auto* nota = seq.getNote (i))
                                    {
                                        auto inicio = nota->getStartBeat().inBeats();
                                        auto quantizado = std::round (inicio * 4.0) / 4.0;
                                        nota->setStartAndLength (
                                            tracktion::BeatPosition::fromBeats (quantizado),
                                            nota->getLengthBeats(), nullptr);
                                        ++notas;
                                    }
                            }
                    dizer (notas > 0 ? u8 ("MIDI quantizado em 1/16: ")
                                           + juce::String (notas) + u8 (" notas.")
                                     : u8 ("Nenhuma nota MIDI para quantizar."));
                    break;
                }
                case 21:
                {
                    auto& t = edit->getTransport();
                    auto inicioBeats = std::floor (
                        edit->tempoSequence.toBeats (t.getPosition()).inBeats() / 16.0)
                        * 16.0;
                    t.setLoopRange (tracktion::TimeRange (
                        edit->tempoSequence.toTime (
                            tracktion::BeatPosition::fromBeats (inicioBeats)),
                        edit->tempoSequence.toTime (
                            tracktion::BeatPosition::fromBeats (inicioBeats + 16.0))));
                    t.looping = true;
                    dizer (u8 ("Loop editável: 4 compassos a partir do cursor."));
                    break;
                }
                case 14:
                    if (indiceSelecionada >= 0 && indiceSelecionada < cabecalhos.size())
                        removerTrilha (&cabecalhos[indiceSelecionada]->getTrilha());
                    else if (! cabecalhos.isEmpty())
                        removerTrilha (&cabecalhos.getLast()->getTrilha());
                    break;
                case 25: definirModoMixer (ModoMixer::completo); break;
                case 26: definirModoMixer (ModoMixer::compactoHorizontal); break;
                case 27: definirModoMixer (ModoMixer::oculto); break;
                case 24:
                    alternarCompactas (! tirasCompactas);
                    break;
                case 22:
                    mostrarTimeline = ! mostrarTimeline;
                    menuItemsChanged();
                    resized();
                    break;
                case 28:
                    mostrarSecoes = ! mostrarSecoes;
                    menuItemsChanged();
                    resized();
                    break;
                case 23:
                    if (aoVoltarInicio != nullptr)
                        aoVoltarInicio();
                    break;
                case 31:
                case 32:
                    mostrarConfiguracoes();
                    break;
                case 41:
                    juce::AlertWindow::showMessageBoxAsync (
                        juce::MessageBoxIconType::InfoIcon,
                        "Forja DAW",
                        u8 ("DAW aberta, leve e funcional, feita para o culto.\n"
                            "Toda honra pertence ao Senhor."));
                    break;
                default:
                    break;
            }
        }

        void paint (juce::Graphics& g) override
        {
            juce::ColourGradient grad (juce::Colour (0xff1c1a18), 0.0f, 0.0f,
                                       ferro, 0.0f, (float) getHeight(), false);
            g.setGradientFill (grad);
            g.fillAll();
            g.setColour (brasa.withAlpha (0.55f));
            g.fillRect (0, 26, getWidth(), 2);
        }

        // Só para conferência visual (FORJA_DEMO=1): trilhas e clipes de
        // exemplo, sem mudar o comportamento normal do programa.
        void demonstracao()
        {
            const char* nomes[] = { "Bumbo", "Caixa", "Chimbal", "Baixo", "Violao", "Voz" };
            auto demo = juce::File ("/tmp/forja-demo.wav");
            for (int i = 0; i < 6; ++i)
            {
                auto trilha = edit->insertNewAudioTrack (
                    te::TrackInsertPoint::getEndOfTracks (*edit), nullptr);
                if (trilha == nullptr)
                    continue;
                trilha->setName (nomes[i]);
                if (demo.existsAsFile())
                {
                    te::ClipPosition pos;
                    pos.time = tracktion::TimeRange (
                        tracktion::TimePosition::fromSeconds (i * 0.5),
                        tracktion::TimePosition::fromSeconds (i * 0.5 + 8.0));
                    trilha->insertWaveClip (nomes[i], demo, pos, true);
                }
            }
            remontarTudo();
            // Conferência da exportação (FORJA_DEMO_EXPORT=/caminho.wav):
            // renderiza a demonstração direto para o arquivo indicado.
            if (auto* destino = std::getenv ("FORJA_DEMO_EXPORT"))
                exportarPara (juce::File (juce::String::fromUTF8 (destino)), false);
            // Conferência visual do conceito: mixer compacto horizontal
            // com o loop aceso, só no modo demonstração.
            if (std::getenv ("FORJA_DEMO_HORIZONTAL") != nullptr)
            {
                definirModoMixer (ModoMixer::compactoHorizontal);
                edit->getTransport().looping = true;
            }
        }

        bool keyPressed (const juce::KeyPress& tecla) override
        {
            auto ctrl = tecla.getModifiers().isCommandDown()
                        || tecla.getModifiers().isCtrlDown();
            if (ctrl && (tecla.getKeyCode() == 'T' || tecla.getKeyCode() == 't'))
            {
                adicionarTrilha();
                return true;
            }
            if (ctrl && (tecla.getKeyCode() == 'Z' || tecla.getKeyCode() == 'z'))
            {
                if (tecla.getModifiers().isShiftDown())
                    edit->getUndoManager().redo();
                else
                    edit->getUndoManager().undo();
                remontarTudo();
                return true;
            }
            if (ctrl && (tecla.getKeyCode() == 'Y' || tecla.getKeyCode() == 'y'))
            {
                edit->getUndoManager().redo();
                remontarTudo();
                return true;
            }
            if (ctrl && (tecla.getKeyCode() == 'M' || tecla.getKeyCode() == 'm'))
            {
                alternarMixer();
                return true;
            }
            if (ctrl && (tecla.getKeyCode() == 'K' || tecla.getKeyCode() == 'k'))
            {
                alternarCompactas (! tirasCompactas);
                return true;
            }
            if ((tecla.getKeyCode() == 'S' || tecla.getKeyCode() == 's')
                && ! ctrl && linhaTempo != nullptr)
            {
                if (linhaTempo->cortarEm (
                        edit->getTransport().getPosition().inSeconds()))
                    dizer (u8 ("Clipe cortado no cursor."));
                return true;
            }
            if (tecla == juce::KeyPress::spaceKey)
            {
                auto& t = edit->getTransport();
                if (t.isPlaying())
                    t.stop (false, false);
                else
                    t.play (false);
                return true;
            }
            return false;
        }

        void resized() override
        {
            auto area = getLocalBounds();
            barraMenus.setBounds (area.removeFromTop (26));
            area = area.reduced (10, 4);
            auto cab = area.removeFromTop (34);
            menuArquivo.setVisible (false);
            configAudio.setVisible (false);
            titulo.setBounds (cab.removeFromLeft (juce::jmin (320, getWidth() / 3)));
            posicao.setBounds (cab.removeFromRight (340).reduced (2));
            configAudio.setBounds (cab.removeFromRight (110).reduced (2));
            configAudio.setVisible (true);

            auto transporte = area.removeFromTop (44);
            inicio.setBounds (transporte.removeFromLeft (48).reduced (3));
            play.setBounds   (transporte.removeFromLeft (104).reduced (3));
            pausa.setBounds  (transporte.removeFromLeft (52).reduced (3));
            parar.setBounds  (transporte.removeFromLeft (96).reduced (3));
            gravar.setBounds (transporte.removeFromLeft (110).reduced (3));
            loop.setBounds   (transporte.removeFromLeft (112).reduced (3));
            metronomo.setBounds (transporte.removeFromLeft (118).reduced (3));
            transporte.removeFromLeft (10);
            bpmRotulo.setBounds (transporte.removeFromLeft (38).reduced (0, 8));
            bpm.setBounds (transporte.removeFromLeft (64).reduced (3));

            auto secoes = area.removeFromTop (30);
            for (auto* b : botoesSecao)
            {
                b->setVisible (mostrarSecoes);
                if (mostrarSecoes)
                    b->setBounds (secoes.removeFromLeft (104).reduced (2));
            }
            refazer.setBounds  (secoes.removeFromRight (96).reduced (2));
            desfazer.setBounds (secoes.removeFromRight (96).reduced (2));
            compactas.setBounds (secoes.removeFromRight (140).reduced (2));
            ocultarMixer.setBounds (secoes.removeFromRight (130).reduced (2));

            auto rodape = area.removeFromBottom (38);
            adicionar.setBounds (rodape.removeFromLeft (170).reduced (3));
            salvar.setBounds (rodape.removeFromLeft (140).reduced (3));
            abrir.setBounds  (rodape.removeFromLeft (140).reduced (3));
            dispositivo.setBounds (rodape.removeFromRight (360).reduced (3));
            estado.setBounds (rodape);

            // Mixer embaixo, trilhas em cima, divisor arrastável entre
            // os dois. Três modos (menu Exibir): completo, compacto
            // horizontal (conceito de gravação) e oculto.
            bool mixerVisivel = modoMixer != ModoMixer::oculto;
            bool horizontal = modoMixer == ModoMixer::compactoHorizontal;
            trilhasViewport.setVisible (mostrarTimeline);
            mesaViewport.setVisible (mixerVisivel);
            divisor.setVisible (mixerVisivel && mostrarTimeline && ! horizontal);
            for (auto* tira : tiras)
                tira->setVisible (modoMixer == ModoMixer::completo);
            for (auto* tiraH : tirasH)
                tiraH->setVisible (horizontal);
            if (master != nullptr)
                master->setVisible (modoMixer == ModoMixer::completo);
            if (masterH != nullptr)
                masterH->setVisible (horizontal);
            int alturaHorizontal = juce::jlimit (96, 300,
                (int) tirasH.size() * (TiraHorizontal::alturaIdeal + 4) + 12);
            auto alturaMesa = ! mixerVisivel ? 0
                : ! mostrarTimeline ? area.getHeight()
                : horizontal ? juce::jmin (alturaHorizontal,
                                           juce::jmax (96, area.getHeight() - 170))
                : juce::jlimit (220, juce::jmax (220, area.getHeight() - 170),
                                (int) ((float) area.getHeight() * fracaoMesa));
            auto mesaArea = area.removeFromBottom (alturaMesa);
            if (mixerVisivel && mostrarTimeline && ! horizontal)
                divisor.setBounds (area.removeFromBottom (9));
            auto trilhasArea = area;

            trilhasViewport.setBounds (trilhasArea);
            auto alturaConteudo = juce::jmax (trilhasArea.getHeight(),
                LinhaTempo::alturaRegua
                    + (int) cabecalhos.size() * LinhaTempo::alturaFaixa);
            trilhasConteudo.setSize (trilhasArea.getWidth() - 12, alturaConteudo);
            int larguraCab = juce::jlimit (170, 250, getWidth() / 4);
            auto cabArea = juce::Rectangle<int> (0, LinhaTempo::alturaRegua,
                larguraCab, alturaConteudo - LinhaTempo::alturaRegua);
            for (auto* cabecalho : cabecalhos)
                cabecalho->setBounds (cabArea.removeFromTop (LinhaTempo::alturaFaixa)
                                          .reduced (0, 2));
            if (linhaTempo != nullptr)
                linhaTempo->setBounds (larguraCab, 0,
                                       trilhasConteudo.getWidth() - larguraCab,
                                       alturaConteudo);

            if (horizontal)
            {
                // Tiras horizontais empilhadas com rolagem vertical;
                // master compacto dourado fixo à direita.
                auto masterArea = mesaArea.removeFromRight (300);
                if (masterH != nullptr)
                    masterH->setBounds (masterArea.reduced (3));
                mesaViewport.setScrollBarsShown (true, false);
                mesaViewport.setBounds (mesaArea);
                auto alturaMesaConteudo = juce::jmax (mesaArea.getHeight(),
                    (int) tirasH.size() * (TiraHorizontal::alturaIdeal + 4) + 6);
                mesaConteudo.setSize (mesaArea.getWidth() - 12, alturaMesaConteudo);
                auto conteudo = mesaConteudo.getLocalBounds();
                for (auto* tiraH : tirasH)
                    tiraH->setBounds (conteudo.removeFromTop (
                                          TiraHorizontal::alturaIdeal + 4)
                                          .reduced (2, 2));
            }
            else
            {
                // Mesa com rolagem horizontal; master fixo à direita.
                auto masterArea = mesaArea.removeFromRight (TiraMaster::larguraIdeal + 6);
                if (master != nullptr)
                    master->setBounds (masterArea.reduced (3));
                mesaViewport.setScrollBarsShown (false, true);
                mesaViewport.setBounds (mesaArea);
                auto larguraConteudo = juce::jmax (mesaArea.getWidth(),
                    (int) tiras.size() * (TiraCanal::larguraIdeal + 4));
                mesaConteudo.setSize (larguraConteudo, mesaArea.getHeight());
                auto conteudo = mesaConteudo.getLocalBounds();
                for (auto* tira : tiras)
                    tira->setBounds (conteudo.removeFromLeft (TiraCanal::larguraIdeal + 4)
                                         .reduced (2, 3));
            }
        }

    private:
        void dizer (const juce::String& msg)
        {
            estado.setText (msg, juce::dontSendNotification);
        }

        // Liga as entradas de áudio e MIDI do sistema para armar/gravar.
        void prepararEntradas()
        {
            auto& dm = engine.getDeviceManager();
            dm.rescanWaveDeviceList();
            dm.rescanMidiDeviceList();
            for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
                if (auto* wip = dm.getWaveInDevice (i))
                {
                    // Monitoração audível da entrada armada.
                    wip->setMonitorMode (te::InputDevice::MonitorMode::automatic);
                    if (! wip->isEnabled())
                        wip->setEnabled (true);
                }
            for (auto& midi : dm.getMidiInDevices())
                if (midi != nullptr)
                {
                    midi->setMonitorMode (te::InputDevice::MonitorMode::automatic);
                    if (! midi->isEnabled())
                        midi->setEnabled (true);
                }
            edit->getTransport().ensureContextAllocated();
        }

        // Entradas do cabeçalho com nome físico real: interface aberta
        // + canal físico da placa (não só "Input 1" genérico).
        juce::StringArray nomesEntradas()
        {
            juce::StringArray nomes;
            auto& dm = engine.getDeviceManager();
            juce::String interfaceNome;
            if (auto* disp = dm.deviceManager.getCurrentAudioDevice())
                interfaceNome = disp->getName();
            for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
                if (auto* wip = dm.getWaveInDevice (i))
                {
                    auto canais = wip->getChannels();
                    juce::String rotulo;
                    if (! canais.empty())
                    {
                        rotulo = u8 ("Canal ")
                                 + juce::String (canais[0].indexInDevice + 1);
                        if (canais.size() > 1)
                            rotulo += "+" + juce::String (canais[1].indexInDevice + 1);
                        rotulo += " (" + wip->getName() + ")";
                    }
                    else
                        rotulo = wip->getName();
                    if (interfaceNome.isNotEmpty())
                        rotulo = interfaceNome + u8 (" · ") + rotulo;
                    nomes.add (rotulo);
                }
            for (auto& midi : dm.getMidiInDevices())
                if (midi != nullptr && midi->isEnabled())
                    nomes.add ("MIDI: " + midi->getName());
            return nomes;
        }

        // Instância de entrada pelo índice físico: os primeiros são os
        // canais de áudio da placa, depois as entradas MIDI.
        te::InputDeviceInstance* instanciaEntrada (int indice)
        {
            auto& dm = engine.getDeviceManager();
            edit->getTransport().ensureContextAllocated();
            te::InputDevice* alvo = nullptr;
            if (indice >= 0 && indice < dm.getNumWaveInDevices())
                alvo = dm.getWaveInDevice (indice);
            else
            {
                int midiIdx = indice - dm.getNumWaveInDevices();
                auto midis = dm.getMidiInDevices();
                juce::Array<te::InputDevice*> habilitados;
                for (auto& m : midis)
                    if (m != nullptr && m->isEnabled())
                        habilitados.add (m.get());
                if (juce::isPositiveAndBelow (midiIdx, habilitados.size()))
                    alvo = habilitados[midiIdx];
            }
            if (alvo == nullptr)
                return nullptr;
            for (auto* instancia : edit->getAllInputDevices())
                if (&instancia->getInputDevice() == alvo)
                    return instancia;
            return nullptr;
        }

        bool armarTrilha (te::AudioTrack& trilha, bool armar, int indiceEntrada)
        {
            auto* instancia = instanciaEntrada (indiceEntrada);
            if (instancia == nullptr)
            {
                dizer (u8 ("Nenhuma entrada encontrada neste aparelho. "
                           "Confere a interface/controlador em Áudio/MIDI…"));
                return false;
            }
            // Trocar de entrada desarma a anterior de verdade.
            for (auto* outra : edit->getAllInputDevices())
                if (outra != instancia)
                    outra->setRecordingEnabled (trilha.itemID, false);
            if (armar)
            {
                // MIDI sem instrumento fica mudo: entra o sintetizador interno.
                if (instancia->getInputDevice().getDeviceType()
                        != te::InputDevice::waveDevice)
                {
                    bool temInstrumento = false;
                    for (auto* plug : trilha.pluginList)
                        if (plug->isSynth())
                            temInstrumento = true;
                    if (! temInstrumento)
                        if (auto plug = edit->getPluginCache().createNewPlugin (
                                te::FourOscPlugin::xmlTypeName, {}))
                            trilha.pluginList.insertPlugin (*plug, 0, nullptr);
                }
                instancia->getInputDevice().setMonitorMode (
                    te::InputDevice::MonitorMode::automatic);
                auto resultado = instancia->setTarget (
                    trilha.itemID, true, &edit->getUndoManager(), 0);
                if (! resultado.has_value())
                {
                    dizer (u8 ("Não consegui ligar a entrada: ")
                           + resultado.error());
                    return false;
                }
                instancia->setRecordingEnabled (trilha.itemID, true);
                auto nomes = nomesEntradas();
                dizer (u8 ("Trilha armada: ") + trilha.getName() + " <- "
                       + (juce::isPositiveAndBelow (indiceEntrada, nomes.size())
                              ? nomes[indiceEntrada] : juce::String())
                       + u8 (" — aperta ● Gravar no transporte."));
            }
            else
            {
                for (auto* outra : edit->getAllInputDevices())
                    outra->setRecordingEnabled (trilha.itemID, false);
                dizer (u8 ("Trilha desarmada: ") + trilha.getName());
            }
            repaint();
            return true;
        }

        bool algumaArmada()
        {
            for (auto* cabecalho : cabecalhos)
                if (cabecalho->estaArmada())
                    return true;
            return false;
        }

        void alternarGravacao()
        {
            auto& t = edit->getTransport();
            if (t.isRecording())
            {
                pararTransporte();
                return;
            }
            if (! algumaArmada())
            {
                dizer (u8 ("Arma uma trilha primeiro (botão ● ARMAR no cabeçalho dela)."));
                return;
            }
            t.record (false);
            dizer (u8 ("Gravando… aperta Parar para finalizar o clipe."));
        }

        void pararTransporte()
        {
            auto& t = edit->getTransport();
            bool estavaGravando = t.isRecording();
            t.stop (false, false);
            t.setPosition (tracktion::TimePosition::fromSeconds (0.0));
            if (estavaGravando)
            {
                dizer (u8 ("Gravação finalizada: o clipe está na trilha."));
                // O clipe entra de forma assíncrona; remonta já já.
                juce::Timer::callAfterDelay (600, [this] { remontarTudo(); });
            }
        }

        juce::StringArray nomesBarramentos()
        {
            return { u8 ("Salão"), u8 ("Eco"), u8 ("Fone"), u8 ("Aux 4") };
        }

        void definirModoMixer (ModoMixer modo)
        {
            modoMixer = modo;
            if (modo != ModoMixer::oculto)
                ultimoModoVisivel = modo;
            ocultarMixer.setButtonText (modo == ModoMixer::oculto
                                            ? u8 ("Mostrar mixer")
                                            : u8 ("Ocultar mixer"));
            menuItemsChanged();
            resized();
            dizer (modo == ModoMixer::completo
                       ? u8 ("Mixer completo, mesa antiga.")
                   : modo == ModoMixer::compactoHorizontal
                       ? u8 ("Mixer compacto horizontal: volume, pan, mute e solo.")
                       : u8 ("Mixer oculto: trilhas com a tela toda (Ctrl+M volta)."));
        }

        void alternarMixer()
        {
            definirModoMixer (modoMixer == ModoMixer::oculto
                                  ? ultimoModoVisivel : ModoMixer::oculto);
        }

        void alternarCompactas (bool compactar)
        {
            tirasCompactas = compactar;
            compactas.setToggleState (compactar, juce::dontSendNotification);
            for (auto* tira : tiras)
                tira->setCompacta (compactar);
            menuItemsChanged();
            dizer (compactar ? u8 ("Tiras compactas: só nome, M/S, fader e medidor.")
                             : u8 ("Tiras completas, com os knobs."));
        }

        void mostrarFX (te::AudioTrack& trilha)
        {
            auto* janela = new JanelaFX (trilha);
            janela->aoFechar = [this] { remontarTudo(); };
            juce::DialogWindow::LaunchOptions opcoes;
            opcoes.content.setOwned (janela);
            opcoes.dialogTitle = u8 ("FX da faixa");
            opcoes.dialogBackgroundColour = ferro;
            opcoes.escapeKeyTriggersCloseButton = true;
            opcoes.useNativeTitleBar = true;
            opcoes.resizable = false;
            opcoes.launchAsync();
        }

        void mostrarRota (te::AudioTrack& trilha)
        {
            auto* janela = new JanelaRota (trilha, nomesBarramentos());
            juce::DialogWindow::LaunchOptions opcoes;
            opcoes.content.setOwned (janela);
            opcoes.dialogTitle = u8 ("Roteamento da faixa");
            opcoes.dialogBackgroundColour = ferro;
            opcoes.escapeKeyTriggersCloseButton = true;
            opcoes.useNativeTitleBar = true;
            opcoes.resizable = false;
            opcoes.launchAsync();
        }

        void mostrarEQ (te::AudioTrack& trilha)
        {
            auto* janela = new JanelaEQ (trilha);
            janela->aoFechar = [this] { remontarTudo(); };
            juce::DialogWindow::LaunchOptions opcoes;
            opcoes.content.setOwned (janela);
            opcoes.dialogTitle = u8 ("EQ gráfico da faixa");
            opcoes.dialogBackgroundColour = ferro;
            opcoes.escapeKeyTriggersCloseButton = true;
            opcoes.useNativeTitleBar = true;
            opcoes.resizable = true;
            opcoes.launchAsync();
        }

        te::AuxSendPlugin* acharSend (te::AudioTrack& trilha, int bus)
        {
            for (auto* plug : trilha.pluginList)
                if (auto* send = dynamic_cast<te::AuxSendPlugin*> (plug))
                    if (send->getBusNumber() == bus)
                        return send;
            return nullptr;
        }

        bool faseInvertida (te::AudioTrack& trilha)
        {
            for (auto* plug : trilha.pluginList)
                if (auto* eq = dynamic_cast<te::EqualiserPlugin*> (plug))
                    return eq->phaseInvert.get();
            return false;
        }

        // Clique direito na tira ou no cabeçalho: sends e entrada sem
        // abrir janela, mais armar, fase, renomear e remover.
        void mostrarMenuTrilha (int indice)
        {
            auto trilhas = te::getAudioTracks (*edit);
            if (! juce::isPositiveAndBelow (indice, trilhas.size()))
                return;
            auto& trilha = *trilhas[indice];
            juce::PopupMenu menu;
            menu.addSectionHeader (trilha.getName());
            menu.addItem (1, u8 ("Armar para gravação"), true,
                          cabecalhos[indice]->estaArmada());
            menu.addItem (2, u8 ("Inverter fase (Ø)"), true, faseInvertida (trilha));
            menu.addSeparator();

            juce::PopupMenu menuEntrada;
            auto entradas = nomesEntradas();
            if (entradas.isEmpty())
                menuEntrada.addItem (100, u8 ("Sem entrada neste aparelho"), false);
            for (int i = 0; i < entradas.size(); ++i)
                menuEntrada.addItem (100 + i, entradas[i], true,
                                     cabecalhos[indice]->getEntrada() == i);
            menu.addSubMenu (u8 ("Entrada"), menuEntrada);

            juce::PopupMenu menuSends;
            auto barramentos = nomesBarramentos();
            const double niveis[] = { -24.0, -18.0, -12.0, -6.0, 0.0, 6.0 };
            for (int bus = 0; bus < barramentos.size(); ++bus)
            {
                auto* send = acharSend (trilha, bus);
                juce::PopupMenu menuBus;
                menuBus.addItem (200 + bus * 20, u8 ("Send ligado"), true,
                                 send != nullptr);
                menuBus.addSeparator();
                for (int n = 0; n < 6; ++n)
                    menuBus.addItem (201 + bus * 20 + n,
                                     u8 ("Nível ") + juce::String (niveis[n], 0) + " dB",
                                     true,
                                     send != nullptr
                                         && std::abs (send->getGainDb() - niveis[n]) < 0.6);
                menuSends.addSubMenu (barramentos[bus]
                                          + (send != nullptr ? u8 ("  ●") : ""),
                                      menuBus);
            }
            menuSends.addSeparator();
            menuSends.addItem (5, u8 ("Abrir roteamento…"));
            menu.addSubMenu ("Sends", menuSends);

            juce::PopupMenu menuSaida;
            menuSaida.addItem (300, u8 ("Master"), false, true);
            menuSaida.addItem (5, u8 ("Abrir roteamento…"));
            menu.addSubMenu (u8 ("Saída"), menuSaida);

            menu.addSeparator();
            menu.addItem (7, u8 ("TRACO completo…"));
            menu.addItem (8, u8 ("Módulo da tira (TRACO/MINISAT/comp)"), true,
                          (bool) trilha.state.getProperty ("forjaModuloTira", true));
            menu.addItem (6, u8 ("FX da faixa…"));
            menu.addItem (3, u8 ("Renomear…"));
            menu.addItem (4, u8 ("Remover trilha"));

            menu.showMenuAsync (juce::PopupMenu::Options(),
                [this, indice, niveis] (int escolha)
                {
                    auto trilhasAgora = te::getAudioTracks (*edit);
                    if (escolha == 0
                        || ! juce::isPositiveAndBelow (indice, trilhasAgora.size()))
                        return;
                    auto& t = *trilhasAgora[indice];
                    if (escolha == 1)
                    {
                        bool armar = ! cabecalhos[indice]->estaArmada();
                        bool ok = armarTrilha (t, armar,
                                               cabecalhos[indice]->getEntrada());
                        cabecalhos[indice]->setArmadaVisual (armar && ok);
                        tiras[indice]->setArmadaVisual (armar && ok);
                    }
                    else if (escolha == 2)
                    {
                        bool novo = ! faseInvertida (t);
                        for (auto* plug : t.pluginList)
                            if (auto* eq = dynamic_cast<te::EqualiserPlugin*> (plug))
                            { eq->phaseInvert = novo; break; }
                        cabecalhos[indice]->setFaseVisual (novo);
                        tiras[indice]->setFaseVisual (novo);
                    }
                    else if (escolha == 3)
                        cabecalhos[indice]->iniciarRenomear();
                    else if (escolha == 4)
                        removerTrilha (&t);
                    else if (escolha == 5)
                        mostrarRota (t);
                    else if (escolha == 6)
                        mostrarFX (t);
                    else if (escolha == 7)
                        mostrarEQ (t);
                    else if (escolha == 8)
                    {
                        // Track pelada: desliga o módulo da tira sem
                        // perder ajustes; VST externo continua na cadeia.
                        bool novo = ! (bool) t.state.getProperty (
                            "forjaModuloTira", true);
                        t.state.setProperty ("forjaModuloTira", novo, nullptr);
                        for (auto* plug : t.pluginList)
                            if (dynamic_cast<te::EqualiserPlugin*> (plug) != nullptr
                                || dynamic_cast<te::CompressorPlugin*> (plug) != nullptr
                                || dynamic_cast<te::AirWindowsDrive*> (plug) != nullptr
                                || dynamic_cast<te::AirWindowsDeEss*> (plug) != nullptr)
                                plug->setEnabled (novo);
                        remontarTudo();
                    }
                    else if (escolha >= 100 && escolha < 200)
                    {
                        cabecalhos[indice]->setEntrada (escolha - 100);
                        tiras[indice]->setArmadaVisual (
                            cabecalhos[indice]->estaArmada());
                    }
                    else if (escolha >= 200 && escolha < 300)
                    {
                        int bus = (escolha - 200) / 20;
                        int resto = (escolha - 200) % 20;
                        auto* send = acharSend (t, bus);
                        if (resto == 0)
                        {
                            if (send != nullptr)
                                send->deleteFromParent();
                            else if (auto plug = edit->getPluginCache()
                                         .createNewPlugin (
                                             te::AuxSendPlugin::xmlTypeName, {}))
                            {
                                t.pluginList.insertPlugin (
                                    *plug, (int) t.pluginList.size() - 1, nullptr); // pós-fader
                                if (auto* novo = dynamic_cast<te::AuxSendPlugin*> (plug.get()))
                                {
                                    novo->busNumber = bus;
                                    novo->setGainDb (-12.0f);
                                }
                            }
                        }
                        else
                        {
                            if (send == nullptr
                                && (send = [&]() -> te::AuxSendPlugin*
                                    {
                                        if (auto plug = edit->getPluginCache()
                                                .createNewPlugin (
                                                    te::AuxSendPlugin::xmlTypeName, {}))
                                        {
                                            t.pluginList.insertPlugin (
                                                *plug, (int) t.pluginList.size() - 1, nullptr); // pós-fader
                                            auto* novo = dynamic_cast<te::AuxSendPlugin*> (plug.get());
                                            if (novo != nullptr)
                                                novo->busNumber = bus;
                                            return novo;
                                        }
                                        return nullptr;
                                    }()) == nullptr)
                                return;
                            send->setGainDb ((float) niveis[resto - 1]);
                        }
                        dizer (u8 ("Send atualizado: ") + t.getName()
                               + " -> " + nomesBarramentos()[bus]);
                    }
                });
        }

        // Clique direito em qualquer ponto da tira/cabeçalho (inclusive
        // sobre knobs e botões) abre o menu da trilha.
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! e.mods.isPopupMenu())
            {
                // Toque longo (celular/tablet) abre o menu da trilha.
                toqueLongoComponente = e.eventComponent;
                toqueLongoInicio = juce::Time::getMillisecondCounter();
                toqueLongoDisparado = false;
                return;
            }
            for (int i = 0; i < cabecalhos.size(); ++i)
                if (e.eventComponent == cabecalhos[i]
                    || cabecalhos[i]->isParentOf (e.eventComponent)
                    || e.eventComponent == tiras[i]
                    || tiras[i]->isParentOf (e.eventComponent)
                    || (juce::isPositiveAndBelow (i, tirasH.size())
                        && (e.eventComponent == tirasH[i]
                            || tirasH[i]->isParentOf (e.eventComponent))))
                {
                    indiceSelecionada = i;
                    mostrarMenuTrilha (i);
                    return;
                }
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            toqueLongoComponente = nullptr;
        }

        void verificarToqueLongo()
        {
            if (toqueLongoComponente == nullptr || toqueLongoDisparado
                || juce::Time::getMillisecondCounter() - toqueLongoInicio < 650)
                return;
            toqueLongoDisparado = true;
            for (int i = 0; i < cabecalhos.size(); ++i)
                if (toqueLongoComponente == cabecalhos[i]
                    || cabecalhos[i]->isParentOf (toqueLongoComponente)
                    || toqueLongoComponente == tiras[i]
                    || tiras[i]->isParentOf (toqueLongoComponente))
                {
                    indiceSelecionada = i;
                    mostrarMenuTrilha (i);
                    return;
                }
        }

        void remontarTudo()
        {
            auto barramentos = nomesBarramentos();
            for (int i = 0; i < barramentos.size(); ++i)
                edit->setAuxBusName (i, barramentos[i]);
            // Remontar não pode desarmar visualmente quem estava armado
            // nem esquecer a entrada escolhida.
            std::map<uint64_t, std::pair<bool, int>> estadoArmar;
            for (auto* cab : cabecalhos)
                estadoArmar[cab->getTrilha().itemID.getRawID()] =
                    { cab->estaArmada(), cab->getEntrada() };
            cabecalhos.clear();
            tiras.clear();
            tirasH.clear();
            master.reset();
            masterH.reset();
            linhaTempo.reset (new LinhaTempo (*edit));
            linhaTempo->aoClicarRegua = [this] (double segundos)
            { edit->getTransport().setPosition (tracktion::TimePosition::fromSeconds (segundos)); };
            trilhasConteudo.addAndMakeVisible (*linhaTempo);

            auto entradas = nomesEntradas();
            auto trilhas = te::getAudioTracks (*edit);
            for (int i = 0; i < trilhas.size(); ++i)
            {
                auto* cabecalho = new CabecalhoTrilha (*trilhas[i], i + 1, entradas);
                cabecalho->selecionada = (i == indiceSelecionada);
                cabecalho->aoSelecionar = [this, i]
                {
                    indiceSelecionada = i;
                    for (int j = 0; j < cabecalhos.size(); ++j)
                    {
                        cabecalhos[j]->selecionada = (j == i);
                        cabecalhos[j]->repaint();
                    }
                };
                cabecalho->aoArmar = [this, i, cabecalho] (bool armar, int indice)
                {
                    bool ok = armarTrilha (cabecalho->getTrilha(), armar, indice);
                    if (juce::isPositiveAndBelow (i, tiras.size()))
                        tiras[i]->setArmadaVisual (armar && ok);
                    return ok;
                };
                cabecalho->aoFase = [this, i] (bool fase)
                {
                    if (juce::isPositiveAndBelow (i, tiras.size()))
                        tiras[i]->setFaseVisual (fase);
                };
                cabecalho->aoRenomear = [this] { remontarTudo(); };
                cabecalho->addMouseListener (this, true);
                cabecalho->aoRemover = [this, cabecalho]
                { removerTrilha (&cabecalho->getTrilha()); };
                cabecalho->aoFX = [this, cabecalho]
                { mostrarFX (cabecalho->getTrilha()); };
                cabecalho->aoMenu = [this, i] { mostrarMenuTrilha (i); };
                cabecalho->aoRota = [this, cabecalho]
                { mostrarRota (cabecalho->getTrilha()); };
                cabecalho->aoCarregarClipe = [this] (const juce::String& nome)
                {
                    dizer (u8 ("Clipe carregado: ") + nome);
                    remontarTudo();
                };
                cabecalhos.add (cabecalho);
                trilhasConteudo.addAndMakeVisible (cabecalho);

                auto* tira = new TiraCanal (*trilhas[i], i + 1);
                tira->aoRota = [this, tira] { mostrarRota (tira->getTrilha()); };
                tira->aoEQ = [this, tira] { mostrarEQ (tira->getTrilha()); };
                tira->aoArmar = [this, i, tira] (bool armar)
                {
                    int entrada = juce::isPositiveAndBelow (i, cabecalhos.size())
                                      ? cabecalhos[i]->getEntrada() : 0;
                    bool ok = armarTrilha (tira->getTrilha(), armar, entrada);
                    if (juce::isPositiveAndBelow (i, cabecalhos.size()))
                        cabecalhos[i]->setArmadaVisual (armar && ok);
                    return ok;
                };
                tira->aoFase = [this, i] (bool fase)
                {
                    if (juce::isPositiveAndBelow (i, cabecalhos.size()))
                        cabecalhos[i]->setFaseVisual (fase);
                };
                tira->addMouseListener (this, true);
                tira->setCompacta (tirasCompactas);
                auto estadoSalvo = estadoArmar.find (trilhas[i]->itemID.getRawID());
                if (estadoSalvo != estadoArmar.end())
                {
                    cabecalho->setEntrada (estadoSalvo->second.second);
                    cabecalho->setArmadaVisual (estadoSalvo->second.first);
                    tira->setArmadaVisual (estadoSalvo->second.first);
                }
                tiras.add (tira);
                mesaConteudo.addAndMakeVisible (tira);

                auto* tiraH = new TiraHorizontal (*trilhas[i], i + 1);
                tiraH->addMouseListener (this, true);
                tirasH.add (tiraH);
                mesaConteudo.addAndMakeVisible (tiraH);
            }
            master = std::make_unique<TiraMaster> (*edit);
            addAndMakeVisible (*master);
            masterH = std::make_unique<MasterHorizontal> (*edit);
            addAndMakeVisible (*masterH);
            resized();
            repaint();
        }

        void adicionarTrilha()
        {
            auto trilha = edit->insertNewAudioTrack (
                te::TrackInsertPoint::getEndOfTracks (*edit), nullptr);
            if (trilha == nullptr)
                return;
            trilha->setName (u8 ("Trilha ") + juce::String (cabecalhos.size() + 1));
            remontarTudo();
            dizer (u8 ("Trilha nova: arma para gravar ou carrega áudio/MIDI nela."));
        }

        void removerTrilha (te::AudioTrack* trilha)
        {
            auto nome = trilha->getName();
            edit->deleteTrack (trilha);
            remontarTudo();
            dizer (u8 ("Trilha removida: ") + nome);
        }

        void timerCallback() override
        {
            verificarToqueLongo();
            auto& t = edit->getTransport();
            auto posSeg = t.getPosition().inSeconds();
            auto beats = edit->tempoSequence.toBeats (t.getPosition()).inBeats();
            auto compasso = (int) (beats / 4.0) + 1;
            auto tempo = (int) std::fmod (juce::jmax (0.0, beats), 4.0) + 1;
            auto minutos = (int) (posSeg / 60.0);
            auto segundos = (int) std::fmod (juce::jmax (0.0, posSeg), 60.0);
            posicao.setText (juce::String (compasso) + "." + juce::String (tempo)
                                 + "  ·  " + juce::String (minutos) + ":"
                                 + juce::String (segundos).paddedLeft ('0', 2)
                                 + (t.isRecording() ? u8 ("  ·  ● GRAVANDO")
                                    : t.isPlaying() ? u8 ("  ·  tocando") : ""),
                             juce::dontSendNotification);
            if (loop.getToggleState() != t.looping.get())
                loop.setToggleState (t.looping.get(), juce::dontSendNotification);
            gravar.setButtonText (t.isRecording() ? u8 ("● Gravando…")
                                                  : u8 ("● Gravar"));
            play.setColour (juce::TextButton::buttonColourId,
                            t.isPlaying() ? brasa : juce::Colour (0xff232833));
            play.setColour (juce::TextButton::textColourOffId,
                            t.isPlaying() ? juce::Colour (0xff1a1005) : texto);
            int secaoAtual = juce::jlimit (0, botoesSecao.size() - 1,
                                           (int) (beats / 32.0));
            for (int i = 0; i < botoesSecao.size(); ++i)
            {
                botoesSecao[i]->setColour (juce::TextButton::buttonColourId,
                    i == secaoAtual ? brasa : juce::Colour (0xff232833));
                botoesSecao[i]->setColour (juce::TextButton::textColourOffId,
                    i == secaoAtual ? juce::Colour (0xff1a1005) : texto);
            }
            atualizarDispositivo();
            for (auto* tira : tiras)
                tira->setTocando (t.isPlaying());
            for (auto* tiraH : tirasH)
                tiraH->setTocando (t.isPlaying());
            if (master != nullptr)
                master->setTocando (t.isPlaying());
            if (masterH != nullptr)
                masterH->setTocando (t.isPlaying());
            if (linhaTempo != nullptr)
                linhaTempo->repaint();
        }


        void atualizarDispositivo()
        {
            auto& adm = engine.getDeviceManager().deviceManager;
            auto textoDisp = adm.getCurrentAudioDeviceType();
            if (auto* disp = adm.getCurrentAudioDevice())
                textoDisp += " · " + disp->getName()
                           + " · " + juce::String ((int) disp->getCurrentSampleRate())
                           + " Hz · buffer "
                           + juce::String (disp->getCurrentBufferSizeSamples());
            else
                textoDisp = u8 ("Sem dispositivo de áudio");
            if (dispositivo.getText() != textoDisp)
                dispositivo.setText (textoDisp, juce::dontSendNotification);
        }

        void mostrarMenuArquivo()
        {
            juce::PopupMenu menu;
            menu.addItem (1, "Novo projeto");
            menu.addItem (2, "Abrir projeto…");
            menu.addItem (3, "Salvar");
            menu.addItem (4, "Salvar como…");
            menu.addSeparator();
            menu.addItem (5, u8 ("Importar áudio/MIDI…"));
            menu.addSeparator();
            menu.addItem (6, u8 ("Exportar mixagem (WAV)…"));
            menu.addItem (7, u8 ("Exportar MIDI…"));
            menu.showMenuAsync (juce::PopupMenu::Options()
                                    .withTargetComponent (&menuArquivo),
                [this] (int escolha)
                {
                    switch (escolha)
                    {
                        case 1: novoProjeto(); break;
                        case 2: abrirProjeto(); break;
                        case 3: salvarProjeto (false); break;
                        case 4: salvarProjeto (true); break;
                        case 5: importarArquivo(); break;
                        case 6: exportar (false); break;
                        case 7: exportar (true); break;
                        default: break;
                    }
                });
        }

        void novoProjeto()
        {
            edit->getTransport().stop (false, false);
            auto arquivo = juce::File::getSpecialLocation (juce::File::tempDirectory)
                               .getChildFile ("forja-daw-projeto-"
                                              + juce::String (juce::Random::getSystemRandom().nextInt (1000000))
                                              + ".tracktionedit");
            edit = te::createEmptyEdit (engine, arquivo);
            edit->playInStopEnabled = true;
            for (auto* t : te::getAudioTracks (*edit))
                edit->deleteTrack (t);
            arquivoAtual = juce::File{};
            indiceSelecionada = -1;
            prepararEntradas();
            remontarTudo();
            dizer (u8 ("Projeto novo, vazio: + Adicionar trilha para começar."));
        }

        void importarArquivo()
        {
            seletor = std::make_unique<juce::FileChooser> (
                u8 ("Importar áudio ou MIDI"), juce::File{},
                "*.wav;*.mp3;*.flac;*.ogg;*.aif;*.aiff;*.mid;*.midi");
            seletor->launchAsync (juce::FileBrowserComponent::openMode
                                      | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::canSelectMultipleItems,
                [this] (const juce::FileChooser& fc)
                {
                    auto arquivos = fc.getResults();
                    if (arquivos.isEmpty())
                        return;
                    for (int i = 0; i < arquivos.size(); ++i)
                    {
                        // Primeiro arquivo vai para a trilha selecionada
                        // (se houver); os demais ganham trilha nova.
                        if (i == 0 && indiceSelecionada >= 0
                            && indiceSelecionada < cabecalhos.size())
                        {
                            cabecalhos[indiceSelecionada]->importarArquivo (arquivos[i]);
                        }
                        else
                        {
                            adicionarTrilha();
                            if (! cabecalhos.isEmpty())
                                cabecalhos.getLast()->importarArquivo (arquivos[i]);
                        }
                        remontarTudo();
                    }
                    dizer (u8 ("Importado: ") + arquivos[0].getFileName()
                           + (arquivos.size() > 1
                                  ? " (+" + juce::String (arquivos.size() - 1) + ")"
                                  : ""));
                });
        }

        void exportarPara (juce::File arquivo, bool midi)
        {
            dizer (u8 ("Exportando…"));
            te::Renderer::Parameters params (*edit);
            params.tracksToDo = te::toBitSet (te::getAllTracks (*edit));
            params.destFile = arquivo;
            params.createMidiFile = midi;
            params.audioFormat = midi ? nullptr : &formatoWav;
            params.bitDepth = 24;
            auto duracao = edit->getLength().inSeconds();
            params.time = tracktion::TimeRange (
                tracktion::TimePosition::fromSeconds (0.0),
                tracktion::TimePosition::fromSeconds (juce::jmax (1.0, duracao)));
            params.useMasterPlugins = true;
            auto* edicao = edit.get();
            juce::Thread::launch ([this, params, arquivo, edicao]
            {
                auto resultado = te::Renderer::renderToFile (
                    u8 ("Exportar da Forja DAW"), params);
                juce::MessageManager::callAsync ([this, resultado, arquivo, edicao]
                {
                    if (edit.get() != edicao)
                        return;
                    dizer (resultado.existsAsFile()
                               ? u8 ("Exportado: ") + arquivo.getFileName()
                               : u8 ("A exportação falhou."));
                });
            });
        }

        void exportar (bool midi)
        {
            if (te::getAudioTracks (*edit).isEmpty())
            {
                dizer (u8 ("Nada para exportar: adiciona uma trilha primeiro."));
                return;
            }
            seletor = std::make_unique<juce::FileChooser> (
                midi ? u8 ("Exportar MIDI") : u8 ("Exportar mixagem"),
                juce::File{}, midi ? "*.mid" : "*.wav");
            seletor->launchAsync (juce::FileBrowserComponent::saveMode
                                      | juce::FileBrowserComponent::canSelectFiles
                                      | juce::FileBrowserComponent::warnAboutOverwriting,
                [this, midi] (const juce::FileChooser& fc)
                {
                    auto arquivo = fc.getResult();
                    if (arquivo == juce::File{})
                        return;
                    auto extensao = midi ? "mid" : "wav";
                    if (! arquivo.hasFileExtension (extensao))
                        arquivo = arquivo.withFileExtension (extensao);
                    exportarPara (arquivo, midi);
                });
        }

        void mostrarConfiguracoes()
        {
            auto* tela = new TelaConfiguracoes (engine);
            tela->aoAplicar = [this]
            {
                // A lista de entradas reconstrói de forma assíncrona;
                // remonta depois para os canais novos aparecerem.
                juce::Timer::callAfterDelay (400, [this]
                {
                    prepararEntradas();
                    remontarTudo();
                    atualizarDispositivo();
                });
            };
            juce::DialogWindow::LaunchOptions opcoes;
            opcoes.content.setOwned (tela);
            opcoes.dialogTitle = u8 ("Áudio e MIDI");
            opcoes.dialogBackgroundColour = ferro;
            opcoes.escapeKeyTriggersCloseButton = true;
            opcoes.useNativeTitleBar = true;
            opcoes.resizable = false;
            opcoes.launchAsync();
        }

        void salvarProjeto (bool como)
        {
            if (! como && arquivoAtual.existsAsFile())
            {
                te::EditFileOperations operacoes (*edit);
                auto ok = operacoes.saveAs (arquivoAtual, true);
                dizer (ok ? u8 ("Projeto salvo: ") + arquivoAtual.getFileName()
                          : u8 ("Não consegui salvar o projeto."));
                return;
            }
            seletor = std::make_unique<juce::FileChooser> (
                "Salvar projeto da Forja DAW", juce::File{}, "*.tracktionedit");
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
                    if (ok)
                        arquivoAtual = arquivo;
                    dizer (ok ? u8 ("Projeto salvo: ") + arquivo.getFileName()
                              : u8 ("Não consegui salvar o projeto."));
                });
        }

        void abrirProjeto()
        {
            seletor = std::make_unique<juce::FileChooser> (
                "Abrir projeto da Forja DAW", juce::File{}, "*.tracktionedit");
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
                        arquivoAtual = arquivo;
                        indiceSelecionada = -1;
                        edit->playInStopEnabled = true;
                        prepararEntradas();
                        remontarTudo();
                        dizer (u8 ("Projeto aberto: ") + arquivo.getFileName());
                    }
                    else
                        dizer (u8 ("Não consegui abrir esse projeto."));
                });
        }

        te::Engine& engine;
        std::unique_ptr<te::Edit> edit;
        juce::Label titulo, posicao, estado, bpm, bpmRotulo;
        juce::TextButton inicio, play, pausa, parar, gravar, loop, metronomo;
        juce::TextButton adicionar, salvar, abrir, desfazer, refazer;
        juce::TextButton menuArquivo, configAudio, ocultarMixer, compactas;
        Divisor divisor;
        float fracaoMesa = 0.52f;
        bool tirasCompactas = false;
        juce::MenuBarComponent barraMenus;
        ModoMixer modoMixer = ModoMixer::completo;
        ModoMixer ultimoModoVisivel = ModoMixer::completo;
        bool mostrarTimeline = true;
        bool mostrarSecoes = true;
        juce::Label dispositivo;
        juce::File arquivoAtual;
        int indiceSelecionada = -1;
        juce::Component* toqueLongoComponente = nullptr;
        juce::uint32 toqueLongoInicio = 0;
        bool toqueLongoDisparado = false;
        juce::WavAudioFormat formatoWav;
        juce::OwnedArray<juce::TextButton> botoesSecao;
        juce::OwnedArray<CabecalhoTrilha> cabecalhos;
        juce::OwnedArray<TiraCanal> tiras;
        juce::OwnedArray<TiraHorizontal> tirasH;
        std::unique_ptr<LinhaTempo> linhaTempo;
        std::unique_ptr<TiraMaster> master;
        std::unique_ptr<MasterHorizontal> masterH;
        juce::Component mesaConteudo, trilhasConteudo;
        juce::Viewport trilhasViewport;
        juce::Viewport mesaViewport;
        std::unique_ptr<juce::FileChooser> seletor;
    };

    //======================================================================
    // Tela inicial: o que vamos fazer?
    class TelaInicial : public juce::Component,
                        private juce::Timer
    {
    public:
        std::function<void (const juce::String&)> aoEscolher;

        explicit TelaInicial (te::Engine& motor) : engine (motor)
        {
            const char* modos[] = { "Tocar ao vivo", "Gravar", "Tocar multitracks" };
            for (auto* modo : modos)
            {
                auto* b = new juce::TextButton (u8 (modo));
                estiloBotao (*b);
                auto nome = u8 (modo);
                b->onClick = [this, nome] { if (aoEscolher != nullptr) aoEscolher (nome); };
                botoes.add (b);
                addAndMakeVisible (b);
            }
            // Assistente da primeira abertura: configurar interface,
            // entradas/saídas e buffer, com teste de som.
            configurar.setButtonText (u8 ("⚙ Configurar áudio/MIDI"));
            estiloBotao (configurar, true);
            configurar.onClick = [this] { mostrarConfiguracoes(); };
            addAndMakeVisible (configurar);
            testarSom.setButtonText (u8 ("🔊 Testar som"));
            estiloBotao (testarSom);
            testarSom.onClick = [this]
            { engine.getDeviceManager().deviceManager.playTestSound(); };
            addAndMakeVisible (testarSom);
            resumo.setColour (juce::Label::textColourId, apagado);
            resumo.setFont (juce::FontOptions (13.0f));
            resumo.setJustificationType (juce::Justification::centred);
            addAndMakeVisible (resumo);
            atualizarResumo();
            startTimerHz (2);
            if (! arquivoConfigurado().existsAsFile())
                juce::Timer::callAfterDelay (350, [this]
                { if (isShowing()) mostrarConfiguracoes(); });
        }

        static juce::File arquivoConfigurado()
        {
            return juce::File::getSpecialLocation (
                       juce::File::userApplicationDataDirectory)
                .getChildFile ("ForjaDAW").getChildFile ("configurado.txt");
        }

        void mostrarConfiguracoes()
        {
            auto* tela = new TelaConfiguracoes (engine);
            tela->aoAplicar = [this]
            {
                auto arquivo = arquivoConfigurado();
                arquivo.getParentDirectory().createDirectory();
                arquivo.replaceWithText ("configurado");
                atualizarResumo();
            };
            juce::DialogWindow::LaunchOptions opcoes;
            opcoes.content.setOwned (tela);
            opcoes.dialogTitle = u8 ("Primeira configuração — áudio e MIDI");
            opcoes.dialogBackgroundColour = ferro;
            opcoes.escapeKeyTriggersCloseButton = true;
            opcoes.useNativeTitleBar = true;
            opcoes.resizable = false;
            opcoes.launchAsync();
        }

        void atualizarResumo()
        {
            auto& adm = engine.getDeviceManager().deviceManager;
            juce::String textoResumo = adm.getCurrentAudioDeviceType();
            if (auto* disp = adm.getCurrentAudioDevice())
                textoResumo += " · " + disp->getName() + " · "
                    + juce::String ((int) disp->getCurrentSampleRate()) + " Hz · buffer "
                    + juce::String (disp->getCurrentBufferSizeSamples())
                    + u8 (" · entradas: ")
                    + juce::String (disp->getInputChannelNames().size());
            else
                textoResumo = u8 ("Sem dispositivo de áudio — configura aqui embaixo.");
            resumo.setText (textoResumo, juce::dontSendNotification);
        }

        void timerCallback() override { atualizarResumo(); }

        void paint (juce::Graphics& g) override
        {
            juce::ColourGradient grad (juce::Colour (0xff26221f), 0.0f, 0.0f,
                                       ferro, 0.0f, (float) getHeight(), false);
            g.setGradientFill (grad);
            g.fillAll();
            g.setColour (brasa.withAlpha (0.8f));
            g.fillRect (0, getHeight() - 6, getWidth(), 6);
            g.fillRect (0, 0, getWidth(), 3);
            auto area = getLocalBounds();
            // Fita creme com o lema, como na mesa.
            auto fitaArea = juce::Rectangle<int> (area.getCentreX() - 260,
                                                  area.getHeight() / 2 - 118,
                                                  520, 30);
            desenharFitaNome (g, fitaArea,
                              u8 ("Feita por quem toca no culto"), 14.0f);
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
            auto configFaixa = area.withY (area.getHeight() / 2 + 150)
                                   .withHeight (52)
                                   .withSizeKeepingCentre (
                                       juce::jmin (560, area.getWidth() - 40), 52);
            configurar.setBounds (configFaixa.removeFromLeft (
                                      configFaixa.getWidth() * 2 / 3).reduced (6));
            testarSom.setBounds (configFaixa.reduced (6));
            resumo.setBounds (area.withY (area.getHeight() / 2 + 206)
                                  .withHeight (26));
        }

    private:
        te::Engine& engine;
        juce::OwnedArray<juce::TextButton> botoes;
        juce::TextButton configurar, testarSom;
        juce::Label resumo;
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
                if (trabalho == nullptr)
                {
                    trabalho = std::make_unique<TelaTrabalho> (engine, modo);
                    trabalho->aoVoltarInicio = [this]
                    {
                        trabalho->setVisible (false);
                        inicial.setVisible (true);
                    };
                    addAndMakeVisible (*trabalho);
                }
                trabalho->setVisible (true);
                inicial.setVisible (false);
                resized();
                trabalho->grabKeyboardFocus();
            };
            setSize (1280, 900);
            if (std::getenv ("FORJA_DEMO") != nullptr && inicial.aoEscolher != nullptr)
            {
                inicial.aoEscolher ("Gravar");
                if (trabalho != nullptr)
                    trabalho->demonstracao();
            }
        }

        void resized() override
        {
            inicial.setBounds (getLocalBounds());
            if (trabalho != nullptr)
                trabalho->setBounds (getLocalBounds());
        }

    private:
        te::Engine engine { "Forja DAW",
                            std::make_unique<ComportamentoUI>(), nullptr };
        TelaInicial inicial { engine };
        std::unique_ptr<TelaTrabalho> trabalho;
    };
} // namespace

//==============================================================================
class ForjaDAWApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return "Forja DAW"; }
    const juce::String getApplicationVersion() override { return "0.2.0"; }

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
            // Janela normal do sistema: minimizar, maximizar e fechar,
            // tamanho inicial sensato dentro da tela, redimensionável.
            setUsingNativeTitleBar (true);
            setTitleBarButtonsRequired (DocumentWindow::allButtons, false);
            setResizable (true, true);
            setResizeLimits (900, 600, 10000, 10000);
            setContentOwned (new ComponentePrincipal(), false);
            auto areaUtil = juce::Desktop::getInstance().getDisplays()
                                .getPrimaryDisplay()->userArea;
            auto largura = juce::jmin (1280, (int) (areaUtil.getWidth() * 0.92));
            auto altura = juce::jmin (860, (int) (areaUtil.getHeight() * 0.92));
            centreWithSize (juce::jmax (900, largura), juce::jmax (600, altura));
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
