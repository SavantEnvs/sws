// Fuzz the exported ReaScript API NF_Base64_Decode / NF_Base64_Encode
// (nofish/NF_ReaScript.cpp -> Utility/Base64.cpp), as a script would call them.
// Input: byte 0 bit 0 = usePadding for Encode; the rest is the script string.
#include "stdafx.h"
#include <cstdlib>
#include <cstring>
#include <cstdint>

bool NF_Base64_Decode(const char* base64_str, char* decodedStrOut, int);
void NF_Base64_Encode(const char* str, int str_sz, const bool usePadding, char* encodedStrOut, const int encodedStrOut_sz);

// REAPER's realloc_cmd_ptr really grows the script's output buffer; model it with realloc
// on a buffer the harness owns (g_out), so the API's later memcpy has the room REAPER gives it.
static char* g_out = nullptr;
static int g_outSz = 0;
static bool stub_realloc_cmd_ptr(char** ptr, int* ptr_size, int new_size)
{
  if (*ptr != g_out) return false;
  char* n = (char*)realloc(g_out, new_size > 0 ? new_size : 1);
  if (!n) return false;
  g_out = n; g_outSz = new_size;
  *ptr = n; *ptr_size = new_size;
  return true;
}
static const char* stub_GetAppVersion() { return "7.0/linux-x86_64"; }

extern "C" int LLVMFuzzerInitialize(int*, char***)
{
  realloc_cmd_ptr = stub_realloc_cmd_ptr;
  GetAppVersion = stub_GetAppVersion;
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
  if (size < 1) return -1;
  const bool pad = data[0] & 1;
  std::string s((const char*)data + 1, size - 1);
  const char* str = s.c_str(); // ReaScript strings are NUL-terminated

  g_outSz = 4096;
  g_out = (char*)malloc(g_outSz);
  g_out[0] = 0;
  NF_Base64_Decode(str, g_out, g_outSz);
  free(g_out); g_out = nullptr;

  // Encode: str_sz is the buffer size including the NUL terminator (REAPER >= 6.44).
  int encSz = (int)(s.size() * 2 + 16);
  char* enc = (char*)malloc(encSz);
  NF_Base64_Encode(str, (int)strlen(str) + 1, pad, enc, encSz);
  // Round trip: decode what we just encoded.
  g_outSz = 16; g_out = (char*)malloc(g_outSz);
  NF_Base64_Decode(enc, g_out, g_outSz);
  free(g_out); g_out = nullptr;
  free(enc);
  return 0;
}
