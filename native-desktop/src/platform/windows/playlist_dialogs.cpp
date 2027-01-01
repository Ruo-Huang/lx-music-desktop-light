#include "playlist_dialogs.h"
#include "storage/playlist_store.h"
#include <shobjidl.h>
#include <commctrl.h>
#include <memory>
#include <stdexcept>
#include <algorithm>

namespace lx::platform {
namespace {
INT_PTR CALLBACK nameProc(HWND dlg, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_INITDIALOG) {
    SetWindowLongPtrW(dlg, DWLP_USER, lp);
    auto& text = *reinterpret_cast<std::wstring*>(lp);
    SetWindowTextW(dlg, text.empty() ? L"新建歌单" : L"重命名歌单");
    SendDlgItemMessageW(dlg,102,EM_SETLIMITTEXT,128,0);
    SetDlgItemTextW(dlg,102,text.c_str());
    SendDlgItemMessageW(dlg,102,EM_SETSEL,0,-1);
    return TRUE;
  }
  if (msg != WM_COMMAND) return FALSE;
  if (LOWORD(wp) == IDCANCEL) EndDialog(dlg,IDCANCEL);
  else if (LOWORD(wp) == IDOK) {
    wchar_t value[129]{};
    GetDlgItemTextW(dlg,102,value,129);
    if (std::wstring(value).find_first_not_of(L" \t\r\n　") == std::wstring::npos) {
      MessageBoxW(dlg,L"请输入歌单名称。",L"LX Music Light",MB_ICONINFORMATION);
      return TRUE;
    }
    *reinterpret_cast<std::wstring*>(GetWindowLongPtrW(dlg,DWLP_USER)) = value;
    EndDialog(dlg,IDOK);
  } else return FALSE;
  return TRUE;
}
struct Release { void operator()(IUnknown* obj) const { obj->Release(); } };
void require(HRESULT hr) {
  if (FAILED(hr)) throw std::runtime_error("无法打开文件选择器或读取文件路径");
}
}
std::wstring chooseName(HWND parent, const std::wstring& current) {
  std::wstring name = current;
  auto result = DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(101),parent,
                                nameProc,reinterpret_cast<LPARAM>(&name));
  if (result == -1) throw std::runtime_error("无法显示歌单名称对话框");
  return result == IDOK ? name : std::wstring{};
}

std::vector<std::filesystem::path> chooseFiles(HWND parent, Pick kind) {
  namespace fs = std::filesystem;
  IFileOpenDialog* dialog = nullptr;
  require(CoCreateInstance(CLSID_FileOpenDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog)));
  std::unique_ptr<IFileOpenDialog,Release> cleanup(dialog);
  DWORD options = 0;
  require(dialog->GetOptions(&options));
  options |= FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR | FOS_FILEMUSTEXIST;
  if (kind == Pick::Directory || kind == Pick::Destination || kind == Pick::LogDirectory) {
    options |= FOS_PICKFOLDERS;
    dialog->SetTitle(kind==Pick::Directory ? L"添加文件夹中的歌曲（包含子目录）" :
                     kind==Pick::LogDirectory ? L"选择播放日志目录" : L"选择音频保存目录");
  } else if (kind==Pick::Wallpaper) {
    const COMDLG_FILTERSPEC pictures{L"图片 (JPG、PNG、BMP)",L"*.jpg;*.jpeg;*.png;*.bmp"};
    dialog->SetTitle(L"导入软件背景图片");
    require(dialog->SetFileTypes(1,&pictures));
  } else if (kind==Pick::Script) {
    const COMDLG_FILTERSPEC script{L"洛雪自定义音源",L"*.js"};
    dialog->SetTitle(L"导入可信的自定义音源");
    require(dialog->SetFileTypes(1,&script));
  } else {
    const COMDLG_FILTERSPEC backup{L"LX 歌单及数据库", L"*.lxmc;*.json;*.db;*.sqlite;*.sqlite3"};
    const COMDLG_FILTERSPEC audio{L"本地音频", L"*.wav;*.mp3;*.flac;*.m4a;*.aac;*.ogg"};
    if (kind == Pick::Audio) options |= FOS_ALLOWMULTISELECT;
    dialog->SetTitle(kind == Pick::Audio ? L"添加歌曲" : L"导入歌单副本");
    require(dialog->SetFileTypes(1,kind == Pick::Audio ? &audio : &backup));
  }
  require(dialog->SetOptions(options));
  auto hr = dialog->Show(parent);
  if (hr == HRESULT_FROM_WIN32(ERROR_CANCELLED)) return {};
  require(hr);
  IShellItemArray* items = nullptr;
  require(dialog->GetResults(&items));
  std::unique_ptr<IShellItemArray,Release> releaseItems(items);
  DWORD count = 0;
  require(items->GetCount(&count));
  std::vector<fs::path> files;
  for (DWORD i=0; i<count; ++i) {
    IShellItem* item = nullptr;
    require(items->GetItemAt(i,&item));
    std::unique_ptr<IShellItem,Release> releaseItem(item);
    PWSTR path = nullptr;
    require(item->GetDisplayName(SIGDN_FILESYSPATH,&path));
    std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> freePath(path, CoTaskMemFree);
    if (kind != Pick::Directory) files.emplace_back(path);
    else {
      std::error_code ec;
      fs::recursive_directory_iterator it(path,fs::directory_options::skip_permission_denied,ec), end;
      while (!ec && it!=end) {
        if (it->is_regular_file(ec) && storage::isAudioFile(it->path())) files.push_back(it->path());
        it.increment(ec);
      }
      if (ec) throw std::runtime_error("无法完整读取选中的文件夹");
      std::sort(files.begin(),files.end());
    }
  }
  if (kind==Pick::Directory && files.empty()) throw std::runtime_error("文件夹内没有支持的音频文件");
  return files;
}

std::filesystem::path chooseBackupPath(HWND parent, std::wstring name) {
  IFileSaveDialog* dialog=nullptr;
  require(CoCreateInstance(CLSID_FileSaveDialog,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&dialog)));
  std::unique_ptr<IFileSaveDialog,Release> cleanup(dialog);
  DWORD options=0;
  require(dialog->GetOptions(&options));
  require(dialog->SetOptions(options|FOS_FORCEFILESYSTEM|FOS_NOCHANGEDIR|FOS_OVERWRITEPROMPT|FOS_STRICTFILETYPES));
  COMDLG_FILTERSPEC types[]{
#ifdef LX_WITH_ZLIB
    {L"洛雪歌单 (*.lxmc)",L"*.lxmc"},
#endif
    {L"JSON 歌单 (*.json)",L"*.json"}
  };
  require(dialog->SetFileTypes(static_cast<UINT>(std::size(types)),types));
  require(dialog->SetDefaultExtension(types[0].pszSpec+2));
  for (auto& c:name) if (c<32 || wcschr(L"\\/:*?\"<>|",c)) c=L'_';
  name=name.empty() ? L"lx_list" : L"lx_list_part_"+name.substr(0,100);
  require(dialog->SetFileName(name.c_str()));
  dialog->SetTitle(L"导出洛雪歌单");
  auto hr=dialog->Show(parent);
  if (hr==HRESULT_FROM_WIN32(ERROR_CANCELLED)) return {};
  require(hr);
  IShellItem* item=nullptr;
  require(dialog->GetResult(&item));
  std::unique_ptr<IShellItem,Release> releaseItem(item);
  PWSTR path=nullptr;
  require(item->GetDisplayName(SIGDN_FILESYSPATH,&path));
  std::unique_ptr<wchar_t,decltype(&CoTaskMemFree)> freePath(path,CoTaskMemFree);
  return path;
}

namespace {
struct DuplicateView {
  const std::vector<core::Track>& tracks;
  std::vector<core::Indices> groups;
  core::Indices rows;
  std::vector<std::string> selected;
  int checked=0;
};
std::wstring wide(const std::string& s) {
  int n=MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,nullptr,0);
  std::wstring text(n,0);
  MultiByteToWideChar(CP_UTF8,0,s.c_str(),-1,text.data(),n);
  if (n>0) text.pop_back();
  return text;
}
void updateSelection(HWND dlg,const DuplicateView& view) {
  auto text=std::to_wstring(view.groups.size())+L" 组同名歌曲     已勾选 "+std::to_wstring(view.checked)+L" 首";
  SetDlgItemTextW(dlg,113,text.c_str());
  EnableWindow(GetDlgItem(dlg,IDOK),view.checked>0);
}
void arrange(HWND dlg) {
  RECT rect{};
  GetClientRect(dlg,&rect);
  const auto px=[&](int x) {return MulDiv(x,GetDpiForWindow(dlg),96);};
  const int w=rect.right,h=rect.bottom;
  MoveWindow(GetDlgItem(dlg,111),px(12),px(8),w-px(24),px(26),TRUE);
  MoveWindow(GetDlgItem(dlg,112),px(12),px(38),w-px(24),h-px(94),TRUE);
  MoveWindow(GetDlgItem(dlg,113),px(12),h-px(44),w-px(244),px(30),TRUE);
  MoveWindow(GetDlgItem(dlg,IDOK),w-px(222),h-px(44),px(108),px(32),TRUE);
  MoveWindow(GetDlgItem(dlg,IDCANCEL),w-px(104),h-px(44),px(92),px(32),TRUE);
}
INT_PTR CALLBACK duplicateProc(HWND dlg,UINT msg,WPARAM wp,LPARAM lp) {
  auto* view=reinterpret_cast<DuplicateView*>(GetWindowLongPtrW(dlg,DWLP_USER));
  auto table=GetDlgItem(dlg,112);
  if (msg==WM_INITDIALOG) {
    view=reinterpret_cast<DuplicateView*>(lp);
    SetWindowLongPtrW(dlg,DWLP_USER,lp);
    ListView_SetExtendedListViewStyle(table,LVS_EX_FULLROWSELECT|LVS_EX_CHECKBOXES|LVS_EX_GRIDLINES|LVS_EX_LABELTIP);
    const wchar_t* headings[]={L"组别",L"歌曲名",L"艺术家",L"专辑",L"时长",L"来源",L"文件路径 / 歌曲 ID"};
    int widths[]={68,174,115,130,68,65,360};
    for (int i=0;i<7;++i) {
      LVCOLUMNW col{};
      col.mask=LVCF_TEXT|LVCF_WIDTH;
      col.pszText=const_cast<wchar_t*>(headings[i]);
      col.cx=MulDiv(widths[i],GetDpiForWindow(dlg),96);
      ListView_InsertColumn(table,i,&col);
    }
    SendMessageW(table,WM_SETREDRAW,FALSE,0);
    int number=0;
    for (const auto& group:view->groups) {
      auto label=std::to_wstring(++number);
      for (auto index:group) {
        const auto& t=view->tracks[index];
        LVITEMW row{};
        row.mask=LVIF_TEXT;
        row.iItem=static_cast<int>(view->rows.size());
        row.pszText=label.data();
        int inserted=ListView_InsertItem(table,&row);
        if (inserted<0) { EndDialog(dlg,-1); return TRUE; }
        view->rows.push_back(index);
        int column=1;
        for (const auto* s:{&t.title,&t.artist,&t.album,&t.duration,&t.source,
                           t.filePath.empty() ? &t.songId : &t.filePath}) {
          auto value=wide(*s);
          ListView_SetItemText(table,inserted,column,value.data());
          ++column;
        }
      }
    }
    SendMessageW(table,WM_SETREDRAW,TRUE,0);
    arrange(dlg);
    updateSelection(dlg,*view);
    return TRUE;
  }
  if (msg==WM_GETMINMAXINFO) {
    auto* info=reinterpret_cast<MINMAXINFO*>(lp);
    info->ptMinTrackSize={MulDiv(520,GetDpiForWindow(dlg),96),MulDiv(270,GetDpiForWindow(dlg),96)};
    return TRUE;
  }
  if (!view) return FALSE;
  if (msg==WM_SIZE && wp!=SIZE_MINIMIZED) arrange(dlg);
  if (msg==WM_NOTIFY && reinterpret_cast<NMHDR*>(lp)->code==LVN_ITEMCHANGED) {
    auto& item=*reinterpret_cast<NMLISTVIEW*>(lp);
    if ((item.uOldState^item.uNewState)&LVIS_STATEIMAGEMASK) {
      view->checked+=((item.uNewState&LVIS_STATEIMAGEMASK)==INDEXTOSTATEIMAGEMASK(2))-
                     ((item.uOldState&LVIS_STATEIMAGEMASK)==INDEXTOSTATEIMAGEMASK(2));
      updateSelection(dlg,*view);
    }
  }
  if (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL) { EndDialog(dlg,IDCANCEL); return TRUE; }
  if (msg==WM_COMMAND && LOWORD(wp)==IDOK && view->checked>0) {
    auto question=L"从当前歌单移除勾选的 "+std::to_wstring(view->checked)+L" 首歌曲？\n不会删除音频文件。";
    if (MessageBoxW(dlg,question.c_str(),L"歌单去重",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES) {
      for (std::size_t i=0;i<view->rows.size();++i)
        if (ListView_GetCheckState(table,i)) view->selected.push_back(view->tracks[view->rows[i]].id);
      EndDialog(dlg,IDOK);
    }
    return TRUE;
  }
  return FALSE;
}
}
std::vector<std::string> chooseDuplicates(HWND parent,const std::vector<core::Track>& tracks) {
  DuplicateView view{tracks,core::duplicateGroups(tracks),{},{}};
  if (view.groups.empty()) {
    MessageBoxW(parent,L"当前歌单没有同名歌曲。",L"歌单去重",MB_ICONINFORMATION);
    return {};
  }
  auto result=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(110),parent,duplicateProc,
                              reinterpret_cast<LPARAM>(&view));
  if (result==-1) throw std::runtime_error("无法打开歌单去重窗口");
  return view.selected;
}
namespace {
INT_PTR CALLBACK sourceOrderProc(HWND dialog,UINT msg,WPARAM wp,LPARAM lp) try {
  if (msg==WM_INITDIALOG) SetWindowLongPtrW(dialog,DWLP_USER,lp);
  auto names=reinterpret_cast<std::vector<std::string>*>(GetWindowLongPtrW(dialog,DWLP_USER));
  if (!names || (msg!=WM_COMMAND && msg!=WM_INITDIALOG)) return FALSE;
  int count=int(names->size()),action=LOWORD(wp);
  HWND box=GetDlgItem(dialog,121);
  bool init=msg==WM_INITDIALOG;
  int row=init ? 0 : int(SendMessageW(box,LB_GETCURSEL,0,0));
  if (!init && (action==IDOK || action==IDCANCEL)) {EndDialog(dialog,action);return TRUE;}
  if (row<0 || row>=count) return FALSE;
  if (init || (action>=122 && action<=125)) {
    if (!init) {
      int target=action==122 ? 0 : action==123 ? row-1 : action==124 ? row+1 : count-1;
      if (target<0 || target>=count) return TRUE;
      while (row!=target) {
        int next=row+(target<row?-1:1);
        std::swap((*names)[row],(*names)[next]);
        row=next;
      }
    }
    SendMessageW(box,LB_RESETCONTENT,0,0);
    for (int i=0;i<count;++i) {
      auto label=std::to_wstring(i+1)+L"    "+wide((*names)[i]);
      if (SendMessageW(box,LB_ADDSTRING,0,reinterpret_cast<LPARAM>(label.c_str()))<0) {
        EndDialog(dialog,-1);return TRUE;
      }
    }
    SendMessageW(box,LB_SETCURSEL,row,0);
  }
  for (int id=122;id<=125;++id) EnableWindow(GetDlgItem(dialog,id),id<=123?row>0:row<count-1);
  return TRUE;
} catch (...) {EndDialog(dialog,-1);return TRUE;}
}
bool chooseSourceOrder(HWND parent,std::vector<std::string>& names) {
  auto order=names;
  auto result=DialogBoxParamW(GetModuleHandleW(nullptr),MAKEINTRESOURCEW(120),parent,sourceOrderProc,
                              reinterpret_cast<LPARAM>(&order));
  if (result==-1) throw std::runtime_error("无法打开音源排序窗口");
  if (result!=IDOK || order==names) return false;
  names=std::move(order);
  return true;
}
}
