// Included by window_check.cpp. All fixtures are generated in the test directory.
static void makeWallpaper() {
  using namespace Gdiplus;
  Bitmap image(2400,1400);
  {
    Graphics g(&image);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    LinearGradientBrush sky(Point(0,0),Point(0,1100),Color(83,170,197),Color(255,220,169));
    g.FillRectangle(&sky,0,0,2400,1400);
    SolidBrush sun(Color(255,244,179)),ridgeColor(Color(87,159,159)),hillColor(Color(27,104,109));
    g.FillEllipse(&sun,1510,220,410,410);
    Point ridge[]={{0,570},{330,430},{700,710},{970,530},{1310,810},{1890,510},{2400,800},{2400,1400},{0,1400}};
    g.FillPolygon(&ridgeColor,ridge,int(std::size(ridge)));
    Point hills[]={{0,635},{780,940},{1170,770},{1560,990},{2400,540},{2400,1400},{0,1400}};
    g.FillPolygon(&hillColor,hills,int(std::size(hills)));
  }
  CLSID encoder{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
  require(image.Save(L"window-bg.png",&encoder,nullptr)==Ok,"save PNG");
  Bitmap dark(64,128);
  { Graphics g(&dark); g.Clear(Color(0,0,0)); }
  require(dark.Save(L"深色背景.png",&encoder,nullptr)==Ok,"save dark PNG");
  encoder.Data1=0x557cf401;
  require(image.Save(L"window-bg.jpg",&encoder,nullptr)==Ok,"save JPEG");
  encoder.Data1=0x557cf400;
  require(image.Save(L"window-bg.bmp",&encoder,nullptr)==Ok,"save BMP");
}
static void awaitWallpaper(const wchar_t* path) {
  importWallpaper(path);
  for (int i=0;i<500 && settings.importing;++i) {Sleep(10);jobs.poll();}
  require(!settings.importing,"wallpaper job timeout");
}
static void verifyWallpaper() {
  require(lightIcon(48) && SendMessageW(mainWindow,WM_GETICON,ICON_SMALL,0),"Light icons");
  makeWallpaper();
  for (auto path:{L"window-bg.jpg",L"window-bg.bmp",L"window-bg.png"}) {
    awaitWallpaper(path);
    BITMAP b{};
    require(settings.wallpaperError.empty() && settings.wallpaper.image &&
            GetObjectW(settings.wallpaper.image.get(),sizeof(b),&b),"wallpaper import");
    require(b.bmWidth<=1440 && b.bmHeight<=1440 && b.bmWidth*b.bmHeight<=1000000 &&
            std::abs(7*b.bmWidth-12*b.bmHeight)<12,"bounded, proportional wallpaper");
  }
  auto stored=library->option(Wallpaper::key);
  require(!stored.empty(),"wallpaper saved");
  Wallpaper copy;
  copy.restore(stored);
  require(bool(copy.image),"wallpaper restore from library");
  copy.restore("bad image");
  require(!copy.image,"ignore invalid saved wallpaper");
  auto old=settings.wallpaper.image.get();
  importWallpaper(L"window-bg.jpg");
  changeSetting(P::Wallpaper,1);
  jobs.shutdown();
  require(!settings.importing && settings.wallpaper.image.get()==old,"cancel replace");
  std::ofstream("broken-bg.png")<<"not a PNG";
  awaitWallpaper(L"broken-bg.png");
  require(!settings.wallpaperError.empty() && settings.wallpaper.image.get()==old &&
          library->option(Wallpaper::key)==stored,"preserve previous image on error");
  awaitWallpaper(L"window-bg.png");
  require(settings.wallpaperError.empty(),"recovery from invalid file");
  command(SettingsTab,BN_CLICKED);
  settings.select(0);
  UpdateWindow(settings.window);
  SendMessageW(settings.window,WM_LBUTTONUP,0,MAKELPARAM(px(372),px(345)));
  require(prefs[P::WallpaperOpacity]==2,"click wallpaper opacity");
  snapshot(L"light-settings.png");
  command(LibraryTab,BN_CLICKED);
  Preferences check;
  check.load(*library);
  require(check[P::WallpaperOpacity]==2,"remember wallpaper opacity");
  auto list=controls[Songs];
  auto box=layout.box[Songs];
  POINT sample{px(box.x+4),px(box.y+12)};
  auto pixel=snapshot(L"light-library.png",mainWindow,sample);
  require(pixel!=CLR_INVALID && pixel!=background,"wallpaper behind rows");
  SendMessageW(list,LB_SETTOPINDEX,3,0);
  require(snapshot(L"light-scrolled.png",mainWindow,sample)==pixel,"scroll list without moving background");
  SendMessageW(list,LB_SETTOPINDEX,0,0);
  awaitWallpaper(L"深色背景.png");
  require(settings.wallpaperError.empty(),"Unicode image path");
  changeSetting(P::WallpaperOpacity,3);
  changeSetting(P::FontSize,5);
  auto dark=snapshot(L"light-dark.png",mainWindow,sample);
  require(GetRValue(dark)>=152 && GetRValue(dark)<=154,"40% opacity on black");
  changeSetting(P::FontSize,2);
  changeSetting(P::WallpaperOpacity,2);
  settings.wallpaper.restore(stored);
  library->setOption(Wallpaper::key,stored);
  repaintWallpaper();
}
