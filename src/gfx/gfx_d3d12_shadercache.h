/* gfx_d3d12.c's compiled shaders kept on disk: where (shader_cache_init), read back (shader_cache_read) and written
 * (shader_cache_write), for compile(), and the build that skips reading them (g_compile_fresh_tid, Recompile shaders). An
 * include unit of gfx_d3d12.c, moved out for its length as gfx_d3d12_copies.h was: it uses that file's statics and is no
 * file of its own. */
#pragma once

/* Compiled shaders kept on disk (FFXI_CACHE_DIR, or %LOCALAPPDATA%/FFXI, in shaders/): D3DCompile takes most of a second
 * for the scene effects' or a big pipeline's, and every launch made them again - the effects came on seconds into the
 * first zone, and a pipeline new to the session left its draws out for a frame or two. Each by a hash of its source,
 * entry point, target and flags; written to a file of its own, then renamed, so a reader never sees half of one. */
static char g_shader_dir[900];

static void shader_cache_init(void)
{
    const char* dir = getenv("FFXI_CACHE_DIR");
    char base[800];
    if (dir && *dir)
        snprintf(base, sizeof base, "%s", dir);
    else if (getenv("LOCALAPPDATA"))
        snprintf(base, sizeof base, "%s\\FFXI", getenv("LOCALAPPDATA"));
    else
        return;
    CreateDirectoryA(base, NULL);
    snprintf(g_shader_dir, sizeof g_shader_dir, "%s\\shaders", base);
    CreateDirectoryA(g_shader_dir, NULL);
}

static ID3DBlob* shader_cache_read(const char* path)
{
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return NULL;
    ID3DBlob* b = NULL;
    DWORD size = GetFileSize(f, NULL), got = 0;
    if (size >= 32 && size < (16u << 20) && SUCCEEDED(D3DCreateBlob(size, &b)))
    {
        uint8_t* p = (uint8_t*)ID3D10Blob_GetBufferPointer(b);
        uint32_t total = 0;
        if (!ReadFile(f, p, size, &got, NULL) || got != size || memcmp(p, "DXBC", 4) || (memcpy(&total, p + 24, 4), total != size))
        {
            ID3D10Blob_Release(b);
            b = NULL;
        }
    }
    CloseHandle(f);
    return b;
}

/* the thread of a scene effects' build that Recompile shaders asked for (fx_build, from g_fx_fresh), 0 none: its shaders
 * are compiled by D3DCompile and not read back from the cache (they're written to it again), else the rebuild had nothing
 * to do but load the same files - the effects off for a frame and nothing compiled */
static volatile DWORD g_compile_fresh_tid;

static void shader_cache_write(const char* path, ID3DBlob* code)
{
    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s.%lu.tmp", path, (unsigned long)GetCurrentThreadId());
    HANDLE f = CreateFileA(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE)
        return;
    DWORD put = 0, size = (DWORD)ID3D10Blob_GetBufferSize(code);
    int ok = WriteFile(f, ID3D10Blob_GetBufferPointer(code), size, &put, NULL) && put == size;
    CloseHandle(f);
    if (!ok || !MoveFileExA(tmp, path, MOVEFILE_REPLACE_EXISTING))
        DeleteFileA(tmp);
}
