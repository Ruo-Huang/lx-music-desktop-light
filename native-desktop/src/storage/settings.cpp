#include "settings.h"
#include <fstream>
#include <unordered_map>
namespace lx::storage {
Settings::Settings(std::filesystem::path path):path_(std::move(path)){}
bool Settings::load(){ std::ifstream in(path_); if(!in) return false; std::string line; while(std::getline(in,line)){auto p=line.find('='); if(p!=std::string::npos) values_[line.substr(0,p)]=line.substr(p+1);} return true; }
bool Settings::save() const { std::filesystem::create_directories(path_.parent_path()); std::ofstream out(path_,std::ios::trunc); if(!out) return false; for(const auto& [k,v]:values_) out<<k<<'='<<v<<'\n'; return true; }
std::string Settings::get(std::string_view key,std::string fallback) const { auto it=values_.find(std::string(key)); return it==values_.end()?fallback:it->second; }
void Settings::set(std::string key,std::string value){values_[std::move(key)]=std::move(value);}
}
