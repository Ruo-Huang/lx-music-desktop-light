#pragma once
#include "online/service.h"

// Shared by the two opt-in Windows diagnostics only.
namespace tone_probe {
void log(const std::string&);
std::string origin(const std::string&);
lx::online::Script script(const std::string&);
void inspectCalls(const lx::online::Script&);
std::vector<lx::core::Track> catalog(const std::string&);
void checkTone(const std::string& url,int hz);
void play(const std::string& url,bool full);
lx::online::Response live(const lx::online::Request&,std::stop_token stop={});
bool checkLength(const std::string& url,unsigned expected);
}
