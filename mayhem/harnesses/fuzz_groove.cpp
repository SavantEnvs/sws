// Fuzz the Fingers groove-template loader GrooveTemplateHandler::LoadGroove (Fingers/GrooveTemplates.cpp),
// which reads a user-chosen .rgt groove file, then serializes the loaded groove (GrooveToString).
#include "stdafx.h"
#include "Fingers/GrooveTemplates.h"
#include <cstdint>
#include <unistd.h>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size)
{
  const char* tmp = getenv("TMPDIR");
  std::string path = std::string(tmp && *tmp ? tmp : "/tmp") + "/sws_groove_XXXXXX";
  int fd = mkstemp(&path[0]);
  if (fd < 0) return -1;
  size_t off = 0;
  while (off < size) { ssize_t w = write(fd, data + off, size - off); if (w <= 0) break; off += w; }
  close(fd);
  std::string err;
  if (GrooveTemplateHandler::LoadGroove(path, err))
    (void)GrooveTemplateHandler::Instance()->GrooveToString();
  unlink(path.c_str());
  return 0;
}
