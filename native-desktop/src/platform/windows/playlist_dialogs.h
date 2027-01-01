#pragma once
#include <windows.h>
#include <filesystem>
#include <string>
#include <vector>
#include "core/playlist.h"

namespace lx::platform {
enum class Pick { Backup, Audio, Directory, Script, Destination, LogDirectory, Wallpaper };
std::vector<std::filesystem::path> chooseFiles(HWND parent, Pick kind);
bool chooseSourceOrder(HWND parent,std::vector<std::string>& names);
std::wstring chooseName(HWND parent, const std::wstring& current = {});
std::filesystem::path chooseBackupPath(HWND parent, std::wstring name);
std::vector<std::string> chooseDuplicates(HWND parent,const std::vector<core::Track>& tracks);
}
