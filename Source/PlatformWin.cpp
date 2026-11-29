// Zone Studios - small Windows-only helpers, kept in their own file so <windows.h> never meets the JUCE headers
#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #define WIN32_LEAN_AND_MEAN
 #include <windows.h>
 #include <psapi.h>

int zsProcessMemoryMB()
{
    PROCESS_MEMORY_COUNTERS pmc {};
    if (GetProcessMemoryInfo (GetCurrentProcess(), &pmc, sizeof (pmc)))
        return (int) (pmc.WorkingSetSize / (1024 * 1024));
    return 0;
}
#endif
