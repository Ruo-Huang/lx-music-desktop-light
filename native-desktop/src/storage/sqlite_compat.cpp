#include "sqlite_compat.h"
#include <memory>
#include <stdexcept>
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
  return open(path, SQLITE_OPEN_READONLY);
}
bool SqliteCompat::openLibrary(const std::filesystem::path& path){
  return open(path, 0x02 | 0x04); // SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE
}
bool SqliteCompat::open(const std::filesystem::path& path, int flags){
 close();
#ifdef _WIN32
 library_=LoadLibraryExW(L"winsqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
 if(!library_) library_=LoadLibraryExW(L"sqlite3.dll",nullptr,LOAD_LIBRARY_SEARCH_APPLICATION_DIR);
 auto sym=[&](const char* n){return GetProcAddress(static_cast<HMODULE>(library_),n);};
#else
 library_=dlopen("libsqlite3.so",RTLD_NOW); auto sym=[&](const char* n){return dlsym(library_,n);};
#endif
 if(!library_) return false; openFn_=reinterpret_cast<OpenFn>(sym("sqlite3_open_v2")); closeFn_=reinterpret_cast<CloseFn>(sym("sqlite3_close")); execFn_=reinterpret_cast<ExecFn>(sym("sqlite3_exec")); freeFn_=reinterpret_cast<FreeFn>(sym("sqlite3_free"));
 prepare_=reinterpret_cast<decltype(prepare_)>(sym("sqlite3_prepare_v2"));
 bind_=reinterpret_cast<decltype(bind_)>(sym("sqlite3_bind_text"));
 step_=reinterpret_cast<decltype(step_)>(sym("sqlite3_step"));
 finalize_=reinterpret_cast<decltype(finalize_)>(sym("sqlite3_finalize"));
 columnCount_=reinterpret_cast<decltype(columnCount_)>(sym("sqlite3_column_count"));
 columnText_=reinterpret_cast<decltype(columnText_)>(sym("sqlite3_column_text"));
 message_=reinterpret_cast<decltype(message_)>(sym("sqlite3_errmsg"));
 if(!openFn_||!closeFn_||!execFn_||!prepare_||!bind_||!step_||!finalize_||
    !columnCount_||!columnText_||!message_) { close(); return false; }
 auto p=path.u8string();
 if(openFn_(reinterpret_cast<const char*>(p.c_str()),&db_,flags,nullptr)!=SQLITE_OK){close();return false;}
 return true;
}
void SqliteCompat::execute(const char* sql, const Values& params,
                           const std::function<void(const Values&)>& visit) {
  if (!db_) throw std::runtime_error("SQLite database is not open");
  void* stmt = nullptr;
  if (prepare_(db_, sql, -1, &stmt, nullptr) != SQLITE_OK)
    throw std::runtime_error(message_(db_));
  std::unique_ptr<void, decltype(finalize_)> guard(stmt, finalize_);
  int index = 0;
  // SQLITE_STATIC is safe here: params live until after the statement is finalized.
  for (const auto& s : params) {
    if (bind_(stmt, ++index, s.c_str(), static_cast<int>(s.size()), nullptr) != SQLITE_OK)
      throw std::runtime_error(message_(db_));
  }
  constexpr int row = 100, done = 101;
  int rc;
  while ((rc = step_(stmt)) == row) {
    if (!visit) continue;
    Values values;
    for (int i = 0; i < columnCount_(stmt); ++i) {
      auto text = columnText_(stmt, i);
      values.emplace_back(text ? reinterpret_cast<const char*>(text) : "");
    }
    visit(values);
  }
  if (rc != done) throw std::runtime_error(message_(db_));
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



