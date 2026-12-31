#include "service.h"
#include "online_scripts.h"
#include "storage/sqlite_compat.h"
#include <quickjs.h>
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <future>
#include <thread>
#include <stdexcept>
#include <memory>
#include <mutex>

namespace lx::online {
namespace {
using Clock=std::chrono::steady_clock;
// The VM and its promise callbacks stay on one thread. Only plain HTTP values cross threads.
struct Pending {
  JSContext* ctx;
  JSValue callbacks[2]{JS_UNDEFINED,JS_UNDEFINED};
  Request request;
  std::future<Response> task;
  Clock::time_point wake;
  explicit Pending(JSContext* c):ctx(c){}
  ~Pending(){for (auto callback:callbacks) JS_FreeValue(ctx,callback);}
};
struct Host {
  Fetch fetch;
  std::stop_token stop;
  Clock::time_point deadline;
  unsigned requests=0;
  bool source=false;
  std::vector<std::unique_ptr<Pending>> pending{};
  bool expired() const { return stop.stop_requested() || Clock::now()>=deadline; }
};

std::string stringOf(JSContext* ctx,JSValueConst value) {
  size_t length=0;
  auto text=JS_ToCStringLen(ctx,&length,value);
  if (!text) return {};
  std::string result(text,length);
  JS_FreeCString(ctx,text);
  return result;
}
void field(JSContext* ctx,JSValueConst obj,const char* key,const std::string& value) {
  JS_SetPropertyStr(ctx,obj,key,JS_NewStringLen(ctx,value.data(),value.size()));
}
JSValue jsResponse(JSContext* ctx,const Response& response,bool withBytes) {
  auto obj=JS_NewObject(ctx);
  if (JS_IsException(obj)) return obj;
  field(ctx,obj,"body",response.body);
  field(ctx,obj,"headers",response.headers);
  JS_SetPropertyStr(ctx,obj,"statusCode",JS_NewInt32(ctx,response.status));
  if (withBytes) {
    JS_SetPropertyStr(ctx,obj,"bytes",JS_NewInt64(ctx,response.body.size()));
    JS_SetPropertyStr(ctx,obj,"raw",JS_NewUint8ArrayCopy(ctx,
        reinterpret_cast<const uint8_t*>(response.body.data()),response.body.size()));
  }
  return obj;
}
JSValue defer(JSContext* ctx,Request req,int delayMs=0) {
  auto& host=*static_cast<Host*>(JS_GetContextOpaque(ctx));
  if (host.pending.size()>=64) return JS_ThrowInternalError(ctx,"音源待处理的请求过多");
  auto item=std::make_unique<Pending>(ctx);
  item->request=std::move(req);
  item->wake=Clock::now()+std::chrono::milliseconds(delayMs);
  auto promise=JS_NewPromiseCapability(ctx,item->callbacks);
  if (!JS_IsException(promise)) host.pending.push_back(std::move(item));
  return promise;
}
JSValue delay(JSContext* ctx,JSValueConst,int argc,JSValueConst* args) {
  int32_t ms=0;
  if (argc!=1 || JS_ToInt32(ctx,&ms,args[0])<0) return JS_ThrowTypeError(ctx,"invalid timeout");
  try {return defer(ctx,{},std::clamp<int>(ms,0,60000));}
  catch (const std::exception& e) {return JS_ThrowInternalError(ctx,"%s",e.what());}
}
JSValue http(JSContext* ctx,JSValueConst,int argc,JSValueConst* args) {
  auto& host=*static_cast<Host*>(JS_GetContextOpaque(ctx));
  if (argc!=5 || !host.fetch || host.expired() || ++host.requests>24)
    return JS_ThrowInternalError(ctx,"音源请求未启用、已超时或超过次数限制");
  try {
    Request req{stringOf(ctx,args[0]),stringOf(ctx,args[1]),stringOf(ctx,args[2]),stringOf(ctx,args[3])};
    int32_t timeout=0;
    if (JS_ToInt32(ctx,&timeout,args[4])<0) return JS_EXCEPTION;
    req.timeout=std::clamp<int>(timeout,500,10000);
    if (req.url.empty() || req.url.size()>16384 || req.body.size()>1024*1024 || req.headers.size()>16384)
      return JS_ThrowInternalError(ctx,"音源请求无效或过大");
    if (host.source) return defer(ctx,std::move(req));
    return jsResponse(ctx,host.fetch(req),false);
  } catch (const std::exception& error) {
    return JS_ThrowInternalError(ctx,"%s",error.what());
  }
}
JSValue digest(JSContext* ctx,JSValueConst,int argc,JSValueConst* args) {
  if (argc!=1) return JS_ThrowTypeError(ctx,"missing text");
  auto input=stringOf(ctx,args[0]);
  unsigned char bytes[16]{};
  BCRYPT_ALG_HANDLE provider{};
  BCRYPT_HASH_HANDLE hash{};
  bool ok=BCryptOpenAlgorithmProvider(&provider,BCRYPT_MD5_ALGORITHM,nullptr,0)>=0 &&
          BCryptCreateHash(provider,&hash,nullptr,0,nullptr,0,0)>=0 &&
          BCryptHashData(hash,reinterpret_cast<PUCHAR>(input.data()),static_cast<ULONG>(input.size()),0)>=0 &&
          BCryptFinishHash(hash,bytes,sizeof(bytes),0)>=0;
  if (hash) BCryptDestroyHash(hash);
  if (provider) BCryptCloseAlgorithmProvider(provider,0);
  if (!ok)
    return JS_ThrowInternalError(ctx,"摘要计算失败");
  std::string hex;
  for (unsigned char value:bytes) {
    constexpr char digits[]="0123456789abcdef";
    hex+=digits[value>>4]; hex+=digits[value&15];
  }
  return JS_NewStringLen(ctx,hex.data(),hex.size());
}

// No std/os module loader, filesystem, shell or Node bindings.
class Runtime {
 public:
  Runtime(const Fetch& fetch,std::stop_token stop,int seconds)
      :host{fetch,stop,Clock::now()+std::chrono::seconds(seconds)} {
    if (!rt) throw std::bad_alloc();
    JS_SetMemoryLimit(rt.get(),32*1024*1024);
    JS_SetCanBlock(rt.get(),false);
    JS_SetMaxStackSize(rt.get(),512*1024);
    JS_SetInterruptHandler(rt.get(),[](JSRuntime*,void* p)->int{
      return static_cast<Host*>(p)->expired();
    },&host);
    ctx.reset(JS_NewContext(rt.get()));
    if (!ctx) throw std::bad_alloc();
    auto* c=ctx.get();
    JS_SetContextOpaque(c,&host);
    auto global=JS_GetGlobalObject(c);
    JS_SetPropertyStr(c,global,"__http",JS_NewCFunction(c,http,"__http",5));
    JS_SetPropertyStr(c,global,"__delay",JS_NewCFunction(c,delay,"__delay",1));
    JS_SetPropertyStr(c,global,"__md5",JS_NewCFunction(c,digest,"__md5",1));
    JS_FreeValue(c,global);
  }
  ~Runtime(){JS_UpdateStackTop(rt.get());host.pending.clear();}
  void beginRequest(const Fetch& fetch,std::stop_token stop) {
    // The session lock guarantees exclusive VM access as the UI dispatches worker jobs.
    JS_UpdateStackTop(rt.get());
    host.stop=stop;
    host.fetch=fetch;
    host.requests=0;
    host.deadline=Clock::now()+std::chrono::seconds(20);
  }
  bool reusable() const {
    return !host.expired() && !hasNetworkJobs();
  }
  void put(const char* key,const std::string& value) {
    auto global=JS_GetGlobalObject(ctx.get());
    field(ctx.get(),global,key,value);
    JS_FreeValue(ctx.get(),global);
  }
  std::string run(std::string_view code,bool awaitResult=false) {
    auto* c=ctx.get();
    auto result=JS_Eval(c,code.data(),code.size(),"lx-source.js",JS_EVAL_TYPE_GLOBAL);
    if (JS_IsException(result)) fail();
    if (awaitResult) {
      while (JS_PromiseState(c,result)==JS_PROMISE_PENDING) {
        JSContext* job=nullptr;
        if (host.expired()) {
          JS_FreeValue(c,result);
          throw std::runtime_error(host.stop.stop_requested() ? "已取消" : "音源解析超时");
        }
        int status=JS_ExecutePendingJob(rt.get(),&job);
        if (status<0) { JS_FreeValue(c,result); fail(); }
        if (!status) {
          if (host.pending.empty()) {
            JS_FreeValue(c,result);
            throw std::runtime_error("音源没有完成初始化或返回播放地址");
          }
          try { pump(); }
          catch (...) { JS_FreeValue(c,result); throw; }
        }
      }
      auto state=JS_PromiseState(c,result);
      auto value=JS_PromiseResult(c,result);
      JS_FreeValue(c,result);
      result=value;
      if (state!=JS_PROMISE_FULFILLED) {
        auto error=stringOf(c,result);
        JS_FreeValue(c,result);
        throw std::runtime_error(error.substr(0,240));
      }
    }
    std::string value;
    if (!JS_IsUndefined(result) && !JS_IsObject(result)) value=stringOf(c,result);
    JS_FreeValue(c,result);
    return value;
  }
  void load(const Script& script) {
    if (script.code.empty() || script.code.size()>1024*1024) throw std::runtime_error("音源脚本为空或超过 1 MiB");
    host.source=true;
    put("__name",script.name);
    put("__script",script.code);
    run(bridgeScript);
    run(script.code);
  }
  void prepare() {
    run("__inspect()",true);
    // LX sources may emit inited before async discovery has updated their server address.
    const auto limit=Clock::now()+std::chrono::seconds(4);
    while (!host.expired() && Clock::now()<limit) {
      JSContext* job=nullptr;
      const int status=JS_ExecutePendingJob(rt.get(),&job);
      if (status<0) fail();
      if (status) continue;
      if (!hasNetworkJobs()) break;
      pump();
    }
  }
 private:
  bool hasNetworkJobs() const {
    return std::any_of(host.pending.begin(),host.pending.end(),[](const auto& p){
      return p->task.valid() || !p->request.url.empty();
    });
  }
  void pump() {
    auto* c=ctx.get();
    auto& jobs=host.pending;
    int active=0;
    for (auto& item:jobs) if (item->task.valid()) ++active;
    for (auto it=jobs.begin();it!=jobs.end();++it) {
      auto& item=**it;
      if (!item.task.valid() && !item.request.url.empty()) {
        if (active>=4) continue;
        item.task=std::async(std::launch::async,host.fetch,std::move(item.request));
        ++active;
      }
      if (item.task.valid() ? item.task.wait_for(std::chrono::seconds(0))!=std::future_status::ready
                            : item.wake>Clock::now()) continue;
      auto ready=std::move(*it);
      jobs.erase(it);
      JSValue value=JS_UNDEFINED;
      bool rejected=false;
      if (ready->task.valid()) {
        try {value=jsResponse(c,ready->task.get(),true);}
        catch (const std::exception& e) {
          value=JS_NewError(c);
          field(c,value,"message",e.what());
          rejected=true;
        }
      }
      if (JS_IsException(value)) fail();
      auto result=JS_Call(c,ready->callbacks[rejected],JS_UNDEFINED,1,&value);
      JS_FreeValue(c,value);
      if (JS_IsException(result)) fail();
      JS_FreeValue(c,result);
      return;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  [[noreturn]] void fail() {
    auto value=JS_GetException(ctx.get());
    auto error=stringOf(ctx.get(),value);
    JS_FreeValue(ctx.get(),value);
    throw std::runtime_error(host.expired() ? "音源运行超时" : error.substr(0,240));
  }
  Host host;
  std::unique_ptr<JSRuntime,decltype(&JS_FreeRuntime)> rt{JS_NewRuntime(),JS_FreeRuntime};
  std::unique_ptr<JSContext,decltype(&JS_FreeContext)> ctx{nullptr,JS_FreeContext};
};
}

std::vector<core::Track> search(const std::string& source,const std::string& query,unsigned page,
                               const Fetch& fetch,std::stop_token stop) {
  Runtime vm(fetch,stop,14);
  vm.put("__source",source);
  vm.put("__query",query);
  vm.put("__page",std::to_string(page));
  auto json=vm.run(searchScript);
  storage::SqliteCompat sql;
  if (!sql.openLibrary(":memory:")) throw std::runtime_error("无法打开搜索缓存");
  std::vector<core::Track> results;
  sql.execute("SELECT json_extract(value,'$.id'),json_extract(value,'$.name'),json_extract(value,'$.singer'),"
              "json_extract(value,'$.meta.albumName'),json_extract(value,'$.interval'),value FROM json_each(?)",
              {json},[&](const auto& r){
    results.push_back({"search:"+r[0],r[1],r[2],r[3],r[4],"",r[0],source=="wy-list"?"wy":source,r[5]});
  });
  return results;
}
CatalogPage searchPage(const std::string& source,const std::string& query,
                       unsigned page,const Fetch& fetch,std::stop_token stop) {
  if (source!="all") return {search(source,query,page,fetch,stop),{}};
  // One VM at a time. Keep provider order within a rank and retain alternate versions.
  constexpr std::array providers{"wy","kg","kw"};
  std::array<std::vector<core::Track>,providers.size()> lists;
  CatalogPage result;
  std::size_t ranks=0;
  for (std::size_t i=0;i<lists.size();++i) {
    if (stop.stop_requested()) throw std::runtime_error("已取消搜索");
    try {
      lists[i]=search(providers[i],query,page,fetch,stop);
      ranks=std::max(ranks,lists[i].size());
    } catch (const std::runtime_error&) {
      if (stop.stop_requested()) throw;
      result.unavailable.push_back(providers[i]);
    }
  }
  if (result.unavailable.size()==providers.size()) throw std::runtime_error("各平台暂时无法搜索，请检查网络或分平台重试");
  for (std::size_t i=0;i<ranks;++i)
    for (auto& list:lists) if (i<list.size()) result.tracks.push_back(std::move(list[i]));
  return result;
}
std::string inspect(const Script& script) {
  Fetch offline;
  Runtime vm(offline,{},3);
  vm.load(script);
  return vm.run("__inspect()",true);
}
struct SourceSession::Impl {
  Script script;
  std::timed_mutex mutex;
  std::unique_ptr<Runtime> runtime;
  struct Cached {
    std::string metadata,quality;
    Resolved value;
    Clock::time_point expires;
  };
  std::mutex cacheMutex;
  std::vector<Cached> cache;
  explicit Impl(Script s):script(std::move(s)){}
};
SourceSession::SourceSession(Script script):impl_(std::make_unique<Impl>(std::move(script))){}
SourceSession::~SourceSession()=default;
void SourceSession::clearCache() {
  std::lock_guard lock(impl_->cacheMutex);
  impl_->cache.clear();
}
Resolved SourceSession::resolvePlayback(const std::string& metadata,const std::string& quality,
                                        const Fetch& fetch,std::stop_token stop,
                                        const std::function<void(int)>& countdown) {
  try {
    return resolve(metadata,quality,fetch,stop);
  } catch (const std::runtime_error& error) {
    if (std::string_view(error.what()).find("HTTP 429")==std::string_view::npos) throw;
  }
  // Wait outside the VM lock. Do not restart the script or repeat the authentication burst.
  // The per-host Retry-After check still applies if the server requires a longer cooldown.
  std::condition_variable_any timer;
  std::mutex mutex;
  std::unique_lock lock(mutex);
  for (int seconds=60;seconds>0;--seconds) {
    if (stop.stop_requested()) throw std::runtime_error("已取消");
    countdown(seconds);
    timer.wait_for(lock,stop,std::chrono::seconds(1),[]{return false;});
  }
  countdown(0);
  return resolve(metadata,quality,fetch,stop);
}
std::string SourceSession::lyrics(const std::string& metadata,const Fetch& fetch,std::stop_token stop) {
  std::unique_lock lock(impl_->mutex,std::defer_lock);
  while (!lock.try_lock_for(std::chrono::milliseconds(40)))
    if (stop.stop_requested()) return {};
  if (stop.stop_requested()) return {};
  return invoke(metadata,"auto",fetch,stop,true);
}
// All callers hold the session lock while accessing QuickJS.
std::string SourceSession::invoke(const std::string& metadata,const std::string& quality,
                                  const Fetch& fetch,std::stop_token stop,bool lyric) {
  auto& vm=impl_->runtime;
  if (!vm) {
    auto initialized=std::make_unique<Runtime>(fetch,stop,15);
    initialized->load(impl_->script);
    initialized->prepare();
    vm=std::move(initialized);
  }
  vm->beginRequest(fetch,stop);
  std::string result;
  try {
    vm->put("__song",metadata);
    vm->put("__quality",quality);
    result=vm->run(lyric ? "__resolve('lyric')" : "__resolve()",true);
  } catch (...) {
    if (!vm->reusable()) vm.reset();
    throw;
  }
  if (!vm->reusable()) vm.reset();
  return result;
}
Resolved SourceSession::resolve(const std::string& metadata,const std::string& quality,
                               const Fetch& fetch,std::stop_token stop) {
  std::unique_lock lock(impl_->mutex,std::defer_lock);
  while (!lock.try_lock_for(std::chrono::milliseconds(40)))
    if (stop.stop_requested()) throw std::runtime_error("已取消");
  if (stop.stop_requested()) throw std::runtime_error("已取消");
  {
    std::lock_guard guard(impl_->cacheMutex);
    std::erase_if(impl_->cache,[](const auto& item){return item.expires<=Clock::now();});
    for (const auto& item:impl_->cache) {
      if (item.metadata==metadata && item.quality==quality)
        return {item.value.url,item.value.quality,true};
    }
  }
  auto result=invoke(metadata,quality,fetch,stop,false);
  auto sep=result.find('\n');
  if (sep==std::string::npos || sep>24) throw std::runtime_error("音源返回格式不正确");
  auto url=result.substr(sep+1);
  validateUrl(url);
  Resolved value{url,result.substr(0,sep)};
  // Keep a small in-memory cache for replay. Never put temporary URLs in playlists.
  if (!stop.stop_requested() && metadata.size()<=65536) {
    std::lock_guard guard(impl_->cacheMutex);
    if (impl_->cache.size()>=8) impl_->cache.erase(impl_->cache.begin());
    impl_->cache.push_back({metadata,quality,value,Clock::now()+std::chrono::minutes(5)});
  }
  return value;
}
Resolved resolve(const Script& script,const std::string& metadata,const std::string& quality,
                 const Fetch& fetch,std::stop_token stop) {
  return SourceSession(script).resolve(metadata,quality,fetch,stop);
}
}
