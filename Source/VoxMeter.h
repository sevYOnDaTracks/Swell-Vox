#pragma once
// Indicateur avant / après de Swell VOX : état (alimenté à 30 Hz par l'éditeur) + rendu.
// Header seul, dépend de juce_graphics et juce_audio_basics : utilisé par le plugin et par l'outil de snapshot.
#include <juce_graphics/juce_graphics.h>
#include <juce_audio_basics/juce_audio_basics.h>
#include <cmath>
#include "SwellLang.h"

namespace voxmeter {

// Échelle d'affichage : une voix vit entre -45 et 0 dBFS crête, on lui donne toute la hauteur.
inline float toHeight(float gain)
{
    float db = juce::Decibels::gainToDecibels(gain, -90.f);
    return juce::jlimit(0.f, 1.f, (db + 45.f) / 45.f);
}

struct State {
    static constexpr int N = 180;              // 6 s d'historique à 30 Hz
    float hist[2][N]{}; int head = 0;          // hauteurs lissées 0..1 (0 = avant, 1 = après)
    float env[2]{};                            // enveloppe d'affichage
    float clip = 0;                            // voyant clip de sortie (maintien puis extinction)
    bool bypass = false;                       // affiché en haut à droite

    void push(float inPeak, float outPeak)
    {
        const float peaks[2]{ inPeak, outPeak };
        for (int c = 0; c < 2; ++c) {
            float h = toHeight(peaks[c]);
            env[c] += (h > env[c] ? .65f : .22f) * (h - env[c]);   // montée vive, retombée douce
            hist[c][head] = env[c];
        }
        head = (head + 1) % N;
        clip = outPeak >= .999f ? 1.f : clip * .93f;
    }
    float at(int c, int i) const { return hist[c][(head + i) % N]; }   // i = 0 le plus ancien
};

namespace detail {
inline void text(juce::Graphics& g, const juce::String& s, juce::Rectangle<float> r, float size,
                 juce::Colour colour, juce::Justification j = juce::Justification::left, bool bold = false)
{
    g.setColour(colour);
    g.setFont(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain));
    g.drawText(s, r, j);
}

// Silhouette symétrique, lissée (Catmull-Rom), autour de cy.
inline juce::Path mirroredShape(const State& s, int c, juce::Rectangle<float> r)
{
    const float cy = r.getCentreY(), half = r.getHeight() * .5f;
    auto point = [&](int i, float sign) {
        float x = r.getX() + i * r.getWidth() / (State::N - 1);
        float v = .015f + .985f * s.at(c, i);
        return juce::Point<float>(x, cy - sign * half * v);
    };
    juce::Path p;
    auto run = [&](float sign, bool forward) {
        for (int k = 0; k < State::N; ++k) {
            int i = forward ? k : State::N - 1 - k, step = forward ? 1 : -1;
            auto pt = point(i, sign);
            if (k == 0) { if (forward) p.startNewSubPath(pt); else p.lineTo(pt); continue; }
            auto p0 = point(juce::jlimit(0, State::N - 1, i - 2 * step), sign), p1 = point(i - step, sign);
            auto p3 = point(juce::jlimit(0, State::N - 1, i + step), sign);
            p.cubicTo(p1 + (pt - p0) / 6.f, pt - (p3 - p1) / 6.f, pt);
        }
    };
    run(1.f, true); run(-1.f, false); p.closeSubPath();
    return p;
}

inline void fadeEdges(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour surface, float w)
{
    g.setGradientFill(juce::ColourGradient(surface, r.getX(), 0, surface.withAlpha(0.f), r.getX() + w, 0, false));
    g.fillRect(r.withWidth(w));
    g.setGradientFill(juce::ColourGradient(surface.withAlpha(0.f), r.getRight() - 14, 0, surface, r.getRight(), 0, false));
    g.fillRect(r.withLeft(r.getRight() - 14));
}

inline void keys(juce::Graphics& g, juce::Rectangle<float> area, juce::Colour before, juce::Colour after, juce::Colour ink)
{
    float x = area.getX(), y = area.getY();
    g.setColour(before); g.fillEllipse(x, y + 7, 7, 7);
    text(g, swell::tr("Before", "Avant", "Antes"), { x + 13, y, 60, 21 }, 12, ink);
    g.setColour(after); g.fillEllipse(x + 70, y + 7, 7, 7);
    text(g, swell::tr("After", "Après", "Después"), { x + 83, y, 60, 21 }, 12, ink);
}

inline void clipNote(juce::Graphics& g, const State& s, juce::Rectangle<float> area, juce::Colour ink)
{
    if (s.bypass) { text(g, "Bypass", area.withHeight(21), 12, ink, juce::Justification::right); return; }
    if (s.clip < .05f) return;
    auto red = juce::Colour(0xfff27d6f).withAlpha(s.clip);
    g.setColour(red); g.fillEllipse(area.getRight() - 50, area.getY() + 7, 7, 7);
    text(g, "Clip", { area.getRight() - 38, area.getY(), 38, 21 }, 12, ink.interpolatedWith(red, .7f));
}

// Onde pleine : l'après en lavande, l'avant en fantôme gris (fond + liseré).
inline void drawWave(juce::Graphics& g, juce::Rectangle<float> panel, const State& s)
{
    const juce::Colour surface{ 0xff141518 }, before{ 0xff8891a3 }, after{ 0xffaebeff }, ink{ 0xffa4a5af };
    g.setColour(surface); g.fillRoundedRectangle(panel, 9);
    auto inner = panel.reduced(22, 16);
    keys(g, inner.removeFromTop(21), before, after, ink);
    clipNote(g, s, panel.reduced(22, 16), ink);
    auto r = inner.withTrimmedTop(6);

    g.setColour(before.withAlpha(.20f)); g.fillPath(mirroredShape(s, 0, r));
    auto shape = mirroredShape(s, 1, r);
    juce::ColourGradient grad(after.withAlpha(.95f), 0, r.getY(), after.withAlpha(.95f), 0, r.getBottom(), false);
    grad.addColour(.5, after.darker(.9f).withAlpha(.85f));
    g.setGradientFill(grad); g.fillPath(shape);
    g.setColour(after.brighter(.25f).withAlpha(.55f)); g.strokePath(shape, juce::PathStrokeType(1.f));
    g.setColour(before.brighter(.4f).withAlpha(.45f)); g.strokePath(mirroredShape(s, 0, r), juce::PathStrokeType(1.f));
    fadeEdges(g, r.expanded(2, 0), surface, 90);
}

} // namespace detail

inline void draw(juce::Graphics& g, juce::Rectangle<float> panel, const State& s) { detail::drawWave(g, panel, s); }

} // namespace voxmeter
