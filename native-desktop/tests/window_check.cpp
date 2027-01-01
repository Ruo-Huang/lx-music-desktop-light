// Explicit desktop smoke test. Exercise the production controls without a tray icon,
// global keys, the user's library, network access or synthetic OS input.
#include "../src/platform/windows/win32_app.cpp"
#include <iostream>
#include <psapi.h>

static void require(bool ok,const char* detail) {
  if (!ok) throw std::runtime_error(detail);
}
static COLORREF snapshot(const wchar_t* name,HWND window=mainWindow,POINT sample={}) {
  RedrawWindow(window,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);
  RECT r{};GetClientRect(window,&r);
  HDC dc=GetDC(window),buffer=CreateCompatibleDC(dc);
  HBITMAP bitmap=CreateCompatibleBitmap(dc,r.right,r.bottom);
  auto old=SelectObject(buffer,bitmap);
  if (window==mainWindow) require(PrintWindow(window,buffer,PW_CLIENTONLY|PW_RENDERFULLCONTENT),"print test window");
  else SendMessageW(window,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(buffer),PRF_CLIENT);
  auto color=GetPixel(buffer,sample.x,sample.y);
  SelectObject(buffer,old);
  CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
  {
    Gdiplus::Bitmap img(bitmap,nullptr);
    require(img.Save(name,&png,nullptr)==Gdiplus::Ok,"save snapshot");
  }
  DeleteObject(bitmap);
  DeleteDC(buffer);
  ReleaseDC(window,dc);
  return color;
}
#include "wallpaper_check.h"
static void verifySources(int port) {
  require(FindResourceW(nullptr,MAKEINTRESOURCEW(120),RT_DIALOG)!=nullptr,"source order resource");
  const std::vector<std::string> order{"z.js","a.js","c.js"};
  for (auto& name:order) library->setOption("online.script."+name,"throw Error('fixture "+name+"')");
  library->setSourceOrder(order,true);
  require(sourceOrder(true)==order && sourceOrder(false)==std::vector<std::string>{order[0]},"shared source order");
  Track t{"search:test","测试","","","","","song","wy",R"({"id":"wy_7","name":"test","source":"wy","meta":{"songId":7}})"};
  auto oldMode=playMode;
  playMode=PlayMode::None;
  auto wait=[&]{
    for (int i=0;i<500 && !lastFailure;++i) {
      MSG msg{};
      while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {TranslateMessage(&msg);DispatchMessageW(&msg);}
      tick(); Sleep(5);
    }
    require(lastFailure.has_value(),"failed source exhaustion");
    return lastFailure->details;
  };
  playTrack(t,"@search");
  auto report=wait();
  auto first=report.find(L"fixture z.js"),second=report.find(L"fixture a.js"),last=report.find(L"fixture c.js");
  require(first<second && second<last && last!=std::wstring::npos,"resolution failure follows saved order");
  // Enter the auto-skip interval and manually switch to a different first choice.
  auto oldSkip=prefs[P::SkipErrors];
  changeSetting(P::SkipErrors,1);
  playMode=PlayMode::ListLoop;
  playTrack(t,"@search");
  wait();
  require(skipAt && failedIds.contains(t.id),"auto-skip pending");
  library->setSourceOrder({order[1],order[2],order[0]},true);
  playMode=PlayMode::None;
  retryPlayback();
  require(!skipAt && current && !failedIds.contains(t.id),"manual retry clears auto-skip");
  auto retried=wait();
  require(retried.find(L"fixture a.js")<retried.find(L"fixture z.js"),"retry starts at selected source");
  library->setSourceOrder(order,true);
  changeSetting(P::SkipErrors,oldSkip);
  changeSetting(P::PlayFallback,0);
  playTrack(t,"@search");
  require(wait().find(L"fixture a.js")==std::wstring::npos,"single source mode");
  changeSetting(P::PlayFallback,1);
  playTrack(t,"@search");
  resetPlayer();
  jobs.shutdown();
  tick();
  require(!current && !lastFailure && !sourcePlan.next,"cancellation is not a fallback");
  if (port>0) {
    // Exercise a real Windows stream failure independently of script URL validation.
    current=t;
    playingList="@search";
    sourcePlan={order,1,t.onlineJson,"auto",{}};
    std::wstring url=L"http://127.0.0.1:"+std::to_wstring(port)+L"/missing";
    require(stream.start(url,0),"begin 404 stream");
    auto errors=wait();
    require(errors.find(L"fixture a.js")!=std::wstring::npos && errors.find(L"fixture c.js")!=std::wstring::npos &&
            errors.find(L"fixture z.js")==std::wstring::npos,"continue with next script after stream failure");
  }
  auto target=lists.front().id;
  require(storeInList(t,target) && !storeInList(t,target),"add search result to specific list and deduplicate");
  auto saved=library->tracks(target);
  require(!saved.empty() && storeInList(saved.back(),lists.back().id),"copy saved track to other list");
  for (auto& name:order) library->removeSource(name);
  cancelSourceJobs();
  playMode=oldMode;
  lastFailure.reset();
}
static void verifyDesktop() {
  auto old=prefs;
  auto h=g_shell.createLyrics(mainWindow);
  require(h!=nullptr,"lyric window");
  prefs[P::Primary]=0;
  prefs[P::HideFull]=0;
  g_shell.apply(prefs);
  SetWindowPos(h,nullptr,-4300,-3000,0,0,SWP_NOACTIVATE|SWP_NOSIZE|SWP_NOZORDER);
  changeSetting(P::Desktop,1);
  changeSetting(P::Opacity,80);
  changeSetting(P::LyricSize,30);
  changeSetting(P::Unsung,RGB(255,255,254));
  changeSetting(P::Sung,RGB(102,233,176));
  changeSetting(P::Shadow,RGB(20,37,33));
  g_shell.setLyrics(L"第一班车沿着海岸出发",L"The first bus sets off along the coast",5,true,.5,L"天色把远处的山描成浅蓝");
  g_shell.update(false);
  BYTE alpha{};
  require(GetLayeredWindowAttributes(h,nullptr,&alpha,nullptr) && alpha==204,"lyric opacity");
  RECT r{};GetClientRect(h,&r);
  auto hover=[&]{SendMessageW(h,WM_MOUSEMOVE,0,MAKELPARAM(24,12));};
  hover();
  snapshot(L"desktop-toolbar.png",h);
  auto click=[&](int i) {
    hover();
    SendMessageW(h,WM_LBUTTONUP,0,MAKELPARAM(r.right*(2*i+1)/18,12));
    MSG msg{};
    while (PeekMessageW(&msg,mainWindow,changePreference,changePreference,PM_REMOVE)) DispatchMessageW(&msg);
  };
  click(3);click(4);click(7);
  require(prefs[P::LyricSize]==32 && prefs[P::Opacity]==75 && !prefs[P::Top] &&
          !(GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TOPMOST),"toolbar size opacity and topmost");
  click(1);
  require(prefs[P::Lock] && (GetWindowLongPtrW(h,GWL_EXSTYLE)&WS_EX_TRANSPARENT),"lock click through");
  changeSetting(P::Lock,0);
  click(0);
  require(!IsWindowVisible(h),"close lyrics");
  g_shell.shutdown();
  prefs=old;
  g_shell.apply(prefs);
}
static void verifyPlayback() {
  auto dir=fs::current_path();
  auto path=dir/"window-sample.wav";
  {
    std::ofstream wav(path,std::ios::binary);
    auto number=[&](unsigned v,int size){ for (int i=0;i<size;++i) wav.put(static_cast<char>(v>>(8*i))); };
    unsigned bytes=44100*4*6;
    wav<<"RIFF";number(bytes+36,4);wav<<"WAVEfmt ";number(16,4);number(1,2);number(2,2);
    number(44100,4);number(44100*4,4);number(4,2);number(16,2);
    wav<<"data";number(bytes,4);wav<<std::string(bytes,'\0');
  }
  // A generated color swatch tests local cover selection and native bitmap decoding.
  {
    CLSID png{0x557cf406,0x1a04,0x11d3,{0x9a,0x73,0,0,0xf8,0x1e,0xf3,0x2e}};
    Gdiplus::Bitmap art(480,480);
    {
      Gdiplus::Graphics g(&art);
      g.ScaleTransform(6,6);
      g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
      g.Clear(Gdiplus::Color(39,131,125));
      Gdiplus::SolidBrush sun(Gdiplus::Color(253,208,126));
      g.FillEllipse(&sun,18,12,44,44);
      Gdiplus::SolidBrush waves(Gdiplus::Color(92,190,169));
      g.FillEllipse(&waves,-8,44,110,74);
    }
    require(art.Save(L"window-sample.png",&png,nullptr)==Gdiplus::Ok,"write cover");
  }
  std::ofstream(dir/"window-sample.lrc")<<"[offset:100]\n[00:00.10][00:02.10]本地歌词同步测试\n";
  auto song=songs.front();
  song.filePath=lx::storage::utf8Path(path);
  netCover=false;netLyrics=false;
  playDisplayed(song);
  require(current.has_value(),"local silence playback");
  for (int i=0;i<80 && (!cover || g_lyrics.empty() || !player.positionFrames());++i) {
    Sleep(40);tick();
  }
  require(g_lyrics.size()==2 && g_lyrics.front().first==0 && textOf(controls[Status])==L"本地歌词同步测试","local LRC");
  require(bool(cover),"local cover");
  auto bytes=encodeCover(cover);
  require(bytes.size()>8 && bytes.substr(1,3)=="PNG","encode download cover");
  require(player.positionFrames()>0 && clockLabel.find(L"00:06")!=std::wstring::npos,"WASAPI and clock");
  command(Play,BN_CLICKED);
  require(player.paused(),"pause");
  snapshot(L"playing.png");
  command(Status,BN_CLICKED);
  require(details && !IsWindowVisible(controls[Songs]),"open playback details");
  changeSetting(P::Drag,1);
  changeSetting(P::Align,0);
  auto mid=layout.footer/2;
  SendMessageW(mainWindow,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(px(760),mid));
  SendMessageW(mainWindow,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(px(760),mid-lyricGap));
  SendMessageW(mainWindow,WM_LBUTTONUP,0,MAKELPARAM(px(760),mid-lyricGap));
  Sleep(120);tick();
  require(player.paused() && player.positionFrames()==2*player.sampleRate(),"seek from dragged line");
  changeSetting(P::Align,1);
  auto savedLyrics=g_lyrics;
  g_lyrics.clear();
  const wchar_t* verses[]={L"海边的小城苏醒了",L"窗前还留着一小片星光",L"街角面包店亮起灯",L"第一班车沿着海岸出发",
    L"天色把远处的山描成浅蓝",L"白色的浪花追着车窗",L"下一站是晴天"};
  const wchar_t* translations[]={L"The little town by the sea wakes up",L"A little starlight lingers at the window",
    L"The corner bakery turns its lights on",L"The first bus sets off along the coast",L"The sky traces the hills in pale blue",
    L"White waves race the window",L"Next stop, sunshine"};
  for (int i=0;i<7;++i) g_lyrics.push_back({double(i),verses[i],translations[i],{},{}});
  detailLine=3;
  auto frame=DetailLayout(layout);
  auto action=[&](int i) {
    auto b=frame.actions[i];
    SendMessageW(mainWindow,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(px(b.x+10),px(b.y+10)));
    UpdateWindow(mainWindow);
  };
  snapshot(L"light-details.png");
  changeSetting(P::Wallpaper,1);
  require(!settings.wallpaper.image && library->option(Wallpaper::key).empty(),"restore default background");
  snapshot(L"details.png");
  require(detail.lineAt(frame.lyrics.x+5,frame.lyrics.y+frame.lyrics.h/2)==3,"visible lyric row");
  require(lyricText(g_lyrics,prefs,3)==std::wstring(verses[3])+L"\r\n"+translations[3] &&
          lyricText(g_lyrics,prefs).ends_with(translations[6]),"current and full lyric copy text");
  require(detailInfo()[0]==titleOf(song) && detailInfo()[1]==toWide(song.artist) &&
          detailInfo()[2]==toWide(song.album),"metadata copy fields");
  action(1);action(2);
  require(detail.frozen==3 && detail.left,"freeze / left align");
  tick();
  require(detail.frozen==3 && detailLine!=3,"frozen display independent of current line");
  SendMessageW(mainWindow,WM_MOUSEWHEEL,MAKEWPARAM(0,-120),0);
  require(detail.frozen==4 && player.paused(),"frozen scroll");
  SetWindowPos(mainWindow,nullptr,-4000,-3000,px(680),px(456),SWP_NOACTIVATE|SWP_NOZORDER);
  snapshot(L"details-small.png");
  SetWindowPos(mainWindow,nullptr,-4000,-3000,1100,676,SWP_NOACTIVATE|SWP_NOZORDER);
  action(1);action(2);
  require(detail.frozen==-1 && !detail.left,"unfreeze / restore align");
  action(1);
  clearMedia();
  require(detail.frozen<0 && detail.rows.empty(),"discard frozen view on track change");
  g_lyrics=std::move(savedLyrics);
  command(Status,BN_CLICKED);
  require(!details && detail.frozen==-1 && IsWindowVisible(controls[Songs]),"close playback details");
  runAction(Action::Toggle);
  settings.deadline=GetTickCount64()-1;
  tick();
  require(player.paused() && !settings.deadline,"sleep timer");
  changeSetting(P::Resume,1);
  remember();
  require(library->option("player.last").ends_with("|2"),"remember position");
  openFlyout(Mode);
  snapshot(L"preview.png");
  hideFlyout();
  resetPlayer();
}
static void stressPlayback() {
  auto song=songs.front();
  auto path=fs::temp_directory_path()/("lx-stress-"+std::to_string(GetTickCount64()));
  require(fs::create_directory(path),"isolated stress log folder");
  prefs.logDir=path.wstring();
  changeSetting(P::LogHistory,1);
  changeSetting(P::LogDuration,1);
  auto cycle=[&](int count) {
    for (int i=0;i<count;++i) {
      playTrack(song,activeList);
      require(player.sampleRate() && !player.failed(),"rapid start");
      for (int n=0;n<40;++n) {
        player.setPaused(n%2==0);
        player.seekFraction((n%9)/10.);
      }
      prefs[P::FontSize]=i%6;
      changeFonts();
      RedrawWindow(mainWindow,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN);
      require(!player.failed(),"rapid pause/seek");
    }
    for (int i=0;i<100 && (!cover || g_lyrics.empty() || !player.playedMs());++i) {
      Sleep(10);tick();
    }
    require(cover && g_lyrics.size()==2 && player.positionFrames() && !player.failed(),"final track");
    resetPlayer();
    jobs.shutdown();
    Sleep(100);
  };
  auto handles=[] { DWORD value{};require(GetProcessHandleCount(GetCurrentProcess(),&value),"handle count");return value; };
  auto gdi=[] { return GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS); };
  cycle(12);
  auto h=handles(),g=gdi();
  for (int i=1;i<=5;++i) {
    cycle(20);
    auto hh=handles(),gg=gdi();
    std::cout<<i*20<<" switches: handles "<<h<<" -> "<<hh<<", GDI "<<g<<" -> "<<gg<<std::endl;
    require(hh<=h+12 && gg<=g+4,"resource growth");
  }
  playbackLog.shutdown();
  require(!playbackLog.takeError(),"stress writer");
  auto count=[](const fs::path& file) {
    std::ifstream in(file);
    std::string line;
    int n=0;
    while (std::getline(in,line)) ++n;
    return n;
  };
  auto history=path/"lx-music-history.log",duration=path/"lx-music-duration.log";
  require(count(history)>0 && count(history)==count(duration),"stress history and duration pairs");
  fs::remove(history);
  fs::remove(duration);
  fs::remove(path);
  changeSetting(P::LogHistory,0);
  changeSetting(P::LogDuration,0);
  changeSetting(P::LogDirectory,1);
}
#include "playback_soak.h"
#include "source_failover.h"
int main(int argc,char** argv) try {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
  Gdiplus::GdiplusStartupInput input;
  ULONG_PTR token{};
  require(Gdiplus::GdiplusStartup(&token,&input,nullptr)==Gdiplus::Ok,"GDI+");
  if (argc>1 && std::string(argv[1])=="--cover") {
    Track sample{"","Symphony No. 5","Beethoven","","","",""};
    auto result=loadCover(sample,true,{});
    require(bool(result),"artwork lookup");
    std::cout<<"Remote album cover decoded"<<std::endl;
    result.reset();
    Gdiplus::GdiplusShutdown(token);
    CoUninitialize();
    return 0;
  }
  INITCOMMONCONTROLSEX common{sizeof(common),ICC_BAR_CLASSES|ICC_STANDARD_CLASSES|ICC_LISTVIEW_CLASSES};
  InitCommonControlsEx(&common);
  library=std::make_unique<lx::storage::PlaylistStore>(":memory:");
  for (const char* name:{"纯音乐","傍晚散步","咖啡馆里的午后","旅途随听","晴天播放列表"}) library->create(name);
  library->setOption("network.cover","0");
  library->setOption("network.lyrics","0");
  darkBrush=CreateSolidBrush(background);
  sideBrush=CreateSolidBrush(sidebar);
  footerBrush=CreateSolidBrush(footer);
  panelBrush=CreateSolidBrush(panel);
  WNDCLASSW wc{};
  wc.hInstance=GetModuleHandleW(nullptr);
  wc.lpfnWndProc=windowProc;
  wc.lpszClassName=L"LXWindowTest";
  wc.hbrBackground=darkBrush;
  RegisterClassW(&wc);
  mainWindow=CreateWindowExW(WS_EX_TOOLWINDOW,wc.lpszClassName,L"LX Native UI Check",WS_POPUP|WS_CLIPCHILDREN,
      -4000,-3000,1100,676,nullptr,nullptr,wc.hInstance,nullptr);
  require(mainWindow!=nullptr,"create window");
  prefs.load(*library);
  createControls();
  ShowWindow(mainWindow,SW_SHOWNOACTIVATE);
  require(!netCover && !netLyrics,"settings restore");
  bool live=argc==2 && std::string(argv[1])=="--live-tone";
  bool replay=(argc==3 || argc==4) && std::string(argv[1])=="--source-replay";
  if (live || replay || (argc>=4 && std::string(argv[1])=="--soak")) {
    if (live || replay) testSourceFailover(live,live ? 0 : std::stoi(argv[2]),replay && argc==4?std::stoi(argv[3]):1);
    else soakLocal(argv[2],std::stoi(argv[3]),argc>4?std::stoi(argv[4]):0);
    resetPlayer();
    jobs.shutdown();
    g_shell.shutdown();
    DestroyWindow(mainWindow);
    library.reset();
    Gdiplus::GdiplusShutdown(token);
    CoUninitialize();
    return 0;
  }
  for (int i=0;i<18;++i) {
    const char* names[]={"晴空下的风","海边散步","远方来的信","北岸微光","一段很长很长的歌曲标题，用来检查省略显示","The Sunday Train"};
    const char* artists[]={"林间小队","Riverside","山野","夏天乐团","山野与林间小队","Yun"};
    const char* albums[]={"风吹过山丘","海岸线","北方手记","湖边","夏日来信","Window Seat"};
    songs.push_back({std::to_string(i),names[i%6],artists[i%6],albums[i%6],"03:45","","",i%2?"wy":"local"});
  }
  current=songs[1];
  filter(current->id);
  status(L"沿着海岸，一路向北");
  updateClock(L"01:24 / 03:45");
  SetWindowTextW(controls[Play],L"暂停");
  SendMessageW(controls[Seek],TBM_SETPOS,TRUE,370);
  snapshot(L"library.png");
  verifyWallpaper();
  SendMessageW(controls[Mode],WM_MOUSEMOVE,0,0);
  require(fly==Mode && IsWindowVisible(controls[ModeStop]),"open modes");
  snapshot(L"modes.png");
  wchar_t caption[128]{};
  TOOLINFOW tip{};
  tip.cbSize=TTTOOLINFOW_V2_SIZE;
  tip.hwnd=mainWindow;
  tip.uId=reinterpret_cast<UINT_PTR>(controls[ModeRandom]);
  tip.uFlags=TTF_IDISHWND;
  tip.lpszText=caption;
  SendMessageW(tips,TTM_GETTEXTW,128,reinterpret_cast<LPARAM>(&tip));
  std::cout<<"Registered tooltips: "<<SendMessageW(tips,TTM_GETTOOLCOUNT,0,0)<<", mode: "<<utf8(caption)<<std::endl;
  require(std::wstring(caption)==L"列表随机","Chinese mode tooltip");
  for (int i=ModeLoop;i<=ModeStop;++i) {
    openFlyout(Mode);
    SendMessageW(controls[i],BM_CLICK,0,0);
    require(int(library->playMode())==i-ModeLoop && fly==ControlCount,"switch mode");
  }
  SendMessageW(controls[Speaker],WM_MOUSEMOVE,0,0);
  require(fly==Speaker && IsWindowVisible(controls[Volume]),"show volume");
  SendMessageW(controls[Volume],WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(60,12));
  SendMessageW(controls[Volume],WM_LBUTTONUP,0,MAKELPARAM(60,12));
  require(volume()>0.3f && volume()<0.5f,"set volume");
  snapshot(L"volume.png");
  command(SettingsTab,BN_CLICKED);
  require(page==Page::Settings && fly==ControlCount && !IsWindowVisible(controls[Songs]),"settings");
  resetPlayer();
  changeSetting(P::NetCover,1);
  require(netCover && !netLyrics,"network switches");
  snapshot(L"settings.png");
  auto click=[](int x,int y) {
    SendMessageW(settings.window,WM_LBUTTONUP,0,MAKELPARAM(px(x),px(y)));
    UpdateWindow(settings.window);
  };
  SendMessageW(settings.window,WM_MOUSEWHEEL,MAKEWPARAM(0,-2400),0);
  UpdateWindow(settings.window);
  RECT client{};
  GetClientRect(settings.window,&client);
  auto height=MulDiv(client.bottom,96,dpi);
  click(266,height-105);
  click(266,height-67);
  require(prefs[P::LogHistory] && prefs[P::LogDuration] &&
          library->option("log.history")=="1" && library->option("log.duration")=="1","log controls");
  snapshot(L"log-settings.png");
  click(266,height-105);
  click(266,height-67);
  require(!prefs[P::LogHistory] && !prefs[P::LogDuration],"disable logs");
  click(44,70);
  require(settings.section==int(Section::Player),"playback settings page");
  click(266,80);
  require(prefs[P::AutoPlay] && library->option("player.auto")=="1","click and save");
  click(266,80);
  snapshot(L"player-settings.png");
  click(44,211);
  require(settings.section==int(Section::Download),"download settings page");
  snapshot(L"download-settings.png");
  SendMessageW(settings.window,WM_MOUSEWHEEL,MAKEWPARAM(0,-1200),0);
  UpdateWindow(settings.window);
  snapshot(L"embed-settings.png");
  click(44,250);
  require(settings.section==int(Section::Keys),"key settings page");
  snapshot(L"key-settings.png");
  // Disable the real global registrations before exercising the capture path.
  changeSetting(P::GlobalKeys,0);
  SendMessageW(mainWindow,captureKey,int(Action::Rewind),0);
  MSG key{};
  key.message=WM_KEYDOWN;
  key.wParam=VK_F9;
  key.hwnd=settings.window;
  require(keyDown(key) && prefs.keys[int(Action::Rewind)]==VK_F9 &&
          library->option("local.rewind")==std::to_string(VK_F9),"assign key");
  SendMessageW(mainWindow,captureKey,int(Action::Rewind),0);
  key.wParam=VK_DELETE;
  require(keyDown(key) && !prefs.keys[int(Action::Rewind)],"clear key");
  changeSetting(P::LocalKeys,0);
  key.wParam=VK_F5;
  require(!keyDown(key),"disable local key");
  changeSetting(P::LocalKeys,1);
  settings.select(int(Section::Desktop));
  snapshot(L"desktop-settings.png");
  settings.select(int(Section::Detail));
  snapshot(L"detail-settings.png");
  int v=int(volume()*100);
  runAction(Action::Louder);
  require(int(volume()*100)==v+5,"volume action");
  runAction(Action::Mute);
  require(volume()==0,"mute");
  runAction(Action::Mute);
  require(int(volume()*100)==v+5,"unmute");
  settings.select(0);
  library->recordDownload(songs[1],fs::current_path()/"window-sample.wav");
  command(DownloadsTab,BN_CLICKED);
  require(page==Page::Downloads && !onlineView,"downloads");
  require(displayed().size()==1 && displayed().front().source=="local","download history");
  SendMessageW(controls[Songs],LB_SETCURSEL,0,0);
  command(Remove,BN_CLICKED);
  require(downloaded.empty() && library->downloads().empty(),"remove record");
  command(Discover,BN_CLICKED);
  require(onlineView && browse==Browse::Tracks,"online");
  snapshot(L"online.png");
  command(PlaylistTab,BN_CLICKED);
  require(browsingLists() && !IsWindowVisible(controls[Download]),"playlist search");
  command(LibraryTab,BN_CLICKED);
  require(page==Page::Library && visible.size()==18,"restore list");
  SetWindowPos(mainWindow,nullptr,-4000,-3000,680,456,SWP_NOACTIVATE|SWP_NOZORDER);
  snapshot(L"small.png");
  SetWindowPos(mainWindow,nullptr,-4000,-3000,1100,676,SWP_NOACTIVATE|SWP_NOZORDER);
  verifyDesktop();
  verifyPlayback();
  auto wav=fs::current_path()/"window-sample.wav";
  library->addFiles(activeList,{wav});
  reloadTracks();
  changeSetting(P::NetCover,0);
  changeSetting(P::NetLyrics,0);
  changeSetting(P::AutoPlay,0);
  if (argc>1 && std::string(argv[1])=="--stress") {
    awaitWallpaper(L"window-bg.png");
    require(bool(settings.wallpaper.image),"wallpaper during stress");
    stressPlayback();
    changeSetting(P::Wallpaper,1);
  }
  library->setOption("player.last",activeList+"|"+songs.front().id+"|3");
  restorePlayback();
  require(current && pendingSeek==3 && !player.sampleRate(),"restore without autoplay");
  playOrPause();
  Sleep(260);tick();
  require(player.positionFrames()>=3*player.sampleRate(),"resume from saved position");
  resetPlayer();
  auto folder=fs::temp_directory_path()/("lx-playback-"+std::to_string(GetTickCount64()));
  require(fs::create_directory(folder),"isolated log directory");
  prefs.logDir=folder.wstring();
  changeSetting(P::LogHistory,1);
  changeSetting(P::LogDuration,1);
  changeSetting(P::AutoPlay,1);
  restorePlayback();
  Sleep(260);tick();
  require(current && player.positionFrames()>0,"autoplay");
  resetPlayer();
  playbackLog.shutdown();
  for (auto name:{"lx-music-history.log","lx-music-duration.log"}) {
    auto file=folder/name;
    {
      std::ifstream log(file);
      std::string line;
      require(bool(std::getline(log,line)) && line.ends_with(songs.front().title) &&
              !std::getline(log,line),"one log line per playback");
    }
    fs::remove(file);
  }
  fs::remove(folder);
  changeSetting(P::LogHistory,0);
  changeSetting(P::LogDuration,0);
  changeSetting(P::LogDirectory,1);
  require(prefs.logDirectory()==fs::temp_directory_path(),"reset log path");
  playMode=PlayMode::ListLoop;
  songs.insert(songs.begin(),Track{"missing","missing","","","","nonexistent.wav",""});
  playDisplayed(songs.front());
  require(skipAt!=0,"delayed skip on error");
  skipAt=GetTickCount64()-1;tick();
  require(current && current->id!=songs.front().id && player.sampleRate(),"advance after error");
  resetPlayer();
  jobs.shutdown();
  verifySources(argc==3 && std::string(argv[1])=="--stream-check"?std::stoi(argv[2]):0);
  jobs.shutdown();
  DestroyWindow(mainWindow);
  library.reset();
  Gdiplus::GdiplusShutdown(token);
  CoUninitialize();
  std::cout<<"Win32 window checks passed\n";
  return 0;
} catch (const std::exception& e) {
  std::cerr<<e.what()<<std::endl;
  return 1;
}
