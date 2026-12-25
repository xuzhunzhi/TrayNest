#pragma once

#include "winklok.h"

namespace usr
{

    const std::wstring &UserSid();

    struct OwnerOnly // security attributes: full access for this user only
    {
        SECURITY_ATTRIBUTES sa{};
        PSECURITY_DESCRIPTOR sd = nullptr;
        // inherit: files and folders created inside the folder get the same owner-only access
        explicit OwnerOnly(bool inherit = false)
        {
            const std::wstring d = std::wstring(L"D:P(A;") + (inherit ? L"OICI" : L"") + L";FA;;;" + UserSid() + L")";
            if (!UserSid().empty() && ConvertStringSecurityDescriptorToSecurityDescriptorW(d.c_str(), SDDL_REVISION_1, &sd, nullptr))
            {
                sa.nLength = sizeof(sa);
                sa.lpSecurityDescriptor = sd;
            }
        }
        ~OwnerOnly()
        {
            if (sd)
                LocalFree(sd);
        }
        OwnerOnly(const OwnerOnly &) = delete;
        OwnerOnly &operator=(const OwnerOnly &) = delete;
        SECURITY_ATTRIBUTES *Get() { return sd ? &sa : nullptr; }
    };

} // namespace usr
