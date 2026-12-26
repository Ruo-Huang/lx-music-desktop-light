#include "audio_engine.h"
namespace lx::audio { void AudioEngine::play(lx::core::PlayerState& s){s.play();bus_.publish(lx::core::PlayerEvent{s.state(),s.trackId(),{}});} void AudioEngine::pause(lx::core::PlayerState& s){s.pause();bus_.publish(lx::core::PlayerEvent{s.state(),s.trackId(),{}});} }
