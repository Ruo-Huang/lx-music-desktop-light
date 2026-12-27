#include "sqlite_compat.h"
#include <sstream>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif
namespace lx::storage {
namespace { constexpr int SQLITE_OK=0, SQLITE_OPEN_READONLY=0x00000001; }
SqliteCompat::~SqliteCompat(){close();}
bool SqliteCompat::openReadOnly(const std::filesystem::path& path){
#ifdef _WIN32
 library_=LoadLibraryW(L"sqlite3.dll"); if(!library_) library_=LoadLibraryW(L"winsqlite3.dll"); auto sym=[&](const char* n){return GetProcAddress(static_cast<HMODULE>(library_),n);};
#else
 library_=dlopen("libsqlite3.so",RTLD_NOW); auto sym=[&](const char* n){return dlsym(library_,n);};
#endif
 if(!library_) return false; openFn_=reinterpret_cast<OpenFn>(sym("sqlite3_open_v2")); closeFn_=reinterpret_cast<CloseFn>(sym("sqlite3_close")); execFn_=reinterpret_cast<ExecFn>(sym("sqlite3_exec")); freeFn_=reinterpret_cast<FreeFn>(sym("sqlite3_free"));
 if(!openFn_||!closeFn_||!execFn_) { close(); return false; }
 std::string p=path.string(); if(openFn_(p.c_str(),&db_,SQLITE_OPEN_READONLY,nullptr)!=SQLITE_OK){close();return false;} return true;
}
void SqliteCompat::close(){if(db_&&closeFn_) closeFn_(db_); db_=nullptr; closeFn_=nullptr; openFn_=nullptr; execFn_=nullptr; freeFn_=nullptr;
#ifdef _WIN32
 if(library_) FreeLibrary(static_cast<HMODULE>(library_));
#else
 if(library_) dlclose(library_);
#endif
 library_=nullptr;}
std::vector<std::string> SqliteCompat::tableNames(std::string* error){std::vector<std::string> names;for(const auto& row:query("SELECT name FROM sqlite_master WHERE type=\"table\" ORDER BY name",error)){auto it=row.values.find("name");if(it!=row.values.end())names.push_back(it->second);}return names;}
std::vector<Row> SqliteCompat::query(std::string sql,std::string* error){std::vector<Row> rows; if(!db_){if(error)*error="database is not open";return rows;} struct Context{std::vector<Row>* rows;}; Context ctx{&rows}; char* msg=nullptr; auto cb=[](void* opaque,int count,char** values,char** names)->int{auto* c=static_cast<Context*>(opaque);Row row;for(int i=0;i<count;++i)row.values[names[i]?names[i]:""]=values[i]?values[i]:"";c->rows->push_back(std::move(row));return 0;}; int rc=execFn_(db_,sql.c_str(),cb,&ctx,&msg); if(rc!=SQLITE_OK&&error){*error=msg?msg:"sqlite query failed";} if(msg&&freeFn_)freeFn_(msg); return rows;}
}



