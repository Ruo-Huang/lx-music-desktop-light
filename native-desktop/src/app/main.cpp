#include "core/event_bus.h"
#include "core/player_state.h"
#include "audio/audio_engine.h"
#include <iostream>
#ifndef LX_PLATFORM_WINDOWS
int main(int argc,char** argv){ lx::core::EventBus bus; lx::core::PlayerState player; lx::audio::AudioEngine audio(bus); bus.subscribe<lx::core::PlayerEvent>([](const auto& e){std::cout<<"state="<<static_cast<int>(e.state)<<" track="<<e.trackId<<'\n';}); if(argc>1){player.setTrack(argv[1],argv[1]); audio.play(player);} else std::cout<<"LX Music Native core ready\n"; return 0; }
#endif
