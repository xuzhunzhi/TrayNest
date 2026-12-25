#pragma once

#include "winklok.h"

namespace ui
{
    namespace snd
    {

        extern std::map<int, std::vector<BYTE>> g_waves;
        extern bool g_ringing;
        void OnWaveDone(HWAVEOUT h);
        void Stop();
        void Play(int sound, bool loop);
    } // namespace snd
} // namespace ui
