#pragma once
// Звук: гравитационные волны (синус на частоте волны, переведённой в слышимый диапазон,
// как в озвучках LIGO) и гул - запись (CC0, assets/sound/abyss_drone.wav), которую
// проигрываем быстрее или медленнее по физике: как для тебя идёт время снаружи.
// Частота и громкость меняются плавно, без щелчков. Вывод через waveOut из winmm.
#include <atomic>
#include <thread>
#include <cmath>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cstdint>
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

class GwAudio {
public:
    void Start() {
#ifdef _WIN32
        if (running) return;
        running = true;
        worker = std::thread([this] { Loop(); });
#endif
    }
    void Stop() {
        running = false;
        if (worker.joinable()) worker.join();
    }
    ~GwAudio() { Stop(); }

    void Set(float freqHz, float amp) { freq.store(freqHz); gain.store(amp); }
    // rate - во сколько раз быстрее записи играть гул, amp - громкость 0..1
    void SetDrone(float rate, float amp) { droneRate.store(rate); droneGain.store(amp); }

    // WAV 16 бит моно. До Start().
    bool LoadDrone(const char* path) {
        FILE* f = std::fopen(path, "rb");
        if (!f) return false;
        std::vector<unsigned char> d;
        unsigned char tmp[65536]; size_t n;
        while ((n = std::fread(tmp, 1, sizeof(tmp), f)) > 0) d.insert(d.end(), tmp, tmp + n);
        std::fclose(f);
        if (d.size() < 44 || std::memcmp(d.data(), "RIFF", 4) || std::memcmp(d.data() + 8, "WAVE", 4)) return false;
        size_t p = 12;
        int channels = 0, bits = 0;
        while (p + 8 <= d.size()) {
            uint32_t sz; std::memcpy(&sz, d.data() + p + 4, 4);
            if (!std::memcmp(d.data() + p, "fmt ", 4) && sz >= 16) {
                uint16_t ch, bs; std::memcpy(&ch, d.data() + p + 10, 2); std::memcpy(&bs, d.data() + p + 22, 2);
                channels = ch; bits = bs;
            } else if (!std::memcmp(d.data() + p, "data", 4)) {
                if (channels != 1 || bits != 16) return false;
                size_t avail = d.size() - p - 8;
                size_t cnt = (sz < avail ? sz : avail) / 2;
                drone.resize(cnt);
                std::memcpy(drone.data(), d.data() + p + 8, cnt * 2);
                return cnt > 0;
            }
            p += 8 + sz + (sz & 1);
        }
        return false;
    }

private:
    std::atomic<bool> running{false};
    std::atomic<float> freq{40.0f}, gain{0.0f};
    std::atomic<float> droneRate{1.0f}, droneGain{0.0f};
    std::vector<short> drone;
    std::thread worker;

#ifdef _WIN32
    void Loop() {
        const int rate = 44100, n = 1024, nb = 4;
        WAVEFORMATEX wf{};
        wf.wFormatTag = WAVE_FORMAT_PCM; wf.nChannels = 1; wf.nSamplesPerSec = rate;
        wf.wBitsPerSample = 16; wf.nBlockAlign = 2; wf.nAvgBytesPerSec = rate * 2;
        HANDLE ev = CreateEvent(nullptr, FALSE, FALSE, nullptr);
        HWAVEOUT wo = nullptr;
        if (waveOutOpen(&wo, WAVE_MAPPER, &wf, (DWORD_PTR)ev, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) {
            CloseHandle(ev); running = false; return;
        }
        static short buf[4][1024];
        WAVEHDR hdr[4]{};
        double phase = 0.0, f = freq.load(), a = 0.0;
        double dPos = 0.0, dRate = droneRate.load(), dAmp = 0.0;
        const double dLen = (double)drone.size();
        auto fill = [&](short* out) {
            for (int i = 0; i < n; i++) {
                // сглаживание: частота и громкость догоняют цель за ~20 мс
                f += (freq.load() - f) * 0.0012;
                a += (gain.load() - a) * 0.0012;
                phase += 6.283185307 * f / rate;
                if (phase > 6.283185307) phase -= 6.283185307;
                double s = std::sin(phase) * a * 30000.0;
                if (dLen > 2.0) {
                    // тон гула плывёт медленнее (~0.3 с), как и положено при смене высоты
                    dRate += (droneRate.load() - dRate) * 0.00008;
                    dAmp += (droneGain.load() - dAmp) * 0.0004;
                    size_t i0 = (size_t)dPos, i1 = i0 + 1 < drone.size() ? i0 + 1 : 0;
                    double fr = dPos - (double)i0;
                    s += (drone[i0] * (1.0 - fr) + drone[i1] * fr) * dAmp;
                    dPos += dRate;
                    while (dPos >= dLen) dPos -= dLen;
                }
                out[i] = (short)std::fmax(-32767.0, std::fmin(32767.0, s));
            }
        };
        for (int b = 0; b < nb; b++) {
            fill(buf[b]);
            hdr[b].lpData = (LPSTR)buf[b]; hdr[b].dwBufferLength = n * 2;
            waveOutPrepareHeader(wo, &hdr[b], sizeof(WAVEHDR));
            waveOutWrite(wo, &hdr[b], sizeof(WAVEHDR));
        }
        while (running) {
            WaitForSingleObject(ev, 50);
            for (int b = 0; b < nb; b++) {
                if (!(hdr[b].dwFlags & WHDR_DONE)) continue;
                fill(buf[b]);
                waveOutWrite(wo, &hdr[b], sizeof(WAVEHDR));
            }
        }
        waveOutReset(wo);
        for (int b = 0; b < nb; b++) waveOutUnprepareHeader(wo, &hdr[b], sizeof(WAVEHDR));
        waveOutClose(wo);
        CloseHandle(ev);
    }
#endif
};
