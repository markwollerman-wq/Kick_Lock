#include "PluginEditor.h"

namespace
{
namespace Pal
{
const juce::Colour bg (0xff070708), panel (0xff0d0d10), panelHi (0xff1d1d22), text (0xfff2eef0), dim (0xffa09aa0),
                   red (0xffff1f3d), redSoft (0xffff6a7c), redDim (0xff6a1420), kick (0xffd8d8e0);
}

juce::Font font (float size, bool bold = false)
{
    return juce::Font (juce::FontOptions (size, bold ? juce::Font::bold : juce::Font::plain));
}

void glowOutline (juce::Graphics& g, juce::Rectangle<float> r, float radius, juce::Colour c, float strength = 1.0f, int rings = 4)
{
    for (int i = rings; i >= 1; --i)
    {
        g.setColour (c.withAlpha (0.055f * strength * (float) (rings + 1 - i)));
        g.drawRoundedRectangle (r.expanded ((float) i * 1.4f), radius + (float) i * 1.4f, 2.2f);
    }
    g.setColour (c);
    g.drawRoundedRectangle (r, radius, 1.3f);
}

void glossPanel (juce::Graphics& g, juce::Rectangle<float> r, float radius)
{
    g.setGradientFill (juce::ColourGradient (Pal::panelHi, r.getX(), r.getY(), Pal::panel, r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, radius);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawLine (r.getX() + radius, r.getY() + 0.8f, r.getRight() - radius, r.getY() + 0.8f, 1.0f);
}

void glowPath (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width)
{
    g.setColour (c.withAlpha (0.12f));
    g.strokePath (p, juce::PathStrokeType (width + 6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c.withAlpha (0.22f));
    g.strokePath (p, juce::PathStrokeType (width + 2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
} // namespace

// ===========================================================================
NeonLook::NeonLook()
{
    setColour (juce::ComboBox::textColourId, Pal::text);
    setColour (juce::PopupMenu::backgroundColourId, Pal::panel);
    setColour (juce::PopupMenu::textColourId, Pal::text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, Pal::redDim);
    setColour (juce::PopupMenu::highlightedTextColourId, Pal::text);
    setColour (juce::Slider::textBoxTextColourId, Pal::text);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::TooltipWindow::backgroundColourId, Pal::panel);
    setColour (juce::TooltipWindow::textColourId, Pal::text);
    setColour (juce::TooltipWindow::outlineColourId, Pal::red);
}

void NeonLook::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat().reduced (3.0f);
    glossPanel (g, r, 5.0f);
    if (b.getToggleState())
    {
        g.setColour (Pal::red.withAlpha (0.22f));
        g.fillRoundedRectangle (r, 5.0f);
        glowOutline (g, r, 5.0f, Pal::red, 1.2f, 1);
    }
    else
    {
        g.setColour (over && b.isEnabled() ? Pal::red : Pal::redDim);
        g.drawRoundedRectangle (r, 5.0f, 1.0f);
    }
}

void NeonLook::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    g.setColour ((b.getToggleState() ? Pal::text : Pal::dim).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.4f));
    g.setFont (font (12.0f, true));
    g.drawText (b.getButtonText(), b.getLocalBounds(), juce::Justification::centred);
}

void NeonLook::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) w, (float) h).reduced (3.0f);
    glossPanel (g, r, 5.0f);
    g.setColour (box.isMouseOver (true) || box.isPopupActive() ? Pal::red : Pal::redDim);
    g.drawRoundedRectangle (r, 5.0f, 1.0f);
    juce::Path arrow;
    const float ax = (float) w - 15.0f, ay = (float) h * 0.5f;
    arrow.addTriangle (ax - 4.0f, ay - 2.0f, ax + 4.0f, ay - 2.0f, ax, ay + 3.0f);
    g.setColour (Pal::red);
    g.fillPath (arrow);
}

void NeonLook::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (7, 0, box.getWidth() - 28, box.getHeight());
    label.setFont (getComboBoxFont (box));
}

juce::Font NeonLook::getComboBoxFont (juce::ComboBox&) { return font (13.0f); }

void NeonLook::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider& s)
{
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float d = juce::jmin (r.getWidth(), r.getHeight()) - 10.0f;
    auto c = r.withSizeKeepingCentre (d, d);
    const auto mid = c.getCentre();
    const float rad = d * 0.5f, angle = start + pos * (end - start);
    const bool bipolar = s.getMinimum() < 0.0;
    const float from = bipolar ? (start + end) * 0.5f : start;

    juce::Path track, arc;
    track.addCentredArc (mid.x, mid.y, rad, rad, 0.0f, start, end, true);
    g.setColour (juce::Colour (0xff2a2a30));
    g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    if (std::abs (angle - from) > 0.01f)
    {
        arc.addCentredArc (mid.x, mid.y, rad, rad, 0.0f, juce::jmin (from, angle), juce::jmax (from, angle), true);
        glowPath (g, arc, Pal::red, 2.6f);
    }
    auto body = c.reduced (6.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff34343c), body.getX(), body.getY(), juce::Colour (0xff0b0b0d), body.getX(), body.getBottom(), false));
    g.fillEllipse (body);
    g.setColour (juce::Colours::black);
    g.drawEllipse (body, 1.0f);
    const auto tip = mid.getPointOnCircumference (rad - 9.0f, angle), base = mid.getPointOnCircumference (rad * 0.35f, angle);
    g.setColour (Pal::text);
    g.drawLine ({ base, tip }, 2.2f);
}

// ===========================================================================
bool AutoButton::hitTest (int x, int y)
{
    const auto c = getLocalBounds().toFloat().getCentre();
    return c.getDistanceFrom ({ (float) x, (float) y }) < (float) juce::jmin (getWidth(), getHeight()) * 0.5f;
}

void AutoButton::mouseUp (const juce::MouseEvent& e)
{
    if (! contains (e.getPosition())) return;
    if (proc.isListening()) proc.cancelAuto(); else proc.startAuto();
    repaint();
}

void AutoButton::paint (juce::Graphics& g)
{
    const float d = (float) juce::jmin (getWidth(), getHeight()) - 22.0f;
    auto c = getLocalBounds().toFloat().withSizeKeepingCentre (d, d);
    const bool busy = proc.isListening(), over = isMouseOver();
    const auto mid = c.getCentre();

    g.setGradientFill (juce::ColourGradient (over ? juce::Colour (0xff35161c) : juce::Colour (0xff26262c), mid.x, c.getY(),
                                             juce::Colour (0xff08080a), mid.x, c.getBottom(), false));
    g.fillEllipse (c);
    juce::Path ring;
    ring.addCentredArc (mid.x, mid.y, d * 0.5f, d * 0.5f, 0.0f, 0.0f, juce::MathConstants<float>::twoPi, true);
    if (busy)
    {
        g.setColour (Pal::redDim);
        g.strokePath (ring, juce::PathStrokeType (4.0f));
        juce::Path part;
        part.addCentredArc (mid.x, mid.y, d * 0.5f, d * 0.5f, 0.0f, 0.0f, juce::MathConstants<float>::twoPi * proc.listenProgress(), true);
        glowPath (g, part, Pal::red, 5.0f);
    }
    else glowPath (g, ring, Pal::red, over ? 4.5f : 3.0f);

    g.setColour (Pal::text);
    g.setFont (font (24.0f, true));
    g.drawText (busy ? "LISTENING" : "AUTO LOCK", c.withTrimmedBottom (d * 0.14f), juce::Justification::centred);
    g.setColour (Pal::dim);
    g.setFont (font (12.5f));
    g.drawText (busy ? "click to stop" : (proc.lastResult.ok ? "press to listen again" : "press while playing"),
                c.withTrimmedTop (d * 0.24f), juce::Justification::centred);
}

// ===========================================================================
void ScopeView::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto map = r.removeFromBottom (44.0f);
    const float cy = r.getCentreY(), hh = r.getHeight() * 0.46f;
    g.setColour (juce::Colour (0xff1c1c21));
    for (int i = 1; i < 4; ++i) g.drawVerticalLine ((int) (r.getX() + r.getWidth() * (float) i / 4.0f), r.getY(), r.getBottom());
    g.drawHorizontalLine ((int) cy, r.getX(), r.getRight());

    // Last complete hit: 300 ms from the kick
    const double rate = proc.scopeRate.load();
    const int len = (int) (0.3 * rate), write = proc.scopeWrite.load();
    int start = proc.scopeHit.load();
    const int wrap = LowLockProcessor::scopeSize * 1024;
    auto age = [write, wrap] (int s) { return s < 0 ? -1 : (write - s + wrap) % wrap; };
    if (age (start) < len) start = proc.scopePrevHit.load();
    const int a = age (start);
    const bool have = a >= len && a < LowLockProcessor::scopeSize - 64;

    if (have)
    {
        std::vector<float> k ((size_t) len), b ((size_t) len);
        float top = 1.0e-4f;
        for (int i = 0; i < len; ++i)
        {
            const auto j = (size_t) ((start + i) % LowLockProcessor::scopeSize);
            k[(size_t) i] = proc.scopeKick[j].load();
            b[(size_t) i] = proc.scopeBass[j].load();
            top = juce::jmax (top, std::abs (k[(size_t) i]), std::abs (b[(size_t) i]));
        }
        auto X = [&] (int i) { return r.getX() + r.getWidth() * (float) i / (float) (len - 1); };
        auto Y = [&] (float v) { return cy - v / top * hh; };

        // Red blocks: adding up. Grey hatching: cancelling.
        const float colW = r.getWidth() / (float) (len - 1) + 0.6f;
        for (int i = 0; i < len; ++i)
        {
            const float kv = k[(size_t) i], bv = b[(size_t) i];
            const float both = juce::jmin (std::abs (kv), std::abs (bv)) / top;
            if (both < 0.01f) continue;
            const bool together = kv * bv > 0.0f;
            if (! together && (i / 4) % 2 != 0) continue;
            g.setColour (together ? Pal::red.withAlpha (0.34f) : Pal::kick.withAlpha (0.30f));
            const float y0 = Y (kv), y1 = together ? cy : Y (bv);
            g.fillRect (X (i), juce::jmin (y0, y1), colW, std::abs (y1 - y0));
        }
        juce::Path pk, pb;
        for (int i = 0; i < len; ++i)
        {
            const juce::Point<float> p (X (i), Y (k[(size_t) i])), q (X (i), Y (b[(size_t) i]));
            if (i == 0) { pk.startNewSubPath (p); pb.startNewSubPath (q); } else { pk.lineTo (p); pb.lineTo (q); }
        }
        g.setColour (Pal::kick);
        g.strokePath (pk, juce::PathStrokeType (1.6f));
        glowPath (g, pb, Pal::red, 1.8f);
    }
    else
    {
        g.setColour (Pal::dim);
        g.setFont (font (14.0f));
        g.drawText (proc.kickMeter.load() < 0.002f ? "No kick on the sidechain yet" : "Waiting for a kick...", r, juce::Justification::centred);
    }

    // Last 8 kicks, one bar each
    const int count = proc.hitCount.load(), n = LowLockProcessor::mapSize;
    map.removeFromTop (8.0f);
    const float w = map.getWidth() / (float) n;
    for (int i = 0; i < n; ++i)
    {
        auto cell = juce::Rectangle<float> (map.getX() + w * (float) i, map.getY(), w, map.getHeight()).reduced (3.0f, 2.0f);
        g.setColour (juce::Colour (0xff17171b));
        g.fillRoundedRectangle (cell, 3.0f);
        const int idx = count - n + i;
        if (idx < 0) continue;
        const float v = proc.hitScore[(size_t) (idx % n)].load();
        g.setFont (font (12.5f, true));
        if (v >= 0.0f)
        {
            g.setColour (Pal::red.withAlpha (0.12f + 0.0065f * v));
            g.fillRoundedRectangle (cell.withWidth (cell.getWidth() * v * 0.01f), 3.0f);
            g.setColour (Pal::text);
            g.drawText (juce::String (juce::roundToInt (v)) + "%", cell, juce::Justification::centred);
        }
        else if (v > -1.5f)
        {
            g.setColour (Pal::dim);
            g.drawText ("clear", cell, juce::Justification::centred);
        }
    }
}

// ===========================================================================
juce::Point<float> DuckView::handle (int i) const
{
    const auto d = proc.duckShape();
    const auto r = area();
    auto at = [&] (double ms) { return juce::Point<float> (r.getX() + r.getWidth() * (float) ms / 600.0f, r.getBottom() - r.getHeight() * d.gainAt (ms)); };
    if (i == 0) return { at (d.lengthMs * d.hold).x, r.getBottom() - r.getHeight() * (1.0f - d.amount) };
    if (i == 1) return at (d.lengthMs * (d.hold + (1.0 - d.hold) * 0.5));
    return { at (d.lengthMs).x, r.getY() };
}

int DuckView::nearest (juce::Point<float> p) const
{
    int best = -1; float dist = 22.0f;
    for (int i : { 1, 0, 2 }) if (handle (i).getDistanceFrom (p) < dist) { dist = handle (i).getDistanceFrom (p); best = i; }
    return best;
}

void DuckView::change (const char* id, double v)
{
    auto* p = proc.params.getParameter (id);
    p->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, p->convertTo0to1 ((float) v)));
}

static std::initializer_list<const char*> handleParams (int h)
{
    static const std::initializer_list<const char*> a { "amount", "hold" }, b { "curve" }, c { "length" }, none {};
    return h == 0 ? a : h == 1 ? b : h == 2 ? c : none;
}

void DuckView::mouseMove (const juce::MouseEvent& e)
{
    const int h = nearest (e.position);
    if (h != hover) { hover = h; setMouseCursor (h >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor); repaint(); }
}
void DuckView::mouseDown (const juce::MouseEvent& e)
{
    drag = nearest (e.position);
    for (auto* id : handleParams (drag)) proc.params.getParameter (id)->beginChangeGesture();
}
void DuckView::mouseUp (const juce::MouseEvent&)
{
    for (auto* id : handleParams (drag)) proc.params.getParameter (id)->endChangeGesture();
    drag = -1;
}
void DuckView::mouseDrag (const juce::MouseEvent& e)
{
    const auto r = area();
    const double ms = juce::jlimit (0.0, 600.0, (double) ((e.position.x - r.getX()) / r.getWidth()) * 600.0);
    const double up = juce::jlimit (0.0, 1.0, (double) ((r.getBottom() - e.position.y) / r.getHeight()));
    const auto d = proc.duckShape();
    if (drag == 0) { change ("amount", (1.0 - up) * 100.0); change ("hold", juce::jlimit (0.0, 80.0, ms / d.lengthMs * 100.0)); }
    if (drag == 2) change ("length", juce::jlimit (40.0, 600.0, ms));
    if (drag == 1 && d.amount > 0.01f)
    {
        const double rise = juce::jlimit (0.06, 0.82, 1.0 - (1.0 - up) / d.amount);
        change ("curve", juce::jlimit (0.3, 4.0, std::log (rise) / std::log (0.5)));
    }
    repaint();
}

void DuckView::paint (juce::Graphics& g)
{
    auto all = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff050506));
    g.fillRoundedRectangle (all, 5.0f);
    const auto r = area();
    g.setFont (font (10.5f));
    for (int ms = 100; ms < 600; ms += 100)
    {
        const float x = r.getX() + r.getWidth() * (float) ms / 600.0f;
        g.setColour (juce::Colour (0xff1c1c21));
        g.drawVerticalLine ((int) x, r.getY(), r.getBottom());
        g.setColour (Pal::dim.withAlpha (0.7f));
        g.drawText (juce::String (ms), juce::Rectangle<float> (x + 3.0f, r.getBottom() - 11.0f, 30.0f, 12.0f), juce::Justification::left);
    }
    const auto d = proc.duckShape();
    juce::Path line;
    for (int i = 0; i <= 240; ++i)
    {
        const double ms = 600.0 * i / 240.0;
        const juce::Point<float> p (r.getX() + r.getWidth() * (float) i / 240.0f, r.getBottom() - r.getHeight() * d.gainAt (ms));
        if (i == 0) line.startNewSubPath (p); else line.lineTo (p);
    }
    juce::Path fill (line);
    fill.lineTo (r.getBottomRight()); fill.lineTo (r.getBottomLeft()); fill.closeSubPath();
    g.setGradientFill (juce::ColourGradient (Pal::red.withAlpha (0.26f), 0.0f, r.getY(), Pal::red.withAlpha (0.02f), 0.0f, r.getBottom(), false));
    g.fillPath (fill);
    glowPath (g, line, Pal::red, 1.8f);
    for (int i = 0; i < 3; ++i)
    {
        if (i == 1 && d.amount <= 0.01f) continue;
        const float s = (i == hover || i == drag) ? 13.0f : 9.0f;
        g.setColour (Pal::text);
        g.fillEllipse (juce::Rectangle<float> (s, s).withCentre (handle (i)));
    }
}

// ===========================================================================
void LowLockEditor::knob (juce::Slider& s, const char* id, const juce::String& suffix, int decimals)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 18);
    s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    s.setColour (juce::Slider::textBoxTextColourId, Pal::text);
    addAndMakeVisible (s);
    sliderLinks.add (new APVTS::SliderAttachment (proc.params, id, s));
    s.textFromValueFunction = [suffix, decimals] (double v) { return (decimals > 0 ? juce::String (v, decimals) : juce::String (juce::roundToInt (v))) + suffix; };
    s.valueFromTextFunction = [] (const juce::String& t) { return t.retainCharacters ("-0123456789.").getDoubleValue(); };
    s.setDoubleClickReturnValue (true, proc.params.getParameterRange (id).convertFrom0to1 (proc.params.getParameter (id)->getDefaultValue()));
    s.updateText();
}

void LowLockEditor::toggle (juce::TextButton& b, const char* id, const juce::String& tip)
{
    b.setClickingTogglesState (true);
    b.setTooltip (tip);
    addAndMakeVisible (b);
    buttonLinks.add (new APVTS::ButtonAttachment (proc.params, id, b));
}

LowLockEditor::LowLockEditor (LowLockProcessor& p)
    : AudioProcessorEditor (p), proc (p), autoButton (p), scope (p), duckView (p)
{
    setLookAndFeel (&look);
    addAndMakeVisible (autoButton);
    addAndMakeVisible (scope);
    addAndMakeVisible (duckView);
    duckView.setTooltip ("Drag the dots: depth and hold, curve, length");
    knob (delay, "delay", " ms", 2);
    knob (rotate, "rotate", juce::String::fromUTF8 ("\xc2\xb0"), 0);
    knob (amount, "amount", "%", 0);
    knob (length, "length", " ms", 0);
    knob (hold, "hold", "%", 0);
    knob (curve, "curve", "", 2);
    knob (split, "split", " Hz", 0);
    knob (gain, "gain", " dB", 1);
    toggle (flip, "flip", "Flip the bass polarity");
    toggle (mono, "mono", "Fold the bass below 100 Hz to mono");
    toggle (autoPhase, "autoPhase", "On: AUTO LOCK may change the phase. Off: it keeps your settings.");
    toggle (autoDuck, "autoDuck", "On: AUTO LOCK may change the duck. Off: it keeps your settings.");
    toggle (autoLevel, "autoLevel", "On: AUTO LOCK may change the bass level. Off: it keeps yours.");
    toggle (bypass, "bypass", "Hear the original bass, still in time");
    addAndMakeVisible (undo);
    addAndMakeVisible (reset);
    undo.onClick = [this] { proc.undoAuto(); };
    reset.onClick = [this] { proc.resetAll(); };

    auto box = [this] (juce::ComboBox& b, const char* id)
    {
        if (auto* c = dynamic_cast<juce::AudioParameterChoice*> (proc.params.getParameter (id))) b.addItemList (c->choices, 1);
        addAndMakeVisible (b);
        boxLinks.add (new APVTS::ComboBoxAttachment (proc.params, id, b));
    };
    box (trigger, "trigger");
    box (range, "range");
    box (type, "type");
    type.setTooltip ("Tells AUTO LOCK what kind of bass this is. 808 only sets phase and level.");

    setSize (980, 620);
    startTimerHz (30);
    timerCallback();
}

LowLockEditor::~LowLockEditor() { stopTimer(); setLookAndFeel (nullptr); }

void LowLockEditor::timerCallback()
{
    undo.setEnabled (proc.canUndo());
    split.setEnabled (range.getSelectedItemIndex() == 0 || mono.getToggleState());
    repaint (autoArea);
    repaint (scopeArea);
    repaint (footer);
    duckView.repaint();
}

void LowLockEditor::resized()
{
    auto r = getLocalBounds().reduced (14);
    top = r.removeFromTop (52);
    r.removeFromTop (12);
    footer = r.removeFromBottom (24);
    r.removeFromBottom (6);
    auto low = r.removeFromBottom (232);
    r.removeFromBottom (12);
    autoArea = r.removeFromLeft (290);
    r.removeFromLeft (12);
    scopeArea = r;
    phaseArea = low.removeFromLeft (218);
    low.removeFromLeft (12);
    levelArea = low.removeFromRight (134);
    low.removeFromRight (12);
    duckArea = low;

    auto t = top.reduced (8, 10);
    reset.setBounds (t.removeFromRight (100));
    undo.setBounds (t.removeFromRight (100));
    bypass.setBounds (t.removeFromRight (90));

    auto a = autoArea.reduced (14, 10);
    auto typeRow = a.removeFromBottom (32);
    typeRow.removeFromLeft (84);
    type.setBounds (typeRow);
    autoButton.setBounds (a);

    auto s = scopeArea.reduced (14, 8);
    s.removeFromTop (34);
    scope.setBounds (s);

    // Each lower panel: 34 px title row, then controls
    auto head = [] (juce::Rectangle<int>& p, juce::TextButton& b) { p = p.reduced (12, 6); b.setBounds (p.removeFromTop (30).removeFromRight (62)); };
    auto p = phaseArea;
    head (p, autoPhase);
    flip.setBounds (p.removeFromBottom (32));
    p.removeFromTop (20);
    p.removeFromBottom (8);
    delay.setBounds (p.removeFromLeft (p.getWidth() / 2));
    rotate.setBounds (p);

    auto v = levelArea;
    head (v, autoLevel);
    mono.setBounds (v.removeFromBottom (32));
    v.removeFromTop (20);
    v.removeFromBottom (8);
    gain.setBounds (v);

    auto d = duckArea;
    head (d, autoDuck);
    auto knobs = d.removeFromBottom (90);
    d.removeFromBottom (20);
    auto boxes = d.removeFromRight (128);
    d.removeFromRight (8);
    duckView.setBounds (d);
    trigger.setBounds (boxes.removeFromTop (32));
    range.setBounds (boxes.removeFromTop (32));
    const int w = knobs.getWidth() / 5;
    for (auto* k : { &amount, &length, &hold, &curve, &split }) k->setBounds (knobs.removeFromLeft (w));
}

void LowLockEditor::paint (juce::Graphics& g)
{
    g.fillAll (Pal::bg);
    glossPanel (g, top.toFloat(), 9.0f);
    glowOutline (g, top.toFloat(), 9.0f, Pal::red, 0.6f);
    auto title = top.reduced (16, 0).removeFromLeft (260);
    g.setFont (font (26.0f, true));
    for (int i = 3; i >= 1; --i)
    {
        g.setColour (Pal::red.withAlpha (0.12f));
        g.drawText ("LOW LOCK", title.translated (0, -7).expanded (i, i), juce::Justification::centredLeft);
    }
    g.setColour (Pal::red);
    g.drawText ("LOW LOCK", title.translated (0, -7), juce::Justification::centredLeft);
    g.setColour (Pal::dim);
    g.setFont (font (11.0f, true));
    g.drawText ("W O L L E R    v" JucePlugin_VersionString, title.translated (1, 16), juce::Justification::centredLeft);

    // Input meters
    auto meters = top.withTrimmedLeft (300).withWidth (250).reduced (0, 11);
    auto meter = [&g] (juce::Rectangle<int> row, const juce::String& name, float v, juce::Colour c)
    {
        g.setColour (Pal::dim);
        g.setFont (font (11.0f, true));
        g.drawText (name, row.removeFromLeft (42), juce::Justification::centredLeft);
        auto bar = row.toFloat().withSizeKeepingCentre ((float) row.getWidth(), 5.0f);
        g.setColour (juce::Colour (0xff2a2a30));
        g.fillRoundedRectangle (bar, 2.5f);
        const float x = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (v, -60.0f) + 60.0f) / 60.0f);
        if (x > 0.02f) { g.setColour (c); g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * x), 2.5f); }
    };
    meter (meters.removeFromTop (15), "KICK", proc.kickMeter.load(), Pal::kick);
    meter (meters.removeFromBottom (15), "BASS", proc.bassMeter.load(), Pal::red);

    for (auto a : { autoArea, scopeArea, phaseArea, duckArea, levelArea })
    {
        glossPanel (g, a.toFloat(), 8.0f);
        g.setColour (Pal::redDim.withAlpha (0.7f));
        g.drawRoundedRectangle (a.toFloat(), 8.0f, 1.0f);
    }
    auto heading = [&g] (juce::Rectangle<int> a, const juce::String& t)
    {
        g.setColour (Pal::text);
        g.setFont (font (15.0f, true));
        g.drawText (t, a.reduced (14, 6).removeFromTop (30), juce::Justification::centredLeft);
    };
    heading (phaseArea, "PHASE");
    heading (duckArea, "DUCK");
    heading (levelArea, "BASS");

    g.setFont (font (13.0f));
    g.setColour (Pal::dim);
    g.drawText ("Bass type", juce::Rectangle<int> (autoArea.getX() + 18, type.getY(), 80, type.getHeight()), juce::Justification::centredLeft);
    auto label = [&g] (juce::Component& c, const juce::String& t)
    { g.drawText (t, c.getX(), c.getY() - 17, c.getWidth(), 16, juce::Justification::centred); };
    g.setFont (font (12.0f));
    label (delay, "Delay"); label (rotate, "Rotate"); label (gain, "Level");
    label (amount, "Amount"); label (length, "Length"); label (hold, "Hold"); label (curve, "Curve"); label (split, "Lows below");

    // Scope heading: legend and the running average of the last hits
    auto s = scopeArea.reduced (16, 8).removeFromTop (30);
    float sum = 0; int cnt = 0;
    const int n = LowLockProcessor::mapSize, count = proc.hitCount.load();
    for (int i = juce::jmax (0, count - n); i < count; ++i)
    { const float v = proc.hitScore[(size_t) (i % n)].load(); if (v >= 0.0f) { sum += v; ++cnt; } }
    auto right = s.removeFromRight (190);
    g.setColour (Pal::red);
    g.setFont (font (25.0f, true));
    g.drawText (cnt > 0 ? juce::String (juce::roundToInt (sum / (float) cnt)) + "%" : juce::String ("--"), right.removeFromRight (66), juce::Justification::centredRight);
    g.setColour (Pal::dim);
    g.setFont (font (12.5f));
    g.drawText ("In phase", right, juce::Justification::centredRight);
    auto key = [&] (juce::Colour c, const juce::String& t, int w)
    {
        g.setColour (c);
        g.fillRect (s.getX(), s.getCentreY() - 1, 16, 3);
        s.removeFromLeft (22);
        g.setColour (Pal::text);
        g.drawText (t, s.removeFromLeft (w), juce::Justification::centredLeft);
    };
    key (Pal::kick, "Kick", 44);
    key (Pal::red, "Bass", 46);
    g.setColour (Pal::dim);
    g.drawText ("Red fill adds up, grey stripes cancel", s, juce::Justification::centredLeft);

    // Status
    auto f = footer.reduced (4, 0);
    g.setFont (font (13.5f, true));
    g.setColour (proc.statusIsError ? Pal::redSoft : Pal::text);
    juce::String line = proc.status;
    if (proc.lastResult.ok && ! proc.isListening() && proc.lastResult.overlap)
        line << "   In phase: " << juce::roundToInt (proc.lastResult.before) << "% before, " << juce::roundToInt (proc.lastResult.after) << "% after.";
    g.drawText (line, f, juce::Justification::centredLeft);
}
