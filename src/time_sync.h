#pragma once

#include "winklok.h"

namespace ui
{
    enum SyncResult
    {
        SYNC_OK = 0,
        SYNC_CANCELLED,
        SYNC_FAILED
    };
    extern std::atomic<bool> g_syncBusy;
    extern HANDLE g_syncThread;
    extern HANDLE g_syncStop; // manual-reset event: created by Start(), set by Stop()
    bool SyncStopRequested();
    bool StartTimeSync();
} // namespace ui
