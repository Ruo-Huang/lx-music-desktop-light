#include "../src/storage/sqlite_compat.h"
#include "../src/core/event_bus.h"
#include "../src/core/player_state.h"
#include <cassert>
int main(){lx::core::EventBus bus; int count=0; bus.subscribe<lx::core::PlayerEvent>([&](const auto&){++count;}); lx::core::PlayerState p; p.setTrack("id","title"); p.play(); bus.publish(lx::core::PlayerEvent{p.state(),p.trackId(),{}}); assert(count==1); assert(p.state()==lx::core::PlaybackState::Playing); lx::storage::SqliteCompat db; std::string error; assert(db.query("select 1", &error).empty()); assert(!error.empty()); return 0;}
