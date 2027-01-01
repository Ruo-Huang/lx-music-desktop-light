#include "wallpaper.h"
#include "base64.h"
#include <shlwapi.h>
#include <gdiplus.h>
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace lx::platform {
namespace {
constexpr unsigned maxSide=1440, maxPixels=1000000;
CoverImage bitmap(Gdiplus::Bitmap& source) {
  HBITMAP result{};
  if (source.GetHBITMAP(Gdiplus::Color(255,255,255),&result)!=Gdiplus::Ok) return {};
  return CoverImage(result,[](HBITMAP b){DeleteObject(b);});
}
// Apply the camera's EXIF orientation to the small copy, never the full photo.
Gdiplus::RotateFlipType orientation(Gdiplus::Bitmap& source) {
  using namespace Gdiplus;
  constexpr RotateFlipType turns[]{RotateNoneFlipNone,RotateNoneFlipX,Rotate180FlipNone,Rotate180FlipX,
                                   Rotate90FlipX,Rotate90FlipNone,Rotate270FlipX,Rotate270FlipNone};
  UINT size=source.GetPropertyItemSize(PropertyTagOrientation);
  if (size>=sizeof(PropertyItem) && size<=1024) {
    alignas(PropertyItem) BYTE data[1024]{};
    auto item=reinterpret_cast<PropertyItem*>(data);
    if (source.GetPropertyItem(PropertyTagOrientation,size,item)==Ok &&
        item->type==PropertyTagTypeShort && item->length==2 && item->value) {
      auto n=*static_cast<const USHORT*>(item->value);
      if (n>=1 && n<=8) return turns[n-1];
    }
  }
  return RotateNoneFlipNone;
}
}
Wallpaper::Import Wallpaper::prepare(const std::filesystem::path& path) {
  using namespace Gdiplus;
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path,ec)) throw std::runtime_error("无法读取背景图片");
  if (std::filesystem::file_size(path,ec)>32*1024*1024)
    throw std::runtime_error("请选择不超过 32 MB 的背景图片");
  Bitmap source(path.c_str());
  GUID format{};
  auto w=source.GetWidth(),h=source.GetHeight();
  if (!w || !h || source.GetRawFormat(&format)!=Ok ||
      (format!=ImageFormatJPEG && format!=ImageFormatPNG && format!=ImageFormatBMP))
    throw std::runtime_error("请选择有效的 JPG、PNG 或 BMP 图片");
  if (w>16384 || h>16384 || uint64_t(w)*h>40000000)
    throw std::runtime_error("图片分辨率过高，请先缩小到 4000 万像素以内，单边不超过 16384 像素");
  double scale=std::min({1.,double(maxSide)/std::max(w,h),std::sqrt(double(maxPixels)/(w*h))});
  int width=std::max(1,int(w*scale)),height=std::max(1,int(h*scale));
  Bitmap small(width,height,PixelFormat32bppRGB);
  {
    Graphics g(&small);
    g.Clear(Color(255,255,255));
    g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
    ImageAttributes borders;
    borders.SetWrapMode(WrapModeTileFlipXY);
    if (g.DrawImage(&source,Rect(0,0,width,height),0,0,INT(w),INT(h),UnitPixel,&borders)!=Ok)
      throw std::runtime_error("无法解码背景图片");
  }
  auto turn=orientation(source);
  if (turn!=RotateNoneFlipNone && small.RotateFlip(turn)!=Ok) throw std::runtime_error("无法旋转背景图片");
  auto image=bitmap(small);
  auto png=encodeCover(image);
  auto data=png.empty() ? std::string{} : b64(png,true);
  if (data.empty()) throw std::runtime_error("无法保存背景图片");
  return {std::move(image),std::move(data)};
}
void Wallpaper::restore(const std::string& encoded) {
  image.reset();
  if (encoded.empty() || encoded.size()>6*1024*1024) return;
  auto bytes=b64(encoded,false);
  if (!bytes.starts_with("\x89PNG\r\n\x1a\n")) return;
  auto raw=SHCreateMemStream(reinterpret_cast<const BYTE*>(bytes.data()),UINT(bytes.size()));
  if (!raw) return;
  std::unique_ptr<IStream,void(*)(IStream*)> stream(raw,[](IStream* s){s->Release();});
  Gdiplus::Bitmap small(stream.get());
  auto w=small.GetWidth(),h=small.GetHeight();
  if (w && h && w<=maxSide && h<=maxSide && w*h<=maxPixels) image=bitmap(small);
}
void Wallpaper::paint(HDC dc,const Preferences& prefs,HWND child) const {
  if (!image) return;
  auto r=area;
  if (child) MapWindowPoints(GetParent(child),child,reinterpret_cast<POINT*>(&r),2);
  int w=r.right-r.left,h=r.bottom-r.top;
  BITMAP b{};
  if (w<=0 || h<=0 || !RectVisible(dc,&r) || !GetObjectW(image.get(),sizeof(b),&b)) return;
  int sw=std::min<int>(b.bmWidth,std::max(1,MulDiv(b.bmHeight,w,h)));
  int sh=std::min<int>(b.bmHeight,std::max(1,MulDiv(b.bmWidth,h,w)));
  auto src=CreateCompatibleDC(dc);
  if (!src) return;
  auto old=SelectObject(src,image.get());
  if (old) {
    BYTE alpha=BYTE(MulDiv(prefs[P::WallpaperOpacity]+1,255,10));
    GdiAlphaBlend(dc,r.left,r.top,w,h,src,(b.bmWidth-sw)/2,(b.bmHeight-sh)/2,sw,sh,
                  {AC_SRC_OVER,0,alpha,0});
    SelectObject(src,old);
  }
  DeleteDC(src);
}
}
