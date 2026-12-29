#include "platform/windows/window_layout.h"
#include <iostream>
#include <stdexcept>

using namespace lx::platform;
int main() {
  int cases=0;
  for (int width : {Layout::minWidth, 700, 800, 944, 1024, 1120, 1440, 1920}) {
    for (int height : {Layout::minHeight, 480, 640, 720, 900, 1080}) {
      for (int dpi : {96,120,144,168,192}) {
        for (auto page:{Page::Library,Page::Online,Page::Downloads,Page::Settings})
        for (auto browse:{Browse::Tracks,Browse::Playlists,Browse::Detail}) {
        if (page!=Page::Online && browse!=Browse::Tracks) continue;
        Layout l(width,height,page,browse);
        for (auto id:{Mode,Speaker}) {
          auto fly=l.flyout(id);
          if (fly.x<Layout::rail || fly.right()>width || fly.y<0 || fly.bottom()>l.box[id].y)
            throw std::runtime_error("flyout outside bounds");
        }
        l.box[Flyout]=l.art;
        l.box[Volume]=l.clock;
        auto px=[&](int value){return (value*dpi+48)/96;};
        for (int i=0;i<ControlCount;++i) {
          const Box& a=l.box[i];
          if (!a.w && !a.h) continue;
          if (a.x<0 || a.y<0 || a.w<=0 || a.h<=0 ||
              px(a.right())>px(width) || px(a.bottom())>px(height))
            throw std::runtime_error("control outside client area");
          for (int j=0;j<i;++j) {
            const Box& b=l.box[j];
            if (px(a.right())>px(b.x) && px(b.right())>px(a.x) &&
                px(a.bottom())>px(b.y) && px(b.bottom())>px(a.y))
              throw std::runtime_error("controls overlap");
          }
        }
        ++cases;
        }
      }
    }
  }
  std::cout << cases << " window size / DPI combinations passed\n";
}
