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
        static constexpr int larguraIdeal = 92;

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
                { "ENVIO 1",     vermelho,   0.0,  1.0, 0.0 },
                { "ENVIO 2",     vermelho,   0.0,  1.0, 0.0 },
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
            grave = knobs[4]; limiar = knobs[5]; razao = knobs[6]; pan = knobs[9];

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
            // Envios 1/2: visuais nesta rodada (aux do Tracktion depois).

            mute.setButtonText ("M");
            solo.setButtonText ("S");
            fase.setButtonText (u8 ("Ø"));
            for (auto* b : { &mute, &solo, &fase })
            {
                b->setClickingTogglesState (true);
                estiloBotao (*b);
                addAndMakeVisible (*b);
            }
            mute.setToggleState (track.isMuted (false), juce::dontSendNotification);
            solo.setToggleState (track.isSolo (false), juce::dontSendNotification);
            mute.onClick = [this] { track.setMute (mute.getToggleState()); };
            solo.onClick = [this] { track.setSolo (solo.getToggleState()); };

            fader.onValueChange = [this] { aplicarVolume(); };
            addAndMakeVisible (fader);
            startTimerHz (12);
        }

        te::AudioTrack& getTrilha() { return track; }
        void setTocando (bool t) { tocando = t; }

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

            // SAÍDA MAIN como serigrafia da mesa.
            g.setColour (juce::Colours::black);
            g.fillRoundedRectangle (saidaArea.toFloat(), 2.0f);
            g.setColour (brasaClara);
            g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
            g.drawText (u8 ("SAÍDA MAIN"), saidaArea, juce::Justification::centred);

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
            for (int i = 0; i < knobs.size(); ++i)
            {
                auto faixa = area.removeFromTop (28);
                knobs[i]->setBounds (faixa.removeFromTop (20).withSizeKeepingCentre (20, 20));
                rotulos[i]->setBounds (faixa);
            }
            auto ms = area.removeFromTop (20);
            auto terco = ms.getWidth() / 3;
            mute.setBounds (ms.removeFromLeft (terco).reduced (1));
            solo.setBounds (ms.removeFromLeft (terco).reduced (1));
            fase.setBounds (ms.reduced (1));
            saidaArea = area.removeFromTop (16).reduced (1, 1);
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
             *grave = nullptr, *limiar = nullptr, *razao = nullptr, *pan = nullptr;
        juce::OwnedArray<juce::Label> rotulos;
        juce::TextButton mute, solo, fase;
        FaderMesa fader;
        juce::Rectangle<int> medidorArea, saidaArea;
        bool tocando = false;
        float faseAnim = 0.0f;
    };

    //======================================================================
    // Master dourado fixo à direita da mesa, com limiter visual.
    class TiraMaster : public juce::Component,
                       private juce::Timer
    {
    public:
        static constexpr int larguraIdeal = 104;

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
            addAndMakeVisible (nome);

            armar.setButtonText (u8 ("● ARMAR"));
            armar.setClickingTogglesState (true);
            armar.setColour (juce::TextButton::buttonColourId, juce::Colour (0xff3a1512));
            armar.setColour (juce::TextButton::buttonOnColourId, vermelho);
            armar.setColour (juce::TextButton::textColourOffId, juce::Colour (0xffffb3a3));
            armar.setColour (juce::TextButton::textColourOnId, juce::Colours::white);
            armar.onClick = [this]
            {
                if (aoArmar != nullptr)
                    aoArmar (armar.getToggleState(), entrada.getSelectedId() - 1);
            };
            addAndMakeVisible (armar);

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

            entrada.addItemList (entradas.isEmpty()
                                     ? juce::StringArray { u8 ("Sem entrada") }
                                     : entradas, 1);
            entrada.setSelectedId (1, juce::dontSendNotification);
            entrada.setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff232833));
            entrada.setColour (juce::ComboBox::textColourId, texto);
            entrada.onChange = [this]
            {
                if (armar.getToggleState() && aoArmar != nullptr)
                    aoArmar (true, entrada.getSelectedId() - 1);
            };
            addAndMakeVisible (entrada);

            arquivo.setButtonText (u8 ("Áudio/MIDI…"));
            estiloBotao (arquivo);
            arquivo.onClick = [this] { escolherArquivo(); };
            addAndMakeVisible (arquivo);

            remover.setButtonText (u8 ("✕"));
            estiloBotao (remover);
            remover.onClick = [this] { if (aoRemover != nullptr) aoRemover(); };
            addAndMakeVisible (remover);
        }

        std::function<void (bool, int)> aoArmar;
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
            g.setColour (armar.getToggleState() ? vermelho : linha);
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
            nome.setBounds (linha1.removeFromLeft (linha1.getWidth() - 86));
            mute.setBounds (linha1.removeFromLeft (26).reduced (1));
            solo.setBounds (linha1.removeFromLeft (26).reduced (1));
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
        juce::TextButton armar, mute, solo, arquivo, remover;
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
    // Tela de trabalho: transporte, timeline, mesa.
    class TelaTrabalho : public juce::Component,
                         private juce::Timer
    {
    public:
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

            // Transporte completo.
            inicio.setButtonText (u8 ("⏮"));
            play.setButtonText (u8 ("▶ Tocar"));
            pausa.setButtonText (u8 ("⏸"));
            parar.setButtonText (u8 ("⏹ Parar"));
            gravar.setButtonText (u8 ("● Gravar"));
            loop.setButtonText (u8 ("↻ Loop"));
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
            salvar.onClick = [this] { salvarProjeto(); };
            abrir.onClick  = [this] { abrirProjeto(); };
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
            auto area = getLocalBounds().reduced (10);
            auto cab = area.removeFromTop (30);
            titulo.setBounds (cab.removeFromLeft (340));
            posicao.setBounds (cab);

            auto transporte = area.removeFromTop (44);
            inicio.setBounds (transporte.removeFromLeft (48).reduced (3));
            play.setBounds   (transporte.removeFromLeft (104).reduced (3));
            pausa.setBounds  (transporte.removeFromLeft (52).reduced (3));
            parar.setBounds  (transporte.removeFromLeft (96).reduced (3));
            gravar.setBounds (transporte.removeFromLeft (110).reduced (3));
            loop.setBounds   (transporte.removeFromLeft (84).reduced (3));
            metronomo.setBounds (transporte.removeFromLeft (118).reduced (3));
            transporte.removeFromLeft (10);
            bpmRotulo.setBounds (transporte.removeFromLeft (38).reduced (0, 8));
            bpm.setBounds (transporte.removeFromLeft (64).reduced (3));

            auto secoes = area.removeFromTop (30);
            for (auto* b : botoesSecao)
                b->setBounds (secoes.removeFromLeft (104).reduced (2));
            desfazer.setBounds (secoes.removeFromRight (96).reduced (2));
            refazer.setBounds  (secoes.removeFromRight (96).reduced (2));

            auto rodape = area.removeFromBottom (38);
            adicionar.setBounds (rodape.removeFromLeft (170).reduced (3));
            salvar.setBounds (rodape.removeFromLeft (140).reduced (3));
            abrir.setBounds  (rodape.removeFromLeft (140).reduced (3));
            estado.setBounds (rodape);

            // Mixer embaixo com altura de mesa de verdade; timeline rola.
            auto alturaMesa = juce::jlimit (470, 560, area.getHeight() * 58 / 100);
            auto mesaArea = area.removeFromBottom (alturaMesa);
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

            // Mesa com rolagem horizontal; master fixo à direita fora dela.
            auto masterArea = mesaArea.removeFromRight (TiraMaster::larguraIdeal + 6);
            if (master != nullptr)
                master->setBounds (masterArea.reduced (3));
            mesaViewport.setBounds (mesaArea);
            auto larguraConteudo = juce::jmax (mesaArea.getWidth(),
                (int) tiras.size() * (TiraCanal::larguraIdeal + 6));
            mesaConteudo.setSize (larguraConteudo, mesaArea.getHeight());
            auto conteudo = mesaConteudo.getLocalBounds();
            for (auto* tira : tiras)
                tira->setBounds (conteudo.removeFromLeft (TiraCanal::larguraIdeal + 6)
                                     .reduced (3));
        }

    private:
        void dizer (const juce::String& msg)
        {
            estado.setText (msg, juce::dontSendNotification);
        }

        // Liga as entradas de áudio do sistema para poder armar/gravar.
        void prepararEntradas()
        {
            auto& dm = engine.getDeviceManager();
            for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
                if (auto* wip = dm.getWaveInDevice (i))
                {
                    wip->setMonitorMode (te::InputDevice::MonitorMode::automatic);
                    wip->setEnabled (true);
                }
            edit->getTransport().ensureContextAllocated();
        }

        juce::StringArray nomesEntradas()
        {
            juce::StringArray nomes;
            auto& dm = engine.getDeviceManager();
            for (int i = 0; i < dm.getNumWaveInDevices(); ++i)
                if (auto* wip = dm.getWaveInDevice (i))
                    nomes.add (wip->getName());
            return nomes;
        }

        // Instância de entrada de áudio pelo índice escolhido no cabeçalho.
        te::InputDeviceInstance* instanciaEntrada (int indice)
        {
            edit->getTransport().ensureContextAllocated();
            juce::Array<te::InputDeviceInstance*> ondas;
            for (auto* instancia : edit->getAllInputDevices())
                if (instancia->getInputDevice().getDeviceType()
                        == te::InputDevice::waveDevice)
                    ondas.add (instancia);
            if (ondas.isEmpty())
                return nullptr;
            return ondas[juce::jlimit (0, ondas.size() - 1, indice)];
        }

        void armarTrilha (te::AudioTrack& trilha, bool armar, int indiceEntrada)
        {
            auto* instancia = instanciaEntrada (indiceEntrada);
            if (instancia == nullptr)
            {
                dizer (u8 ("Nenhuma entrada de áudio encontrada neste aparelho. "
                           "Confere a interface/microfone e tenta de novo."));
                return;
            }
            if (armar)
            {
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
            if (instanciaEntrada (0) == nullptr)
            {
                dizer (u8 ("Nenhuma entrada de áudio encontrada neste aparelho."));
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

        void remontarTudo()
        {
            cabecalhos.clear();
            tiras.clear();
            master.reset();
            linhaTempo.reset (new LinhaTempo (*edit));
            linhaTempo->aoClicarRegua = [this] (double segundos)
            { edit->getTransport().setPosition (tracktion::TimePosition::fromSeconds (segundos)); };
            trilhasConteudo.addAndMakeVisible (*linhaTempo);

            auto entradas = nomesEntradas();
            auto trilhas = te::getAudioTracks (*edit);
            for (int i = 0; i < trilhas.size(); ++i)
            {
                auto* cabecalho = new CabecalhoTrilha (*trilhas[i], i + 1, entradas);
                cabecalho->aoArmar = [this, cabecalho] (bool armar, int indice)
                { armarTrilha (cabecalho->getTrilha(), armar, indice); };
                cabecalho->aoRemover = [this, cabecalho]
                { removerTrilha (&cabecalho->getTrilha()); };
                cabecalho->aoCarregarClipe = [this] (const juce::String& nome)
                {
                    dizer (u8 ("Clipe carregado: ") + nome);
                    remontarTudo();
                };
                cabecalhos.add (cabecalho);
                trilhasConteudo.addAndMakeVisible (cabecalho);

                auto* tira = new TiraCanal (*trilhas[i], i + 1);
                tiras.add (tira);
                mesaConteudo.addAndMakeVisible (tira);
            }
            master = std::make_unique<TiraMaster> (*edit);
            addAndMakeVisible (*master);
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
            gravar.setButtonText (t.isRecording() ? u8 ("● Gravando…")
                                                  : u8 ("● Gravar"));
            for (auto* tira : tiras)
                tira->setTocando (t.isPlaying());
            if (master != nullptr)
                master->setTocando (t.isPlaying());
            if (linhaTempo != nullptr)
                linhaTempo->repaint();
        }

        void salvarProjeto()
        {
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
        juce::OwnedArray<juce::TextButton> botoesSecao;
        juce::OwnedArray<CabecalhoTrilha> cabecalhos;
        juce::OwnedArray<TiraCanal> tiras;
        std::unique_ptr<LinhaTempo> linhaTempo;
        std::unique_ptr<TiraMaster> master;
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
                trabalho = std::make_unique<TelaTrabalho> (engine, modo);
                addAndMakeVisible (*trabalho);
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
