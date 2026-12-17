// Fuzz the Fingers MIDI take API exported to ReaScript (FNG_AllocMidiTake / FNG_CountMidiNotes /
// FNG_GetMidiNote... / FNG_FreeMidiTake, Fingers/RprMidiTake.cpp). FNG_AllocMidiTake reads the
// take's item state chunk from REAPER (GetSetObjectState) and parses its <SOURCE MIDI ...> events
// (Fingers/RprNode.cpp, RprMidiTemplate.cpp, RprMidiEvent.cpp); FNG_FreeMidiTake re-serializes
// the item and writes it back. The fuzz input is that item state chunk ("<ITEM ...").
// Host model: one item with one in-project MIDI take at position 0, play rate 1, tempo 120 BPM.
#include "stdafx.h"
#include "Fingers/RprMidiTake.h"
#include "Fingers/RprException.h"
#include <cstdint>
#include <cstdlib>

// A MIDI (non-file) PCM source: all RprTake asks is its type and file name.
class FakeMidiSource : public PCM_source {
public:
  PCM_source* Duplicate() override { return nullptr; }
  bool IsAvailable() override { return true; }
  const char* GetType() override { return "MIDI"; }
  const char* GetFileName() override { return ""; }
  bool SetFileName(const char*) override { return false; }
  int GetNumChannels() override { return 0; }
  double GetSampleRate() override { return 0.0; }
  double GetLength() override { return 4.0; }
  int PropertiesWindow(HWND) override { return 0; }
  void GetSamples(PCM_source_transfer_t*) override {}
  void GetPeakInfo(PCM_source_peaktransfer_t*) override {}
  void SaveState(ProjectStateContext*) override {}
  int LoadState(const char*, ProjectStateContext*) override { return -1; }
  void Peaks_Clear(bool) override {}
  int PeaksBuild_Begin() override { return 0; }
  int PeaksBuild_Run() override { return 0; }
  void PeaksBuild_Finish() override {}
};

static FakeMidiSource g_source;
static char g_itemObj, g_takeObj; // opaque handles
static MediaItem* const g_item = (MediaItem*)&g_itemObj;
static MediaItem_Take* const g_take = (MediaItem_Take*)&g_takeObj;
static GUID g_takeGuid; // all-zero GUID: matches "GUID {00000000-...}" in the chunk
static double g_playRate = 1.0, g_startOffs = 0.0, g_itemPos = 0.0, g_itemLen = 4.0;
static const char* g_chunk = "";

static void* stub_GetSetMediaItemTakeInfo(MediaItem_Take*, const char* p, void* set)
{
  if (!strcmp(p, "P_SOURCE")) return &g_source;
  if (!strcmp(p, "P_ITEM")) return g_item;
  if (!strcmp(p, "GUID")) return &g_takeGuid;
  if (!strcmp(p, "D_PLAYRATE")) { if (set) g_playRate = *(double*)set; return &g_playRate; }
  if (!strcmp(p, "D_STARTOFFS")) { if (set) g_startOffs = *(double*)set; return &g_startOffs; }
  return nullptr;
}
static double* itemField(const char* p)
{
  if (!strcmp(p, "D_POSITION")) return &g_itemPos;
  if (!strcmp(p, "D_LENGTH")) return &g_itemLen;
  return nullptr;
}
static void* stub_GetSetMediaItemInfo(MediaItem*, const char* p, void* set)
{ double* f = itemField(p); if (f && set) *f = *(double*)set; return f; }
static double stub_GetMediaItemInfo_Value(MediaItem*, const char* p)
{ double* f = itemField(p); return f ? *f : 0.0; }
static bool stub_SetMediaItemInfo_Value(MediaItem*, const char* p, double v)
{ double* f = itemField(p); if (f) *f = v; return f != nullptr; }
// GetSetObjectState(obj, "") returns a heap copy of the state (freed with FreeHeapPtr); a
// non-empty string sets it (the write-back of FNG_FreeMidiTake; accepted and dropped).
static char* stub_GetSetObjectState(void*, const char* str)
{ return (str && *str) ? nullptr : strdup(g_chunk); }
static void stub_FreeHeapPtr(void* p) { free(p); }
static void stub_guidToString(const GUID*, char* d) { strcpy(d, "{00000000-0000-0000-0000-000000000000}"); }
// Constant 120 BPM: 0.5 s per quarter note.
static double stub_TimeMap2_timeToQN(ReaProject*, double t) { return t * 2.0; }
static double stub_TimeMap2_QNToTime(ReaProject*, double qn) { return qn / 2.0; }
static double stub_TimeMap_timeToQN(double t) { return t * 2.0; }
static double stub_TimeMap_QNToTime(double qn) { return qn / 2.0; }

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
  GetSetMediaItemTakeInfo = stub_GetSetMediaItemTakeInfo;
  GetSetMediaItemInfo = stub_GetSetMediaItemInfo;
  GetMediaItemInfo_Value = stub_GetMediaItemInfo_Value;
  SetMediaItemInfo_Value = stub_SetMediaItemInfo_Value;
  GetSetObjectState = stub_GetSetObjectState;
  FreeHeapPtr = stub_FreeHeapPtr;
  guidToString = stub_guidToString;
  TimeMap2_timeToQN = stub_TimeMap2_timeToQN;
  TimeMap2_QNToTime = stub_TimeMap2_QNToTime;
  TimeMap_timeToQN = stub_TimeMap_timeToQN;
  TimeMap_QNToTime = stub_TimeMap_QNToTime;
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
  // Host contract: GetSetObjectState on a MediaItem always returns an item chunk, "<ITEM ...".
  // (RprParentNode::createItemStateTree returns NULL otherwise and its callers assume it doesn't.)
  if (size < 5 || memcmp(data, "<ITEM", 5) != 0) return -1;
  std::string chunk((const char*)data, size); // REAPER state chunks are NUL-terminated strings
  g_chunk = chunk.c_str();
  g_playRate = 1.0; g_startOffs = 0.0; g_itemPos = 0.0; g_itemLen = 4.0;
  try {
    RprMidiTake* mt = FNG_AllocMidiTake(g_take);
    if (mt) {
      int n = FNG_CountMidiNotes(mt);
      for (int i = 0; i < n && i < 64; i++) {
        RprMidiNote* note = FNG_GetMidiNote(mt, i);
        if (note) {
          (void)FNG_GetMidiNoteIntProperty(note, "PITCH");
          (void)FNG_GetMidiNoteIntProperty(note, "POSITION");
          (void)FNG_GetMidiNoteIntProperty(note, "LENGTH");
          FNG_SetMidiNoteIntProperty(note, "VELOCITY", 100);
        }
      }
      FNG_AddMidiNote(mt);
      FNG_FreeMidiTake(mt); // serializes the item back (write-back to the host)
    }
  } catch (const RprLibException&) {
    // The library's own "unable to parse MIDI data" error path.
  }
  g_chunk = "";
  return 0;
}
