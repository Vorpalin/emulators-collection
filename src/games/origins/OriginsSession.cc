#include "games/origins/OriginsSession.hh"

#include <algorithm>
#include <cmath>
#include <set>
#include <utility>

namespace origins {
namespace {

constexpr float kDeadZoneWidth = 48.0f;
constexpr float kDeadZoneHeight = 32.0f;
/** 90% of the remaining distance is covered in 12 ticks (200 ms). */
constexpr float kCameraSmoothing = 0.1746f;
constexpr int kLandTicks = 8;
/** A longer move in one tick is a respawn, which must not be interpolated. */
constexpr float kTeleportDistance = 8.0f;

const char* worldName(WorldState world) {
  return world == WorldState::Dormant ? "dormant" : "awake";
}

const char* activeName(ActiveIn activeIn) {
  if (activeIn == ActiveIn::Both) return "both";
  return activeIn == ActiveIn::Dormant ? "dormant" : "awake";
}

const char* colliderName(ColliderType type) {
  switch (type) {
    case ColliderType::Solid:
      return "solid";
    case ColliderType::OneWay:
      return "one-way";
    case ColliderType::Spikes:
      return "spikes";
    case ColliderType::Corrupted:
      return "corrupted";
  }
  return "solid";
}

const char* eventName(EventType type) {
  switch (type) {
    case EventType::PlayerJumped:
      return "player-jumped";
    case EventType::PlayerLanded:
      return "player-landed";
    case EventType::PlayerDied:
      return "player-died";
    case EventType::WorldSwitchSucceeded:
      return "world-switch-succeeded";
    case EventType::WorldSwitchRejected:
      return "world-switch-rejected";
    case EventType::CheckpointReached:
      return "checkpoint-reached";
    case EventType::DiscoveryFound:
      return "discovery-found";
    case EventType::LevelCompleted:
      return "level-completed";
  }
  return "";
}

nlohmann::json point(const Point& value) {
  return {{"x", value.x}, {"y", value.y}};
}

nlohmann::json entity(const std::string& id, const std::string& type,
                      ActiveIn activeIn, const Rect& box) {
  return {{"id", id},           {"type", type},
          {"assetId", type},    {"activeIn", activeName(activeIn)},
          {"x", box.x},         {"y", box.y},
          {"width", box.width}, {"height", box.height}};
}

/** Where the camera wants to be on one axis. */
float follow(float camera, float center, float view, float deadZone,
             float levelSize) {
  const float low = center - (view + deadZone) / 2;
  const float high = center - (view - deadZone) / 2;
  return std::clamp(std::clamp(camera, low, high), 0.0f,
                    std::max(levelSize - view, 0.0f));
}

}  // namespace

Progress Engine::progress() const {
  return {checkpointId_, respawnWorld_, found_, completed_};
}

bool Engine::restore(const Progress& progress) {
  const auto checkpoint = std::find_if(
      checkpoints_.begin(), checkpoints_.end(), [&progress](const auto& item) {
        return item.id == progress.checkpointId;
      });
  if (!progress.checkpointId.empty() && checkpoint == checkpoints_.end())
    return false;
  std::set<std::string> unique;
  for (const auto& id : progress.found) {
    const bool known =
        std::any_of(discoveries_.begin(), discoveries_.end(),
                    [&id](const auto& item) { return item.id == id; });
    if (!known || !unique.insert(id).second) return false;
  }

  if (checkpoint != checkpoints_.end()) {
    const Rect& box = checkpoint->box;
    respawnX_ = box.x + (box.width - kPlayerWidth) / 2;
    respawnY_ = box.y + box.height - kPlayerHeight;
    respawnWorld_ = progress.world;
  }
  checkpointId_ = progress.checkpointId;
  found_ = progress.found;
  completed_ = progress.completed;
  respawn();
  return true;
}

bool Session::initialize(const std::string& levelJson) {
  auto level = nlohmann::json::parse(levelJson, nullptr, false);
  if (!level.is_object() || !level.contains("id") || !level["id"].is_string())
    return false;
  Engine next;
  if (!next.loadLevel(level)) return false;
  engine_ = std::move(next);
  levelId_ = level["id"].get<std::string>();
  level_ = std::move(level);
  resetView();
  return true;
}

void Session::update(const Input& input) {
  const Player before = engine_.player();
  previousPlayer_ = {before.x, before.y};
  previousCamera_ = camera_;
  engine_.update(input);
  ++tick_;

  const Player& player = engine_.player();
  if (std::abs(player.x - before.x) > kTeleportDistance ||
      std::abs(player.y - before.y) > kTeleportDistance)
    previousPlayer_ = {player.x, player.y};
  if (player.vx != 0) facingLeft_ = player.vx < 0;
  updateCamera();
  updateAnimation(before.grounded);
}

nlohmann::json Session::snapshot() const {
  const Player& player = engine_.player();
  const auto found = engine_.progress().found;

  auto entities = nlohmann::json::array();
  for (const auto& item : engine_.colliders())
    entities.push_back(
        entity(item.id, colliderName(item.type), item.activeIn, item.box));
  for (const auto& item : engine_.checkpoints())
    entities.push_back(
        entity(item.id, "checkpoint", ActiveIn::Both, item.box));
  for (const auto& item : engine_.discoveries()) {
    auto discovery = entity(item.id, "discovery", ActiveIn::Both, item.box);
    discovery["collected"] =
        std::find(found.begin(), found.end(), item.id) != found.end();
    entities.push_back(std::move(discovery));
  }
  entities.push_back(entity("exit", "exit", ActiveIn::Both, engine_.exit()));

  return {{"tick", tick_},
          {"worldState", worldName(engine_.worldState())},
          {"camera",
           {{"previous", point(previousCamera_)},
            {"current", point(camera_)}}},
          {"player",
           {{"previous", point(previousPlayer_)},
            {"current", point({player.x, player.y})},
            {"width", kPlayerWidth},
            {"height", kPlayerHeight},
            {"facing", facingLeft_ ? "left" : "right"},
            {"animation", animation_}}},
          {"entities", std::move(entities)}};
}

nlohmann::json Session::drainEvents() {
  auto events = nlohmann::json::array();
  for (const auto& event : engine_.drainEvents()) {
    nlohmann::json item{{"seq", event.seq}, {"type", eventName(event.type)}};
    if (!event.entityId.empty()) item["entityId"] = event.entityId;
    events.push_back(std::move(item));
  }
  return events;
}

std::string Session::saveState() const {
  const Progress progress = engine_.progress();
  return nlohmann::json{{"schemaVersion", 1},
                        {"levelId", levelId_},
                        {"checkpointId", progress.checkpointId},
                        {"worldState", worldName(progress.world)},
                        {"found", progress.found},
                        {"completed", progress.completed}}
      .dump();
}

bool Session::loadState(const std::string& state) {
  Progress progress;
  try {
    const auto json = nlohmann::json::parse(state);
    const auto world = json.at("worldState").get<std::string>();
    if (json.at("schemaVersion").get<int>() != 1 ||
        json.at("levelId").get<std::string>() != levelId_ ||
        (world != "dormant" && world != "awake"))
      return false;
    progress.checkpointId = json.at("checkpointId").get<std::string>();
    progress.world =
        world == "dormant" ? WorldState::Dormant : WorldState::Awake;
    progress.found = json.at("found").get<std::vector<std::string>>();
    progress.completed = json.at("completed").get<bool>();
  } catch (const nlohmann::json::exception&) {
    return false;
  }

  Engine next;
  if (!next.loadLevel(level_) || !next.restore(progress)) return false;
  engine_ = std::move(next);
  resetView();
  return true;
}

void Session::resetView() {
  const Player& player = engine_.player();
  previousPlayer_ = {player.x, player.y};
  camera_.x = follow(player.x + kPlayerWidth / 2 - kViewWidth / 2,
                     player.x + kPlayerWidth / 2, kViewWidth, 0,
                     engine_.levelWidth());
  camera_.y = follow(player.y + kPlayerHeight / 2 - kViewHeight / 2,
                     player.y + kPlayerHeight / 2, kViewHeight, 0,
                     engine_.levelHeight());
  previousCamera_ = camera_;
  animation_ = "idle";
  landTicks_ = 0;
  facingLeft_ = false;
  tick_ = 0;
}

void Session::updateCamera() {
  const Player& player = engine_.player();
  const float x = follow(camera_.x, player.x + kPlayerWidth / 2, kViewWidth,
                         kDeadZoneWidth, engine_.levelWidth());
  const float y = follow(camera_.y, player.y + kPlayerHeight / 2, kViewHeight,
                         kDeadZoneHeight, engine_.levelHeight());
  camera_.x += (x - camera_.x) * kCameraSmoothing;
  camera_.y += (y - camera_.y) * kCameraSmoothing;
}

void Session::updateAnimation(bool wasGrounded) {
  const Player& player = engine_.player();
  if (player.grounded && !wasGrounded) landTicks_ = kLandTicks;
  if (player.dead) {
    animation_ = "death";
  } else if (!player.grounded) {
    animation_ = player.vy < 0 ? "jump" : "fall";
  } else if (player.vx != 0) {
    animation_ = "run";
  } else {
    animation_ = landTicks_ > 0 ? "land" : "idle";
  }
  if (landTicks_ > 0) --landTicks_;
}

}  // namespace origins
