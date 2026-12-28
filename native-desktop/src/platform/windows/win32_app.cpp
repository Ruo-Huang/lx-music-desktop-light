#ifdef LX_PLATFORM_WINDOWS
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <filesystem>
#include <string>
#include <vector>
#include <algorithm>
#include <fstream>
#include <sstream>
#include "../../audio/wav_player.h"
#include "../../storage/database_migration.h"
#include "windows_shell.h"
namespace {
std::vector<lx::storage::PlaylistEntry> allSongs, visibleSongs; std::vector<lx::storage::PlaylistSummary> playlists; std::vector<std::pair<double,std::wstring>> g_lyrics; lx::audio::WavPlayer* g_player=nullptr; lx::platform::WindowsShell g_shell; HWND playButton=nullptr,prevButton=nullptr,nextButton=nullptr,playlistCombo=nullptr; std::size_t g_current=0; std::filesystem::path g_dbPath; HWND listBox=nullptr, searchBox=nullptr, countLabel=nullptr, statusLabel=nullptr, progressBar=nullptr,volumeBar=nullptr; HFONT uiFont=nullptr;
std::wstring toWide(const std::string& s){if(s.empty())return L"";int n=MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),nullptr,0);std::wstring w(n,L' ');MultiByteToWideChar(CP_UTF8,0,s.data(),(int)s.size(),w.data(),n);return w;}
void refreshList(){if(!listBox)return;SendMessageW(listBox,LB_RESETCONTENT,0,0);for(std::size_t i=0;i<visibleSongs.size();++i)SendMessageW(listBox,LB_ADDSTRING,0,0);if(countLabel){std::wstring t=std::to_wstring(visibleSongs.size())+L" 首歌曲";SetWindowTextW(countLabel,t.c_str());}InvalidateRect(listBox,nullptr,FALSE);}
void setStatus(const std::string& text){if(statusLabel){auto w=toWide(text);SetWindowTextW(statusLabel,w.c_str());}}
void loadLyrics(const std::filesystem::path& audio){
 g_lyrics.clear();
 auto path=audio; path.replace_extension(L".lrc");
 std::ifstream in(path,std::ios::binary); if(!in){g_shell.setLyrics(L"暂无歌词");return;}
 std::string raw((std::istreambuf_iterator<char>(in)),std::istreambuf_iterator<char>());
 if(raw.size()>=3&&(unsigned char)raw[0]==0xEF&&(unsigned char)raw[1]==0xBB&&(unsigned char)raw[2]==0xBF)raw.erase(0,3);
 double offset=0.0; std::istringstream lines(raw); std::string line;
 while(std::getline(lines,line)){if(!line.empty()&&line.back()=='\r')line.pop_back();
  if(line.rfind("[offset:",0)==0){auto p=line.find(':');auto e=line.find(']',p);if(e!=std::string::npos)try{offset=std::stod(line.substr(p+1,e-p-1))/1000.0;}catch(...){ } continue;}
  std::size_t cursor=0; std::vector<double> stamps;
  while(cursor<line.size()&&line[cursor]=='['){auto e=line.find(']',cursor);if(e==std::string::npos)break;auto stamp=line.substr(cursor+1,e-cursor-1);auto colon=stamp.find(':');if(colon!=std::string::npos)try{stamps.push_back(std::stod(stamp.substr(0,colon))*60.0+std::stod(stamp.substr(colon+1))+offset);}catch(...){ }cursor=e+1;}
  if(stamps.empty())continue;auto text=toWide(line.substr(cursor));for(double sec:stamps)g_lyrics.push_back({std::max(0.0,sec),text});
 }
 std::sort(g_lyrics.begin(),g_lyrics.end(),[](const auto& a,const auto& b){return a.first<b.first;});
 g_shell.setLyrics(g_lyrics.empty()?L"暂无歌词":g_lyrics.front().second);
}bool startEntry(std::size_t index){if(!g_player||index>=visibleSongs.size())return false;std::string error;if(!g_player->start(visibleSongs[index].filePath,&error)){setStatus(error.empty()?"当前格式暂不支持":error);return false;}g_current=index;loadLyrics(visibleSongs[index].filePath);setStatus("正在播放: "+visibleSongs[index].label);return true;}
void applySearch(){wchar_t text[256]{};GetWindowTextW(searchBox,text,256);std::wstring q(text);std::transform(q.begin(),q.end(),q.begin(),::towlower);visibleSongs.clear();for(const auto& entry:allSongs){auto w=toWide(entry.label);auto lower=w;std::transform(lower.begin(),lower.end(),lower.begin(),::towlower);if(q.empty()||lower.find(q)!=std::wstring::npos)visibleSongs.push_back(entry);}refreshList();}
void selectPlaylist(int index){if(index<0||index>=(int)playlists.size()||g_dbPath.empty())return;allSongs=lx::storage::DatabaseMigration::loadPlaylistEntries(g_dbPath,playlists[(std::size_t)index].id);visibleSongs=allSongs;g_current=0;applySearch();setStatus("已切换歌单: "+playlists[(std::size_t)index].name);}
void drawText(HDC dc,int x,int y,const wchar_t* text,COLORREF color){SetTextColor(dc,color);SetBkMode(dc,TRANSPARENT);TextOutW(dc,x,y,text,(int)wcslen(text));}
LRESULT CALLBACK windowProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
 if(msg==WM_DESTROY){PostQuitMessage(0);return 0;}
 if(msg==WM_COMMAND&&reinterpret_cast<HWND>(lp)==playlistCombo&&HIWORD(wp)==CBN_SELCHANGE){selectPlaylist((int)SendMessageW(playlistCombo,CB_GETCURSEL,0,0));return 0;}
 if(msg==WM_COMMAND&&lp==0&&(wp==1001||wp==1002||wp==1003)){HWND target=wp==1001?playButton:(wp==1002?prevButton:nextButton);PostMessageW(hwnd,WM_COMMAND,MAKEWPARAM(0,BN_CLICKED),(LPARAM)target);return 0;}
 if(msg==WM_APP+20){if(lp==WM_LBUTTONUP||lp==WM_LBUTTONDBLCLK)g_shell.toggleLyrics();if(lp==WM_RBUTTONUP){POINT p{};GetCursorPos(&p);HMENU menu=CreatePopupMenu();AppendMenuW(menu,MF_STRING,1,L"显示/隐藏桌面歌词");AppendMenuW(menu,MF_STRING,2,L"退出");SetForegroundWindow(hwnd);int cmd=TrackPopupMenu(menu,TPM_RETURNCMD|TPM_NONOTIFY,p.x,p.y,0,hwnd,nullptr);DestroyMenu(menu);if(cmd==1)g_shell.toggleLyrics();else if(cmd==2)PostMessageW(hwnd,WM_CLOSE,0,0);}return 0;}
 if(msg==WM_HOTKEY){if(wp==1&&g_player&&g_player->totalFrames()>0)g_player->setPaused(!g_player->paused()); if(wp==2&&!visibleSongs.empty()){g_current=(g_current+visibleSongs.size()-1)%visibleSongs.size();startEntry(g_current);} if(wp==3&&!visibleSongs.empty()){g_current=(g_current+1)%visibleSongs.size();startEntry(g_current);} return 0;}
 if(msg==WM_COMMAND&&reinterpret_cast<HWND>(lp)==searchBox&&HIWORD(wp)==EN_CHANGE){applySearch();return 0;} if(msg==WM_COMMAND&&reinterpret_cast<HWND>(lp)==playButton&&HIWORD(wp)==BN_CLICKED){if(g_player){if(g_player->totalFrames()==0){setStatus("请先双击歌曲");}else{g_player->setPaused(!g_player->paused());setStatus(g_player->paused()?"已暂停":"继续播放");}}return 0;} if(msg==WM_COMMAND&&reinterpret_cast<HWND>(lp)==prevButton&&HIWORD(wp)==BN_CLICKED){if(g_player&&!visibleSongs.empty()){g_current=(g_current+visibleSongs.size()-1)%visibleSongs.size();startEntry(g_current);}return 0;} if(msg==WM_COMMAND&&reinterpret_cast<HWND>(lp)==nextButton&&HIWORD(wp)==BN_CLICKED){if(g_player&&!visibleSongs.empty()){g_current=(g_current+1)%visibleSongs.size();startEntry(g_current);}return 0;} if(msg==WM_COMMAND&&reinterpret_cast<HWND>(lp)==listBox&&HIWORD(wp)==LBN_DBLCLK){int sel=(int)SendMessageW(listBox,LB_GETCURSEL,0,0);if(sel>=0&&sel<(int)visibleSongs.size()&&g_player){g_current=(std::size_t)sel;startEntry((std::size_t)sel); }return 0;}
 if(msg==WM_HSCROLL&&reinterpret_cast<HWND>(lp)==volumeBar&&g_player){int v=(int)SendMessageW(volumeBar,TBM_GETPOS,0,0);g_player->setVolume(v/100.0f);return 0;} if(msg==WM_HSCROLL&&reinterpret_cast<HWND>(lp)==progressBar&&g_player&&g_player->totalFrames()>0){int pos=(int)SendMessageW(progressBar,TBM_GETPOS,0,0);g_player->seekFraction(pos/1000.0);return 0;}
 if(msg==WM_TIMER&&wp==1){if(g_player&&g_player->totalFrames()>0&&g_player->positionFrames()>=g_player->totalFrames()&&!g_player->paused()&&!visibleSongs.empty()){g_current=(g_current+1)%visibleSongs.size();startEntry(g_current);return 0;} if(g_player&&g_player->totalFrames()>0){auto pct=(unsigned)(100.0*g_player->positionFrames()/g_player->totalFrames());std::string state=g_player->paused()?"已暂停 ":"播放中 ";auto rate=g_player->sampleRate();auto elapsed=rate?g_player->positionFrames()/rate:0;auto total=rate?g_player->totalFrames()/rate:0;if(!g_lyrics.empty()){std::wstring line=g_lyrics.front().second;for(const auto& item:g_lyrics)if(item.first<=elapsed)line=item.second;g_shell.setLyrics(line);}auto fmt=[](std::uint32_t sec){return std::to_string(sec/60)+":"+(sec%60<10?"0":"")+std::to_string(sec%60);};setStatus(state+fmt(elapsed)+" / "+fmt(total)+"  "+std::to_string(pct)+"%");if(progressBar)SendMessageW(progressBar,TBM_SETPOS,TRUE,pct*10);g_shell.setTaskbarProgress(g_player->positionFrames(),g_player->totalFrames(),g_player->paused());}return 0;}
 if(msg==WM_SIZE){RECT r{};GetClientRect(hwnd,&r);int left=230;int bottom=76; if(searchBox)MoveWindow(searchBox,left+20,18,460,32,TRUE); if(countLabel)MoveWindow(countLabel,left+520,24,180,24,TRUE); if(statusLabel)MoveWindow(statusLabel,left+370,r.bottom-76,430,30,TRUE); if(listBox)MoveWindow(listBox,left,64,r.right-left-28,r.bottom-64-bottom,TRUE); return 0;}
 if(msg==WM_MEASUREITEM){reinterpret_cast<MEASUREITEMSTRUCT*>(lp)->itemHeight=42;return TRUE;}
 if(msg==WM_DRAWITEM){auto* d=reinterpret_cast<DRAWITEMSTRUCT*>(lp);if(d->hwndItem==listBox&&d->itemID<visibleSongs.size()){COLORREF bg=(d->itemState&ODS_SELECTED)?RGB(75,92,116):((d->itemID%2)?RGB(36,39,46):RGB(31,34,40));HBRUSH brush=CreateSolidBrush(bg);FillRect(d->hDC,&d->rcItem,brush);DeleteObject(brush);auto old=SelectObject(d->hDC,uiFont);drawText(d->hDC,d->rcItem.left+16,d->rcItem.top+12,toWide(visibleSongs[d->itemID].label).c_str(),(d->itemState&ODS_SELECTED)?RGB(255,255,255):RGB(220,224,230));SelectObject(d->hDC,old);return TRUE;}return FALSE;}
 if(msg==WM_PAINT){PAINTSTRUCT ps{};HDC dc=BeginPaint(hwnd,&ps);RECT r{};GetClientRect(hwnd,&r);HBRUSH b=CreateSolidBrush(RGB(31,34,40));FillRect(dc,&r,b);DeleteObject(b);auto old=SelectObject(dc,uiFont);drawText(dc,24,20,L"LX Music",RGB(245,166,35));drawText(dc,24,72,L"我的音乐",RGB(230,232,236));drawText(dc,24,114,L"本地音乐",RGB(230,232,236));drawText(dc,24,156,L"播放列表",RGB(230,232,236));SelectObject(dc,old);EndPaint(hwnd,&ps);return 0;}
 return DefWindowProcW(hwnd,msg,wp,lp);
}
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int show){HANDLE mutex=CreateMutexW(nullptr,TRUE,L"Local\\LXMusicNative.SingleInstance");if(!mutex||GetLastError()==ERROR_ALREADY_EXISTS){if(mutex)CloseHandle(mutex);return 0;}int argc=0;LPWSTR* args=CommandLineToArgvW(GetCommandLineW(),&argc);std::filesystem::path dbPath,wavPath;bool testAudio=false;if(args&&argc>1){std::wstring c=args[1];if(c==L"--test-db"&&argc>2)dbPath=args[2];else if(c==L"--test-audio"&&argc>2){wavPath=args[2];testAudio=true;}}if(args)LocalFree(args);if(!dbPath.empty()){g_dbPath=dbPath;playlists=lx::storage::DatabaseMigration::loadPlaylists(dbPath);if(!playlists.empty())allSongs=lx::storage::DatabaseMigration::loadPlaylistEntries(dbPath,playlists.front().id);else allSongs=lx::storage::DatabaseMigration::loadPlaylistEntries(dbPath);}visibleSongs=allSongs;const wchar_t* cls=L"LXMusicNativeWindow";WNDCLASSW wc{};wc.hInstance=instance;wc.lpfnWndProc=windowProc;wc.lpszClassName=cls;wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hbrBackground=CreateSolidBrush(RGB(31,34,40));RegisterClassW(&wc);std::wstring title=L"LX Music Native - Windows 11";HWND hwnd=CreateWindowExW(0,cls,title.c_str(),WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,1180,760,nullptr,nullptr,instance,nullptr);if(!hwnd){CloseHandle(mutex);return 1;}g_shell.initialize(hwnd);uiFont=CreateFontW(15,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,L"Segoe UI");playlistCombo=CreateWindowExW(0,L"COMBOBOX",L"歌单",WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST,250,54,300,30,hwnd,nullptr,instance,nullptr); for(const auto& p:playlists)SendMessageW(playlistCombo,CB_ADDSTRING,0,(LPARAM)toWide(p.name).c_str()); if(!playlists.empty())SendMessageW(playlistCombo,CB_SETCURSEL,0,0); searchBox=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",L"",WS_CHILD|WS_VISIBLE|ES_AUTOHSCROLL,250,20,460,32,hwnd,nullptr,instance,nullptr);SendMessageW(searchBox,WM_SETFONT,(WPARAM)uiFont,TRUE);statusLabel=CreateWindowExW(0,L"STATIC",L"双击歌曲开始播放",WS_CHILD|WS_VISIBLE,600,680,430,30,hwnd,nullptr,instance,nullptr);SendMessageW(statusLabel,WM_SETFONT,(WPARAM)uiFont,TRUE);countLabel=CreateWindowExW(0,L"STATIC",L"0 首歌曲",WS_CHILD|WS_VISIBLE,730,28,160,24,hwnd,nullptr,instance,nullptr);SendMessageW(countLabel,WM_SETFONT,(WPARAM)uiFont,TRUE);listBox=CreateWindowExW(WS_EX_CLIENTEDGE,L"LISTBOX",nullptr,WS_CHILD|WS_VISIBLE|WS_VSCROLL|LBS_OWNERDRAWFIXED|LBS_NOINTEGRALHEIGHT|LBS_NOTIFY,230,70,920,590,hwnd,nullptr,instance,nullptr);SendMessageW(listBox,WM_SETFONT,(WPARAM)uiFont,TRUE);refreshList();lx::audio::WavPlayer player; g_player=&player; progressBar=CreateWindowExW(0,TRACKBAR_CLASSW,L"",WS_CHILD|WS_VISIBLE|TBS_AUTOTICKS,600,680,260,30,hwnd,nullptr,instance,nullptr);SendMessageW(progressBar,TBM_SETRANGE,TRUE,MAKELONG(0,1000));volumeBar=CreateWindowExW(0,TRACKBAR_CLASSW,L"",WS_CHILD|WS_VISIBLE|TBS_AUTOTICKS,870,680,120,30,hwnd,nullptr,instance,nullptr);SendMessageW(volumeBar,TBM_SETRANGE,TRUE,MAKELONG(0,100));SendMessageW(volumeBar,TBM_SETPOS,TRUE,100);playButton=CreateWindowExW(0,L"BUTTON",L"播放/暂停",WS_CHILD|WS_VISIBLE,360,680,110,30,hwnd,nullptr,instance,nullptr); prevButton=CreateWindowExW(0,L"BUTTON",L"上一首",WS_CHILD|WS_VISIBLE,240,680,100,30,hwnd,nullptr,instance,nullptr); nextButton=CreateWindowExW(0,L"BUTTON",L"下一首",WS_CHILD|WS_VISIBLE,480,680,100,30,hwnd,nullptr,instance,nullptr); if(testAudio){wchar_t temp[MAX_PATH]{};GetTempPathW(MAX_PATH,temp);std::string error;player.start(wavPath,&error,std::filesystem::path(temp)/L"lx-music-native-test.log");}RegisterHotKey(hwnd,1,0,VK_MEDIA_PLAY_PAUSE);RegisterHotKey(hwnd,2,0,VK_MEDIA_PREV_TRACK);RegisterHotKey(hwnd,3,0,VK_MEDIA_NEXT_TRACK);ShowWindow(hwnd,show);UpdateWindow(hwnd);SetTimer(hwnd,1,200,nullptr);MSG m{};while(GetMessageW(&m,nullptr,0,0)>0){TranslateMessage(&m);DispatchMessageW(&m);}UnregisterHotKey(hwnd,1);UnregisterHotKey(hwnd,2);UnregisterHotKey(hwnd,3);player.stop();g_player=nullptr;g_shell.shutdown();if(uiFont)DeleteObject(uiFont);CloseHandle(mutex);return (int)m.wParam;}
#endif













