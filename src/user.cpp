#include "user.h"

namespace usr
{

    const std::wstring &UserSid()
{
    static const std::wstring sid = []
    {
        std::wstring s;
        HANDLE t = nullptr;
        if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t))
        {
            DWORD n = 0;
            GetTokenInformation(t, TokenUser, nullptr, 0, &n);
            std::vector<BYTE> b(n ? n : 1);
            LPWSTR str = nullptr;
            if (n && GetTokenInformation(t, TokenUser, b.data(), n, &n) &&
                ConvertSidToStringSidW(((TOKEN_USER *)b.data())->User.Sid, &str))
            {
                s = str;
                LocalFree(str);
            }
            CloseHandle(t);
        }
        return s;
    }();
    return sid;
}

} // namespace usr
