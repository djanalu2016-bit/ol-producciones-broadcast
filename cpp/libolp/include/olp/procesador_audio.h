// Ol Producciones Broadcast (C++): procesador de audio propio. Paridad con Procesador.cs de la version C# 1.0.34.
// Ecualizador de 5 bandas, compresor enlazado estereo y limitador final. Codigo original.
#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>

namespace olp {
struct PresetProcesador { const wchar_t* nombre; int v[11]; };
// Orden: 5 ganancias EQ (dB), umbral, relacion, ataque ms, liberacion ms, ganancia de salida dB, techo dB.
inline const PresetProcesador kPresets[4] = {
    {L"Estudio de radio FM, profesional", {2, -1, 0, 2, 2, -18, 3, 10, 150, 4, -1}},
    {L"Voz clara", {-3, -2, 1, 3, 1, -20, 3, 5, 120, 3, -1}},
    {L"M\u00fasica suave", {1, 0, 0, 1, 1, -14, 2, 20, 250, 2, -1}},
    {L"Plano, sin cambios", {0, 0, 0, 0, 0, 0, 1, 10, 100, 0, -1}}};

class ProcesadorAudio {
public:
    std::atomic<bool> on{false};
    std::atomic<float> grComp{0}, grLim{0};
    ProcesadorAudio() { const int* v = kPresets[0].v; configurar({double(v[0]), double(v[1]), double(v[2]), double(v[3]), double(v[4])}, v[5], v[6], v[7], v[8], v[9], v[10]); }
    void configurar(const std::array<double, 5>& gains, double thrDb, double ratioV, double atkMs, double relMs, double makeupDb, double ceilDb) {
        for (int i = 0; i < 5; ++i) c_[i] = banda(i, gains[i]);
        thr_ = float(thrDb); ratio_ = float(std::max(1.0, ratioV)); makeup_ = float(std::pow(10, makeupDb / 20)); ceil_ = float(std::pow(10, std::min(0.0, ceilDb) / 20));
        atk_ = float(std::exp(-1.0 / (44.1 * std::max(0.5, atkMs)))); rel_ = float(std::exp(-1.0 / (44.1 * std::max(5.0, relMs)))); limRel_ = float(std::exp(-1.0 / (44.1 * 80)));
    }
    void par(float& l, float& r) {
        double x[2] = {l, r};
        for (int ch = 0; ch < 2; ++ch) {
            double v = x[ch];
            for (int b = 0; b < 5; ++b) {
                const Bq& q = c_[b]; St& s = s_[ch][b];
                if (q.b0 == 1 && q.b1 == q.a1 && q.b2 == q.a2) continue;
                double y = q.b0 * v + q.b1 * s.x1 + q.b2 * s.x2 - q.a1 * s.y1 - q.a2 * s.y2; s.x2 = s.x1; s.x1 = v; s.y2 = s.y1; s.y1 = y; v = y;
            }
            x[ch] = v;
        }
        float a = float(std::max(std::fabs(x[0]), std::fabs(x[1])));
        env_ = a > env_ ? atk_ * env_ + (1 - atk_) * a : rel_ * env_ + (1 - rel_) * a; if (a > env_) env_ = a * (1 - atk_) + env_ * atk_;
        float lv = env_ > 1e-6f ? 20.f * std::log10(env_) : -120.f, over = lv - thr_, red = 0;
        if (over > 3) red = over * (1 - 1 / ratio_); else if (over > -3) { float t = over + 3; red = (1 - 1 / ratio_) * t * t / 12.f; }
        float gC = std::pow(10.f, -red / 20) * makeup_; grComp = red;
        float o0 = float(x[0]) * gC, o1 = float(x[1]) * gC;
        float pk = std::max(std::fabs(o0), std::fabs(o1)), need = pk > ceil_ ? ceil_ / pk : 1.f;
        if (need < limG_) limG_ = need; else limG_ = 1.f - (1.f - limG_) * limRel_;
        grLim = limG_ < 1.f ? -20.f * std::log10(limG_) : 0.f;
        l = o0 * limG_; r = o1 * limG_;
    }
private:
    struct Bq { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };
    struct St { double x1 = 0, x2 = 0, y1 = 0, y2 = 0; };
    static Bq banda(int i, double g) {
        static const double F[5] = {80, 250, 1000, 4000, 10000};
        const double fs = 44100, A = std::pow(10, g / 40), w = 2 * 3.14159265358979323846 * F[i] / fs, cw = std::cos(w), sw = std::sin(w);
        double b0, b1, b2, a0, a1, a2;
        if (i == 0) { double al = sw / 2 * std::sqrt(2.0), s = 2 * std::sqrt(A) * al; b0 = A * ((A + 1) - (A - 1) * cw + s); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - s); a0 = (A + 1) + (A - 1) * cw + s; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - s; }
        else if (i == 4) { double al = sw / 2 * std::sqrt(2.0), s = 2 * std::sqrt(A) * al; b0 = A * ((A + 1) + (A - 1) * cw + s); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - s); a0 = (A + 1) - (A - 1) * cw + s; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - s; }
        else { double al = sw / 2.0; b0 = 1 + al * A; b1 = -2 * cw; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cw; a2 = 1 - al / A; }
        return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
    }
    Bq c_[5]; St s_[2][5]; float thr_ = -18, ratio_ = 3, makeup_ = 1.5f, ceil_ = 0.891f, atk_ = 0, rel_ = 0, limRel_ = 0, env_ = 0, limG_ = 1.f;
};
}  // namespace olp
