#include <Windows.h>
#include <dsound.h>
#include <iostream>

#include "include/MinHook.h"

uintptr_t dllBase = 0;

bool bgmPlayed = true;
LPDIRECTSOUNDBUFFER8 bgmBuffer = NULL;
WAVEFORMATEX bgmFormat = {};
DSBCAPS bgmCaps = {};

double positionSeconds(DWORD offset) {
    return static_cast<double>(offset) / ((bgmFormat.nSamplesPerSec) * ((bgmFormat.nChannels * bgmFormat.wBitsPerSample) / 8));
}

typedef HRESULT(WINAPI* pPlay)(LPDIRECTSOUNDBUFFER8 a1, DWORD dwReserved1, DWORD dwPriority, DWORD dwFlags);
pPlay orig_Play;    
unsigned int playIterator = 0;
HRESULT WINAPI hook_Play(LPDIRECTSOUNDBUFFER8 a1, DWORD dwReserved1, DWORD dwPriority, DWORD dwFlags) {
    // std::cout << "SKIBISYNC: play is called " << playIterator << std::endl;

    if (!bgmPlayed) {
        bgmCaps.dwSize = sizeof(bgmCaps);
        a1->GetFormat(&bgmFormat, sizeof(bgmFormat), NULL);
        a1->GetCaps(&bgmCaps);
        if (positionSeconds(bgmCaps.dwBufferBytes) >= 30) {
            std::cout << "SKIBISYNC: this is the BGM! " << positionSeconds(bgmCaps.dwBufferBytes) << std::endl;
            bgmBuffer = a1;
            bgmPlayed = true;
        }
    }

    playIterator++;
    return orig_Play(a1, dwReserved1, dwPriority, dwFlags);
}

DWORD seekPosition(double seconds) {
    DWORD pos = (seconds * bgmFormat.nSamplesPerSec * (bgmFormat.nChannels * bgmFormat.wBitsPerSample / 8));
    if (pos >= bgmCaps.dwBufferBytes) {
        std::cout << "SKIBISYNC: OUT OF BOUNDS AUDIO ERROR: " << pos << " " << bgmCaps.dwBufferBytes << std::endl;
        return 0;
    }
    return pos;
}

bool lastBgm = false;
int pollIterator = 0;
int songStartTime = 0;

typedef int(*psub_41E4B0)(int a1);
psub_41E4B0 orig_sub_41E4B0;
int hook_sub_41E4B0(int a1) {
    if (lastBgm != bgmPlayed) {
        songStartTime = pollIterator;
        std::cout << "SKIBISYNC: START SONG NOW!\n";
    }

    if (bgmBuffer != NULL && pollIterator % 60 == 0) {
        float delta = (double)(pollIterator - songStartTime) * 16.680567;
        std::cout << "SKIBISYNC: SYNCING AUDIO TO " << delta << " MS\n";
        bgmBuffer->SetCurrentPosition(seekPosition(delta / 1000.0));
    }

    lastBgm = bgmPlayed;
    pollIterator++;
    return orig_sub_41E4B0(a1);
}


typedef HRESULT(WINAPI* pCreateSoundBuffer)(void* a1, LPCDSBUFFERDESC pcDSBufferDesc, LPDIRECTSOUNDBUFFER* ppDSBuffer, LPUNKNOWN pUnkOuter);
pCreateSoundBuffer orig_CreateSoundBuffer;
HRESULT WINAPI hook_CreateSoundBuffer(void* a1, LPCDSBUFFERDESC pcDSBufferDesc, LPDIRECTSOUNDBUFFER* ppDSBuffer, LPUNKNOWN pUnkOuter) {
    auto retVal = orig_CreateSoundBuffer(a1, pcDSBufferDesc, ppDSBuffer, pUnkOuter);
    void** bufferVtable = *(void***)*ppDSBuffer;
    MH_CreateHook(bufferVtable[12], hook_Play, (void**)&orig_Play); MH_EnableHook(MH_ALL_HOOKS);
    return retVal;
}

typedef HRESULT(WINAPI* pDirectSoundCreate8)(LPCGUID lpcGuidDevice, LPDIRECTSOUND8* ppDS8, LPUNKNOWN pUnkOuter);
pDirectSoundCreate8 orig_DirectSoundCreate8;
HRESULT WINAPI hook_DirectSoundCreate8(LPCGUID lpcGuidDevice, LPDIRECTSOUND8* ppDS8, LPUNKNOWN pUnkOuter) {
    auto retVal = orig_DirectSoundCreate8(lpcGuidDevice, ppDS8, pUnkOuter);
    void** vftable = *(void***)*ppDS8;
    MH_CreateHook(vftable[3], hook_CreateSoundBuffer, (void**)&orig_CreateSoundBuffer); MH_EnableHook(MH_ALL_HOOKS);
    std::cout << "SKIBISYNC: HOOKED SOUNDBUFFER\n";
    return retVal;
}

typedef char* (__cdecl* pgetChartSoundFilePath)(int a1, int a2, int a3);
pgetChartSoundFilePath orig_getChartSoundFilePath;
char* __cdecl hook_getChartSoundFilePath(int a1, int a2, int a3) {
    auto retVal = orig_getChartSoundFilePath(a1, a2, a3);
    std::cout << "SKIBISYNC: CHART FILE FOUND AT " << retVal << std::endl;
    bgmPlayed = false;
    bgmBuffer = NULL;
    bgmFormat = {};
    bgmCaps = {};

    lastBgm = false;
    pollIterator = 0;
    return retVal;
}

void main() {
    // Alloc debug console
    FreeConsole();
    AllocConsole();

    SetConsoleTitle(L"Maxitune6RR Console");

    FILE* pNewStdout = nullptr;
    FILE* pNewStderr = nullptr;
    FILE* pNewStdin = nullptr;

    ::freopen_s(&pNewStdout, "CONOUT$", "w", stdout);
    ::freopen_s(&pNewStderr, "CONOUT$", "w", stderr);
    ::freopen_s(&pNewStdin, "CONIN$", "r", stdin);
    std::cout.clear();
    std::cerr.clear();
    std::cin.clear();
    std::wcout.clear();
    std::wcerr.clear();
    std::wcin.clear();


    MH_Initialize();
    
    dllBase = (uintptr_t)GetModuleHandleA(0); 
    MH_CreateHookApi(L"dsound.dll", "DirectSoundCreate8", hook_DirectSoundCreate8, (void**)&orig_DirectSoundCreate8);
    MH_CreateHook((void*)(dllBase + 0x1CD40), hook_getChartSoundFilePath, (void**)&orig_getChartSoundFilePath);
    MH_CreateHook((void*)(dllBase + 0x1E4B0), hook_sub_41E4B0, (void**)&orig_sub_41E4B0);
    std::cout << "SKIBISYNC: HOOKED INIT STUFF\n";

    MH_EnableHook(MH_ALL_HOOKS);
}

BOOL APIENTRY DllMain( HMODULE hModule,
                       DWORD  ul_reason_for_call,
                       LPVOID lpReserved
                     )
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
        main();
        break;
    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
    case DLL_PROCESS_DETACH:
        break;
    }
    return TRUE;
}

