// Opt-in. Use the production message pump and render both windows off screen.
// Output anonymous counters only. Never export the imported tracks or their paths.
static HWND prepareSoak() {
  SendMessageW(controls[Volume],TBM_SETPOS,TRUE,0);
  require(volume()==0 && !netCover && !netLyrics,"isolated audio test");
  prefs[P::Awake]=prefs[P::Primary]=prefs[P::HideFull]=prefs[P::Top]=0;
  auto h=g_shell.createLyrics(mainWindow);
  require(h!=nullptr,"create desktop lyrics");
  g_shell.apply(prefs);
  SetWindowPos(h,nullptr,-4000,-3000,0,0,SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOZORDER);
  prefs[P::Desktop]=1;
  g_shell.apply(prefs);
  require(IsWindowVisible(h),"show desktop lyrics");
  return h;
}
static void pumpSoak() {
  MSG msg{};
  while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
    require(msg.message!=WM_QUIT,"unexpected shutdown");
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  MsgWaitForMultipleObjects(0,nullptr,FALSE,15,QS_ALLINPUT);
}
// DWM may cull windows outside the monitor. Exercise real paint handlers without
// showing the user's artwork or retaining any screenshots or measurement DCs.
static void renderSoak(HWND window) {
  RECT r{};
  GetClientRect(window,&r);
  HDC dc=GetDC(window),buffer=CreateCompatibleDC(dc);
  auto bitmap=CreateCompatibleBitmap(dc,r.right,r.bottom);
  auto original=SelectObject(buffer,bitmap);
  bool ok=original!=nullptr;
  if (ok) {
    if (window==mainWindow) ok=PrintWindow(window,buffer,PW_CLIENTONLY|PW_RENDERFULLCONTENT);
    else SendMessageW(window,WM_PRINTCLIENT,reinterpret_cast<WPARAM>(buffer),PRF_CLIENT);
    SelectObject(buffer,original);
  }
  DeleteObject(bitmap);
  DeleteDC(buffer);
  ReleaseDC(window,dc);
  require(ok,"render failed");
}
static void sampleSoak(ULONGLONG ms,int switches,int errors,int fallback) {
  HANDLE self=GetCurrentProcess();
  PROCESS_MEMORY_COUNTERS_EX m{};
  m.cb=sizeof(m);
  DWORD handles{};
  require(GetProcessMemoryInfo(self,reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m),sizeof(m)) &&
          GetProcessHandleCount(self,&handles),"resource counters");
  FILETIME start,exit,kernel,user;
  require(GetProcessTimes(self,&start,&exit,&kernel,&user),"process time");
  auto cpu=[](FILETIME t){return ((ULONGLONG(t.dwHighDateTime)<<32)+t.dwLowDateTime)/10000;};
  std::cout<<ms<<','<<switches<<','<<errors<<','<<fallback<<','<<m.WorkingSetSize/1024<<','<<m.PrivateUsage/1024
           <<','<<m.PeakWorkingSetSize/1024<<','<<handles<<','<<GetGuiResources(self,GR_GDIOBJECTS)
           <<','<<GetGuiResources(self,GR_USEROBJECTS)<<','<<cpu(kernel)+cpu(user)<<','<<g_lyrics.size()
           <<','<<int(bool(cover))<<','<<detail.rows.size()<<','
           <<(stream.active()?stream.playedMs():player.playedMs())<<std::endl;
}
static void soakLocal(const fs::path& path,int seconds,int interval) {
  require(seconds>0 && interval>=0,"soak duration");
  library->importFile(path);
  reloadLists();
  require(!songs.empty() && std::all_of(songs.begin(),songs.end(),[](auto& s){return s.source=="local";}),
          "expected local tracks");
  auto h=prepareSoak();
  playMode=PlayMode::ListLoop;
  prefs[P::SkipErrors]=1;
  std::cout<<"ms,starts,errors,synthetic_lyrics,ws_kib,private_kib,peak_ws_kib,handles,gdi,user,cpu_ms,lines,cover,rows,played_ms"<<std::endl;
  playDisplayed(songs.front());
  showDetails(true);
  auto start=GetTickCount64(),last=start,progress=start,next=start+1000,frame=start;
  std::string previous;
  int starts=0,errors=0,synthetic=0,painted=0;
  std::vector<bool> heard(songs.size()),missing(songs.size());
  size_t index=0;
  int natural=0;
  uint64_t played=0;
  require(SetTimer(mainWindow,1,200,nullptr)!=0,"timer");
  for (;;) {
    pumpSoak();
    auto now=GetTickCount64();
    require(current && details && IsWindowVisible(h) && IsWindowVisible(mainWindow),"both windows open");
    if (previous!=current->id) {
      if (starts>=int(songs.size())) ++natural;
      previous=current->id;
      auto it=std::find_if(songs.begin(),songs.end(),[&](const auto& t){return t.id==previous;});
      require(it!=songs.end(),"current track outside playlist");
      index=size_t(it-songs.begin());
      played=0;
      ++starts;
      last=now;
    }
    if (skipAt && !missing[index]) {missing[index]=true;++errors;}
    // Keep both render paths exercised even for tracks without timed metadata.
    if (!skipAt && !jobs.busy(Task::Lyrics) && g_lyrics.empty()) {
      for (int i=0;i<300;++i)
        g_lyrics.push_back({double(i*2),L"同步测试 "+std::to_wstring(i),L"Line "+std::to_wstring(i),{},{}});
      ++synthetic;
    }
    auto clock=player.playedMs();
    if (clock>played) {played=clock;progress=now;heard[index]=true;}
    require(now-progress<10000,"playback stalled");
    if (now>=frame) {
      renderSoak(mainWindow);
      renderSoak(h);
      if (!g_lyrics.empty()) {
        require(!detail.rows.empty(),"detail lyrics were not drawn");
        ++painted;
      }
      frame=now+200;
    }
    if (now>=next || now-start>=seconds*1000ULL) {
      sampleSoak(now-start,starts,errors,synthetic);
      next=now+5000;
    }
    if (now-start>=seconds*1000ULL) break;
    // After traversing the list once, allow natural endings for the remaining time.
    if (interval && starts<int(songs.size()) && !skipAt && now-last>=interval*1000ULL) {
      step(Advance::Next);
      last=now;
    }
  }
  KillTimer(mainWindow,1);
  require(painted>0,"no lyrics rendered");
  std::cerr<<"dual window frames with lyrics: "<<painted<<", playlist entries: "<<songs.size()
           <<", distinct tracks with clock progress: "<<std::count(heard.begin(),heard.end(),true)
           <<", failed tracks: "<<errors<<", automatic transitions after pass: "<<natural<<std::endl;
}
