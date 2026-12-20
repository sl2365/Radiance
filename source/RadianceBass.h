#pragma once
#include <algorithm>
#include <array>
#include <cmath>

namespace radiancefx
{
class Bass
{
public:
    // Keep the first five stored choices intact.
    enum Mode { punch, dynamic, harmonics, resonant, subharmonic, tight, virtualBass, saturation, octaveUp, synthesis, wavefold, resonantCut, bassDynamics, count };
    using Weights = std::array<float, count>;
    struct Settings
    {
        float g = 0.0f, shape = 0.0f;
        float cutCoefficient = 0.0f, cutMix = 0.0f;
        float response = 0.0f, dynamics = 0.0f;
        float harmonic = 0.0f, subBlend = 0.5f, body = 0.0f;
        float drive = 0.5f, soften = 0.0f;
        float synthesisG = 0.0f;
    };
    void reset() noexcept { states = {}; }
    void prepare(double sampleRate) noexcept
    {
        rate = static_cast<float>(std::max(1.0, sampleRate));
        fast = pole(0.005f); slow = pole(0.090f);
        dc = pole(0.055f); subSmooth = pole(0.002f); peakRelease = pole(0.070f);
        reset();
    }
    static float tuning(float hz, double sr) noexcept
    {
        return static_cast<float>(std::tan(3.141592653589793 *
            std::min(static_cast<double>(std::clamp(hz, 30.0f, 240.0f)), sr * 0.2) /
            std::max(1.0, sr)));
    }
    static float responseCoefficient(float milliseconds, double sr) noexcept
    {
        const float seconds = std::clamp(milliseconds, 10.0f, 250.0f) / 1000.0f;
        return -std::expm1(-1.0f / (seconds * static_cast<float>(std::max(1.0, sr))));
    }
    static float lowCutCoefficient(float hz, double sr) noexcept
    {
        // Keep the filter warm at OFF; fade the cut in for the first 5 Hz.
        const float f = std::clamp(hz, 5.0f, 120.0f);
        const auto g = static_cast<float>(std::tan(3.141592653589793 * f / std::max(1.0, sr)));
        return g / (1.0f + g);
    }
    static float lowCutMix(float hz) noexcept { return std::clamp(hz / 5.0f, 0.0f, 1.0f); }

    float generated(float input, int channel, const Settings& c, const Weights& w) noexcept
    {
        auto& s = states[static_cast<std::size_t>(std::clamp(channel, 0, 1))];
        // SHAPE changes the TPT damping rather than merely boosting gain.
        // The centre is the exact moderate-Q original filter.
        const float g = c.g;
        const float damping = 0.85f - c.shape * (c.shape >= 0.0f ? 0.50f : 0.95f);
        const float a = 1.0f / (1.0f + g * (damping + g));
        const float v1 = a * (s.ic1 + g * (input - s.ic2));
        const float v2 = s.ic2 + g * v1;
        s.ic1 = 2.0f * v1 - s.ic1;
        s.ic2 = 2.0f * v2 - s.ic2;
        const float low = std::clamp(v2, -2.0f, 2.0f);
        const float band = std::clamp(v1, -2.0f, 2.0f);
        const float magnitude = std::abs(low);
        s.fast += fast * (magnitude - s.fast);
        s.slow += c.response * (magnitude - s.slow);
        const bool usesTransient = w[punch] > 0.0f || w[tight] > 0.0f;
        const float transient = usesTransient
            ? std::clamp((s.fast - s.slow) / (s.slow + 0.0005f), 0.0f, 1.0f) : 0.0f;
        const float punchSignal = usesTransient ? low * (0.70f + 4.5f * transient) : 0.0f;
        const float dynamicSignal = w[dynamic] > 0.0f ? low * (3.8f / (1.0f + 2.2f * s.slow)) : 0.0f;
        // Keep shared envelope/DC states warm for seamless mode changes.
        s.peak = std::max(magnitude, s.peak * (1.0f - peakRelease));
        s.evenDc += dc * (magnitude - s.evenDc);
        float harmonicSignal = 0.0f, virtualSignal = 0.0f;
        if (w[harmonics] > 0.0f || w[virtualBass] > 0.0f)
        {
            const float normalised = low / std::max(0.00001f, s.peak);
            const float evenGain = 1.0f - c.harmonic;
            const float oddGain = 1.0f + c.harmonic;
            const float oddShape = low * (normalised * normalised - 0.75f);
            if (w[harmonics] > 0.0f)
            {
                // At centred HARM, retain the original expression.
                harmonicSignal = 3.5f * evenGain * (magnitude - s.evenDc)
                    + 3.5f * oddGain * low * (normalised * normalised - 0.75f);
            }
            if (w[virtualBass] > 0.0f)
            {
                // Smooth quadratic second harmonic and cubic third harmonic.
                // Remove the low end of this added signal so small speakers
                // get upper harmonic cues rather than wasted sub energy.
                const float quad = low * normalised;
                if (!s.virtualActive) { s.quadDc = quad; s.virtualLow = 0.0f; s.virtualActive = true; }
                s.quadDc += dc * (quad - s.quadDc);
                const float shaped = 5.0f * evenGain * (quad - s.quadDc) + 4.2f * oddGain * oddShape;
                const float vg = 0.8f * g;
                const float coefficient = vg / (1.0f + vg);
                const float v = coefficient * (shaped - s.virtualLow);
                const float lp = s.virtualLow + v;
                s.virtualLow = lp + v;
                virtualSignal = shaped - lp;
            }
        }
        if (w[virtualBass] <= 0.0f) s.virtualActive = false;
        const float resonance = band * 3.5f + 2.0f * c.body * low;
        // Preserve warm octave tracking even while another mode is selected.
        // Require a plausible, consistent bass period; best on single notes.
        s.elapsed = std::min(s.elapsed + 1.0f, rate);
        const float threshold = std::max(0.00001f, s.fast * 0.04f);
        if (low < -threshold) s.crossingArmed = true;
        if (s.crossingArmed && low > threshold)
        {
            s.crossingArmed = false;
            const bool valid = s.elapsed >= rate / 350.0f && s.elapsed <= rate / 18.0f;
            s.validPeriod = valid && s.previousPeriod > 0.0f
                && std::abs(s.elapsed - s.previousPeriod) < 0.65f * s.previousPeriod;
            s.previousPeriod = valid ? s.elapsed : 0.0f;
            s.elapsed = 0.0f;
            s.polarity = -s.polarity;
        }
        const float subTarget = s.validPeriod && s.elapsed < rate / 18.0f
            ? s.polarity * std::min(s.fast, 1.0f) : 0.0f;
        s.sub += subSmooth * (subTarget - s.sub);
        s.subDc += dc * (s.sub - s.subDc);
        const float subSignal = 1.2f * (1.0f - c.subBlend) * low
            + 8.0f * c.subBlend * (s.sub - s.subDc);
        // Focused transient-rich upper bass, with a reduction of the deep
        // component. BODY restores more low-end weight as desired.
        const float tightSignal = w[tight] > 0.0f
            ? (2.8f * band * (1.0f + 1.2f * transient) / (1.0f + s.slow))
                + (-0.65f + 2.2f * c.body) * low : 0.0f;
        float result = w[punch] * punchSignal + w[dynamic] * dynamicSignal
            + w[harmonics] * harmonicSignal + w[resonant] * resonance
            + w[subharmonic] * subSignal + w[tight] * tightSignal + w[virtualBass] * virtualSignal;
        // New modes operate on the complementary low-band component.
        // Output is a correction, so the unprocessed upper band remains intact.
        // The legacy seven modes are untouched when their weights are exclusive.
        if (w[saturation] > 0.0f || w[octaveUp] > 0.0f || w[synthesis] > 0.0f || w[wavefold] > 0.0f)
        {
            const float drive = std::clamp(c.drive, 0.0f, 1.0f);
            const float soften = std::clamp(c.soften, 0.0f, 1.0f);
            float correction = 0.0f;
            if (w[saturation] > 0.0f)
            {
                const float driven = low * (1.0f + 9.0f * drive);
                const float coloured = driven / (1.0f + std::abs(driven));
                correction += w[saturation] * drive * (coloured - low);
            }
            if (w[octaveUp] > 0.0f)
            {
                const float quad = low * low / std::max(0.00001f, s.peak);
                if (!s.octaveActive) s.octaveDc = quad;
                s.octaveDc += dc * (quad - s.octaveDc);
                correction += w[octaveUp] * drive * (2.0f * (quad - s.octaveDc) - low);
            }
            s.octaveActive = w[octaveUp] > 0.0f;
            if (w[synthesis] > 0.0f)
            {
                // An input-following sine at FREQ, not pitch tracking. Frequency
                // is derived from the smoothed TPT tuning to avoid discontinuities.
                const float envelopeTarget = std::min(magnitude, 1.0f);
                const float attack = fast * (1.0f - 0.8f * soften);
                const float release = c.response * (1.0f - 0.65f * soften);
                s.synthEnvelope += (envelopeTarget > s.synthEnvelope ? attack : release)
                    * (envelopeTarget - s.synthEnvelope);
                s.synthPhase += 2.0f * std::atan(c.synthesisG > 0.0f ? c.synthesisG : g);
                if (s.synthPhase >= 6.28318530718f) s.synthPhase -= 6.28318530718f;
                correction += w[synthesis] * drive * 2.5f * s.synthEnvelope * std::sin(s.synthPhase);
            }
            else { s.synthPhase = 0.0f; s.synthEnvelope = 0.0f; }
            if (w[wavefold] > 0.0f)
            {
                const float driven = low * (1.0f + 16.0f * drive);
                const float wrapped = std::fmod(driven + 1.0f, 4.0f);
                const float positive = wrapped < 0.0f ? wrapped + 4.0f : wrapped;
                const float folded = 1.0f - std::abs(positive - 2.0f);
                correction += w[wavefold] * drive * (folded - low);
            }
            // Only the correction is softened. The dry upper band is unchanged.
            const float sg = std::min(1.0f, 6.0f * g);
            const float sc = sg / (1.0f + sg);
            const float sv = sc * (correction - s.colourLow);
            const float sl = s.colourLow + sv;
            s.colourLow = sl + sv;
            result += correction + soften * (sl - correction);
        }
        else
        {
            s.octaveActive = false;
            s.synthPhase = s.synthEnvelope = s.colourLow = 0.0f;
        }
        // High-pass output of the existing state-variable split. SHAPE
        // raises the Q; AMOUNT blends the resulting low-frequency cut.
        if (w[resonantCut] > 0.0f)
            result += w[resonantCut] * (-low - damping * band);
        // Bass Dynamics is implemented by the separate stereo-linked
        // low-band manager, after the selected enhancement correction.
        if (c.dynamics != 0.0f)
        {
            const float contrast = std::clamp((s.fast - s.slow) / (s.fast + s.slow + 0.00001f), -1.0f, 1.0f);
            const float attack = std::max(0.0f, contrast), body = std::max(0.0f, -contrast);
            const float gain = c.dynamics >= 0.0f
                ? 1.0f + c.dynamics * (2.2f * attack - 0.8f * body)
                : 1.0f - c.dynamics * (2.2f * body - 0.8f * attack);
            result *= gain;
        }
        // Only the added signal is cut; the dry bass is never removed by
        // LOW CUT. Smooth coefficient and mix are supplied by the processor.
        const float cutV = c.cutCoefficient * (result - s.cutLow);
        const float cutLp = s.cutLow + cutV;
        s.cutLow = cutLp + cutV;
        return result - c.cutMix * cutLp;
    }

    float generated(float input, int channel, float g, const Weights& w) noexcept
    {
        Settings settings; settings.g = g; settings.response = slow;
        return generated(input, channel, settings, w);
    }
private:
    float pole(float seconds) const noexcept { return -std::expm1(-1.0f / (seconds * rate)); }
    struct State
    {
        float ic1 = 0, ic2 = 0, fast = 0, slow = 0, evenDc = 0, peak = 0;
        float sub = 0, subDc = 0, elapsed = 0, previousPeriod = 0, polarity = 1;
        float quadDc = 0, virtualLow = 0, cutLow = 0;
        float octaveDc = 0, synthPhase = 0, synthEnvelope = 0, colourLow = 0;
        bool crossingArmed = false, validPeriod = false, virtualActive = false, octaveActive = false;
    };
    std::array<State, 2> states {};
    float rate = 44100, fast = 0, slow = 0, dc = 0, subSmooth = 0, peakRelease = 0;
};

// Independent bass-band management. Every operation is a correction to
// the original signal; all neutral settings return immediately and exactly.
class BassManagement
{
public:
    struct Settings
    {
        float crossoverG=0.0f, response=0.0f, compression=0.0f, punch=0.0f;
        float shelf=0.0f, clarity=0.0f, mono=0.0f, rumble=0.0f, solo=0.0f, mid=0.0f;
    };
    void prepare(double sr) noexcept
    {
        rate=static_cast<float>(std::max(1.0,sr));
        rumbleG=tuning(30.0f,sr);
        attack=-std::expm1(-1.0f/(0.005f*rate));
        reset();
    }
    void reset() noexcept { channel={}; fastEnv=slowEnv=sideState=0.0f; gain=1.0f; running=false; }
    static float tuning(float hz,double sr) noexcept
    {
        return static_cast<float>(std::tan(3.141592653589793 *
            std::min(static_cast<double>(std::clamp(hz,1.0f,400.0f)),sr*0.2)/std::max(1.0,sr)));
    }
    void process(float& l,float& r,bool stereo,const Settings& c) noexcept
    {
        if (c.compression==0.0f && c.punch==0.0f && c.shelf==0.0f && c.clarity==0.0f
            && c.mono==0.0f && c.rumble==0.0f && c.solo==0.0f)
        {
            if(running) reset();
            return;
        }
        running=true;
        const float g=c.crossoverG;
        const float p=g/(1.0f+g);
        const float upperG=std::min(1.0f,3.0f*g), upperP=upperG/(1.0f+upperG);
        const float lowL=split(l,channel[0],p);
        const float lowR=stereo?split(r,channel[1],p):lowL;
        const float peak=std::max(std::abs(lowL),std::abs(lowR));
        fastEnv += (peak>fastEnv?attack:c.response)*(peak-fastEnv);
        slowEnv += c.response*(peak-slowEnv);
        const float threshold=0.24f-0.17f*c.compression;
        const float over=std::max(0.0f,fastEnv/threshold-1.0f);
        const float target=(1.0f+0.22f*c.compression)/(1.0f+1.8f*c.compression*over);
        gain += (target<gain?attack:c.response)*(target-gain);
        const float onset=std::clamp((fastEnv-slowEnv)/(fastEnv+slowEnv+0.00001f),0.0f,1.0f);
        const float dynamics=(c.compression>0.0f?gain-1.0f:0.0f)+c.punch*onset*1.5f;
        // Tone and compression corrections can be centred without
        // changing the original side signal.
        const auto correction=[&](float input,float low,Channel& s) noexcept
        {
            const float lowMid=lowpass(lowpass(input,s.upper1,upperP),s.upper2,upperP)-low;
            return low*(dynamics+c.shelf)-c.clarity*0.85f*lowMid;
        };
        float dl=correction(l,lowL,channel[0]);
        float dr=stereo?correction(r,lowR,channel[1]):dl;
        if(stereo && c.mid>0.0f)
        {
            const float mid=0.5f*(dl+dr);
            dl+=c.mid*(mid-dl); dr+=c.mid*(mid-dr);
        }
        l+=dl;
        if(stereo) r+=dr;
        // A complementary first-order side high-pass centres the low
        // end without changing the mid or the high frequencies.
        if(stereo)
        {
            const float sideLow=lowpass(0.5f*(l-r),sideState,p)*c.mono;
            l-=sideLow; r+=sideLow;
        }
        const float rp=rumbleG/(1.0f+rumbleG);
        const auto audition=[&](float y,Channel& s) noexcept
        {
            const float soloLow=lowpass(lowpass(y,s.solo1,p),s.solo2,p);
            y+=c.solo*(soloLow-y);
            const float high1=y-lowpass(y,s.rumble1,rp);
            const float high2=high1-lowpass(high1,s.rumble2,rp);
            return y+c.rumble*(high2-y);
        };
        l=audition(l,channel[0]);
        if(stereo) r=audition(r,channel[1]);
    }
private:
    struct Channel { float low1=0,low2=0,upper1=0,upper2=0,solo1=0,solo2=0,rumble1=0,rumble2=0; };
    static float lowpass(float x,float& state,float p) noexcept
    {
        const float v=p*(x-state), y=state+v;
        state=y+v; return y;
    }
    static float split(float x,Channel& s,float p) noexcept
    { return lowpass(lowpass(x,s.low1,p),s.low2,p); }
    std::array<Channel,2> channel{};
    float rate=44100.0f, rumbleG=0.0f, attack=0.0f, fastEnv=0.0f, slowEnv=0.0f, gain=1.0f, sideState=0.0f;
    bool running=false;
};

}
