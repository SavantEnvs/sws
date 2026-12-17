// Known-answer tests for the SWS code the fuzz harnesses reach. Each check prints PASS/FAIL;
// mayhem/test.sh counts them. Built with normal flags by mayhem/build.sh.
#include "stdafx.h"
#include "SnM/SnM_Chunk.h"
#include "Snapshots/SnapshotClass.h"
#include "Fingers/GrooveTemplates.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>

bool NF_Base64_Decode(const char* base64_str, char* decodedStrOut, int);
void NF_Base64_Encode(const char* str, int str_sz, const bool usePadding, char* encodedStrOut, const int encodedStrOut_sz);
struct SPlaylistEntry { double length; string title; string path; bool exists; };
void ParseM3U(string listpath, vector<SPlaylistEntry> &filelist);
void ParsePLS(string listpath, vector<SPlaylistEntry> &filelist);

static char* g_out; static int g_outSz;
static bool stub_realloc_cmd_ptr(char** ptr, int* sz, int n)
{ char* p = (char*)realloc(g_out, n + 1); if (!p) return false; p[n] = 0; g_out = p; g_outSz = n; *ptr = p; *sz = n; return true; }
static const char* stub_GetAppVersion() { return "7.0/linux-x86_64"; }

static MediaTrack* stub_GetMasterTrack(ReaProject*) { return nullptr; }
static int stub_CountTracks(ReaProject*) { return 0; }
static void stub_stringToGuid(const char*, GUID* g) { memset(g, 0, sizeof(*g)); }
static void stub_guidToString(const GUID*, char* d) { strcpy(d, "{00000000-0000-0000-0000-000000000000}"); }

static int g_fail = 0;
static void check(const char* name, bool ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", name); if (!ok) g_fail++; }

static std::string enc(const char* s, bool pad)
{ char buf[256] = {0}; NF_Base64_Encode(s, (int)strlen(s) + 1, pad, buf, sizeof(buf)); return buf; }
static std::string dec(const char* s, bool* ok)
{ g_outSz = 1; g_out = (char*)calloc(1, 2); *ok = NF_Base64_Decode(s, g_out, g_outSz);
  std::string r = *ok ? std::string(g_out, g_outSz) : std::string(); free(g_out); g_out = nullptr; return r; }

static std::string writeTmp(const char* content)
{ char p[] = "/tmp/sws_kat_XXXXXX"; int fd = mkstemp(p); if (write(fd, content, strlen(content)) < 0) {} close(fd); return p; }

int main()
{
  setvbuf(stdout, nullptr, _IOLBF, 0);
  realloc_cmd_ptr = stub_realloc_cmd_ptr;
  GetAppVersion = stub_GetAppVersion;
  GetMasterTrack = stub_GetMasterTrack;
  CountTracks = stub_CountTracks;
  stringToGuid = stub_stringToGuid;
  guidToString = stub_guidToString;

  check("base64_encode_nopad", enc("hello", false) == "aGVsbG8");
  check("base64_encode_pad", enc("hello", true) == "aGVsbG8=");
  check("base64_encode_pad2", enc("hi", true) == "aGk=");
  check("base64_encode_3", enc("abc", true) == "YWJj");
  bool ok;
  check("base64_decode", dec("aGVsbG8gd29ybGQ=", &ok) == "hello world" && ok);
  check("base64_decode_nopad", dec("aGVsbG8", &ok) == "hello" && ok);

  {
    WDL_FastString s("<TRACK\nNAME foo\n<FXCHAIN\n<VST \"VST: ReaEQ (Cockos)\" reaeq.dll 0 \"\" 0\nAAAA\n>\n>\n>\n");
    SNM_ChunkIndenter p(&s, false);
    p.Indent();
    check("chunk_indent", strcmp(p.GetChunk()->Get(), "<TRACK\n  NAME foo\n  <FXCHAIN\n    <VST \"VST: ReaEQ (Cockos)\" reaeq.dll 0 \"\" 0\n      AAAA\n    >\n  >\n>\n") == 0);
  }
  {
    WDL_FastString s("<TRACK\nNAME foo\n<FXCHAIN\n<VST \"VST: ReaEQ (Cockos)\" reaeq.dll 0 \"\" 0\nAAAA\n>\n<JS loser/3BandEQ \"\"\n0 0\n>\n>\n>\n");
    SNM_FXSummaryParser q(&s);
    WDL_PtrList<SNM_FXSummary>* l = q.GetSummaries();
    check("fxsummary_count", l && l->GetSize() == 2);
    check("fxsummary_names", l && l->GetSize() == 2 && !strcmp(l->Get(0)->m_type.Get(), "VST") && !strcmp(l->Get(1)->m_type.Get(), "JS"));
  }
  {
    WDL_FastString s("<TRACK\nNAME foo\n<FXCHAIN\nBYPASS 0\n>\n<ITEM\nPOSITION 1\n>\n>\n");
    SNM_ChunkParserPatcher c(&s, false);
    WDL_FastString sub;
    c.GetSubChunk("FXCHAIN", 2, 0, &sub);
    check("chunk_subchunk", !strcmp(sub.Get(), "<FXCHAIN\nBYPASS 0\n>\n"));
    check("chunk_replace", c.ReplaceLine("TRACK", "NAME", 1, 0, "NAME bar\n") && strstr(c.GetChunk()->Get(), "NAME bar\n") && !strstr(c.GetChunk()->Get(), "NAME foo"));
  }
  {
    std::string p = writeTmp("#EXTM3U\n#EXTINF:331,Artist - Song\nC:\\music\\song.mp3\n#EXTINF:12.5,Other\nD:\\x.wav\n");
    vector<SPlaylistEntry> l; ParseM3U(p, l); unlink(p.c_str());
    check("m3u_parse", l.size() == 2 && l[0].length == 331 && l[0].title == "Artist - Song" && l[0].path == "C:\\music\\song.mp3" && l[1].length == 12.5);
  }
  {
    std::string p = writeTmp(/* Winamp-style CRLF: ParsePLS requires the \r on every line */ "[playlist]\r\nNumberOfEntries=2\r\nFile1=C:\\a.mp3\r\nTitle1=A\r\nLength1=215\r\nFile2=C:\\b.mp3\r\nTitle2=B\r\nLength2=7\r\n");
    vector<SPlaylistEntry> l; ParsePLS(p, l); unlink(p.c_str());
    check("pls_parse", l.size() == 2 && l[0].path == "C:\\a.mp3" && l[0].title == "A" && l[0].length == 215 && l[1].length == 7);
  }
  {
    std::string p = writeTmp("Version: 1\nNumber of beats in groove: 2\nGroove: 2 positions\n0 1\n0.5 0.8\n");
    std::string err;
    bool ok = GrooveTemplateHandler::LoadGroove(p, err); unlink(p.c_str());
    check("groove_load", ok && GrooveTemplateHandler::Instance()->GrooveToString() ==
          "Version: 1\nNumber of beats in groove: 2\nGroove: 2 positions\n0 1\n0.5 0.8\n");
    p = writeTmp("Version: 7\n");
    check("groove_bad_version", !GrooveTemplateHandler::LoadGroove(p, err)); unlink(p.c_str());
  }
  {
    Snapshot snap("<SWSSNAPSHOT \"Mix\" 3 255 1700000000 hi\nTRACK {00000000-0000-0000-0000-000000000000} 0.5 0 0 0 1 0 0 6 1 0 0 -1 0 0 0\n<FX \"JS: gain\" 2\nAAAAAAAA8D8AAAAAAADgPw\n>\n>\n");
    WDL_FastString out; snap.GetChunk(&out);
    check("snapshot_header", !strncmp(out.Get(), "<SWSSNAPSHOT \"Mix\" 3 255 1700000000 hi\n", 39));
    check("snapshot_fx_params", strstr(out.Get(), "<FX \"JS: gain\" 2\nAAAAAAAA8D8AAAAAAADgPw\n>\n") != nullptr);
  }
  printf("RESULT failed=%d\n", g_fail);
  return g_fail ? 1 : 0;
}
