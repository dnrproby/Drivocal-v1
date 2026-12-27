#include "../Source/dsp/Engine.h"
#include <cstdio>

int main()
{
    int failures = 0;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
    {
        drv::Audio dry;
        dry.resize ((int) sr * 4);
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < dry.size(); ++i)
                dry.ch[c][(size_t) i] = 0.5f * (float) std::sin (2 * drv::kPi * 220.0 * i / sr);

        for (int fx = 0; fx < drv::NumEffects; ++fx)
            for (int curve = 0; curve < 4; ++curve)
                for (int rate = 0; rate < 6; ++rate)
                {
                    drv::Settings s;
                    s.sr = sr; s.curve = curve; s.rate = rate; s.mix = 1.0f;
                    const drv::Region r { (int) sr, (int) sr * 2, fx };
                    const auto out = drv::render (dry, { r }, s);
                    float peak = 0, changed = 0, outside = 0, jump = 0;
                    for (int c = 0; c < 2; ++c)
                        for (int i = 0; i < dry.size(); ++i)
                        {
                            const float v = out.ch[c][(size_t) i], d = std::abs (v - dry.ch[c][(size_t) i]);
                            if (! std::isfinite (v)) peak = 1e9f;
                            peak = std::max (peak, std::abs (v));
                            if (i < r.start) outside = std::max (outside, d); else changed = std::max (changed, d);
                            if (i > 0 && (std::abs (i - r.start) < 3 || std::abs (i - r.end) < 3))
                                jump = std::max (jump, std::abs (v - out.ch[c][(size_t) i - 1]));
                        }
                    if (peak > 2.5f || changed < 0.01f || outside > 0.0f || jump > 0.2f)
                    {
                        std::printf ("FALLO fx=%d curve=%d rate=%d sr=%.0f peak=%f changed=%f outside=%f jump=%f\n",
                                     fx, curve, rate, sr, peak, changed, outside, jump);
                        ++failures;
                    }
                }
        const auto rs = drv::resample (dry, sr, 44100.0);
        if (std::abs (rs.size() - 44100 * 4) > 1) { std::puts ("FALLO resample"); ++failures; }
    }
    std::printf ("%d fallos\n", failures);
    return failures == 0 ? 0 : 1;
}
