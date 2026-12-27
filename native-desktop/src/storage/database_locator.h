#pragma once
#include <filesystem>
#include <vector>
namespace lx::storage { class DatabaseLocator { public: static std::vector<std::filesystem::path> findCandidates(); }; }
