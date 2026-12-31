// Núcleos de efectos que usa la cadena de canal (puerta de ruido, delay, modulación y reverb).
// Vienen del motor de Servicios de Radio, con el permiso escrito del titular, compilados adentro de
// Ol Producciones Broadcast. Se extrajeron tal cual del archivo grande del motor para no arrastrar
// todo el resto.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <vector>

// Los núcleos son internos de la biblioteca: no se exportan.
// Declaraciones adelantadas: las estructuras y funciones de abajo se llaman entre sí.
extern "C" void srb_reverb_allpass(float* dst, const float* src, std::size_t n, float* buffer,
                                   std::size_t delay, std::size_t pos, float fb);
extern "C" double srb_reverb_comb_accumulate(float* acc, const float* src, std::size_t n,
                                             float* buffer, std::size_t delay, std::size_t pos,
                                             float fb, double damp, double state);
extern "C" void srb_reverb_predelay(float* dst, const float* src, std::size_t n, float* buffer,
                                    std::size_t capacity, std::size_t pos, std::size_t delay);
extern "C" void srb_reverb_mix(float* dst, const float* src, const float* l, const float* r,
                               std::size_t n, float w1, float w2, float dry, float wet);
extern "C" void srb_scale_float(float* dst, const float* src, std::size_t samples, float gain);
extern "C" double srb_gate_rms(const float* src, std::size_t n);
extern "C" void srb_gate_envelope(float* dst, const float* src, std::size_t frames,
                                  std::size_t channels, double start, double end);

struct ReverbFilterState {
    float* buffer;
    std::size_t delay;
    std::size_t position;
    double history;
    float feedback;

    void advance(std::size_t frames) { position = (position + frames) % delay; }

    void allpass(float* dst, const float* src, std::size_t frames) {
        srb_reverb_allpass(dst, src, frames, buffer, delay, position, feedback);
        advance(frames);
    }

    void accumulate(float* dst, const float* src, std::size_t frames, float fb, double damp) {
        history = srb_reverb_comb_accumulate(dst, src, frames, buffer, delay, position,
                                            fb, damp, history);
        advance(frames);
    }
};

extern "C" void srb_reverb_process(
    float* dst, const float* src, std::size_t frames,
    float* predelay, std::size_t capacity, std::size_t position, std::size_t delay,
    ReverbFilterState* input_diffusers, ReverbFilterState* combs, ReverbFilterState* output_diffusers,
    float* diff0, float* diff1, float* left, float* right,
    float feedback, double damping, float normalization, float w1, float w2, float dry, float wet) {
    srb_reverb_predelay(left, src, frames, predelay, capacity, position, delay);
    input_diffusers[0].allpass(diff0, left, frames);
    input_diffusers[1].allpass(diff1, diff0, frames);
    input_diffusers[2].allpass(diff0, diff1, frames);
    input_diffusers[3].allpass(diff1, diff0, frames);

    float* accumulators[] = {left, right};
    for (std::size_t channel = 0; channel < 2; ++channel) {
        float* acc = accumulators[channel];
        std::fill_n(acc, frames, 0.0f);
        for (std::size_t i = 0; i < 8; ++i) {
            combs[channel * 8 + i].accumulate(acc, diff1, frames, feedback, damping);
        }
        srb_scale_float(acc, acc, frames, normalization);
        output_diffusers[channel * 2].allpass(diff0, acc, frames);
        output_diffusers[channel * 2 + 1].allpass(acc, diff0, frames);
    }
    srb_reverb_mix(dst, src, left, right, frames, w1, w2, dry, wet);
}

extern "C" void srb_modulated_delay(float* dst, const float* joined, std::size_t history, std::size_t frames, double sr, double phase, double rate, double depth, double delay, double width, double mix) {
    constexpr double pi = 3.14159265358979323846;
    for (std::size_t i = 0; i < frames; ++i) {
        const double p = phase + i*(2*pi*rate/sr);
        for (std::size_t ch = 0; ch < 2; ++ch) {
            const double mod = std::sin(p + ch*pi*width/100.0);
            const double d = std::clamp((delay+depth*mod)*sr/1000.0, 1.0, double(history-2));
            const double read = double(history+i)-d;
            const auto low = static_cast<std::size_t>(std::floor(read));
            const double frac = read-low;
            const float wet = static_cast<float>(joined[2*low+ch]*(1-frac)+joined[2*(low+1)+ch]*frac);
            dst[2*i+ch] = joined[2*(history+i)+ch]*static_cast<float>(1-mix)+wet*static_cast<float>(mix);
        }
    }
}

extern "C" void srb_stereo_delay(float* dst, const float* src, std::size_t frames, std::size_t channels, float* left, float* right, std::size_t capacity, std::size_t pos, std::size_t dl, std::size_t dr, float fb, float dry, float wet) {
    for (std::size_t i=0; i<frames; ++i) {
        const float l = left[(pos+capacity-dl)%capacity];
        const float r = right[(pos+capacity-dr)%capacity];
        const float a = src[i*channels], b = src[i*channels+1];
        left[pos] = a+l*fb;
        right[pos] = b+r*fb;
        dst[i*2] = a*dry+l*wet;
        dst[i*2+1] = b*dry+r*wet;
        if (++pos == capacity) pos=0;
    }
}

extern "C" void srb_reverb_allpass(float* dst, const float* src, std::size_t n, float* buffer, std::size_t delay, std::size_t pos, float fb) {
    for (std::size_t i=0; i<n; ++i) {
        const float old = buffer[pos];
        const float next = src[i]+old*fb;
        dst[i] = old-next*fb;
        buffer[pos] = next;
        if (++pos == delay) pos=0;
    }
}

extern "C" double srb_reverb_comb(float* dst, const float* src, std::size_t n, float* buffer, std::size_t delay, std::size_t pos, float fb, double damp, double state) {
    std::size_t done = 0;
    while (done < n) {
        const std::size_t chunk = std::min(delay, n-done);
        for (std::size_t j=0; j<chunk; ++j) {
            const float old = buffer[pos];
            state = (1.0-damp)*static_cast<double>(old)+damp*state;
            dst[done+j] = old;
            buffer[pos] = src[done+j]+static_cast<float>(state)*fb;
            if (++pos == delay) pos=0;
        }
        if (std::abs(state)<1e-15) state=0.0;
        done += chunk;
    }
    return state;
}

extern "C" void srb_reverb_predelay(float* dst, const float* src, std::size_t n, float* buffer, std::size_t capacity, std::size_t pos, std::size_t delay) {
    for (std::size_t i=0; i<n; ++i) {
        buffer[pos] = (src[2*i]+src[2*i+1])*0.5f;
        dst[i] = buffer[(pos+capacity-delay)%capacity];
        if (++pos == capacity) pos=0;
    }
}

extern "C" void srb_reverb_mix(float* dst, const float* src, const float* l, const float* r, std::size_t n, float w1, float w2, float dry, float wet) {
    for (std::size_t i=0; i<n; ++i) {
        const float wl = l[i]*w1+r[i]*w2;
        const float wr = r[i]*w1+l[i]*w2;
        dst[2*i] = src[2*i]*dry+wl*wet;
        dst[2*i+1] = src[2*i+1]*dry+wr*wet;
    }
}

extern "C" int srb_noise_gate(
    float* dst, const float* src, std::size_t frames, double sample_rate,
    double threshold_db, double attack_ms, double hold_ms, double release_ms,
    double reduction_db, double* gain, double* hold_samples) {
    const double rms_db = 20.0 * std::log10(srb_gate_rms(src, frames * 2) + 1e-12);
    const double rate = std::max(1.0, sample_rate);
    double target = 1.0;
    if (rms_db >= threshold_db) {
        *hold_samples = std::trunc(std::max(0.0, hold_ms) / 1000.0 * rate);
    } else if (*hold_samples > 0) {
        *hold_samples = std::max(0.0, *hold_samples - frames);
    } else {
        target = reduction_db <= -79.5 ? 0.0 : std::pow(10.0, reduction_db / 20.0);
    }

    const double start = *gain;
    const double tau = (target > start ? attack_ms : release_ms) / 1000.0;
    const double alpha = 1.0 - std::exp(-(frames / rate) / std::max(tau, 0.001));
    *gain += (target - start) * alpha;

    if (start == *gain) {
        if (*gain == 1.0) return 0;
        if (*gain == 0.0) {
            std::memset(dst, 0, frames * 2 * sizeof(float));
        } else {
            srb_scale_float(dst, src, frames * 2, static_cast<float>(*gain));
        }
    } else {
        srb_gate_envelope(dst, src, frames, 2, start, *gain);
    }
    return 1;
}

extern "C" void srb_modulated_delay_ring(float* dst, const float* src,
    float* ring, std::size_t history, std::size_t frames, std::size_t* cursor,
    double sr, double phase, double rate, double depth, double delay, double width, double mix) {
    constexpr double pi = 3.14159265358979323846;
    auto w = *cursor;
    for (std::size_t i=0; i<frames; ++i) {
        const double p = phase+i*(2*pi*rate/sr);
        for (std::size_t ch=0; ch<2; ++ch) {
            const double d=std::clamp((delay+depth*std::sin(p+ch*pi*width/100.0))*sr/1000.0,1.0,double(history-2));
            const double read=double(history+i)-d;
            const auto low=static_cast<std::size_t>(std::floor(read));
            const double frac=read-low;
            const auto back=history+i-low;
            const auto a=(w+history-back)%history;
            const auto b=(a+1)%history;
            const float wet=static_cast<float>(ring[2*a+ch]*(1-frac)+ring[2*b+ch]*frac);
            dst[2*i+ch]=src[2*i+ch]*static_cast<float>(1-mix)+wet*static_cast<float>(mix);
        }
        ring[2*w]=src[2*i];
        ring[2*w+1]=src[2*i+1];
        w=(w+1)%history;
    }
    *cursor=w;
}

extern "C" double srb_reverb_comb_accumulate(float* acc, const float* src,
    std::size_t n, float* buffer, std::size_t delay, std::size_t pos,
    float fb, double damp, double state) {
    std::size_t done=0;
    while (done<n) {
        const auto chunk=std::min(delay,n-done);
        for (std::size_t j=0; j<chunk; ++j) {
            const float old=buffer[pos];
            state=(1.0-damp)*static_cast<double>(old)+damp*state;
            acc[done+j]+=old;
            buffer[pos]=src[done+j]+static_cast<float>(state)*fb;
            if (++pos==delay) pos=0;
        }
        if (std::abs(state)<1e-15) state=0.0;
        done+=chunk;
    }
    return state;
}



extern "C" void srb_scale_float(float* dst, const float* src, std::size_t samples, float gain) {
    for (std::size_t i = 0; i < samples; ++i)
        dst[i] = src[i] * gain;
}

extern "C" void srb_gate_envelope(float* dst, const float* src, std::size_t frames, std::size_t channels, double start, double end) {
    if (!frames) return;
    const double step = (end-start)/static_cast<double>(std::max<std::size_t>(1,frames-1));
    for (std::size_t i=0; i<frames; ++i) {
        const float gain = static_cast<float>(frames>1 && i==frames-1 ? end : start+i*step);
        for (std::size_t ch=0; ch<channels; ++ch)
            dst[i*channels+ch] = src[i*channels+ch]*gain;
    }
}

extern "C" double srb_gate_rms(const float* src, std::size_t n) {
    float sum = 0.0f;
    for (std::size_t i=0; i<n; ++i) sum += src[i]*src[i];
    return n ? std::sqrt(static_cast<double>(sum)/n+1e-12) : 0.0;
}
