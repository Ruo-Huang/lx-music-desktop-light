#pragma once
#include <algorithm>
#include <array>

namespace lx::platform {
// Layout uses device-independent pixels. The view scales each edge once at the current DPI.
enum Control {
  Discover, Sources, Lists, Create, Import, ExportList, SortList, Duplicates, Rename, DeleteList, Search, Add, Folder, Up, Down, Remove,
  Combined, WY, TX, KG, KW, MG, Submit, Collect, Download, PrevPage, NextPage,
  Songs, Previous, Play, Next, Status, Seek, Mode, Volume, ControlCount
};
struct Box {
  int x, y, w, h;
  int right() const { return x+w; }
  int bottom() const { return y+h; }
};
struct Layout {
  static constexpr int minWidth = 656, minHeight = 456;
  int side, footer, left, right;
  std::array<Box,ControlCount> box{};
  explicit Layout(int width, int height, bool online=false) {
    const int w = std::max(width,minWidth);
    side = std::clamp(w/5,150,232);
    footer = std::max(height,minHeight)-84;
    left = side+20;
    right = w-20;
    box[Discover] = {14,68,side-28,36};
    box[Sources] = {14,110,side-28,34};
    box[Lists] = {10,184,side-20,footer-184-104};
    box[Create] = {14,footer-92,side-28,34};
    box[Import] = {14,footer-50,side-28,34};
    box[SortList] = {right-334,24,66,32};
    box[Duplicates] = {right-262,24,58,32};
    box[ExportList] = {right-198,24,64,32};
    box[Rename] = {right-128,24,68,32};
    box[DeleteList] = {right-54,24,54,32};
    box[Remove] = {right-54,78,54,34};
    box[Down] = {right-114,78,54,34};
    box[Up] = {right-174,78,54,34};
    box[Folder] = {right-258,78,78,34};
    box[Add] = {right-350,78,86,34};
    box[Search] = {left,78,right-left-362,34};
    if (online) {
      for (auto id:{SortList,Duplicates,ExportList,Rename,DeleteList,Remove,Down,Up,Folder,Add})
        box[id]={};
      const int tabWidth=std::clamp((right-left-120)/6,56,74);
      for (int id=Combined;id<=MG;++id)
        box[id]={right-(MG-id+1)*tabWidth+4,24,tabWidth-4,32};
      box[Submit]={right-350,78,60,34};
      box[Collect]={right-284,78,82,34};
      box[Download]={right-196,78,56,34};
      box[PrevPage]={right-134,78,64,34};
      box[NextPage]={right-64,78,64,34};
    }
    box[Songs] = {left,157,right-left,footer-165};
    box[Previous] = {16,footer+24,52,36};
    box[Play] = {74,footer+21,60,42};
    box[Next] = {140,footer+24,52,36};
    box[Status] = {212,footer+12,w-394,26};
    box[Seek] = {206,footer+43,w-386,26};
    box[Mode] = {w-164,footer+9,146,30};
    box[Volume] = {w-128,footer+47,110,26};
  }
};
}
