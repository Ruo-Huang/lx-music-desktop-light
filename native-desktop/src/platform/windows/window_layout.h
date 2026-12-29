#pragma once
#include <algorithm>
#include <array>

namespace lx::platform {
enum class Page { Library, Online, Downloads, Settings };
enum class Browse { Tracks, Playlists, Detail };
enum Control {
  Discover, LibraryTab, DownloadsTab, SettingsTab, Sources, Lists, Create, Import,
  ExportList, SortList, Duplicates, Rename, DeleteList, More, Search, Add, Folder, Up, Down, Remove,
  Combined, WY, TX, KG, KW, MG, Submit, Collect, Download, PrevPage, NextPage,
  TrackTab, PlaylistTab, Back, OpenDir, CoverSetting, LyricSetting, DesktopSetting,
  Songs, Previous, Play, Next, Status, Seek, Mode, Speaker, LyricButton,
  Flyout, ModeLoop, ModeRandom, ModeSequence, ModeSingle, ModeStop, Volume, ControlCount
};
struct Box {
  int x, y, w, h;
  int right() const { return x+w; }
  int bottom() const { return y+h; }
  bool contains(int a,int b) const {return a>=x && a<right() && b>=y && b<bottom();}
};
struct Layout {
  static constexpr int minWidth=680,minHeight=456,rail=66;
  int side, footer, left, right;
  Box art{},clock{};
  std::array<Box,ControlCount> box{};
  explicit Layout(int width,int height,Page page=Page::Library,Browse browse=Browse::Tracks) {
    int w=std::max(width,minWidth),h=std::max(height,minHeight);
    side=rail+(page==Page::Library ? std::clamp(w/6,154,230) : 0);
    left=side+20;
    right=w-20;
    footer=h-82;
    for(int i=Discover;i<=SettingsTab;++i) box[i]={0,70+(i-Discover)*60,rail,54};
    if(page==Page::Library){
      box[Create]={side-70,19,29,32};
      box[Import]={side-40,19,29,32};
      box[Lists]={rail+6,66,side-rail-12,footer-78};
      box[Search]={left,18,std::min(390,right-left-207),36};
      int i=0;
      for(auto id:{More,ExportList,SortList,Folder,Add}) box[id]={right-36-39*i++,18,36,36};
    }else if(page==Page::Online){
      box[TrackTab]={left,19,66,34};
      box[PlaylistTab]={left+68,19,94,34};
      if(browse!=Browse::Detail) {
        box[Search]={left+178,18,std::min(372,right-left-306),36};
        box[Submit]={box[Search].right(),18,38,36};
      }else box[Back]={left+175,18,36,36};
      box[Sources]={right-36,18,36,36};
      if(browse==Browse::Tracks)
        for(int i=Combined;i<=MG;++i) box[i]={left+(i-Combined)*59,65,56,30};
      if(browse!=Browse::Playlists) {
        box[Collect]={right-154,63,34,34};
        box[Download]={right-116,63,34,34};
      }
      box[PrevPage]={right-72,63,34,34};
      box[NextPage]={right-34,63,34,34};
    }else if(page==Page::Downloads){
      box[Search]={left,18,std::min(390,right-left-132),36};
      box[OpenDir]={right-36,18,36,36};
      box[Remove]={right-76,18,36,36};
      box[Download]={right-116,18,36,36};
    }else{
      int y=78;
      for (auto id:{Sources,CoverSetting,LyricSetting,DesktopSetting}) {
        box[id]={left,y,std::min(700,right-left),62};
        y+=68;
      }
    }
    if(page!=Page::Settings) box[Songs]={left,141,right-left,footer-149};
    box[Seek]={rail,footer-5,w-rail,10};
    art={rail+14,footer+13,56,56};
    int cursor=right;
    auto reserve=[&](Control id,int size){
      cursor-=size;
      box[id]={cursor,footer+44-size/2,size,size};
      cursor-=w<820?1:6;
    };
    reserve(Next,40); reserve(Play,46); reserve(Previous,40);
    cursor-=8;
    reserve(LyricButton,34); reserve(Mode,34); reserve(Speaker,34);
    clock={cursor-124,footer+28,120,32};
    box[Status]={art.right()+13,footer+12,clock.x-art.right()-20,60};
  }
  Box flyout(Control id) const {
    int w=id==Mode?210:172;
    return {box[id].x+box[id].w/2-w/2,footer-42,w,50};
  }
};
}
