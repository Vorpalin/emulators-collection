#include <emscripten/bind.h>

#include <string>

#include "games/origins/OriginsSession.hh"

namespace {

/** JSON strings at the boundary; see web/src/games/origins/originsEngine.ts. */
class OriginsEngine {
 public:
  bool initialize(const std::string& level) {
    return session_.initialize(level);
  }
  void update(bool left, bool right, bool jump, bool switchWorld,
              bool restart) {
    session_.update({left, right, jump, switchWorld, restart});
  }
  std::string getSnapshot() const { return session_.snapshot().dump(); }
  std::string drainEvents() { return session_.drainEvents().dump(); }
  std::string saveState() const { return session_.saveState(); }
  bool loadState(const std::string& state) { return session_.loadState(state); }

 private:
  origins::Session session_;
};

}  // namespace

EMSCRIPTEN_BINDINGS(origins) {
  emscripten::class_<OriginsEngine>("OriginsEngine")
      .constructor<>()
      .function("initialize", &OriginsEngine::initialize)
      .function("update", &OriginsEngine::update)
      .function("getSnapshot", &OriginsEngine::getSnapshot)
      .function("drainEvents", &OriginsEngine::drainEvents)
      .function("saveState", &OriginsEngine::saveState)
      .function("loadState", &OriginsEngine::loadState);
}
