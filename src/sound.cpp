#include "sound.h"

#include "ui_api.h"

namespace ui
{
    namespace snd
    {

        struct Timbre
        {
            int n;
            float ratio[6], amp[6], dec[6];
            float k, attack;
        };
        static const Timbre kTimbre[] = {
            /* 0 bell     */ {4, {1, 2.76f, 5.4f, 8.93f}, {1, .5f, .25f, .12f}, {1, 1.6f, 2.4f, 3.4f}, 1.7f, .004f},
            /* 1 marimba  */ {3, {1, 3.97f, 9.9f}, {1, .4f, .12f}, {1, 3.f, 6.f}, 5.5f, .003f},
            /* 2 harp     */ {5, {1, 2, 3, 4, 5}, {1, .55f, .3f, .18f, .1f}, {1, 1.3f, 1.6f, 2.f, 2.4f}, 2.8f, .003f},
            /* 3 pad      */ {3, {1, 2, 3}, {1, .3f, .12f}, {1, 1.4f, 2.f}, .75f, .5f},
            /* 4 digital  */ {2, {1, 2}, {1, .18f}, {1, 1.5f}, 9.f, .004f},
            /* 5 musicbox */ {3, {1, 2.01f, 4.98f}, {1, .45f, .2f}, {1, 2.f, 3.f}, 3.6f, .002f},
            /* 6 gong     */ {5, {1, 1.47f, 2.09f, 2.56f, 3.2f}, {1, .7f, .55f, .4f, .25f}, {1, 1.1f, 1.25f, 1.5f, 1.9f}, .65f, .02f},
        };

        struct Tone
        {
            float f, t, v;
            int tb;
        }; // frequency (Hz), start (s), volume, timbre
        struct Def
        {
            float total;
            std::vector<Tone> notes;
        };

        // Index = sound id - 1.
        static const std::vector<Def> kDefs = {
            /* 1 Crystal Bells */ {4.6f, {{1046.5f, 0, .9f, 0}, {1318.5f, .24f, .85f, 0}, {1568.f, .48f, .85f, 0}, {2093.f, .72f, .8f, 0}, {1568.f, 1.f, .65f, 0}, {1318.5f, 1.24f, .65f, 0}, {1046.5f, 1.5f, .6f, 0}}},
            /* 2 Soft Chimes   */ {5.0f, {{1318.5f, 0, .8f, 0}, {1046.5f, .6f, .75f, 0}, {784.f, 1.2f, .75f, 0}, {880.f, 1.8f, .65f, 0}, {1046.5f, 2.4f, .6f, 0}}},
            /* 3 Marimba       */ {3.4f, {{523.25f, 0, .9f, 1}, {659.25f, .2f, .9f, 1}, {784.f, .4f, .9f, 1}, {659.25f, .6f, .9f, 1}, {1046.5f, .8f, .9f, 1}, {784.f, 1.f, .9f, 1}, {659.25f, 1.2f, .9f, 1}, {784.f, 1.4f, .9f, 1}, {587.33f, 1.7f, .9f, 1}, {784.f, 1.9f, .9f, 1}, {987.77f, 2.1f, .9f, 1}, {784.f, 2.3f, .9f, 1}, {1174.7f, 2.5f, .9f, 1}}},
            /* 4 Golden Harp   */ {4.0f, {{523.25f, 0, .8f, 2}, {659.25f, .2f, .8f, 2}, {784.f, .4f, .8f, 2}, {987.77f, .6f, .8f, 2}, {1174.7f, .8f, .8f, 2}, {987.77f, 1.f, .7f, 2}, {784.f, 1.2f, .7f, 2}, {659.25f, 1.4f, .7f, 2}, {1046.5f, 1.8f, .9f, 2}, {1318.5f, 1.8f, .6f, 2}}},
            /* 5 Sunrise       */ {7.0f, {{261.63f, 0, .7f, 3}, {329.63f, .7f, .6f, 3}, {392.f, 1.4f, .6f, 3}, {523.25f, 2.1f, .55f, 3}, {659.25f, 2.8f, .5f, 3}}},
            /* 6 Digital Pulse */ {2.4f, {{880.f, 0, .8f, 4}, {880.f, .2f, .8f, 4}, {880.f, .4f, .8f, 4}, {1174.7f, .9f, .8f, 4}, {1174.7f, 1.1f, .8f, 4}, {1174.7f, 1.3f, .8f, 4}}},
            /* 7 Music Box     */ {4.8f, {{1046.5f, 0, .8f, 5}, {784.f, .28f, .8f, 5}, {1318.5f, .56f, .8f, 5}, {1046.5f, .84f, .8f, 5}, {1568.f, 1.12f, .8f, 5}, {1318.5f, 1.4f, .8f, 5}, {2093.f, 1.68f, .8f, 5}, {1568.f, 1.96f, .8f, 5}, {1046.5f, 2.6f, .7f, 5}, {1318.5f, 2.9f, .7f, 5}, {1568.f, 3.2f, .7f, 5}}},
            /* 8 Zen Gong      */ {7.0f, {{196.f, 0, 1.f, 6}, {1318.5f, 2.2f, .35f, 0}, {1046.5f, 2.9f, .3f, 0}}},
        };

        static std::vector<BYTE> Render(const Def &d)
        {
            const int sr = 22050;
            const int N = (int)(d.total * sr);
            std::vector<float> buf(N, 0.f);
            for (const Tone &n : d.notes)
            {
                const Timbre &tm = kTimbre[n.tb];
                const int s0 = (int)(n.t * sr);
                const int len = (int)(std::min(d.total - n.t, 6.5f / tm.k) * sr);
                for (int i = 0; i < len && s0 + i < N; ++i)
                {
                    const float t = (float)i / sr;
                    float s = 0.f;
                    for (int p = 0; p < tm.n; ++p)
                    {
                        if (n.f * tm.ratio[p] > 10000.f)
                            continue; // stay below Nyquist
                        s += tm.amp[p] * std::sin(6.2831853f * n.f * tm.ratio[p] * t) * std::exp(-tm.k * tm.dec[p] * t);
                    }
                    buf[s0 + i] += s * std::min(1.f, t / tm.attack) * n.v;
                }
            }
            float peak = 1e-6f;
            for (float v : buf)
                peak = std::max(peak, std::fabs(v));
            const int fade = (int)(0.08f * sr); // silent seam so the loop never clicks
            std::vector<BYTE> w(44 + (size_t)N * 2);
            auto put32 = [&](int o, uint32_t v)
            { memcpy(&w[o], &v, 4); };
            auto put16 = [&](int o, uint16_t v)
            { memcpy(&w[o], &v, 2); };
            memcpy(&w[0], "RIFF", 4);
            put32(4, 36 + N * 2);
            memcpy(&w[8], "WAVEfmt ", 8);
            put32(16, 16);
            put16(20, 1);
            put16(22, 1);
            put32(24, sr);
            put32(28, sr * 2);
            put16(32, 2);
            put16(34, 16);
            memcpy(&w[36], "data", 4);
            put32(40, N * 2);
            for (int i = 0; i < N; ++i)
            {
                float v = buf[i] / peak * 0.8f;
                if (i > N - fade)
                    v *= (float)(N - i) / fade;
                put16(44 + i * 2, (uint16_t)(int16_t)std::lround(v * 32767.f));
            }
            return w;
        }

        std::map<int, std::vector<BYTE>> g_waves; // UI thread only
        static const std::vector<BYTE> *Wave(int id)
        {
            if (id < 1 || id > (int)kDefs.size())
                return nullptr;
            auto it = g_waves.find(id);
            if (it == g_waves.end())
                it = g_waves.emplace(id, Render(kDefs[id - 1])).first;
            return &it->second;
        }

        bool g_ringing = false; // a looping alert sound is playing

        // The sounds play through the mod's own waveOut stream. PlaySound has one channel per process, shared with
        // Explorer's shell sounds: an Explorer sound (emptying the Recycle Bin...) silently stopped a ringing alarm, and
        // stopping a preview cut Explorer's own sounds off. PlaySound stays only as a fallback when waveOut cannot be used.
        static HWAVEOUT g_wo = nullptr;
        static WAVEHDR g_woHdr{};
        static std::vector<BYTE> g_woFile; // PCM data of a sound read from a file (must outlive the playback)
        static bool g_usedPlaySound = false;

        static void WoClose()
        {
            if (g_wo)
            {
                waveOutReset(g_wo);
                waveOutUnprepareHeader(g_wo, &g_woHdr, sizeof(WAVEHDR));
                waveOutClose(g_wo);
                g_wo = nullptr;
            }
            g_woHdr = WAVEHDR{};
        }
        static bool WoStart(const WAVEFORMATEX &fmt, const BYTE *data, DWORD bytes, bool loop)
        {
            WoClose();
            if (!data || !bytes)
                return false;
            HWND cb = g_panelWnd.load();
            if (waveOutOpen(&g_wo, WAVE_MAPPER, &fmt, (DWORD_PTR)cb, 0, cb ? CALLBACK_WINDOW : CALLBACK_NULL) != MMSYSERR_NOERROR)
            {
                g_wo = nullptr;
                return false;
            }
            g_woHdr = WAVEHDR{};
            g_woHdr.lpData = (LPSTR)data;
            g_woHdr.dwBufferLength = bytes;
            if (waveOutPrepareHeader(g_wo, &g_woHdr, sizeof(WAVEHDR)) != MMSYSERR_NOERROR)
            {
                waveOutClose(g_wo);
                g_wo = nullptr;
                g_woHdr = WAVEHDR{};
                return false;
            }
            if (loop)
            {
                g_woHdr.dwFlags |= WHDR_BEGINLOOP | WHDR_ENDLOOP;
                g_woHdr.dwLoops = 0x7FFFFFFF; // until stopped
            }
            if (waveOutWrite(g_wo, &g_woHdr, sizeof(WAVEHDR)) != MMSYSERR_NOERROR)
            {
                WoClose();
                return false;
            }
            return true;
        }
        // The window message of a finished one-shot sound. Stale ones (of a sound that was stopped meanwhile) are ignored.
        void OnWaveDone(HWAVEOUT h)
        {
            if (g_wo && h == g_wo && (g_woHdr.dwFlags & WHDR_DONE))
                WoClose();
        }
        // Plain PCM .wav only (what the Windows alarm files are); anything else falls back to PlaySound.
        static bool LoadWavFile(const wchar_t *path, WAVEFORMATEX &fmt, std::vector<BYTE> &pcm)
        {
            HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h == INVALID_HANDLE_VALUE)
                return false;
            LARGE_INTEGER sz{};
            if (!GetFileSizeEx(h, &sz) || sz.QuadPart < 44 || sz.QuadPart > 16LL * 1024 * 1024)
            {
                CloseHandle(h);
                return false;
            }
            std::vector<BYTE> f((size_t)sz.QuadPart);
            DWORD got = 0;
            const bool read = ReadFile(h, f.data(), (DWORD)f.size(), &got, nullptr) && got == f.size();
            CloseHandle(h);
            if (!read || memcmp(f.data(), "RIFF", 4) != 0 || memcmp(f.data() + 8, "WAVE", 4) != 0)
                return false;
            bool haveFmt = false;
            size_t p = 12;
            while (p + 8 <= f.size())
            {
                uint32_t len = 0;
                memcpy(&len, &f[p + 4], 4);
                const size_t avail = f.size() - (p + 8);
                if (memcmp(&f[p], "fmt ", 4) == 0 && len >= 16 && len <= avail)
                {
                    WAVEFORMATEX w{};
                    memcpy(&w, &f[p + 8], 16); // wFormatTag .. wBitsPerSample
                    if (w.wFormatTag != WAVE_FORMAT_PCM || w.nChannels == 0 || w.nBlockAlign == 0)
                        return false;
                    w.cbSize = 0;
                    fmt = w;
                    haveFmt = true;
                }
                else if (memcmp(&f[p], "data", 4) == 0 && haveFmt)
                {
                    size_t n = std::min<size_t>(len, avail);
                    n -= n % fmt.nBlockAlign;
                    if (!n)
                        return false;
                    pcm.assign(f.begin() + (std::ptrdiff_t)(p + 8), f.begin() + (std::ptrdiff_t)(p + 8 + n));
                    return true;
                }
                p += 8 + (size_t)len + (len & 1);
            }
            return false;
        }

        void Stop()
        {
            WoClose();
            if (g_usedPlaySound)
            { // only when the fallback was used: otherwise Explorer's own sounds are none of our business
                PlaySoundW(nullptr, nullptr, 0);
                g_usedPlaySound = false;
            }
        }

        void Play(int sound, bool loop)
        {
            Stop(); // one sound at a time, as with PlaySound
            if (const auto *w = Wave(sound))
            {
                WAVEFORMATEX fmt{};
                fmt.wFormatTag = WAVE_FORMAT_PCM;
                fmt.nChannels = 1;
                fmt.nSamplesPerSec = 22050;
                fmt.wBitsPerSample = 16;
                fmt.nBlockAlign = 2;
                fmt.nAvgBytesPerSec = 22050 * 2;
                if (w->size() > 44 && WoStart(fmt, w->data() + 44, (DWORD)(w->size() - 44), loop))
                    return;
                g_usedPlaySound = true;
                PlaySoundW((LPCWSTR)w->data(), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT | (loop ? SND_LOOP : 0));
                return;
            }
            wchar_t path[MAX_PATH] = {};
            GetWindowsDirectoryW(path, MAX_PATH);
            wcscat(path, L"\\Media\\Alarm01.wav");
            if (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES)
            {
                GetWindowsDirectoryW(path, MAX_PATH);
                wcscat(path, L"\\Media\\Ring01.wav");
            }
            if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES)
            {
                WAVEFORMATEX fmt{};
                if (LoadWavFile(path, fmt, g_woFile) && WoStart(fmt, g_woFile.data(), (DWORD)g_woFile.size(), loop))
                    return;
                g_usedPlaySound = true;
                PlaySoundW(path, nullptr, SND_FILENAME | SND_ASYNC | SND_NODEFAULT | (loop ? SND_LOOP : 0));
            }
            else
            {
                g_usedPlaySound = true;
                PlaySoundW(L"SystemExclamation", nullptr, SND_ALIAS | SND_ASYNC | (loop ? SND_LOOP : 0));
            }
        }


    } // namespace snd
} // namespace ui