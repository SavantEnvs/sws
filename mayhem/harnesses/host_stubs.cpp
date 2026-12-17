// Link-only stand-ins for SWS/WDL/SWELL symbols referenced by UI/action code that shares a
// translation unit with the fuzzed parsers (e.g. IX/PlaylistImport.cpp's PlaylistImport action,
// which opens a file dialog). None is reachable from the harnessed entry points; the functions
// abort if ever called, and the SWELL pointer (normally filled in by the host) stays NULL.
#include <cstdlib>
#include <string>
#define UNREACHABLE { abort(); }
#define WEAK __attribute__((weak)) // a real definition, when its TU is linked, wins
WEAK char* (*BrowseForFiles)(const char*, const char*, const char*, bool, const char*) = nullptr;
WEAK const char* GetLocalizedActionName(const char*, int, const char*) UNREACHABLE
WEAK int IsSwsAction(const char*) UNREACHABLE
WEAK std::string ParseFileExtension(std::string) UNREACHABLE
WEAK const char* __localizeFunc(const char* str, const char*, int) { return str; } // no langpack: identity
struct COMMAND_T;
WEAK int SWSRegisterCmds(COMMAND_T*, const char*, bool) UNREACHABLE
// Snapshots/Snapshots.cpp: registers one host action per snapshot slot (host-side, no parsing).
WEAK void RegisterSnapshotSlot(int) {}
// SWELL's lstrcpyn (a host-provided pointer under SWELL_PROVIDED_BY_APP), with its semantics:
// copy at most l-1 chars and always NUL-terminate.
static char* swell_lstrcpyn(char* dest, const char* src, int l)
{
  if (l < 1) return dest;
  int i = 0;
  for (; i < l - 1 && src[i]; i++) dest[i] = src[i];
  dest[i] = 0;
  return dest;
}
WEAK char* (*lstrcpyn)(char*, const char*, int) = swell_lstrcpyn;
