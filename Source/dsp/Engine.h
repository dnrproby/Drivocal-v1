// Motor DSP en C++ estándar (sin JUCE): se puede probar de forma aislada.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace drv
{
constexpr double kPi = 3.14159265358979323846;
enum Effect { Throw = 0, Reverse, Stutter, Tape, Demon, Doubler, Phone, NumEffects };
enum Curve  { Smooth = 0, Sharp, FadeIn, FadeOut };

struct Audio
{
    std::vector<float> ch[2];
    int size() const { return (int) ch[0].size(); }
    void resize (int n) { for (auto& c : ch) c.resize ((size_t) n, 0.0f); }
};

struct Region { int start = 0, end = 0, effect = 0; };

struct Settings
{
    double sr = 44100.0, bpm = 120.0;
    float mix = 0.65f, feedback = 0.4f, toneDb = 0.0f;
    int rate = 3;            // 1/1 .. 1/32
    int curve = Smooth;
};

inline int rateSamples (const Settings& s)
{
    const double beats = 4.0 / double (1 << s.rate);
    return std::max (16, (int) std::lround (beats * 60.0 / s.bpm * s.sr));
}

// Interpolación cúbica Hermite con protección de bordes
inline float readAt (const std::vector<float>& x, double pos)
{
    const int n = (int) x.size(), i = (int) std::floor (pos);
    const float f = (float) (pos - i);
    auto at = [&] (int k) { return (k >= 0 && k < n) ? x[(size_t) k] : 0.0f; };
    const float a = at (i - 1), b = at (i), c = at (i + 1), d = at (i + 2);
    return b + 0.5f * f * (c - a + f * (2.0f * a - 5.0f * b + 4.0f * c - d + f * (3.0f * (b - c) + d - a)));
}

struct Biquad
{
    enum Type { LowPass, HighPass, BandPass };
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;

    Biquad (Type t, double freq, double sr, double q = 0.707)
    {
        const double w = 2.0 * kPi * std::min (freq, sr * 0.45) / sr;
        const double c = std::cos (w), al = std::sin (w) / (2.0 * q), a0 = 1.0 + al;
        if (t == LowPass)       { b0 = (1 - c) / 2; b1 = 1 - c;    b2 = b0; }
        else if (t == HighPass) { b0 = (1 + c) / 2; b1 = -(1 + c); b2 = b0; }
        else                    { b0 = al;          b1 = 0;        b2 = -al; }
        b0 /= a0; b1 /= a0; b2 /= a0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
    }
    float process (float x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
};

// Filtro tilt con pivote en 1 kHz
struct Tilt
{
    float a, lowGain, highGain, lp = 0;
    Tilt (double sr, float db)
        : a ((float) (1.0 - std::exp (-2.0 * kPi * 1000.0 / sr))),
          lowGain (std::pow (10.0f, -db / 40.0f)), highGain (std::pow (10.0f, db / 40.0f)) {}
    float process (float x) { lp += a * (x - lp); return lp * lowGain + (x - lp) * highGain; }
};

// Envolvente 0..1 de cada bloque pintado (extremos siempre en 0: sin clics)
inline float envelope (int i, int n, const Settings& s)
{
    double in = 0.02 * s.sr, out = in;
    if (s.curve == Sharp)   { in = out = 0.002 * s.sr; }
    if (s.curve == FadeIn)  { in = 0.5 * n;  out = 0.005 * s.sr; }
    if (s.curve == FadeOut) { in = 0.005 * s.sr; out = 0.5 * n; }
    in  = std::max (1.0, std::min (in,  0.5 * n));
    out = std::max (1.0, std::min (out, 0.5 * n));
    const double g = std::min (1.0, std::min (i / in, (n - 1 - i) / out));
    return (float) (0.5 - 0.5 * std::cos (kPi * std::max (0.0, g)));
}

inline void makeWet (const Audio& dry, const Region& r, const Settings& s, Audio& wet)
{
    const int n = r.end - r.start;
    const float sr = (float) s.sr;
    wet.resize (n);

    for (int c = 0; c < 2; ++c)
    {
        const auto& x = dry.ch[c];
        auto& y = wet.ch[c];

        if (r.effect == Reverse)
        {
            for (int i = 0; i < n; ++i) y[(size_t) i] = x[(size_t) (r.end - 1 - i)];
        }
        else if (r.effect == Stutter)
        {
            const int slice = std::max (8, std::min (rateSamples (s), std::max (8, n / 2)));
            const float edge = std::max (1.0f, std::min (0.003f * sr, slice * 0.25f));
            for (int i = 0; i < n; ++i)
            {
                const int p = i % slice;
                float g = std::min (1.0f, std::min (p / edge, (slice - 1 - p) / edge));
                if (s.curve == Sharp) // compuerta rítmica al 75 %
                    g *= std::min (1.0f, std::max (0.0f, (slice * 0.75f - p) / edge));
                y[(size_t) i] = readAt (x, r.start + p) * std::max (0.0f, g);
            }
        }
        else if (r.effect == Tape)
        {
            const double k = s.curve == Sharp ? 0.35 : (s.curve == FadeIn ? 2.0 : 1.0);
            double pos = r.start;
            for (int i = 0; i < n; ++i)
            {
                const double t = double (i) / n;
                const float g = (float) std::min (1.0, (1.0 - t) / 0.08);
                y[(size_t) i] = readAt (x, pos) * g;
                pos += std::pow (1.0 - t, k); // velocidad 1 -> 0
            }
        }
        else if (r.effect == Demon)
        {
            // FEEDBACK controla la profundidad: -5 a -12 semitonos
            const double semis = -5.0 - 7.0 * (s.feedback / 0.95f);
            const double ratio = std::pow (2.0, semis / 12.0);
            const double window = 0.05 * s.sr;
            Biquad f1 (Biquad::BandPass, 450, s.sr, 2.0), f2 (Biquad::BandPass, 900, s.sr, 3.0),
                   lp (Biquad::LowPass, 3500, s.sr);
            double phase = 0.0;
            for (int i = 0; i < n; ++i)
            {
                float v = 0.0f;
                for (int h = 0; h < 2; ++h)
                {
                    const double p = std::fmod (phase + 0.5 * h, 1.0);
                    const double g = std::sin (kPi * p);
                    v += (float) (g * g) * readAt (x, r.start + i - p * window);
                }
                phase = std::fmod (phase + (1.0 - ratio) / window, 1.0);
                const float body = lp.process (v * 0.75f + 0.7f * f1.process (v) + 0.45f * f2.process (v));
                y[(size_t) i] = 0.8f * body + 0.25f * std::tanh (4.0f * body);
            }
        }
        else if (r.effect == Doubler)
        {
            const double baseMs = c == 0 ? 18.0 : 29.0, depthMs = c == 0 ? 3.0 : 4.0;
            const double lfoHz = c == 0 ? 0.6 : 0.83, offset = c == 0 ? 0.0 : kPi * 0.5;
            for (int i = 0; i < n; ++i)
            {
                const double ms = baseMs + depthMs * std::sin (2 * kPi * lfoHz * i / s.sr + offset);
                y[(size_t) i] = 0.7f * (x[(size_t) (r.start + i)] + readAt (x, r.start + i - ms * 0.001 * s.sr));
            }
        }
        else // Phone
        {
            Biquad h1 (Biquad::HighPass, 450, s.sr), h2 (Biquad::HighPass, 450, s.sr),
                   l1 (Biquad::LowPass, 3200, s.sr), l2 (Biquad::LowPass, 3200, s.sr);
            const float drive = 1.0f + (s.toneDb + 12.0f) / 24.0f * 7.0f;
            for (int i = 0; i < n; ++i)
            {
                const float v = l2.process (l1.process (h2.process (h1.process (x[(size_t) (r.start + i)]))));
                y[(size_t) i] = 0.7f * std::tanh (drive * v) / std::tanh (drive);
            }
        }

        Tilt tilt (s.sr, s.toneDb);
        for (auto& v : y) v = tilt.process (v);
    }
}

// Delay estéreo ping-pong sobre la última sílaba; añade cola más allá del bloque
inline void applyThrow (const Audio& dry, const Region& r, const Settings& s, Audio& out)
{
    const int n = r.end - r.start;
    const int delay = rateSamples (s);
    const int beat = (int) (60.0 / s.bpm * s.sr);
    const int sendLen = std::min (n, std::max ((int) (0.08 * s.sr), std::min (n / 4, beat)));
    const int sendStart = r.end - sendLen;
    const double repeats = s.feedback > 0.01f ? std::ceil (std::log (0.001) / std::log ((double) s.feedback)) : 1.0;
    const int tail = (int) std::min ((repeats + 1.0) * delay, 8.0 * s.sr);
    const int total = sendLen + tail;
    if (out.size() < sendStart + total) out.resize (sendStart + total);

    std::vector<float> line[2] = { std::vector<float> ((size_t) total), std::vector<float> ((size_t) total) };
    Biquad hp[2] = { { Biquad::HighPass, 300, s.sr }, { Biquad::HighPass, 300, s.sr } };
    Biquad lp[2] = { { Biquad::LowPass, 3800, s.sr }, { Biquad::LowPass, 3800, s.sr } };
    Tilt tilt[2] = { { s.sr, s.toneDb }, { s.sr, s.toneDb } };
    Settings sendEnv = s; sendEnv.curve = Smooth;
    const int fadeOut = std::min (total, (int) (0.05 * s.sr));

    for (int i = 0; i < total; ++i)
    {
        float echo[2] = { 0, 0 };
        if (i >= delay)
            for (int c = 0; c < 2; ++c)
                echo[c] = lp[c].process (hp[c].process (line[c][(size_t) (i - delay)]));

        for (int c = 0; c < 2; ++c)
        {
            const float send = i < sendLen ? dry.ch[c][(size_t) (sendStart + i)] * envelope (i, sendLen, sendEnv) : 0.0f;
            line[c][(size_t) i] = send + s.feedback * echo[1 - c];
            const float g = std::min (1.0f, float (total - 1 - i) / (float) fadeOut);
            out.ch[c][(size_t) (sendStart + i)] += s.mix * g * tilt[c].process (echo[c]);
        }
    }
}

inline Audio render (const Audio& dry, std::vector<Region> regions, const Settings& s)
{
    Audio out = dry, wet;
    for (auto& r : regions)
    {
        r.start = std::max (0, std::min (r.start, dry.size()));
        r.end   = std::max (0, std::min (r.end,   dry.size()));
        if (r.effect == Throw || r.end - r.start < 32) continue;
        makeWet (dry, r, s, wet);
        const int n = r.end - r.start;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                const float g = s.mix * envelope (i, n, s);
                float& o = out.ch[c][(size_t) (r.start + i)];
                o += g * (wet.ch[c][(size_t) i] - o);
            }
    }
    for (const auto& r : regions) // los throws van al final porque son aditivos
        if (r.effect == Throw && r.end - r.start >= 32)
            applyThrow (dry, r, s, out);
    return out;
}

// Remuestreo sinc con ventana (con antialias al bajar la frecuencia)
inline Audio resample (const Audio& in, double fromSr, double toSr)
{
    if (std::abs (fromSr - toSr) < 0.5) return in;
    Audio out;
    out.resize ((int) std::llround (in.size() * toSr / fromSr));
    const double step = fromSr / toSr, cut = std::min (1.0, toSr / fromSr) * 0.97;
    const int half = 24;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < out.size(); ++i)
        {
            const double pos = i * step;
            const int centre = (int) pos;
            double sum = 0, norm = 0;
            for (int k = centre - half; k <= centre + half; ++k)
            {
                const double d = pos - k, x = kPi * d * cut;
                const double w = 0.5 + 0.5 * std::cos (kPi * d / (half + 1));
                const double h = (std::abs (x) < 1e-9 ? 1.0 : std::sin (x) / x) * w;
                norm += h;
                if (k >= 0 && k < in.size()) sum += h * in.ch[c][(size_t) k];
            }
            out.ch[c][(size_t) i] = (float) (sum / norm);
        }
    return out;
}
} // namespace drv
