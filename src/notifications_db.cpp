#include "notifications_db.h"

#include "calendar.h"
#include "engine.h"

#include "user.h"

namespace ui
{
    namespace wpn
    {
        // ---- toast payload (XML) -> title / body -------------------------------------------------------------
        static std::wstring XmlDecode(const std::wstring &s)
        {
            std::wstring o;
            o.reserve(s.size());
            for (size_t i = 0; i < s.size(); ++i)
            {
                if (s[i] != L'&')
                {
                    o += s[i];
                    continue;
                }
                size_t e = std::wstring::npos; // an entity is short: look at the next few characters only (no scan to the end)
                for (size_t k = i + 1; k < s.size() && k <= i + 10; ++k)
                    if (s[k] == L';')
                    {
                        e = k;
                        break;
                    }
                if (e == std::wstring::npos)
                {
                    o += s[i];
                    continue;
                }
                const std::wstring ent = s.substr(i + 1, e - i - 1);
                if (ent == L"lt")
                    o += L'<';
                else if (ent == L"gt")
                    o += L'>';
                else if (ent == L"amp")
                    o += L'&';
                else if (ent == L"quot")
                    o += L'"';
                else if (ent == L"apos")
                    o += L'\'';
                else if (ent.size() > 1 && ent[0] == L'#')
                {
                    const bool hex = ent[1] == L'x' || ent[1] == L'X';
                    wchar_t *endp = nullptr;
                    const unsigned long cp = wcstoul(ent.c_str() + (hex ? 2 : 1), &endp, hex ? 16 : 10);
                    if (endp && *endp == 0 && cp > 0 && cp < 0x110000)
                    {
                        if (cp > 0xFFFF && sizeof(wchar_t) == 2)
                        {
                            o += (wchar_t)(0xD800 + ((cp - 0x10000) >> 10));
                            o += (wchar_t)(0xDC00 + ((cp - 0x10000) & 0x3FF));
                        }
                        else
                            o += (wchar_t)cp;
                    }
                }
                else
                {
                    o += s[i];
                    continue;
                }
                i = e;
            }
            return o;
        }

        static std::wstring StripTags(const std::wstring &s)
        {
            std::wstring o;
            for (size_t i = 0; i < s.size();)
            {
                if (s.compare(i, 9, L"<![CDATA[") == 0)
                {
                    const size_t e = s.find(L"]]>", i + 9);
                    o += s.substr(i + 9, e == std::wstring::npos ? std::wstring::npos : e - i - 9);
                    i = e == std::wstring::npos ? s.size() : e + 3;
                }
                else if (s[i] == L'<')
                {
                    const size_t e = s.find(L'>', i);
                    i = e == std::wstring::npos ? s.size() : e + 1;
                }
                else
                    o += s[i++];
            }
            return o;
        }

        // The first <text> of the toast is its title, the following ones are the body lines. Attribution lines and
        // everything from <actions> on (buttons, inputs) are left out.
        static void ParseToast(const std::wstring &xml, std::wstring &title, std::wstring &body)
        {
            title.clear();
            body.clear();
            size_t end = xml.find(L"<actions");
            if (end == std::wstring::npos)
                end = xml.size();
            std::vector<std::wstring> texts;
            size_t p = 0;
            while ((p = xml.find(L"<text", p)) != std::wstring::npos && p < end)
            {
                const size_t q = p + 5;
                if (q >= xml.size())
                    break;
                const wchar_t c = xml[q];
                if (!(c == L'>' || c == L' ' || c == L'/' || c == L'\t' || c == L'\r' || c == L'\n'))
                {
                    p = q;
                    continue;
                }
                const size_t gt = xml.find(L'>', q);
                if (gt == std::wstring::npos)
                    break;
                if (xml[gt - 1] == L'/')
                {
                    p = gt + 1;
                    continue;
                }
                const size_t close = xml.find(L"</text>", gt + 1);
                if (close == std::wstring::npos)
                    break;
                const bool attribution = xml.substr(p, gt - p).find(L"attribution") != std::wstring::npos;
                const std::wstring val = XmlDecode(StripTags(xml.substr(gt + 1, close - gt - 1)));
                if (!attribution && !val.empty())
                    texts.push_back(val);
                p = close + 7;
            }
            if (texts.empty())
                return;
            title = texts[0];
            for (size_t i = 1; i < texts.size(); ++i)
                body += (i > 1 ? L"\n" : L"") + texts[i];
        }

        // ---- winsqlite3.dll ---------------------------------------------------------------------------------------
        struct Sqlite
        {
            HMODULE dll = nullptr;
            bool tried = false, ok = false;
            int (*open_v2)(const char *, void **, int, const char *) = nullptr;
            int (*close)(void *) = nullptr;
            int (*prepare_v2)(void *, const char *, int, void **, const char **) = nullptr;
            int (*step)(void *) = nullptr;
            int (*finalize)(void *) = nullptr;
            long long (*column_int64)(void *, int) = nullptr;
            const void *(*column_blob)(void *, int) = nullptr;
            int (*column_bytes)(void *, int) = nullptr;
            const unsigned char *(*column_text)(void *, int) = nullptr;

            template <class F>
            bool Bind(const char *name, F &fn)
            {
                fn = reinterpret_cast<F>(GetProcAddress(dll, name));
                return fn != nullptr;
            }
            bool Load()
            {
                if (tried)
                    return ok;
                tried = true;
                dll = LoadLibraryExW(L"winsqlite3.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
                if (!dll)
                    return false;
                ok = Bind("sqlite3_open_v2", open_v2) && Bind("sqlite3_close", close) && Bind("sqlite3_prepare_v2", prepare_v2) &&
                     Bind("sqlite3_step", step) && Bind("sqlite3_finalize", finalize) && Bind("sqlite3_column_int64", column_int64) &&
                     Bind("sqlite3_column_blob", column_blob) && Bind("sqlite3_column_bytes", column_bytes) &&
                     Bind("sqlite3_column_text", column_text);
                return ok;
            }
            void Release()
            {
                if (dll)
                    FreeLibrary(dll);
                *this = Sqlite();
            }
        };
        static Sqlite g_sql;
        void Release() { g_sql.Release(); }

        static std::wstring DbPath()
        {
            wchar_t b[MAX_PATH] = {};
            const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", b, MAX_PATH);
            if (!n || n >= MAX_PATH)
                return L"";
            return std::wstring(b) + L"\\Microsoft\\Windows\\Notifications\\wpndatabase.db";
        }

        // Cheap change detector for the database and its write-ahead log.
        unsigned long long Signature()
        {
            const std::wstring db = DbPath();
            unsigned long long sig = 0;
            int k = 1;
            for (const std::wstring &f : {db, db + L"-wal"})
            {
                WIN32_FILE_ATTRIBUTE_DATA d{};
                if (!f.empty() && GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &d))
                    sig += (((unsigned long long)d.ftLastWriteTime.dwHighDateTime << 32) | d.ftLastWriteTime.dwLowDateTime) * (unsigned)(2 * k + 1) +
                           (((unsigned long long)d.nFileSizeHigh << 32) | d.nFileSizeLow) * (unsigned)(7 * k);
                ++k;
            }
            return sig;
        }

        // Background read state (see "background reading" below). g_cancel is checked inside the long loops.
        static std::atomic<bool> g_cancel{false}, g_busy{false};

        using usr::OwnerOnly;
        using usr::UserSid; // shared with the calendar files (defined before namespace cal)

        // The database is in use by Windows, so it is read with every sharing mode allowed.
        static bool CopyShared(const std::wstring &src, const std::wstring &dst)
        {
            OwnerOnly acl;
            if (!acl.Get())
                return false;
            HANDLE in = CreateFileW(src.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                                    FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
            if (in == INVALID_HANDLE_VALUE)
                return false;
            LARGE_INTEGER size{};
            if (!GetFileSizeEx(in, &size) || size.QuadPart < 0 || size.QuadPart > 256LL * 1024 * 1024)
            {
                CloseHandle(in);
                return false;
            }
            HANDLE out = CreateFileW(dst.c_str(), GENERIC_WRITE, 0, acl.Get(), CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr);
            if (out == INVALID_HANDLE_VALUE)
            {
                CloseHandle(in);
                return false;
            }
            std::vector<char> buf(1 << 18);
            bool ok = true;
            LONGLONG copied = 0;
            for (;;)
            {
                if (g_cancel.load())
                {
                    ok = false;
                    break;
                }
                DWORD got = 0;
                if (!ReadFile(in, buf.data(), (DWORD)buf.size(), &got, nullptr))
                {
                    ok = false;
                    break;
                }
                if (got == 0)
                    break;
                DWORD put = 0;
                if (!WriteFile(out, buf.data(), got, &put, nullptr) || put != got)
                {
                    ok = false;
                    break;
                }
                copied += got;
            }
            if (copied != size.QuadPart)
                ok = false; // reject a source file that changed or was truncated during the copy
            CloseHandle(in);
            CloseHandle(out);
            return ok;
        }

        static std::wstring Utf8ToWide(const char *s, int n)
        {
            if (!s || n <= 0)
                return L"";
            const int w = MultiByteToWideChar(CP_UTF8, 0, s, n, nullptr, 0);
            if (w <= 0)
                return L"";
            std::wstring o((size_t)w, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, s, n, &o[0], w);
            return o;
        }

        static std::wstring DecodePayload(const void *p, int n)
        {
            if (!p || n <= 0)
                return L"";
            const unsigned char *b = (const unsigned char *)p;
            if (n >= 2 && ((b[0] == 0xFF && b[1] == 0xFE) || (b[0] != 0 && b[1] == 0)))
            { // UTF-16LE, with or without a byte-order mark
                const int skip = b[0] == 0xFF ? 2 : 0;
                std::wstring s((size_t)((n - skip) / 2), L'\0');
                if (!s.empty())
                    memcpy(&s[0], b + skip, s.size() * 2);
                return s;
            }
            const int off = (n >= 3 && b[0] == 0xEF && b[1] == 0xBB && b[2] == 0xBF) ? 3 : 0;
            return Utf8ToWide((const char *)b + off, n - off);
        }

        // The private copy lives in the mod's own storage folder (removed together with the mod), under a fixed name: only
        // one read runs at a time. Anything left from an interrupted read is deleted before the next one and at start-up.
        static std::wstring CopyBase()
        { // inside the owner-only data folder (cal::DataDir is named after the user's SID and carries the restricted ACL)
            const std::wstring d = cal::DataDir();
            return d.empty() ? L"" : d + L"\\wpndatabase.db";
        }
        static void DeleteCopy(const std::wstring &dst)
        {
            if (dst.empty())
                return;
            DeleteFileW(dst.c_str());
            DeleteFileW((dst + L"-wal").c_str());
            DeleteFileW((dst + L"-shm").c_str());
            DeleteFileW((dst + L"-journal").c_str());
        }
        void CleanupLeftovers()
        {
            DeleteCopy(CopyBase());
            // v1.2.0 and earlier kept this private snapshot in the shared mod-storage root.
            // Remove it on upgrade as well, including SQLite sidecars, so notification history
            // is not left behind in a folder shared by Windows users.
            const std::wstring sid = usr::UserSid();
            if (!sid.empty())
            {
                wchar_t dir[MAX_PATH] = {};
                if (Wh_GetModStoragePath(dir, ARRAYSIZE(dir)) && dir[0])
                    DeleteCopy(std::wstring(dir) + L"\\wpndatabase-" + sid + L".db");
            }
        }

        // Reads the toast notifications currently held by Windows, newest first. False: they could not be read.
        // Runs on the background reader thread, never on the UI thread (a large database takes a while to copy).
        static bool ReadAll(std::vector<Item> &out)
        {
            out.clear();
            if (!g_sql.Load())
                return false;
            const std::wstring src = DbPath();
            const std::wstring dst = CopyBase();
            if (src.empty() || dst.empty())
                return false;
            auto cleanup = [&]()
            { DeleteCopy(dst); };
            cleanup(); // a leftover of an interrupted read
            if (!CopyShared(src, dst))
            {
                cleanup();
                return false;
            }
            auto copySidecar = [&](const wchar_t *suffix)
            {
                const std::wstring sidecar = src + suffix;
                const DWORD attrs = GetFileAttributesW(sidecar.c_str());
                if (attrs == INVALID_FILE_ATTRIBUTES)
                {
                    const DWORD error = GetLastError();
                    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
                }
                return !(attrs & FILE_ATTRIBUTE_DIRECTORY) && CopyShared(sidecar, dst + suffix);
            };
            if (!copySidecar(L"-wal") || !copySidecar(L"-journal"))
            { // an existing WAL/journal is part of the database snapshot, not an optional decoration
                cleanup();
                return false;
            }
            const std::string path = [&]()
            {
                const int n = WideCharToMultiByte(CP_UTF8, 0, dst.c_str(), -1, nullptr, 0, nullptr, nullptr);
                std::string s((size_t)std::max(n, 1), '\0');
                WideCharToMultiByte(CP_UTF8, 0, dst.c_str(), -1, &s[0], n, nullptr, nullptr);
                return s;
            }();
            {
                OwnerOnly a;
                HANDLE h = CreateFileW(
                    (dst + L"-shm").c_str(), GENERIC_WRITE, 0, a.Get(),
                    CREATE_NEW, FILE_ATTRIBUTE_TEMPORARY, nullptr);
                if (h != INVALID_HANDLE_VALUE)
                    CloseHandle(h);
            }
            void *db = nullptr;
            bool ok = false;
            if (g_sql.open_v2(path.c_str(), &db, 2 /*SQLITE_OPEN_READWRITE: our private copy*/, nullptr) == 0 && db)
            {
                void *st = nullptr;
                const char *sql = "SELECT n.Id, n.ArrivalTime, n.ExpiryTime, h.PrimaryId, n.Payload FROM Notification n "
                                  "LEFT JOIN NotificationHandler h ON h.RecordId = n.HandlerId WHERE n.Type = 'toast' "
                                  "ORDER BY n.ArrivalTime DESC LIMIT 300";
                if (g_sql.prepare_v2(db, sql, -1, &st, nullptr) == 0 && st)
                {
                    const long long nowWall = td::WallMs();
                    size_t totalPayloadBytes = 0;
                    int stepResult = 0;
                    while (!g_cancel.load() && (stepResult = g_sql.step(st)) == 100 /*SQLITE_ROW*/)
                    {
                        Item it;
                        it.id = g_sql.column_int64(st, 0);
                        it.arrival = g_sql.column_int64(st, 1) / 10000 - 11644473600000LL; // FILETIME -> wall ms
                        const long long expiry = g_sql.column_int64(st, 2);
                        if (expiry > 0 && expiry / 10000 - 11644473600000LL < nowWall)
                            continue; // already expired
                        it.expiry = expiry > 0 ? expiry / 10000 - 11644473600000LL : 0;
                        const unsigned char *pid = g_sql.column_text(st, 3);
                        const int aumidBytes = g_sql.column_bytes(st, 3);
                        if (pid && aumidBytes > 0 && aumidBytes <= 4096)
                            it.aumid = Utf8ToWide((const char *)pid, aumidBytes);
                        const int payloadBytes = g_sql.column_bytes(st, 4);
                        constexpr int kMaxToastPayloadBytes = 1024 * 1024;
                        constexpr size_t kMaxTotalPayloadBytes = 16 * 1024 * 1024;
                        if (payloadBytes <= 0 || payloadBytes > kMaxToastPayloadBytes ||
                            totalPayloadBytes + (size_t)payloadBytes > kMaxTotalPayloadBytes)
                            continue; // notification payloads come from other apps; keep parsing memory bounded
                        totalPayloadBytes += (size_t)payloadBytes;
                        const std::wstring xml = DecodePayload(g_sql.column_blob(st, 4), payloadBytes);
                        ParseToast(xml, it.title, it.body);
                        if (it.title.size() > 1024)
                            it.title.resize(1024);
                        if (it.body.size() > 8192)
                            it.body.resize(8192);
                        if (it.title.empty() && it.body.empty())
                            continue;
                        out.push_back(std::move(it));
                    }
                    ok = stepResult == 101 /*SQLITE_DONE*/;
                    g_sql.finalize(st);
                }
                g_sql.close(db);
            }
            else if (db)
                g_sql.close(db);
            cleanup();
            return ok;
        }

        // ---- background reading -----------------------------------------------------------------------------------------
        // One short-lived reader thread at a time. The UI thread asks for a read (StartRead), keeps painting, and gets a
        // WM_NOTIF_READ when the result is ready (TakeResult). Shutdown() cancels and joins the thread (no timeout), so no
        // thread of the mod outlives it.
        static std::mutex g_resultMx;
        static ReadResult g_result;
        static HANDLE g_readThread = nullptr;
        struct ReadRequest
        {
            HWND wnd;
            unsigned long long sig;
        };
        static DWORD WINAPI ReadThreadProc(LPVOID p)
        {
            std::unique_ptr<ReadRequest> rq(static_cast<ReadRequest *>(p));
            std::vector<Item> v;
            const bool ok = ReadAll(v);
            if (!g_cancel.load())
            {
                {
                    std::lock_guard<std::mutex> lk(g_resultMx);
                    g_result.ok = ok;
                    g_result.sig = rq->sig;
                    g_result.items = std::move(v);
                    g_result.ready = true;
                }
                PostMessageW(rq->wnd, WM_NOTIF_READ, 0, 0);
            }
            g_busy.store(false);
            return 0;
        }
        bool Busy() { return g_busy.load(); }
        // False when a read is already running (the caller asks again when that one is done) or no thread could be made.
        bool StartRead(HWND wnd, unsigned long long sig)
        {
            if (!wnd || g_busy.load())
                return false;
            if (g_readThread)
            { // the previous reader has finished (g_busy is cleared as its last act): collect it
                WaitForSingleObject(g_readThread, INFINITE);
                CloseHandle(g_readThread);
                g_readThread = nullptr;
            }
            g_cancel.store(false);
            g_busy.store(true);
            ReadRequest *rq = new ReadRequest{wnd, sig};
            g_readThread = CreateThread(nullptr, 0, ReadThreadProc, rq, 0, nullptr);
            if (!g_readThread)
            {
                delete rq;
                g_busy.store(false);
                return false;
            }
            return true;
        }
        bool TakeResult(ReadResult &out)
        {
            std::lock_guard<std::mutex> lk(g_resultMx);
            if (!g_result.ready)
                return false;
            out = std::move(g_result);
            g_result = ReadResult();
            return true;
        }
        void Shutdown()
        {
            g_cancel.store(true);
            if (g_readThread)
            {
                WaitForSingleObject(g_readThread, INFINITE);
                CloseHandle(g_readThread);
                g_readThread = nullptr;
            }
            g_busy.store(false);
        }

        // ---- notifications dismissed in TrayNest ("id@seconds" keys) ----------------------------------------------------
        static std::vector<std::wstring> g_hidden;
        static std::wstring KeyOf(const Item &it) { return std::to_wstring(it.id) + L"@" + std::to_wstring(it.arrival / 1000); }
        bool IsHidden(const Item &it) { return std::find(g_hidden.begin(), g_hidden.end(), KeyOf(it)) != g_hidden.end(); }
        void SaveHidden()
        {
            std::wstring s;
            for (const std::wstring &k : g_hidden)
                s += (s.empty() ? L"" : L",") + k;
            Wh_SetStringValue(L"nfHidden", s.c_str());
        }
        void LoadHidden()
        {
            g_hidden.clear();
            std::vector<wchar_t> buf(20000);
            const size_t n = Wh_GetStringValue(L"nfHidden", buf.data(), buf.size());
            if (n > 0 && n < buf.size())
                for (const std::wstring &k : td::Split(std::wstring(buf.data(), n), L','))
                    if (!k.empty() && g_hidden.size() < 600)
                        g_hidden.push_back(k);
        }
        // Adds the key without saving (true: the list changed). Dismissing many at once saves once at the end.
        bool HideNoSave(const Item &it)
        {
            if (IsHidden(it))
                return false;
            if (g_hidden.size() >= 600)
                g_hidden.erase(g_hidden.begin());
            g_hidden.push_back(KeyOf(it));
            return true;
        }
        void Hide(const Item &it)
        {
            if (HideNoSave(it))
                SaveHidden();
        }
        // Forget hidden keys whose notification no longer exists, so the list cannot grow without bound.
        void Prune(const std::vector<Item> &now)
        {
            const size_t before = g_hidden.size();
            g_hidden.erase(std::remove_if(g_hidden.begin(), g_hidden.end(), [&](const std::wstring &k)
                                          {
                for (const Item &it : now)
                    if (KeyOf(it) == k)
                        return false;
                return true; }),
                           g_hidden.end());
            if (g_hidden.size() != before)
                SaveHidden();
        }

        std::wstring FallbackName(const std::wstring &id)
        {
            std::wstring s = id.substr(0, id.find(L'!'));
            const size_t slash = s.find_last_of(L"\\/");
            if (slash != std::wstring::npos)
                s = s.substr(slash + 1);
            if (s.size() > 4 && _wcsicmp(s.c_str() + s.size() - 4, L".exe") == 0)
                s.resize(s.size() - 4);
            const size_t us = s.find(L'_');
            if (us != std::wstring::npos && s.find(L'.') != std::wstring::npos)
                s.resize(us); // package family name
            const size_t dot = s.find_last_of(L'.');
            if (dot != std::wstring::npos && dot + 1 < s.size())
                s = s.substr(dot + 1);
            return s.empty() ? std::wstring(i18n::Tr(L"Notification")) : s;
        }
        // The shell name of the app a notification belongs to. Packaged apps ("Vendor.App_xyz!App") and desktop apps
        // ("{6D809377-...}\\App\\app.exe") are both AppsFolder parsing names and need the shell:AppsFolder\\ prefix; only a
        // real file path, a URL or an explicit shell: name is passed on as it is.
        std::wstring ParsingName(const std::wstring &id)
        {
            const bool drivePath = id.size() >= 3 && iswalpha(id[0]) && id[1] == L':' && (id[2] == L'\\' || id[2] == L'/');
            if (drivePath || id.compare(0, 2, L"\\\\") == 0 || _wcsnicmp(id.c_str(), L"shell:", 6) == 0 || id.find(L"://") != std::wstring::npos)
                return id;
            return L"shell:AppsFolder\\" + id;
        }
        // Opens the app a notification belongs to (the same thing the Start menu does). False: the launch failed.
        bool LaunchApp(const std::wstring &id)
        {
            if (id.empty())
                return true; // nothing to open
            const std::wstring target = ParsingName(id);
            return (INT_PTR)ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL) > 32;
        }
    } // namespace wpn

    // ---- Do not disturb ----
    namespace dnd
    {
        struct IQuietHoursSettings : public IUnknown
        {
            // IQuietHoursSettings (undocumented). The slots up to get_ActiveProfile must all be declared so its vtable slot is right;
            // only the ones named below are ever called.
            virtual HRESULT STDMETHODCALLTYPE get_UserSelectedProfile(LPWSTR *profileId) = 0;
            virtual HRESULT STDMETHODCALLTYPE put_UserSelectedProfile(LPWSTR profileId) = 0;
            virtual HRESULT STDMETHODCALLTYPE GetProfile(LPWSTR profileId, void **profile) = 0;
            virtual HRESULT STDMETHODCALLTYPE GetAllProfileData(UINT32 *count, void *data) = 0;
            virtual HRESULT STDMETHODCALLTYPE GetDisplayNameForProfile(LPWSTR profileId, LPWSTR *name) = 0;
            virtual HRESULT STDMETHODCALLTYPE get_QuietMomentsManager(void **manager) = 0;
            virtual HRESULT STDMETHODCALLTYPE get_OffProfileId(LPWSTR *profileId) = 0;
            virtual HRESULT STDMETHODCALLTYPE get_ActiveQuietMomentProfile(LPWSTR *profileId) = 0;
            virtual HRESULT STDMETHODCALLTYPE put_ActiveQuietMomentProfile(LPWSTR profileId) = 0;
            virtual HRESULT STDMETHODCALLTYPE get_ActiveProfile(LPWSTR *profileId) = 0; // the profile Windows is really applying right now
        };
        static const GUID kClsid = {0xF53321FA, 0x34F8, 0x4B7F, {0xB9, 0xA3, 0x36, 0x18, 0x77, 0xCB, 0x94, 0xCF}};
        static const GUID kIid = {0x6BFF4732, 0x81EC, 0x4FFB, {0xAE, 0x67, 0xB6, 0xC1, 0xBC, 0x29, 0x63, 0x1F}};
        static const wchar_t kOff[] = L"Microsoft.QuietHoursProfile.Unrestricted";
        static const wchar_t kOn[] = L"Microsoft.QuietHoursProfile.PriorityOnly";
        static IQuietHoursSettings *Open()
        {
            IQuietHoursSettings *q = nullptr;
            if (FAILED(CoCreateInstance(kClsid, nullptr, CLSCTX_LOCAL_SERVER, kIid, (void **)&q)))
                return nullptr;
            return q;
        }
        // On Windows 11 the profile the user selected stays "Unrestricted" while Do not disturb is applied by a focus session or an
        // automatic rule, so it alone cannot say whether notifications are really being held back. The profile Windows is applying
        // (get_ActiveProfile) is the effective state; the most restrictive of the two is reported.
        bool Get(bool &on)
        {
            IQuietHoursSettings *q = Open();
            if (!q)
                return false;
            LPWSTR sel = nullptr, act = nullptr;
            const bool okSel = SUCCEEDED(q->get_UserSelectedProfile(&sel)) && sel;
            const bool okAct = SUCCEEDED(q->get_ActiveProfile(&act)) && act;
            if (okSel || okAct)
                on = (okSel && wcscmp(sel, kOff) != 0) || (okAct && wcscmp(act, kOff) != 0);
            if (sel)
                CoTaskMemFree(sel);
            if (act)
                CoTaskMemFree(act);
            q->Release();
            return okSel || okAct;
        }
        bool Set(bool on)
        {
            IQuietHoursSettings *q = Open();
            if (!q)
                return false;
            std::wstring profile = on ? kOn : kOff;
            const bool ok = SUCCEEDED(q->put_UserSelectedProfile(profile.data()));
            q->Release();
            return ok;
        }
    } // namespace dnd
} // namespace ui