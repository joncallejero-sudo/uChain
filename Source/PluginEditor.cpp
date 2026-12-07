#include "PluginEditor.h"

namespace
{
    const juce::Colour bgTop    { 0xff13141a };
    const juce::Colour bgBottom { 0xff0a0b0e };
    const juce::Colour panel    { 0xff16181f };
    const juce::Colour panelEdge{ 0xff252831 };
    const juce::Colour track    { 0xff2a2d37 };
    const juce::Colour textDim  { 0xff8a8f9c };
    const juce::Colour textMain { 0xffe9ebf0 };

    const juce::Colour styleColours[4] =
    {
        juce::Colour (0xff9d5cff),   // Trap       - violet
        juce::Colour (0xffff5fb7),   // Plug       - pink
        juce::Colour (0xffff4a3d),   // Detroit    - red
        juce::Colour (0xffffb43d),   // West Coast - gold
    };
    const char* styleNames[4] = { "TRAP", "PLUG", "DETROIT", "WEST COAST" };
    juce::String u8s (const char* text) { return juce::String::fromUTF8 (text); }

    const juce::String styleTips[4] =
    {
        u8s ("Trap: brillante, comprimido y con aire. Delay a negras con ducking."),
        u8s ("Plug: suave, muy aireado y ancho. Delay con puntillo y reverb larga."),
        u8s ("Detroit: agresiva, al frente y seca. Mucha compresión, saturación 'grit' y slapback."),
        u8s ("West Coast: limpia, cálida (válvula) y con pegada. Delay a corcheas y plate corta."),
    };

    juce::Font font (float size, bool bold = false)
    {
        return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
    }

    float normDb (float db, float lo, float hi) { return juce::jlimit (0.0f, 1.0f, (db - lo) / (hi - lo)); }
}

//==============================================================================
UChainLookAndFeel::UChainLookAndFeel()
{
    setColour (juce::Slider::textBoxTextColourId, textMain);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxHighlightColourId, juce::Colour (0x449d5cff));
    setColour (juce::Label::textColourId, textMain);
    setColour (juce::ComboBox::backgroundColourId, juce::Colour (0xff1c1e26));
    setColour (juce::ComboBox::outlineColourId, panelEdge);
    setColour (juce::ComboBox::textColourId, textMain);
    setColour (juce::ComboBox::arrowColourId, textDim);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff1a1c23));
    setColour (juce::PopupMenu::textColourId, textMain);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff2c2f3a));
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xf01c1e26));
    setColour (juce::TooltipWindow::textColourId, textMain);
    setColour (juce::TooltipWindow::outlineColourId, panelEdge);
    setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff1c1e26));
    setColour (juce::TextEditor::textColourId, textMain);
    setColour (juce::TextEditor::highlightColourId, juce::Colour (0x669d5cff));
    setColour (juce::CaretComponent::caretColourId, textMain);
}

void UChainLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h,
                                          float pos, float a0, float a1, juce::Slider& s)
{
    auto bounds = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (4.0f);
    const float size = juce::jmin (bounds.getWidth(), bounds.getHeight());
    const auto r = bounds.withSizeKeepingCentre (size, size);
    const auto c = r.getCentre();
    const float radius = size * 0.5f;
    const float angle = a0 + pos * (a1 - a0);
    const float tw = juce::jmax (3.0f, radius * 0.11f);
    const float arcR = radius - tw;

    juce::Path bg;
    bg.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
    g.setColour (track);
    g.strokePath (bg, juce::PathStrokeType (tw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    if (pos > 0.001f)
    {
        juce::Path v;
        v.addCentredArc (c.x, c.y, arcR, arcR, 0.0f, a0, angle, true);
        const auto col = s.isEnabled() ? accent : textDim;
        g.setColour (col.withAlpha (0.22f));
        g.strokePath (v, juce::PathStrokeType (tw * 2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (col);
        g.strokePath (v, juce::PathStrokeType (tw, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    const float kr = arcR - tw * 1.6f;
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3b3f4c), c.x, c.y - kr,
                                             juce::Colour (0xff15171c), c.x, c.y + kr, false));
    g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
    g.setColour (juce::Colour (0xff0b0c0f));
    g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.5f);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawEllipse (c.x - kr + 1.5f, c.y - kr + 1.5f, kr * 2.0f - 3.0f, kr * 2.0f - 3.0f, 1.0f);

    juce::Path p;
    const float pw = juce::jmax (2.5f, kr * 0.10f);
    p.addRoundedRectangle (-pw * 0.5f, -kr + kr * 0.16f, pw, kr * 0.55f, pw * 0.5f);
    g.setColour (juce::Colours::white.withAlpha (0.92f));
    g.fillPath (p, juce::AffineTransform::rotation (angle).translated (c.x, c.y));
}

void UChainLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&,
                                              bool highlighted, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.5f);
    const auto col = b.findColour (juce::TextButton::buttonOnColourId);
    const float corner = 10.0f;

    if (b.getToggleState())
    {
        g.setColour (col.withAlpha (0.25f));
        g.fillRoundedRectangle (r.expanded (1.0f), corner + 1.0f);
        g.setGradientFill (juce::ColourGradient (col.brighter (0.15f), r.getX(), r.getY(),
                                                 col.darker (0.45f), r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle (r, corner);
        g.setColour (juce::Colours::white.withAlpha (0.25f));
        g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
    }
    else
    {
        g.setColour (down ? juce::Colour (0xff23252e) : juce::Colour (0xff1a1c23));
        g.fillRoundedRectangle (r, corner);
        g.setColour (col.withAlpha (highlighted ? 0.8f : 0.35f));
        g.drawRoundedRectangle (r, corner, 1.5f);
    }
}

void UChainLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool highlighted, bool)
{
    g.setFont (font (16.0f, true));
    g.setColour (b.getToggleState() ? juce::Colours::white : (highlighted ? textMain : textDim));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
}

void UChainLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool)
{
    auto r = b.getLocalBounds().toFloat();
    auto sw = r.removeFromLeft (36.0f).withSizeKeepingCentre (30.0f, 16.0f);
    const bool on = b.getToggleState();

    g.setColour (on ? accent : track);
    g.fillRoundedRectangle (sw, 8.0f);
    const float kx = on ? sw.getRight() - 14.0f : sw.getX() + 2.0f;
    g.setColour (juce::Colours::white.withAlpha (on ? 1.0f : 0.7f));
    g.fillEllipse (kx, sw.getY() + 2.0f, 12.0f, 12.0f);

    g.setFont (font (12.0f, true));
    g.setColour (on || highlighted ? textMain : textDim);
    g.drawText (b.getButtonText(), r.withTrimmedLeft (4.0f), juce::Justification::centredLeft);
}

juce::Label* UChainLookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setFont (font (12.5f));
    l->setColour (juce::Label::textColourId, textDim);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    return l;
}

juce::Font UChainLookAndFeel::getComboBoxFont (juce::ComboBox&) { return font (13.0f); }
juce::Font UChainLookAndFeel::getPopupMenuFont() { return font (14.0f); }

//==============================================================================
Knob::Knob (juce::AudioProcessorValueTreeState& state, const juce::String& paramId,
            const juce::String& title, const juce::String& tooltip)
{
    slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 80, 18);
    slider.setMouseDragSensitivity (220);
    slider.setTooltip (tooltip);
    addAndMakeVisible (slider);

    label.setText (title, juce::dontSendNotification);
    label.setFont (font (12.5f, true));
    label.setJustificationType (juce::Justification::centred);
    label.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (label);

    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);

    if (auto* p = state.getParameter (paramId))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
}

void Knob::resized()
{
    auto r = getLocalBounds();
    label.setBounds (r.removeFromTop (18));
    slider.setBounds (r);
}

//==============================================================================
void MeterPanel::drawBar (juce::Graphics& g, juce::Rectangle<float> r, float norm, juce::Colour c,
                          bool fromTop, const juce::String& name, const juce::String& value)
{
    auto label = r.removeFromBottom (34.0f);
    g.setColour (juce::Colour (0xff0f1014));
    g.fillRoundedRectangle (r, 4.0f);

    const float h = r.getHeight() * norm;
    auto fill = fromTop ? r.withHeight (h) : r.withTop (r.getBottom() - h);
    if (h > 0.5f)
    {
        g.setGradientFill (juce::ColourGradient (c.brighter (0.2f), fill.getX(), fill.getY(),
                                                 c.darker (0.3f), fill.getX(), fill.getBottom(), false));
        g.fillRoundedRectangle (fill, 4.0f);
    }

    g.setFont (font (11.0f, true));
    g.setColour (textDim);
    g.drawText (name, label.removeFromTop (16.0f), juce::Justification::centred);
    g.setFont (font (10.5f));
    g.setColour (textMain);
    g.drawText (value, label, juce::Justification::centred);
}

void MeterPanel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (panel);
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (panelEdge);
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.0f);

    auto inner = r.reduced (12.0f);
    g.setFont (font (12.0f, true));
    g.setColour (textDim);
    g.drawText ("METERS", inner.removeFromTop (18.0f), juce::Justification::centredLeft);

    auto info = inner.removeFromBottom (78.0f);
    inner.removeFromBottom (6.0f);

    const float bw = (inner.getWidth() - 12.0f) / 3.0f;
    auto fmt = [] (float db) { return db <= -99.0f ? juce::String ("-inf") : juce::String (db, 1); };

    const float okToRed = normDb (out, -60.0f, 0.0f);
    drawBar (g, inner.removeFromLeft (bw), normDb (in, -60.0f, 0.0f), juce::Colour (0xff4fd18b), false, "IN", fmt (in));
    inner.removeFromLeft (6.0f);
    drawBar (g, inner.removeFromLeft (bw), juce::jlimit (0.0f, 1.0f, -gr / 24.0f), accent, true, "COMP", juce::String (gr, 1));
    inner.removeFromLeft (6.0f);
    drawBar (g, inner.removeFromLeft (bw), okToRed, out > -3.0f ? juce::Colour (0xffffb43d) : juce::Colour (0xff4fd18b), false, "OUT", fmt (out));

    g.setFont (font (11.0f));
    auto line = [&] (const juce::String& k, const juce::String& v)
    {
        auto row = info.removeFromTop (19.0f);
        g.setColour (textDim);
        g.drawText (k, row, juce::Justification::centredLeft);
        g.setColour (textMain);
        g.drawText (v, row, juce::Justification::centredRight);
    };
    line ("Auto gain", autoGainOn ? ((autoGain >= 0 ? "+" : "") + juce::String (autoGain, 1) + " dB") : juce::String ("off"));
    line ("De-ess", juce::String (deess, 1) + " dB");
    line ("Gate", juce::String (gate, 1) + " dB");
    line ("Noise", noise <= -99.0f ? juce::String ("-") : juce::String (juce::roundToInt (noise)) + " dB");
}

//==============================================================================
UChainAudioProcessorEditor::UChainAudioProcessorEditor (UChainAudioProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      rescue (p.apvts, ParamID::rescue, "MIC RESCUE",
              u8s ("Arregla los defectos típicos de un micro barato: graves sucios, 'caja' de 300-700 Hz y dureza en 3 kHz. Súbelo cuanto peor sea el micro.")),
      gate   (p.apvts, ParamID::gate, "GATE",
              u8s ("Quita el ruido de fondo entre frases. Mide el ruido de tu habitación automáticamente: no hay que poner umbral.")),
      deess  (p.apvts, ParamID::deess, "DE-ESS",
              u8s ("Controla las eses y 'sh' que pinchan. Actúa después del brillo para pillarlas siempre.")),
      punch  (p.apvts, ParamID::punch, "PUNCH",
              u8s ("Compresión en dos etapas (FET rápido + opto). Más = voz más delante y más constante.")),
      warmth (p.apvts, ParamID::warmth, "WARMTH",
              u8s ("Saturación analógica con oversampling (cinta / válvula / grit según el estilo) y cuerpo en graves.")),
      air    (p.apvts, ParamID::air, "AIR",
              u8s ("Brillo y aire. Incluye un exciter que recrea los agudos que un micro malo no capta.")),
      width  (p.apvts, ParamID::width, "WIDTH",
              u8s ("Doblaje estéreo: abre la voz a los lados manteniendo el centro y los graves en mono.")),
      delay  (p.apvts, ParamID::delay, "DELAY",
              u8s ("Delay sincronizado al tempo de FL con ducking: suena en los huecos, no tapa la voz.")),
      reverb (p.apvts, ParamID::reverb, "REVERB",
              u8s ("Reverb con ducking: da espacio sin embarrar la voz.")),
      input  (p.apvts, ParamID::input, "INPUT", u8s ("Ganancia de entrada.")),
      output (p.apvts, ParamID::output, "OUTPUT", u8s ("Ganancia de salida (antes del limitador).")),
      mix    (p.apvts, ParamID::mix, "MIX", u8s ("Mezcla voz original / procesada. Bajarlo un poco = compresión en paralelo."))
{

    presetBox.setTextWhenNothingSelected ("Presets");
    for (int i = 0; i < UChainAudioProcessor::getNumPresets(); ++i)
        presetBox.addItem (UChainAudioProcessor::getPresetName (i), i + 1);
    presetBox.setSelectedId (proc.getLastPreset() + 1, juce::dontSendNotification);
    presetBox.onChange = [this] { proc.applyPreset (presetBox.getSelectedId() - 1); };
    presetBox.setTooltip (u8s ("Presets de fábrica. Elige uno como punto de partida y ajusta."));
    addAndMakeVisible (presetBox);

    for (int i = 0; i < 4; ++i)
    {
        auto& b = styleButtons[(size_t) i];
        b.setButtonText (styleNames[i]);
        b.setColour (juce::TextButton::buttonOnColourId, styleColours[i]);
        b.setClickingTogglesState (false);
        b.setTooltip (styleTips[i]);
        b.onClick = [this, i] { selectStyle (i); };
        addAndMakeVisible (b);
    }

    for (auto* k : { &rescue, &gate, &deess, &punch, &warmth, &air, &width, &delay, &reverb, &input, &output, &mix })
        addAndMakeVisible (*k);

    if (auto* syncParam = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (ParamID::delaySync)))
        syncBox.addItemList (syncParam->choices, 1);
    syncBox.setTooltip (u8s ("Tiempo del delay. Auto = el que mejor va con el estilo elegido."));
    addAndMakeVisible (syncBox);
    syncAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.apvts, ParamID::delaySync, syncBox);

    autoGainButton.setTooltip (u8s ("Ajusta solo el nivel de entrada para que la cadena suene igual grabes fuerte o flojo."));
    limiterButton.setTooltip (u8s ("Limitador final a -1 dBFS: nunca clipea."));
    addAndMakeVisible (autoGainButton);
    addAndMakeVisible (limiterButton);
    autoGainAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, ParamID::autoGain, autoGainButton);
    limiterAttachment  = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.apvts, ParamID::limiter, limiterButton);

    addAndMakeVisible (meters);

    // set after all children exist so every sub-component (slider text boxes too) picks it up
    setLookAndFeel (&lnf);

    setResizable (false, false);
    setSize (940, 590);
    timerCallback();
    startTimerHz (30);
}

UChainAudioProcessorEditor::~UChainAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

int UChainAudioProcessorEditor::currentStyle() const
{
    if (auto* p = proc.apvts.getRawParameterValue (ParamID::style))
        return juce::jlimit (0, 3, (int) p->load());
    return 0;
}

void UChainAudioProcessorEditor::selectStyle (int index)
{
    if (auto* p = proc.apvts.getParameter (ParamID::style))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) index));
        p->endChangeGesture();
    }
}

void UChainAudioProcessorEditor::timerCallback()
{
    const int s = currentStyle();
    if (s != shownStyle)
    {
        shownStyle = s;
        lnf.accent = styleColours[s];
        meters.accent = styleColours[s];
        for (int i = 0; i < 4; ++i)
            styleButtons[(size_t) i].setToggleState (i == s, juce::dontSendNotification);
        repaint();
    }

    // meter ballistics: instant attack, ~25 dB/s fall
    auto fall = [] (float shown, float fresh, float step) { return fresh > shown ? fresh : juce::jmax (fresh, shown - step); };
    auto rise = [] (float shown, float fresh, float step) { return fresh < shown ? fresh : juce::jmin (fresh, shown + step); };

    meters.in    = fall (meters.in,  proc.inPeak.take(),  0.8f);
    meters.out   = fall (meters.out, proc.outPeak.take(), 0.8f);
    meters.gr    = rise (meters.gr,    proc.compGr.take(),  0.6f);
    meters.deess = rise (meters.deess, proc.deessGr.take(), 0.6f);
    meters.gate  = rise (meters.gate,  proc.gateGr.take(),  1.5f);
    proc.limGr.take();
    meters.autoGain = proc.autoGainDb.load();
    meters.noise = proc.noiseFloorDb.load();
    meters.autoGainOn = autoGainButton.getToggleState();
    meters.repaint();
}

void UChainAudioProcessorEditor::paint (juce::Graphics& g)
{
    const auto accent = lnf.accent;
    g.setGradientFill (juce::ColourGradient (bgTop, 0.0f, 0.0f, bgBottom, 0.0f, (float) getHeight(), false));
    g.fillAll();
    g.setGradientFill (juce::ColourGradient (accent.withAlpha (0.16f), 90.0f, 20.0f,
                                             juce::Colours::transparentBlack, 520.0f, 300.0f, true));
    g.fillRect (getLocalBounds());

    // logo
    const auto logoFont = font (46.0f, true);
    g.setFont (logoFont);
    const float uW = juce::GlyphArrangement::getStringWidth (logoFont, "u");
    g.setColour (accent);
    g.drawText ("u", 22, 14, 60, 54, juce::Justification::centredLeft);
    g.setColour (textMain);
    g.drawText ("Chain", 22 + (int) std::ceil (uW), 14, 200, 54, juce::Justification::centredLeft);

    g.setFont (font (12.0f, true));
    g.setColour (textDim);
    g.drawText ("VOCAL CHAIN  |  TRAP  -  PLUG  -  DETROIT  -  WEST COAST", 24, 64, 480, 16, juce::Justification::centredLeft);

    g.setFont (font (11.0f, true));
    g.drawText ("PRESET", presetBox.getX(), presetBox.getY() - 18, 100, 16, juce::Justification::centredLeft);

    // sections
    auto section = [&] (juce::Rectangle<int> r, const juce::String& title)
    {
        g.setColour (panel);
        g.fillRoundedRectangle (r.toFloat(), 12.0f);
        g.setColour (panelEdge);
        g.drawRoundedRectangle (r.toFloat().reduced (0.5f), 12.0f, 1.0f);
        g.setColour (accent);
        g.fillEllipse ((float) r.getX() + 14.0f, (float) r.getY() + 15.0f, 7.0f, 7.0f);
        g.setFont (font (12.0f, true));
        g.setColour (textMain);
        g.drawText (title, r.getX() + 28, r.getY() + 9, 200, 18, juce::Justification::centredLeft);
    };
    section (cleanSection, "CLEAN-UP");
    section (toneSection,  "TONE & DYNAMICS");
    section (spaceSection, "SPACE");
    section (levelSection, "LEVEL");

    g.setFont (font (11.5f));
    g.setColour (textDim);
    g.drawText (u8s ("Pon tu afinador (Auto-Tune / Pitcher / Graillon) ANTES de uChain.   ¿Micro malo? Sube MIC RESCUE.   Doble clic en un knob = valor por defecto."),
                18, getHeight() - 32, getWidth() - 36, 20, juce::Justification::centredLeft);
}

void UChainAudioProcessorEditor::resized()
{
    const int m = 18;
    auto area = getLocalBounds().reduced (m);

    // header
    auto header = area.removeFromTop (72);
    presetBox.setBounds (header.removeFromRight (280).withTrimmedTop (26).withHeight (32));

    // styles
    area.removeFromTop (8);
    auto styles = area.removeFromTop (54);
    const int gap = 10;
    const int bw = (styles.getWidth() - gap * 3) / 4;
    for (int i = 0; i < 4; ++i)
    {
        styleButtons[(size_t) i].setBounds (styles.removeFromLeft (bw));
        styles.removeFromLeft (gap);
    }

    area.removeFromTop (12);
    area.removeFromBottom (34);

    meters.setBounds (area.removeFromRight (128));
    area.removeFromRight (12);

    auto top = area.removeFromTop ((area.getHeight() - 12) / 2);
    area.removeFromTop (12);
    auto bottom = area;

    const int colW = (top.getWidth() - 12) / 2;
    cleanSection = top.removeFromLeft (colW);
    toneSection  = top.withTrimmedLeft (12);
    spaceSection = bottom.removeFromLeft (colW);
    levelSection = bottom.withTrimmedLeft (12);

    auto layoutKnobs = [] (juce::Rectangle<int> sec, std::initializer_list<Knob*> knobs)
    {
        auto r = sec.reduced (10).withTrimmedTop (26);
        const int w = r.getWidth() / (int) knobs.size();
        for (auto* k : knobs)
            k->setBounds (r.removeFromLeft (w).reduced (2, 0));
    };

    layoutKnobs (cleanSection, { &rescue, &gate, &deess });
    layoutKnobs (toneSection,  { &punch, &warmth, &air });
    layoutKnobs (spaceSection, { &width, &delay, &reverb });
    layoutKnobs (levelSection, { &input, &output, &mix });

    syncBox.setBounds (spaceSection.getRight() - 122, spaceSection.getY() + 8, 110, 22);
    limiterButton.setBounds (levelSection.getRight() - 80, levelSection.getY() + 8, 70, 22);
    autoGainButton.setBounds (limiterButton.getX() - 112, levelSection.getY() + 8, 108, 22);
}
