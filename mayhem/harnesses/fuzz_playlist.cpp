// Fuzz the IX playlist importers ParseM3U / ParsePLS (IX/PlaylistImport.cpp), which read a
// user-chosen .m3u/.pls file. Byte 0 bit 0 selects the format; the rest is the file.
#include "stdafx.h"
#include <cstdint>
#include <unistd.h>

struct SPlaylistEntry { double length; string title; string path; bool exists; };
void ParseM3U(string listpath, vector<SPlaylistEntry> &filelist);
void ParsePLS(string listpath, vector<SPlaylistEntry> &filelist);

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
  if (size < 1) return -1;
  const char* tmp = getenv("TMPDIR");
  std::string path = std::string(tmp && *tmp ? tmp : "/tmp") + "/sws_playlist_XXXXXX";
  int fd = mkstemp(&path[0]);
  if (fd < 0) return -1;
  size_t off = 1;
  while (off < size) { ssize_t w = write(fd, data + off, size - off); if (w <= 0) break; off += w; }
  close(fd);
  vector<SPlaylistEntry> list;
  if (data[0] & 1) ParsePLS(path, list); else ParseM3U(path, list);
  unlink(path.c_str());
  return 0;
}
