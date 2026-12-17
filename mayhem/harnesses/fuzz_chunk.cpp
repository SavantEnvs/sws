// Fuzz SWS's RPP state-chunk parser/patcher (SnM/SnM_ChunkParserPatcher.h, SnM/SnM_Chunk.cpp)
// on an untrusted track/item chunk, the way S&M actions process chunks REAPER hands them.
#include "stdafx.h"
#include "SnM/SnM_Chunk.h"
#include <cstdint>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
  WDL_FastString in;
  in.SetRaw((const char*)data, (int)size);
  if (in.GetLength() != (int)size) return -1; // allocation failure
  {
    WDL_FastString s(in.Get());
    SNM_ChunkIndenter p(&s, false);
    p.Indent();
  }
  {
    WDL_FastString s(in.Get());
    SNM_FXSummaryParser q(&s);
    WDL_PtrList<SNM_FXSummary>* l = q.GetSummaries();
    if (l) for (int i = 0; i < l->GetSize(); i++) (void)l->Get(i)->m_name.GetLength();
  }
  {
    WDL_FastString s(in.Get());
    SNM_TrackEnvParserPatcher e(&s, false);
    (void)e.GetTrackEnvelopes();
    e.OffsetEnvelopes(1.5);
    e.RemoveEnvelopes();
  }
  {
    WDL_FastString s(in.Get());
    SNM_ChunkParserPatcher c(&s, false);
    WDL_FastString sub;
    c.GetSubChunk("FXCHAIN", 2, 0, &sub, "ITEM");
    c.RemoveSubChunk("SOURCE", 3, 0);
    c.ReplaceLine("TRACK", "NAME", 1, 0, "NAME fuzz");
    c.RemoveLines("GUID");
  }
  return 0;
}
