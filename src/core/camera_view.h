// [camera] view.fresh (camera.cpp): each frame drawn with the camera as it is that frame. The game builds its view once a frame,
// after the frame is shown: FUN_100153B0, the last call of the frame's function (FUN_100118A0, after its drawing and Present), does
// m = camera->view(); gfx->SetTransform(VIEW, m); keep(*m), the keep into the scene's +94h, where the next frame's drawing takes
// its view from. So every frame was drawn with the camera of the frame before: the character, moved this frame, against a view
// that hadn't followed it yet. At an even pace that's a steady frame behind (a frame's lag on turning the camera); above 60 FPS,
// where frames differ in length, the character and its name jumped against the world on the long ones. With it on, the camera's
// update for your character (third person, FUN_1001EC70, at both its calls; first person, FUN_10020F20) goes through
// view_follow() / view_first(), which build the view again once the update has moved the camera, as the game's build does (its
// view() takes the camera's new eye as the one it was built from, so the build at the frame's end finds it unmoved and skips, unless
// something has moved it since). From xi-on-anything's 3340fb5 (host/frame.c's frame_view, the patterns of its
// tools/version/frame_sites.py). camera.cpp includes this inside its anonymous namespace, after camera_stick.h; it is no file of
// its own.
#pragma once

// The camera's update for an actor: push esi; call camera (no arguments); mov ecx,eax; call update (thiscall, the actor on the
// stack, ret 4). The function with first and third person's (FUN_100A5C10) has both end so: then mov ecx,esi; call; pop esi;
// add esp,18h; ret. Third person's other (FUN_100A6xxx) has a call straight after it.
constexpr char kViewUpdates[] = "56 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8B CE E8 ?? ?? ?? ?? 5E 83 C4 18 C3";
constexpr char kViewUpdateNext[] = "56 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? E8";
constexpr std::ptrdiff_t kViewCamera = 1, kViewUpdate = 8; // the calls, from the pattern's start
constexpr std::uintptr_t kViewFirstBefore = 0x100; // first person's comes before third person's, within this
// The camera's update itself (YmCameraManager::Follow): sub esp,1E0h; mov al,[...]; push esi; push edi; mov edi,ecx; ...
constexpr char kViewFollow[] = "81 EC E0 01 00 00 A0 ?? ?? ?? ?? 56 57 8B F9 84 C0 89 7C 24 10";
// The view's build: call view; mov ecx,[gfx]; mov esi,eax; push esi; push 2; call SetTransform; sub esp,40h; mov ecx,10h;
// mov edi,esp; rep movsd; call keep; add esp,40h
constexpr char kViewBuild[] = "E8 ?? ?? ?? ?? 8B 0D ?? ?? ?? ?? 8B F0 56 6A 02 E8 ?? ?? ?? ?? 83 EC 40 B9 10 00 00 00 8B FC F3 A5 E8 "
                              "?? ?? ?? ?? 83 C4 40";
constexpr std::ptrdiff_t kViewBuildGfx = 7, kViewBuildSet = 0x10, kViewBuildKeep = 0x21;
constexpr unsigned kViewMostMatches = 16; // the unpacked image keeps a copy of the code: its matches call the copy, and are passed
constexpr std::uint32_t kViewTransform = 2; // D3DTS_VIEW

struct ViewMatrix {
    float m[16];
};
using ViewUpdateFn = void(__thiscall*)(void* camera, std::uint32_t actor);
using ViewGetFn = const float*(__thiscall*)(void* camera);
using ViewSetFn = int(__thiscall*)(void* gfx, std::uint32_t transform, const float* m);
using ViewKeepFn = void(__cdecl*)(ViewMatrix m);

enum ViewSite { kViewThird, kViewThirdNext, kViewFirst, kViewSites };
std::uintptr_t g_view_site[kViewSites] = {}; // the calls of the camera's update (0: not found)
ViewUpdateFn g_view_update[kViewSites] = {}; // the game's update each calls
ViewGetFn g_view_get = nullptr;
ViewSetFn g_view_set = nullptr;
ViewKeepFn g_view_keep = nullptr;
void* const* g_view_gfx = nullptr; // the game's graphics object
bool g_view_searched = false;
bool g_view_failed = false;  // not found, or a call couldn't be changed: not tried again
bool g_view_patched = false; // the calls go through view_follow() / view_first()

std::wstring read(const wchar_t* key, const wchar_t* fallback);

// As the game's build at the frame's end does it, for the camera the update has just moved
void view_build(void* camera)
{
    void* const gfx = *g_view_gfx;
    if (camera == nullptr || gfx == nullptr)
        return;
    const float* const m = g_view_get(camera);
    if (m == nullptr)
        return;
    g_view_set(gfx, kViewTransform, m);
    ViewMatrix copy;
    std::memcpy(copy.m, m, sizeof copy.m);
    g_view_keep(copy);
}

// thiscall's camera in ecx and the actor on the stack, ret 4: fastcall's first in ecx, the second (edx) unused, the third on the
// stack, popped by the callee
void __fastcall view_follow(void* camera, void*, std::uint32_t actor)
{
    g_view_update[kViewThird](camera, actor);
    view_build(camera);
}

void __fastcall view_first(void* camera, void*, std::uint32_t actor)
{
    g_view_update[kViewFirst](camera, actor);
    view_build(camera);
}

// The sites: third person's two calls of the camera's update, first person's in the same function before its third person's, and
// the view's build (what it calls, and the graphics object)
void find_view()
{
    g_view_searched = true;
    const HMODULE module = GetModuleHandleW(L"FFXiMain.dll");
    const std::uintptr_t follow = module != nullptr ? scan::find(module, kViewFollow) : 0;
    const std::uintptr_t build = module != nullptr ? scan::find(module, kViewBuild) : 0;
    if (follow == 0 || build == 0) {
        log::write(L"Camera: the game's camera update or its view's build wasn't found; [camera] view.fresh does nothing");
        return;
    }
    const auto base = reinterpret_cast<std::uintptr_t>(module);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(module)->e_lfanew);
    const std::size_t size = nt->OptionalHeader.SizeOfImage;
    std::uintptr_t found[kViewSites] = {};
    std::uintptr_t updates[kViewMostMatches] = {};
    for (unsigned i = 0; i < kViewMostMatches; ++i) {
        updates[i] = scan::find(base, size, kViewUpdates, i);
        if (updates[i] == 0)
            break;
        if (found[kViewThird] == 0 && call_target(updates[i] + kViewUpdate) == follow)
            found[kViewThird] = updates[i];
    }
    for (unsigned i = 0; i < kViewMostMatches && found[kViewThird] != 0; ++i) {
        const std::uintptr_t at = updates[i];
        if (at != 0 && at < found[kViewThird] && found[kViewThird] - at < kViewFirstBefore &&
            call_target(at + kViewCamera) == call_target(found[kViewThird] + kViewCamera) && call_target(at + kViewUpdate) != follow)
            found[kViewFirst] = at;
    }
    for (unsigned i = 0; i < kViewMostMatches && found[kViewThirdNext] == 0; ++i) {
        const std::uintptr_t at = scan::find(base, size, kViewUpdateNext, i);
        if (at == 0)
            break;
        if (call_target(at + kViewUpdate) == follow)
            found[kViewThirdNext] = at;
    }
    if (found[kViewThird] == 0 || found[kViewThirdNext] == 0 || found[kViewFirst] == 0) {
        log::write(L"Camera: the calls of the game's camera update weren't all found (third person %ls, %ls; first person %ls); "
                   L"[camera] view.fresh does nothing",
                   found[kViewThird] != 0 ? L"found" : L"not found", found[kViewThirdNext] != 0 ? L"found" : L"not found",
                   found[kViewFirst] != 0 ? L"found" : L"not found");
        return;
    }
    for (int i = 0; i < kViewSites; ++i) {
        g_view_site[i] = found[i] + kViewUpdate;
        g_view_update[i] = reinterpret_cast<ViewUpdateFn>(call_target(g_view_site[i]));
    }
    g_view_get = reinterpret_cast<ViewGetFn>(call_target(build));
    g_view_set = reinterpret_cast<ViewSetFn>(call_target(build + kViewBuildSet));
    g_view_keep = reinterpret_cast<ViewKeepFn>(call_target(build + kViewBuildKeep));
    g_view_gfx = reinterpret_cast<void* const*>(static_cast<std::uintptr_t>(scan::operand(build, kViewBuildGfx)));
}

// The three calls to ours, or back to the game's update; a call that isn't what it should be (something else has changed it) is
// left alone, and the rest with it
bool patch_view(bool on)
{
    std::uintptr_t ours[kViewSites] = {};
    ours[kViewThird] = ours[kViewThirdNext] = reinterpret_cast<std::uintptr_t>(&view_follow);
    ours[kViewFirst] = reinterpret_cast<std::uintptr_t>(&view_first);
    for (int i = 0; i < kViewSites; ++i) {
        const auto game = reinterpret_cast<std::uintptr_t>(g_view_update[i]);
        if (call_target(g_view_site[i]) != (on ? game : ours[i]))
            return false;
    }
    for (int i = 0; i < kViewSites; ++i) {
        std::uint8_t call[5];
        branch(call, 0xE8, g_view_site[i], on ? ours[i] : reinterpret_cast<std::uintptr_t>(g_view_update[i]));
        if (!write_code(g_view_site[i], call, sizeof call))
            return false;
    }
    return true;
}

// read_settings' view.fresh, said in the log when it changes (and at the start when it's off)
bool view_fresh_setting(bool first)
{
    const std::wstring text = read(L"view.fresh", L"1");
    const bool on = !(_wcsicmp(text.c_str(), L"0") == 0 || _wcsicmp(text.c_str(), L"off") == 0);
    if (!first && on != g_settings.view_fresh)
        log::write(on ? L"Camera: each frame is drawn with the camera as it is that frame ([camera] view.fresh=1)"
                      : L"Camera: each frame is drawn with the camera of the frame before, as the game has it ([camera] view.fresh=0)");
    else if (first && !on)
        log::write(L"Camera: each frame is drawn with the camera of the frame before, as the game has it ([camera] view.fresh=0)");
    return on;
}

// on_frame's: the calls patched in or out as view.fresh is
void view_frame()
{
    const bool on = g_settings.view_fresh;
    if (on == g_view_patched || g_view_failed)
        return;
    if (!g_view_searched)
        find_view();
    if (g_view_site[kViewThird] == 0) {
        g_view_failed = true;
        return;
    }
    const std::uintptr_t game = reinterpret_cast<std::uintptr_t>(GetModuleHandleW(L"FFXiMain.dll"));
    if (!patch_view(on)) {
        log::write(L"Camera: couldn't change the calls of the game's camera update at FFXiMain.dll+0x%X, +0x%X and +0x%X (something "
                   L"else may have changed them); [camera] view.fresh does nothing",
                   static_cast<unsigned>(g_view_site[kViewThird] - game), static_cast<unsigned>(g_view_site[kViewThirdNext] - game),
                   static_cast<unsigned>(g_view_site[kViewFirst] - game));
        g_view_failed = true;
        return;
    }
    g_view_patched = on;
    if (on)
        log::write(L"Camera: the view is built once the camera's moved, so each frame is drawn with its own camera ([camera] "
                   L"view.fresh), through the calls at FFXiMain.dll+0x%X, +0x%X and +0x%X",
                   static_cast<unsigned>(g_view_site[kViewThird] - game), static_cast<unsigned>(g_view_site[kViewThirdNext] - game),
                   static_cast<unsigned>(g_view_site[kViewFirst] - game));
}
