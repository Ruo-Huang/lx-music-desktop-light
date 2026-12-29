#pragma once
#include "window_layout.h"
#include <gdiplus.h>
#include <initializer_list>

namespace lx::platform {
// Rasterize at the monitor's DPI so symbols don't depend on installed icon fonts.
inline void glyph(HDC dc,Control id,RECT r,COLORREF rgb,int variant=0) {
  using namespace Gdiplus;
  Graphics g(dc);
  g.SetSmoothingMode(SmoothingModeAntiAlias);
  REAL size=static_cast<REAL>(std::min(r.right-r.left,r.bottom-r.top));
  g.TranslateTransform((r.left+r.right-size)/2.f,(r.top+r.bottom-size)/2.f);
  g.ScaleTransform(size/24.f,size/24.f);
  Color color; color.SetFromCOLORREF(rgb);
  Pen p(color,1.85f);
  p.SetLineCap(LineCapRound,LineCapRound,DashCapRound);
  p.SetLineJoin(LineJoinRound);
  SolidBrush b(color);
  auto path=[&](std::initializer_list<Point> pts){ g.DrawLines(&p,pts.begin(),static_cast<int>(pts.size())); };
  auto dot=[&](int x,int y){g.FillEllipse(&b,x-2,y-2,4,4);};
  auto arrow=[&](int x,int y){path({{x-3,y-3},{x,y},{x-3,y+3}});};
  auto triangle=[&](int x) {
    Point pts[]={{x,4},{x+13,12},{x,20}};
    g.FillPolygon(&b,pts,3);
    g.DrawPolygon(&p,pts,3);
  };
  switch (id) {
    case Discover: case Submit:
      g.DrawEllipse(&p,3,3,14,14);path({{15,15},{21,21}});break;
    case LibraryTab:
      path({{3,16},{3,3},{16,3}});g.DrawRectangle(&p,7,7,14,14);
      path({{14,16},{14,11},{17,12}});dot(13,16);break;
    case DownloadsTab: case Download: case Import:
      if (variant) {g.FillRectangle(&b,5,5,14,14);break;}
      path({{12,3},{12,15}});path({{7,10},{12,15},{17,10}});
      path({{3,14},{3,20},{21,20},{21,14}});break;
    case SettingsTab:
      path({{7,3},{17,3},{22,12},{17,21},{7,21},{2,12},{7,3}});
      g.DrawEllipse(&p,8,8,8,8);break;
    case Sources:
      path({{3,6},{21,6}});path({{3,12},{21,12}});path({{3,18},{21,18}});
      dot(9,6);dot(16,12);dot(7,18);break;
    case SortList:
      path({{3,5},{13,5}});path({{3,11},{10,11}});path({{3,17},{8,17}});
      path({{17,5},{17,19}});path({{13,15},{17,19},{21,15}});break;
    case ExportList:
      path({{12,15},{12,3}});path({{7,8},{12,3},{17,8}});path({{3,13},{3,20},{21,20},{21,13}});break;
    case Create: case Add: case Collect:
      p.SetWidth(id==Collect ? 3.f:2.f);path({{12,4},{12,20}});path({{4,12},{20,12}});break;
    case OpenDir: case Control::Folder:
      path({{2,19},{2,5},{9,5},{11,8},{21,8},{21,19},{2,19}});break;
    case More:dot(5,12);dot(12,12);dot(19,12);break;
    case Remove:
      path({{3,6},{21,6}});path({{9,3},{15,3}});path({{5,6},{6,21},{18,21},{19,6}});
      path({{10,10},{10,17}});path({{14,10},{14,17}});break;
    case Back: case PrevPage: path({{15,5},{8,12},{15,19}});break;
    case NextPage:path({{9,5},{16,12},{9,19}});break;
    case Songs:
      p.SetWidth(2.5f);
      g.DrawArc(&p,3,3,18,18,180,180);path({{3,12},{3,19},{6,19},{6,12}});
      path({{21,12},{21,19},{18,19},{18,12}});break;
    case Lists:
      p.SetWidth(3.f);path({{5,9},{5,18}});path({{12,4},{12,18}});path({{19,7},{19,18}});break;
    case Previous: case Next:
      if (id==Previous) {g.TranslateTransform(24.f,0.f);g.ScaleTransform(-1.f,1.f);}
      triangle(3);p.SetWidth(3.5f);path({{20,5},{20,19}});break;
    case Play:
      if (variant==2) {g.FillRectangle(&b,5,5,14,14);break;}
      if (variant==1) {p.SetWidth(4.5f);path({{7,4},{7,20}});path({{17,4},{17,20}});}
      else triangle(6);
      break;
    case Speaker:
      path({{2,9},{6,9},{12,4},{12,20},{6,15},{2,15},{2,9}});
      if (variant==0) {path({{16,10},{21,15}});path({{16,15},{21,10}});}
      else {g.DrawArc(&p,9,6,8,12,-55,110);if (variant>45) g.DrawArc(&p,7,2,14,20,-50,100);}
      break;
    case ModeLoop: case ModeSingle:
      path({{3,11},{3,6},{20,6}});arrow(20,6);
      path({{21,13},{21,18},{4,18}});path({{7,15},{4,18},{7,21}});
      if (id==ModeSingle) path({{10,11},{12,9},{12,15}});break;
    case ModeRandom:
      path({{3,5},{6,5},{17,19},{21,19}});arrow(21,19);
      path({{3,19},{6,19},{9,15}});path({{14,9},{17,5},{21,5}});arrow(21,5);break;
    case ModeSequence:
      path({{3,5},{17,5}});path({{3,11},{17,11}});path({{3,18},{20,18}});arrow(20,18);break;
    case ModeStop:
      triangle(3);path({{18,7},{21,5},{21,19}});break;
    case Status:
      g.DrawEllipse(&p,2,2,20,20);g.DrawEllipse(&p,9,9,6,6);g.DrawArc(&p,5,5,14,14,193,73);break;
    default: break;
  }
}
}
