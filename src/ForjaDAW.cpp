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
            : cor (corTampa), minV (minimo), maxV (maximo), valor (inicial) {}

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

        void mouseDrag (const juce::MouseEvent& e) override
        {
            auto delta = (double) (yInicial - e.position.y) / 110.0 * (maxV - minV);
            setValor (valorInicial + delta);
            if (aoMudar != nullptr)
                aoMudar (valor);
        }

    private:
        juce::Colour cor;
        double minV, maxV, valor;
        float yInicial = 0.0f;
        double valorInicial = 0.0;
    };

    juce::Label* rotulo (const char* textoRotulo)
    {
        auto* l = new juce::Label ({}, u8 (textoRotulo));
        l->setFont (juce::FontOptions (7.5f, juce::Font::bold));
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

    //======================================================================
    // Tira de canal da mesa, densa como a referência: fileiras completas
    // de knobs, M/S/Ø, SAÍDA MAIN, fader comprido com medidor, fita.
    class TiraCanal : public juce::Component,
                      private juce::Timer
    {
    public:
        static constexpr int larguraIdeal = 80;

        TiraCanal (te::AudioTrack& trilha, int numero)
            : track (trilha), num (numero)
        {
            struct Fila { const char* nome; juce::Colour cor; double min, max, ini; };
            const Fila filas[] = {
                { "GANHO",       azul,     -24.0, 24.0, 0.0 },
                { "CORTE GRAVE", ambar,      0.0,  1.0, 0.0 },
                { "AGUDO",       azul,     -15.0, 15.0, 0.0 },
                { "MÉDIO",       azul,     -15.0, 15.0, 0.0 },
                { "GRAVE",       azul,     -15.0, 15.0, 0.0 },
                { "COMP LIMIAR", brasa,     0.01,  1.0, 1.0 },
                { "COMP RAZÃO",  brasa,      1.0, 20.0, 1.0 },
                { "SATURAÇÃO",   vermelho,   0.0,  1.0, 0.0 },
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

            // EQ e compressor internos: reaproveita os que a trilha já
            // tiver (a mesa remonta ao adicionar/remover/reabrir).
            auto& edit = track.edit;
            for (auto* p : track.pluginList)
            {
                if (eq == nullptr)   eq   = dynamic_cast<te::EqualiserPlugin*> (p);
                if (comp == nullptr) comp = dynamic_cast<te::CompressorPlugin*> (p);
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

            ganho->aoMudar = [this] (double) { aplicarVolume(); };
            agudo->aoMudar = [this] (double v) { if (eq != nullptr && track.pluginList.contains (eq)) eq->setHighGain ((float) v); };
            medio->aoMudar = [this] (double v) { if (eq != nullptr && track.pluginList.contains (eq)) { eq->setMidGain1 ((float) v); eq->setMidGain2 ((float) v); } };
            grave->aoMudar = [this] (double v) { if (eq != nullptr && track.pluginList.contains (eq)) eq->setLowGain ((float) v); };
            corte->aoMudar = [this] (double v) { if (eq != nullptr && track.pluginList.contains (eq)) eq->setLowFreq (20.0f + (float) v * 380.0f); };
            limiar->aoMudar = [this] (double v) { if (comp != nullptr && track.pluginList.contains (comp)) comp->setThreshold ((float) v); };
            razao->aoMudar  = [this] (double v) { if (comp != nullptr && track.pluginList.contains (comp)) comp->setRatio ((float) v); };
            pan->aoMudar = [this] (double v)
            {
                if (auto* vp = track.getVolumePlugin())
                    vp->setPan ((float) v);
            };
            // Sem sends na tira da DAW (decisão do Pablo: envio fica na
            // DAW mesmo; sends só no mixer do Drumforge). No lugar, a
            // saturação para o gostinho analógico — visual nesta rodada,
            // o DSP Forja entra na integração gradual dos plugins.
            (void) saturacao;

            // Knobs nascem com o valor que já está no plugin, para o
            // gráfico do EQ e a tira nunca contarem histórias diferentes.
            if (eq != nullptr)
            {
                agudo->setValor (eq->hiGainValue.get());
                medio->setValor ((eq->midGainValue1.get() + eq->midGainValue2.get()) * 0.5);
                grave->setValor (eq->loGainValue.get());
                corte->setValor (juce::jlimit (0.0, 1.0,
                    ((double) eq->loFreqValue.get() - 20.0) / 380.0));
            }
            if (auto* vp = track.getVolumePlugin())
                pan->setValor (vp->getPan());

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

            eqGrafico.setButtonText (u8 ("EQ ▸"));
            eqGrafico.setTooltip (u8 ("Abrir o EQ em modo gráfico"));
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


            auto nivel = tocando && ! track.isMuted (false)
                             ? (float) fader.getValue() * (0.55f + 0.35f * std::abs (std::sin (faseAnim)))
                             : 0.0f;
            desenharMedidor (g, medidorArea, nivel);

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
                for (int i = 0; i < knobs.size(); ++i)
                {
                    auto faixa = area.removeFromTop (26);
                    knobs[i]->setBounds (faixa.removeFromTop (18).withSizeKeepingCentre (18, 18));
                    rotulos[i]->setBounds (faixa);
                }
            auto ms = area.removeFromTop (20);
            auto terco = ms.getWidth() / 3;
            mute.setBounds (ms.removeFromLeft (terco).reduced (1));
            solo.setBounds (ms.removeFromLeft (terco).reduced (1));
            fase.setBounds (ms.reduced (1));
            auto linhaArm = area.removeFromTop (20);
            if (compacta)
                armar.setBounds (linhaArm.reduced (1));
            else
            {
                armar.setBounds (linhaArm.removeFromLeft (linhaArm.getWidth() / 2).reduced (1));
                eqGrafico.setBounds (linhaArm.reduced (1));
                saida.setBounds (area.removeFromTop (16).reduced (1));
            }
            area.removeFromBottom (22);              // fita
            medidorArea = area.removeFromRight (7).reduced (0, 6);
            fader.setBounds (area);
        }

    private:
        void aplicarVolume()
        {
            if (auto* vp = track.getVolumePlugin())
                vp->setVolumeDb ((float) ganho->getValor()
                                 + (float) (fader.getValue() - 0.75) * 40.0f);
        }

        void timerCallback() override { faseAnim += 0.35f; repaint (medidorArea); }

        te::AudioTrack& track;
        int num;
        te::EqualiserPlugin* eq = nullptr;
        te::CompressorPlugin* comp = nullptr;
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
        float faseAnim = 0.0f;
    };

    //======================================================================
    // Master dourado fixo à direita da mesa, com limiter visual.
    class TiraMaster : public juce::Component,
                       private juce::Timer
    {
    public:
        static constexpr int larguraIdeal = 96;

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

            g.setColour (brasaClara);
            g.fillRoundedRectangle (limiterArea.toFloat(), 2.0f);
            g.setColour (juce::Colour (0xff1a1005));
            g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
            g.drawText (u8 ("LIMITER −0,3 dB"), limiterArea, juce::Justification::centred);

            auto nivel = tocando
                             ? (float) fader.getValue() * (0.6f + 0.3f * std::abs (std::sin (faseAnim)))
                             : 0.0f;
            desenharMedidor (g, medidorArea, nivel);
            desenharMedidor (g, medidorArea2, nivel * 0.92f);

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
                auto faixa = area.removeFromTop (28);
                knobs[i]->setBounds (faixa.removeFromTop (20).withSizeKeepingCentre (20, 20));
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
            faseAnim += 0.35f;
            repaint (medidorArea);
            repaint (medidorArea2);
        }

        te::Edit& edit;
        juce::OwnedArray<Knob> knobs;
        juce::OwnedArray<juce::Label> rotulos;
        FaderMesa fader;
        juce::Rectangle<int> medidorArea, medidorArea2, limiterArea;
        bool tocando = false;
        float faseAnim = 0.0f;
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

            auto nivel = tocando && ! track.isMuted (false)
                             ? (float) fader.getValue()
                                   * (0.55f + 0.35f * std::abs (std::sin (faseAnim)))
                             : 0.0f;
            desenharMedidorHorizontal (g, medidorArea, nivel);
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
        void timerCallback() override { faseAnim += 0.35f; repaint (medidorArea); }

        te::AudioTrack& track;
        int num;
        FaderHorizontal fader;
        Knob panKnob;
        juce::Label* panRotulo = nullptr;
        juce::TextButton mute, solo;
        juce::Rectangle<int> numeroArea, fitaArea, medidorArea;
        bool tocando = false;
        float faseAnim = 0.0f;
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
            auto nivel = tocando
                             ? (float) fader.getValue()
                                   * (0.6f + 0.3f * std::abs (std::sin (faseAnim)))
                             : 0.0f;
            desenharMedidorHorizontal (g, medidorArea, nivel);
            desenharMedidorHorizontal (g, medidorArea2, nivel * 0.92f);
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
            faseAnim += 0.35f;
            repaint (medidorArea);
            repaint (medidorArea2);
        }

        te::Edit& edit;
        FaderHorizontal fader;
        Knob panKnob;
        juce::Label* panRotulo = nullptr;
        juce::Rectangle<int> fitaArea, medidorArea, medidorArea2;
        bool tocando = false;
        float faseAnim = 0.0f;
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
            nome.setBounds (linha1.removeFromLeft (linha1.getWidth() - 164));
            fx.setBounds (linha1.removeFromLeft (30).reduced (1));
            rota.setBounds (linha1.removeFromLeft (38).reduced (1));
            fase.setBounds (linha1.removeFromLeft (24).reduced (1));
            mute.setBounds (linha1.removeFromLeft (24).reduced (1));
            solo.setBounds (linha1.removeFromLeft (24).reduced (1));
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
        juce::TextButton armar, mute, solo, arquivo, remover, fx, rota, fase;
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
                    g.setColour (midi ? juce::Colour (0xff7fb2e8) : brasaClara);
                    g.drawRoundedRectangle (bloco.toFloat().reduced (0.5f), 5.0f, 1.0f);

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
            if (e.y > alturaRegua || aoClicarRegua == nullptr)
                return;
            auto segundosVisiveis = juce::jmax (16.0, duracaoProjeto() * 1.15);
            auto segundos = (double) e.x / (double) juce::jmax (1, getWidth())
                            * segundosVisiveis;
            aoClicarRegua (juce::jmax (0.0, segundos));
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

        te::Edit& edit;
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
            setup.useDefaultInputChannels = true;
            setup.useDefaultOutputChannels = true;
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
            bool viuEq = false, viuComp = false;
            for (auto* plug : track.pluginList)
            {
                if (dynamic_cast<te::VolumeAndPanPlugin*> (plug) != nullptr)
                    continue;
                bool daTira = false;
                if (dynamic_cast<te::EqualiserPlugin*> (plug) != nullptr && ! viuEq)
                { viuEq = true; daTira = true; }
                if (dynamic_cast<te::CompressorPlugin*> (plug) != nullptr && ! viuComp)
                { viuComp = true; daTira = true; }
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
            for (auto* plug : track.pluginList)
                if (auto* e = dynamic_cast<te::EqualiserPlugin*> (plug))
                { eq = e; break; }

            titulo.setText (u8 ("EQ gráfico — ") + track.getName(),
                            juce::dontSendNotification);
            titulo.setFont (juce::FontOptions (16.0f, juce::Font::bold));
            titulo.setColour (juce::Label::textColourId, texto);
            addAndMakeVisible (titulo);
            nota.setText (u8 ("Grave e agudo são prateleira (shelf); os dois médios "
                              "são sino (peak). Os knobs da tira mexem nestas bandas."),
                          juce::dontSendNotification);
            nota.setColour (juce::Label::textColourId, apagado);
            nota.setFont (juce::FontOptions (11.0f));
            addAndMakeVisible (nota);
            addAndMakeVisible (curva);

            struct Def { const char* nome; };
            const Def defs[] = { { "Grave" }, { "Médio 1" }, { "Médio 2" }, { "Agudo" } };
            for (int i = 0; i < 4; ++i)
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
            startTimer (250);
            setSize (640, 520);
        }

        std::function<void()> aoFechar;
        void paint (juce::Graphics& g) override { g.fillAll (ferro); }

        void resized() override
        {
            auto area = getLocalBounds().reduced (12);
            titulo.setBounds (area.removeFromTop (26));
            nota.setBounds (area.removeFromTop (30));
            curva.setBounds (area.removeFromTop (210).reduced (0, 4));
            for (auto* b : bandas)
            {
                auto faixaBanda = area.removeFromTop (40).reduced (0, 3);
                b->nome.setBounds (faixaBanda.removeFromLeft (86));
                auto terco = faixaBanda.getWidth() / 3;
                b->freq.setBounds (faixaBanda.removeFromLeft (terco).reduced (2, 0));
                b->ganho.setBounds (faixaBanda.removeFromLeft (terco).reduced (2, 0));
                b->q.setBounds (faixaBanda.reduced (2, 0));
            }
            fechar.setBounds (area.removeFromBottom (36)
                                  .removeFromRight (110).reduced (2));
        }

    private:
        struct Curva : public juce::Component
        {
            te::EqualiserPlugin* eq = nullptr;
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
                    auto db = (double) eq->getDBGainAtFrequency ((float) freq);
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
            else             { eq->setHighFreq (f); eq->setHighGain (g); eq->setHighQ (q); }
            curva.repaint();
        }

        void atualizarSliders()
        {
            curva.eq = eq;
            if (eq == nullptr)
                return;
            const float freqs[]  = { eq->loFreqValue.get(), eq->midFreqValue1.get(),
                                     eq->midFreqValue2.get(), eq->hiFreqValue.get() };
            const float ganhos[] = { eq->loGainValue.get(), eq->midGainValue1.get(),
                                     eq->midGainValue2.get(), eq->hiGainValue.get() };
            const float qs[]     = { eq->loQValue.get(), eq->midQValue1.get(),
                                     eq->midQValue2.get(), eq->hiQValue.get() };
            for (int i = 0; i < 4; ++i)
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
        te::EqualiserPlugin* eq = nullptr;
        juce::Label titulo, nota;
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

            posicao.setFont (juce::FontOptions (16.0f, juce::Font::bold));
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

        void paint (juce::Graphics& g) override { g.fillAll (ferro); }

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
            auto cab = area.removeFromTop (30);
            menuArquivo.setBounds (cab.removeFromLeft (86).reduced (2));
            configAudio.setBounds (cab.removeFromLeft (104).reduced (2));
            titulo.setBounds (cab.removeFromLeft (300));
            posicao.setBounds (cab);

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
                b->setBounds (secoes.removeFromLeft (104).reduced (2));
            desfazer.setBounds (secoes.removeFromRight (96).reduced (2));
            refazer.setBounds  (secoes.removeFromRight (96).reduced (2));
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
            auto cabArea = juce::Rectangle<int> (0, LinhaTempo::alturaRegua, 250,
                alturaConteudo - LinhaTempo::alturaRegua);
            for (auto* cabecalho : cabecalhos)
                cabecalho->setBounds (cabArea.removeFromTop (LinhaTempo::alturaFaixa)
                                          .reduced (0, 2));
            if (linhaTempo != nullptr)
                linhaTempo->setBounds (250, 0, trilhasConteudo.getWidth() - 250,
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
                    wip->setMonitorMode (te::InputDevice::MonitorMode::automatic);
                    wip->setEnabled (true);
                }
            for (auto& midi : dm.getMidiInDevices())
                if (midi != nullptr)
                {
                    midi->setMonitorMode (te::InputDevice::MonitorMode::automatic);
                    midi->setEnabled (true);
                }
            edit->getTransport().ensureContextAllocated();
        }

        // Entradas do cabeçalho: áudio primeiro, depois MIDI com prefixo.
        juce::StringArray nomesEntradas()
        {
            juce::StringArray nomes;
            auto& dm = engine.getDeviceManager();
            for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
                if (auto* wip = dm.getWaveInDevice (i))
                    nomes.add (wip->getName());
            for (auto& midi : dm.getMidiInDevices())
                if (midi != nullptr && midi->isEnabled())
                    nomes.add ("MIDI: " + midi->getName());
            return nomes;
        }

        // Instância de entrada (áudio ou MIDI) pelo nome escolhido.
        te::InputDeviceInstance* instanciaEntrada (int indice)
        {
            auto nomes = nomesEntradas();
            if (nomes.isEmpty())
                return nullptr;
            auto nome = nomes[juce::jlimit (0, nomes.size() - 1, indice)];
            bool midi = nome.startsWith ("MIDI: ");
            if (midi)
                nome = nome.substring (6);
            edit->getTransport().ensureContextAllocated();
            for (auto* instancia : edit->getAllInputDevices())
            {
                auto& disp = instancia->getInputDevice();
                bool ehMidi = disp.getDeviceType() != te::InputDevice::waveDevice;
                if (ehMidi == midi && disp.getName() == nome)
                    return instancia;
            }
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
                [[ maybe_unused ]] auto resultado = instancia->setTarget (
                    trilha.itemID, true, &edit->getUndoManager(), 0);
                instancia->setRecordingEnabled (trilha.itemID, true);
                dizer (u8 ("Trilha armada: ") + trilha.getName()
                       + u8 (" — aperta ● Gravar no transporte."));
            }
            else
            {
                instancia->setRecordingEnabled (trilha.itemID, false);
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
            menu.addItem (7, u8 ("EQ gráfico…"));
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
                                    *plug, indiceAntesDoVolume (t), nullptr);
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
                                                *plug, indiceAntesDoVolume (t), nullptr);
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
                return;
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
                prepararEntradas();
                remontarTudo();
                atualizarDispositivo();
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
        juce::Label dispositivo;
        juce::File arquivoAtual;
        int indiceSelecionada = -1;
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
                estiloBotao (*b);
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
        TelaInicial inicial;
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
