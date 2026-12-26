#include <algorithm>
#include <cassert>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

#include "games/origins/OriginsEngine.hh"

namespace {

using nlohmann::json;
using origins::Engine;
using origins::EventType;
using origins::Input;
using origins::WorldState;

json box(const std::string& id, float x, float y, float width, float height) {
  return {{"id", id}, {"x", x}, {"y", y}, {"width", width}, {"height", height}};
}

json collider(const std::string& id, const std::string& type,
              const std::string& activeIn, float x, float y, float width,
              float height) {
  json result = box(id, x, y, width, height);
  result["type"] = type;
  result["activeIn"] = activeIn;
  return result;
}

// A floor whose top is at y = 320, with the player standing on it at x = 32.
json level(const std::vector<json>& extra = {}) {
  json colliders =
      json::array({collider("floor", "solid", "both", 0, 320, 640, 64)});
  for (const auto& item : extra) colliders.push_back(item);
  return {{"schemaVersion", 1},
          {"size", {{"width", 640}, {"height", 384}}},
          {"gameplay",
           {{"spawn", {{"x", 32}, {"y", 306}, {"worldState", "dormant"}}},
            {"colliders", colliders},
            {"checkpoints", json::array()},
            {"discoveries", json::array()},
            {"exit", box("exit", 600, 288, 24, 32)}}}};
}

Engine start(const json& data) {
  Engine engine;
  const bool loaded = engine.loadLevel(data);
  assert(loaded);
  return engine;
}

void run(Engine& engine, const Input& input, int ticks) {
  for (int i = 0; i < ticks; ++i) engine.update(input);
}

bool has(Engine& engine, EventType type) {
  const auto events = engine.drainEvents();
  return std::any_of(events.begin(), events.end(),
                     [type](const auto& event) { return event.type == type; });
}

float jumpHeight(int heldTicks) {
  Engine engine = start(level());
  float highest = engine.player().y;
  for (int i = 0; i < 60; ++i) {
    Input input;
    input.jump = i < heldTicks;
    engine.update(input);
    highest = std::min(highest, engine.player().y);
  }
  return 306 - highest;
}

void testJumpHeightDependsOnHold() {
  const float tap = jumpHeight(1);
  const float held = jumpHeight(60);
  assert(tap > 16 && tap < 21);
  assert(held > 36 && held < 41);
}

void testRunningReachesMaximumSpeedAndStopsAtWalls() {
  Engine engine =
      start(level({collider("wall", "solid", "both", 100, 256, 16, 64)}));
  Input input;
  input.right = true;
  run(engine, input, 10);
  assert(engine.player().vx == origins::kMaxRunSpeed);
  run(engine, input, 60);
  assert(engine.player().x == 90);
}

void testCoyoteTime() {
  for (const int delay : {3, 10}) {
    json data = level();
    data["gameplay"]["colliders"][0]["width"] = 64;
    Engine engine = start(data);
    Input input;
    input.right = true;
    while (engine.player().grounded) engine.update(input);
    run(engine, input, delay);
    engine.drainEvents();
    input.jump = true;
    engine.update(input);
    assert(has(engine, EventType::PlayerJumped) == (delay == 3));
  }
}

void testOneWayPlatform() {
  Engine engine =
      start(level({collider("ledge", "one-way", "both", 16, 292, 64, 8)}));
  Input input;
  input.jump = true;
  run(engine, input, 60);
  assert(engine.player().grounded);
  assert(engine.player().y == 292 - origins::kPlayerHeight);
}

void testWorldSwitchIsRejectedInsideABlock() {
  Engine engine =
      start(level({collider("ghost", "solid", "awake", 64, 296, 64, 24)}));
  Input input;
  input.right = true;
  while (engine.player().x < 70) engine.update(input);
  input.switchWorld = true;
  engine.update(input);
  assert(engine.worldState() == WorldState::Dormant);
  assert(has(engine, EventType::WorldSwitchRejected));
}

void testSwitchingRemovesTheGround() {
  json data = level();
  data["gameplay"]["colliders"][0]["activeIn"] = "dormant";
  Engine engine = start(data);
  Input input;
  input.switchWorld = true;
  run(engine, input, 10);  // Holding the key switches only once.
  assert(engine.worldState() == WorldState::Awake);
  assert(engine.player().y > 306);
}

void testDeathRespawnsAtTheCheckpointWithItsWorld() {
  json data = level({collider("spikes", "spikes", "awake", 200, 312, 16, 8)});
  data["gameplay"]["checkpoints"] = json::array({box("cp", 64, 288, 16, 32)});
  Engine engine = start(data);
  Input input;
  input.right = true;
  run(engine, input, 40);
  assert(has(engine, EventType::CheckpointReached));
  input.switchWorld = true;
  while (!engine.player().dead) engine.update(input);
  run(engine, Input{}, origins::kRespawnTicks);
  assert(!engine.player().dead);
  assert(engine.player().x == 67);
  assert(engine.worldState() == WorldState::Dormant);
}

void testDiscoveriesAreFoundOnceAndTheExitCompletes() {
  json data = level();
  data["gameplay"]["discoveries"] =
      json::array({box("fragment", 64, 300, 12, 12)});
  data["gameplay"]["exit"] = box("exit", 120, 288, 24, 32);
  Engine engine = start(data);
  Input input;
  input.right = true;
  run(engine, input, 120);
  assert(engine.discoveryCount() == 1);
  assert(engine.completed());
  assert(has(engine, EventType::LevelCompleted));
}

void testInvalidLevelsAreRejected() {
  Engine engine = start(level());
  json duplicate = level({collider("floor", "solid", "both", 0, 0, 16, 16)});
  json buried = level({collider("block", "solid", "awake", 24, 296, 32, 24)});
  json negative = level({collider("bad", "solid", "both", 0, 0, -1, 16)});
  for (const auto& data : {json::object(), duplicate, buried, negative}) {
    const bool loaded = engine.loadLevel(data);
    assert(!loaded);
  }
  assert(engine.player().x == 32);
}

}  // namespace

int main() {
  testJumpHeightDependsOnHold();
  testRunningReachesMaximumSpeedAndStopsAtWalls();
  testCoyoteTime();
  testOneWayPlatform();
  testWorldSwitchIsRejectedInsideABlock();
  testSwitchingRemovesTheGround();
  testDeathRespawnsAtTheCheckpointWithItsWorld();
  testDiscoveriesAreFoundOnceAndTheExitCompletes();
  testInvalidLevelsAreRejected();
}
