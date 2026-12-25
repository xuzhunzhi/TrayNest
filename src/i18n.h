#pragma once

#include <string>
#include <string_view>

// UI translation layer ported from the TrayNest Multilingual fork.
// English literals are the lookup keys; missing rows fall back to English.
namespace i18n
{
    void Init();
    const wchar_t *Tr(const wchar_t *s);
    std::wstring Tr(const std::wstring &s);
    std::wstring FmtS(const wchar_t *en, const std::wstring &value);
    std::wstring FmtSI(const wchar_t *en, const std::wstring &value, int n);
    const wchar_t *LocaleName();
    const wchar_t *DWriteLocale();
    int PackCount();
    int CurrentPackIndex();
    std::wstring CurrentCode();
    std::wstring PackName(int i);
    void SetLanguageByIndex(int i);
    void SetLanguageCode(const std::wstring &code);
    void CycleLanguage(int dir);
}
