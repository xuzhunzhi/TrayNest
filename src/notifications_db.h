#pragma once

#include "winklok.h"

namespace ui
{

    namespace wpn
    {
        struct Item
        {
            long long id = 0, arrival = 0; // arrival: wall ms
            long long expiry = 0;          // wall ms, 0 = none (checked again when the rows are built)
            std::wstring aumid, title, body;
        };

        enum : UINT
        {
            WM_NOTIF_READ = WM_APP + 40
        };

        struct ReadResult
        {
            bool ready = false, ok = false;
            unsigned long long sig = 0;
            std::vector<Item> items;
        };

        void Release();
        unsigned long long Signature();
        void CleanupLeftovers();
        bool Busy();
        bool StartRead(HWND wnd, unsigned long long sig);
        bool TakeResult(ReadResult &out);
        void Shutdown();
        void SaveHidden();
        void LoadHidden();
        bool IsHidden(const Item &it);
        bool HideNoSave(const Item &it);
        void Hide(const Item &it);
        void Prune(const std::vector<Item> &now);
        std::wstring FallbackName(const std::wstring &id);
        std::wstring ParsingName(const std::wstring &id);
        bool LaunchApp(const std::wstring &id);
    } // namespace wpn

    namespace dnd
    {
        bool Get(bool &on);
        bool Set(bool on);
    } // namespace dnd
} // namespace ui
