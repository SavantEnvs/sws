// Fuzz the SWS snapshot loader: Snapshot::Snapshot(const char* chunk) (Snapshots/SnapshotClass.cpp),
// which parses the <SWSSNAPSHOT ...> blocks SWS stores in .RPP project files when a project is
// loaded, then re-serializes it (GetChunk), as saving the project does.
// Host model: an empty project (no master track, no tracks), so GUID lookups find nothing.
#include "stdafx.h"
#include "Snapshots/SnapshotClass.h"
#include <cstdint>
#include <cstdio>

static MediaTrack* stub_GetMasterTrack(ReaProject*) { return nullptr; }
static int stub_CountTracks(ReaProject*) { return 0; }
static MediaTrack* stub_GetTrack(ReaProject*, int) { return nullptr; }
// REAPER's stringToGuid: parse "{XXXXXXXX-XXXX-XXXX-XXXX-XXXXXXXXXXXX}", zero GUID on failure.
static void stub_stringToGuid(const char* str, GUID* g)
{
  unsigned int d1 = 0, d2 = 0, d3 = 0, b[8] = {0};
  memset(g, 0, sizeof(*g));
  if (str && sscanf(str, "{%8x-%4x-%4x-%2x%2x-%2x%2x%2x%2x%2x%2x}", &d1, &d2, &d3,
                    &b[0], &b[1], &b[2], &b[3], &b[4], &b[5], &b[6], &b[7]) == 11)
  {
    g->Data1 = d1; g->Data2 = (unsigned short)d2; g->Data3 = (unsigned short)d3;
    for (int i = 0; i < 8; i++) g->Data4[i] = (unsigned char)b[i];
  }
}
static void stub_guidToString(const GUID* g, char* dest)
{
  sprintf(dest, "{%08X-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X}", (unsigned)g->Data1, g->Data2, g->Data3,
          g->Data4[0], g->Data4[1], g->Data4[2], g->Data4[3], g->Data4[4], g->Data4[5], g->Data4[6], g->Data4[7]);
}

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
  GetMasterTrack = stub_GetMasterTrack;
  CountTracks = stub_CountTracks;
  GetTrack = stub_GetTrack;
  stringToGuid = stub_stringToGuid;
  guidToString = stub_guidToString;
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
  std::string chunk((const char*)data, size); // project chunks are NUL-terminated strings
  Snapshot* s = new Snapshot(chunk.c_str());
  WDL_FastString out;
  s->GetChunk(&out);
  delete s;
  return 0;
}
