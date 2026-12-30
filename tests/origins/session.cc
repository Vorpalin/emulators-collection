#include <cassert>
#include <nlohmann/json.hpp>
#include <string>

#include "games/origins/OriginsSession.hh"

namespace {

using nlohmann::json;
using origins::Input;
using origins::Session;

json box(const std::string& id, float x, float y, float width, float height) {
  return {{"id", id}, {"x", x}, {"y", y}, {"width", width}, {"height", height}};
}

std::string level() {
  json floor = box("floor", 0, 320, 1280, 64);
  floor["type"] = "solid";
  floor["activeIn"] = "both";
  return json{
      {"schemaVersion", 1},
      {"id", "test"},
      {"size", {{"width", 1280}, {"height", 384}}},
      {"gameplay",
       {{"spawn", {{"x", 32}, {"y", 306}, {"worldState", "dormant"}}},
        {"colliders", json::array({floor})},
        {"checkpoints", json::array({box("cp", 320, 288, 16, 32)})},
        {"discoveries", json::array({box("fragment", 200, 300, 12, 12)})},
        {"exit", box("exit", 1200, 288, 24, 32)}}}}
      .dump();
}

Session start() {
  Session session;
  const bool ready = session.initialize(level());
  assert(ready);
  return session;
}

void runRight(Session& session, int ticks) {
  Input input;
  input.right = true;
  for (int i = 0; i < ticks; ++i) session.update(input);
}

void testSnapshotFollowsThePlayerInsideTheLevel() {
  Session session = start();
  const json initial = session.snapshot();
  assert(initial["camera"]["current"]["x"] == 0);
  assert(initial["camera"]["current"]["y"] == 204);
  runRight(session, 240);
  const json moved = session.snapshot();
  assert(moved["player"]["animation"] == "run");
  assert(moved["player"]["previous"]["x"] < moved["player"]["current"]["x"]);
  assert(moved["camera"]["current"]["x"] > 100);
  assert(moved["camera"]["current"]["x"] <= 960);
  assert(session.snapshot() == moved);  // Reading does not change anything.
}

void testRestartIsNotInterpolated() {
  Session session = start();
  runRight(session, 60);
  Input input;
  input.restart = true;
  session.update(input);
  const json player = session.snapshot()["player"];
  assert(player["previous"] == player["current"]);
}

void testEventsAreDrainedOnce() {
  Session session = start();
  runRight(session, 240);
  const json events = session.drainEvents();
  assert(events.size() == 2);
  assert(events[0]["type"] == "discovery-found");
  assert(events[1]["entityId"] == "cp");
  const json again = session.drainEvents();
  assert(again.empty());
}

void testDiscoveryHintabilityMustBeExplicit() {
  Session defaultSession = start();
  const json defaultSnapshot = defaultSession.snapshot();
  bool defaultHintable = true;
  for (const auto& entity : defaultSnapshot["entities"]) {
    if (entity["id"] == "fragment")
      defaultHintable = entity.value("hintable", false);
  }
  assert(!defaultHintable);

  json data = json::parse(level());
  data["gameplay"]["discoveries"][0]["hintable"] = true;
  Session hinted;
  assert(hinted.initialize(data.dump()));
  const json hintedSnapshot = hinted.snapshot();
  bool optedIn = false;
  for (const auto& entity : hintedSnapshot["entities"]) {
    if (entity["id"] == "fragment") optedIn = entity.value("hintable", false);
  }
  assert(optedIn);
}

void testSaveResumesAtTheCheckpoint() {
  Session played = start();
  runRight(played, 240);
  Session resumed = start();
  const bool loaded = resumed.loadState(played.saveState());
  assert(loaded);
  assert(resumed.snapshot()["player"]["current"]["x"] == 323);
  assert(resumed.saveState() == played.saveState());
}

void testInvalidSavesAreRejected() {
  Session session = start();
  const json valid = json::parse(session.saveState());
  json otherLevel = valid, checkpoint = valid, unknown = valid;
  otherLevel["levelId"] = "other";
  checkpoint["checkpointId"] = "missing";
  unknown["found"] = json::array({"missing"});
  for (const auto& state : {std::string("nonsense"), otherLevel.dump(),
                            checkpoint.dump(), unknown.dump()}) {
    const bool loaded = session.loadState(state);
    assert(!loaded);
  }
  assert(session.saveState() == valid.dump());
}

}  // namespace

int main() {
  testSnapshotFollowsThePlayerInsideTheLevel();
  testRestartIsNotInterpolated();
  testEventsAreDrainedOnce();
  testDiscoveryHintabilityMustBeExplicit();
  testSaveResumesAtTheCheckpoint();
  testInvalidSavesAreRejected();
}
