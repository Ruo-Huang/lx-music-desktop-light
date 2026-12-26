#pragma once
#include "../core/event_bus.h"
#include "../core/player_state.h"
namespace lx::audio { class AudioEngine { public: explicit AudioEngine(lx::core::EventBus& bus):bus_(bus){} void play(lx::core::PlayerState& state); void pause(lx::core::PlayerState& state); private: lx::core::EventBus& bus_; }; }
