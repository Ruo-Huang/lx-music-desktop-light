#include "stream_player.h"
#include <windows.h>
#include <initguid.h>
#include <mfplay.h>
#include <atomic>
#include <algorithm>

namespace lx::audio {
struct StreamPlayer::Events final: IMFPMediaPlayerCallback {
  std::atomic<ULONG> refs{1};
  const ULONGLONG deadline=GetTickCount64()+30000;
  std::atomic_bool seeking{false},opening{true},ended{false},failed{false},stopped{false};
  std::atomic<float> volume{0};
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid,void** dest) override {
    if (!dest) return E_POINTER;
    *dest=nullptr;
    if (iid!=IID_IUnknown && iid!=IID_IMFPMediaPlayerCallback) return E_NOINTERFACE;
    *dest=static_cast<IMFPMediaPlayerCallback*>(this);
    AddRef();
    return S_OK;
  }
  ULONG STDMETHODCALLTYPE AddRef() override { return ++refs; }
  ULONG STDMETHODCALLTYPE Release() override {
    auto left=--refs;
    if (!left) delete this;
    return left;
  }
  void STDMETHODCALLTYPE OnMediaPlayerEvent(MFP_EVENT_HEADER* event) override {
    if (stopped) return;
    if (event->eEventType==MFP_EVENT_TYPE_ERROR || FAILED(event->hrEvent)) {failed=true;return;}
    if (event->eEventType==MFP_EVENT_TYPE_MEDIAITEM_CREATED) {
      auto* item=MFP_GET_MEDIAITEM_CREATED_EVENT(event)->pMediaItem;
      if (!item || FAILED(event->pMediaPlayer->SetMediaItem(item))) failed=true;
    }
    if (event->eEventType==MFP_EVENT_TYPE_MEDIAITEM_SET) {
      event->pMediaPlayer->SetVolume(volume.load());
      if (FAILED(event->pMediaPlayer->Play())) failed=true;
    }
    if (event->eEventType==MFP_EVENT_TYPE_PLAY) opening=false;
    if (event->eEventType==MFP_EVENT_TYPE_POSITION_SET) seeking=false;
    if (event->eEventType==MFP_EVENT_TYPE_PLAYBACK_ENDED) ended=true;
  }
};
StreamPlayer::~StreamPlayer(){stop();}
bool StreamPlayer::start(const std::wstring& url,float volume) {
  stop();
  played_=lastPosition_=0;
  lastTick_=GetTickCount64();
  events_=new Events();
  events_->volume=volume;
  // Resolve the URL asynchronously so a slow server cannot stall the Win32 message pump.
  if (FAILED(MFPCreateMediaPlayer(nullptr,FALSE,MFP_OPTION_NONE,events_,nullptr,&player_)) ||
      FAILED(player_->CreateMediaItemFromURL(url.c_str(),FALSE,0,nullptr))) {
    stop();
    return false;
  }
  return true;
}
void StreamPlayer::stop() {
  if (events_) events_->stopped=true;
  if (player_) {
    player_->Shutdown();
    player_->Release();
    player_=nullptr;
  }
  if (events_) {events_->Release();events_=nullptr;}
}
bool StreamPlayer::ended() const {return events_ && events_->ended;}
bool StreamPlayer::opening() const {return events_ && events_->opening;}
bool StreamPlayer::failed() const {
  return events_ && (events_->failed || (opening() && GetTickCount64()>events_->deadline));
}
bool StreamPlayer::paused() const {
  MFP_MEDIAPLAYER_STATE state{};
  return player_ && SUCCEEDED(player_->GetState(&state)) && state==MFP_MEDIAPLAYER_STATE_PAUSED;
}
void StreamPlayer::setPaused(bool pause) {if (player_) pause ? player_->Pause() : player_->Play();}
void StreamPlayer::setVolume(float volume) {
  if (events_) events_->volume=volume;
  if (player_) player_->SetVolume(volume);
}
static std::uint32_t milliseconds(IMFPMediaPlayer* player,bool duration) {
  if (!player) return 0;
  PROPVARIANT value{};
  HRESULT hr=duration ? player->GetDuration(MFP_POSITIONTYPE_100NS,&value) :
                        player->GetPosition(MFP_POSITIONTYPE_100NS,&value);
  auto ms=SUCCEEDED(hr) && (value.vt==VT_UI8 || value.vt==VT_I8) ? value.uhVal.QuadPart/10000 : 0;
  PropVariantClear(&value);
  return static_cast<std::uint32_t>(ms);
}
std::uint32_t StreamPlayer::positionMs() const {return milliseconds(player_,false);}
std::uint32_t StreamPlayer::durationMs() const {return milliseconds(player_,true);}
std::uint64_t StreamPlayer::playedMs() {
  if (!events_ || opening() || events_->seeking) return played_;
  auto now=GetTickCount64();
  auto pos=positionMs();
  if (ended() && !pos) pos=durationMs();
  // Count media clock progress, capped by elapsed time. A stalled stream
  // and a paused clock add nothing even when the UI was busy.
  if (pos>lastPosition_) played_+=std::min<std::uint64_t>(pos-lastPosition_,now-lastTick_);
  lastPosition_=pos;
  lastTick_=now;
  return played_;
}
void StreamPlayer::seekFraction(double position) {
  if (!player_) return;
  PROPVARIANT value{};
  value.vt=VT_I8;
  value.hVal.QuadPart=static_cast<LONGLONG>(std::clamp(position,0.,1.)*durationMs()*10000);
  playedMs();
  events_->seeking=true;
  if (SUCCEEDED(player_->SetPosition(MFP_POSITIONTYPE_100NS,&value))) {
    lastPosition_=static_cast<std::uint32_t>(value.hVal.QuadPart/10000);
    lastTick_=GetTickCount64();
  } else events_->seeking=false;
}
}
