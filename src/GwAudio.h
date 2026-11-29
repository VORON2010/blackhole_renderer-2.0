#pragma once
// Звук гравитационных волн: синус на частоте волны, переведённой в слышимый диапазон
// (как в озвучках LIGO). Частота и громкость меняются плавно, без щелчков.
// Вывод через waveOut из winmm - без сторонних библиотек.
#include <atomic>
#include <thread>
#include <cmath>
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

private:
    std::atomic<bool> running{false};
    std::atomic<float> freq{40.0f}, gain{0.0f};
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
        auto fill = [&](short* out) {
            for (int i = 0; i < n; i++) {
                // сглаживание: частота и громкость догоняют цель за ~20 мс
                f += (freq.load() - f) * 0.0012;
                a += (gain.load() - a) * 0.0012;
                phase += 6.283185307 * f / rate;
                if (phase > 6.283185307) phase -= 6.283185307;
                out[i] = (short)(std::sin(phase) * a * 30000.0);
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
