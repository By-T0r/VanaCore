// AUTO START, beside START when Retail is picked: every profile with Auto Start on (its switch on the Profiles tab; the App's
// vanacore.ini lists their settings files in [app.autostart] as <n>=<file>) started, each as START starts one: VanaCore.exe
// --retail --ini <its file>, a PlayOnline of its own, which logs in to the profile's PlayOnline slot by itself ([client]
// retail.slot, src\core\pollogin.cpp). They're started one after another, the next kGap after the one before has its
// PlayOnline up (its pol.exe running, or its VanaCore.exe ended, or kMostWait gone by), so each one's administrator prompt
// comes up on its own and the PlayOnlines boot apart; each logs in by itself meanwhile. The App shuts after the last, or
// stays on its Errors tab when one didn't start.
#include "home.h"

#include <tlhelp32.h>

#include <algorithm>
#include <cwchar>

namespace vcapp {

namespace {

constexpr ULONGLONG kGap = 2000;        // ms from one's PlayOnline coming up to the next being started
constexpr ULONGLONG kMostWait = 180000; // ms one's pol.exe is waited for at most (an administrator prompt left unanswered)

bool exists(const std::wstring& path)
{
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

bool same(const std::wstring& a, const std::wstring& b)
{
    return _wcsicmp(a.c_str(), b.c_str()) == 0;
}

// The pol.exe running now (elevated ones too: only their names are read)
std::vector<unsigned long> pol_ids()
{
    std::vector<unsigned long> out;
    const HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return out;
    PROCESSENTRY32W entry{sizeof entry};
    for (BOOL more = Process32FirstW(snap, &entry); more; more = Process32NextW(snap, &entry))
        if (_wcsicmp(entry.szExeFile, L"pol.exe") == 0)
            out.push_back(entry.th32ProcessID);
    CloseHandle(snap);
    return out;
}

} // namespace

std::vector<int> Home::auto_list() const
{
    std::vector<int> out;
    const Server& retail = servers_.front();
    for (int i = 0; i < static_cast<int>(retail.accounts.size()); ++i)
        if (retail.accounts[i].autostart)
            out.push_back(i);
    return out;
}

// What AUTO START needs, as START does: Retail picked, VanaCore beside the App, PlayOnline found
bool Home::can_auto_start() const
{
    return current().retail() && !game_.empty() && !install_.pol.empty();
}

// The run begun with the profiles that have Auto Start on now, the first started at once
bool Home::start_auto()
{
    const Server& retail = servers_.front();
    auto_ = AutoRun{};
    for (const int i : auto_list())
        auto_.queue.push_back({retail.accounts[i].user, retail.accounts[i].file});
    auto_.running = !auto_.queue.empty();
    if (!auto_.running)
        return true;
    error_.clear();
    menu_ = false;
    SetTimer(window_, kAutoTimer, kAutoTick, nullptr);
    return auto_step();
}

// The one started last: its PlayOnline still waited for (true), or up, or never coming (what went wrong in auto_.failed)
bool Home::auto_waiting(ULONGLONG now)
{
    for (const unsigned long id : pol_ids()) // its pol.exe: one that wasn't running before it was started
        if (std::find(auto_.before.begin(), auto_.before.end(), id) == auto_.before.end())
            return false;
    const AutoRun::Item& item = auto_.queue[auto_.next - 1];
    const bool ended = auto_.process == nullptr || WaitForSingleObject(auto_.process, 0) == WAIT_OBJECT_0;
    DWORD code = 0;
    if (ended && auto_.process != nullptr && GetExitCodeProcess(auto_.process, &code) && code != 0)
        auto_.failed += item.user + L": VanaCore.exe stopped before PlayOnline started (exit code " + std::to_wstring(code) +
                        L"; logs\\vanacore.log says why).\n";
    else if (!ended && now - auto_.since >= kMostWait)
        auto_.failed += item.user + L": PlayOnline hadn't started after 3 minutes (VanaCore's window says why).\n";
    else if (!ended)
        return true;
    return false;
}

// The run's next move (kAutoTimer): the one started last waited for till its PlayOnline is up, kGap after, the next one
// started; after the last, the App shut, or its Errors tab with what didn't start. False: the App's shut.
bool Home::auto_step()
{
    if (!auto_.running)
        return true;
    const ULONGLONG now = GetTickCount64();
    if (auto_.waiting) {
        if (auto_waiting(now))
            return true;
        if (auto_.process != nullptr)
            CloseHandle(auto_.process);
        auto_.process = nullptr;
        auto_.waiting = false;
        auto_.since = now;
    }
    if (auto_.next >= auto_.queue.size()) { // the last one's up
        KillTimer(window_, kAutoTimer);
        auto_.running = false;
        if (auto_.failed.empty()) {
            DestroyWindow(window_);
            return false;
        }
        view_ = kServerView;
        tab_ = kErrors;
        return true;
    }
    if (auto_.next > 0 && now - auto_.since < kGap)
        return true;
    const AutoRun::Item& item = auto_.queue[auto_.next++];
    const bool own = !same(item.file, L"vanacore.ini"); // (vanacore.ini needs no --ini, and may be missing: VanaCore's defaults)
    if (own && !exists(dir_ + L"\\" + item.file)) {
        auto_.failed += item.user + L": its settings file, " + item.file + L", isn't in VanaCore's folder any more.\n";
        auto_.since = now - kGap; // (nothing started: the next one at once)
        return true;
    }
    write_launch(dir_ + L"\\" + item.file, item.user);
    std::wstring args = L"--retail";
    if (own)
        args += L" --ini \"" + item.file + L"\"";
    auto_.before = pol_ids();
    auto_.since = now;
    if (!launch(args, &auto_.process)) {
        auto_.failed += item.user + L": " + error_ + L"\n";
        error_.clear();
        auto_.process = nullptr;
        auto_.since = now - kGap;
        return true;
    }
    auto_.waiting = true;
    return true;
}

// The glass bar while a run's going: the profile being started and how far along, a bar sliding along under it
bool Home::draw_auto(float x, float w, float mid)
{
    if (!auto_.running)
        return false;
    const std::size_t count = auto_.queue.size();
    // (waiting for one: it; between two: the next)
    const std::size_t at = std::min(auto_.waiting || auto_.next >= count ? auto_.next - 1 : auto_.next, count - 1);
    const std::wstring line = L"Starting " + auto_.queue[at].user + L"  \x00B7  " + std::to_wstring(at + 1) + L" of " +
                              std::to_wstring(count) + L"\x2026";
    constexpr float bw = 300;
    const float cx = x + w / 2;
    canvas_.text_centred(canvas_.fit(line, ui::Font::Body, w - 40, false), ui::Font::Body, cx, mid - 10, ui::rgb(ui::pal::white));
    canvas_.marquee(cx - bw / 2, mid + 10, bw);
    SetTimer(window_, kMarqueeTimer, kMarqueeFrame, nullptr); // (drawn again then: home.cpp's WM_TIMER)
    return true;
}

} // namespace vcapp
