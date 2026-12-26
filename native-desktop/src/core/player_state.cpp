#include "player_state.h"
namespace lx::core {
void PlayerState::setTrack(std::string id, std::string title) { trackId_=std::move(id); title_=std::move(title); positionMs_=0; state_=PlaybackState::Ready; }
void PlayerState::play() { if (!trackId_.empty()) state_=PlaybackState::Playing; }
void PlayerState::pause() { if (state_==PlaybackState::Playing) state_=PlaybackState::Paused; }
void PlayerState::stop() { state_=PlaybackState::Stopped; positionMs_=0; }
void PlayerState::setPosition(std::int64_t ms) { positionMs_=ms<0?0:ms; }
}
