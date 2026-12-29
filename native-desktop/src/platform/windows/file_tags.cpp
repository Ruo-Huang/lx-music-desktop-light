#include "storage/playlist_store.h"
#include <windows.h>
#include <shobjidl.h>
#include <initguid.h>
#include <propkey.h>
#include <propvarutil.h>
#include <memory>

namespace lx::storage {
Track readFileTags(const std::filesystem::path& path) {
  Track tags;
  IPropertyStore* raw=nullptr;
  if (FAILED(SHGetPropertyStoreFromParsingName(path.c_str(),nullptr,GPS_BESTEFFORT,IID_PPV_ARGS(&raw))))
    return tags;
  std::unique_ptr<IPropertyStore,void(*)(IPropertyStore*)> properties(raw,[](IPropertyStore* p){p->Release();});
  auto get=[&](const PROPERTYKEY& key) {
    PROPVARIANT value{};
    std::string result;
    if (SUCCEEDED(properties->GetValue(key,&value))) {
      PWSTR text=nullptr;
      if (SUCCEEDED(PropVariantToStringAlloc(value,&text)) && text) {
        result=utf8Path(text);
        CoTaskMemFree(text);
      }
    }
    PropVariantClear(&value);
    return result;
  };
  tags.title=get(PKEY_Title);
  tags.artist=get(PKEY_Music_Artist);
  tags.album=get(PKEY_Music_AlbumTitle);
  PROPVARIANT duration{};
  if (SUCCEEDED(properties->GetValue(PKEY_Media_Duration,&duration)) && duration.vt==VT_UI8) {
    auto s=duration.uhVal.QuadPart/10000000;
    tags.duration=(s<600 ? "0" : "")+std::to_string(s/60)+(s%60<10 ? ":0" : ":")+std::to_string(s%60);
  }
  PropVariantClear(&duration);
  return tags;
}
}
