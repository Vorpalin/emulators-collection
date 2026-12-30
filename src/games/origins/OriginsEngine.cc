#include "games/origins/OriginsEngine.hh"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <utility>

namespace origins {
namespace {

bool overlaps(const Rect& a, const Rect& b) {
  return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height &&
         b.y < a.y + a.height;
}

bool isActive(ActiveIn activeIn, WorldState world) {
  if (activeIn == ActiveIn::Both) return true;
  return (activeIn == ActiveIn::Dormant) == (world == WorldState::Dormant);
}

bool isSolid(const Collider& collider, WorldState world) {
  return (collider.type == ColliderType::Solid ||
          collider.type == ColliderType::Corrupted) &&
         isActive(collider.activeIn, world);
}

bool isHazard(const Collider& collider, WorldState world) {
  if (collider.type == ColliderType::Spikes)
    return isActive(collider.activeIn, world);
  return collider.type == ColliderType::Corrupted &&
         !isActive(collider.activeIn, world);
}

float approach(float value, float target, float step) {
  return value < target ? std::min(value + step, target)
                        : std::max(value - step, target);
}

Rect readRect(const nlohmann::json& json) {
  const Rect rect{json.at("x").get<float>(), json.at("y").get<float>(),
                  json.at("width").get<float>(),
                  json.at("height").get<float>()};
  if (!std::isfinite(rect.x) || !std::isfinite(rect.y) ||
      !std::isfinite(rect.width) || !std::isfinite(rect.height) ||
      rect.width <= 0 || rect.height <= 0)
    throw std::invalid_argument("invalid rectangle");
  return rect;
}

ActiveIn readActiveIn(const std::string& value) {
  if (value == "dormant") return ActiveIn::Dormant;
  if (value == "awake") return ActiveIn::Awake;
  if (value == "both") return ActiveIn::Both;
  throw std::invalid_argument("unknown world state");
}

ColliderType readType(const std::string& value) {
  if (value == "solid") return ColliderType::Solid;
  if (value == "one-way") return ColliderType::OneWay;
  if (value == "spikes") return ColliderType::Spikes;
  if (value == "corrupted") return ColliderType::Corrupted;
  throw std::invalid_argument("unknown collider type");
}

std::string readId(const nlohmann::json& json, std::set<std::string>& ids) {
  auto id = json.at("id").get<std::string>();
  if (id.empty() || !ids.insert(id).second)
    throw std::invalid_argument("missing or duplicate id");
  return id;
}

}  // namespace

bool Engine::loadLevel(const nlohmann::json& level) {
  Engine next;
  try {
    if (level.at("schemaVersion").get<int>() != 1) return false;
    next.levelWidth_ = level.at("size").at("width").get<float>();
    next.levelHeight_ = level.at("size").at("height").get<float>();

    const auto& gameplay = level.at("gameplay");
    std::set<std::string> ids;
    for (const auto& item : gameplay.at("colliders")) {
      Collider collider{
          readId(item, ids), readType(item.at("type").get<std::string>()),
          readActiveIn(item.at("activeIn").get<std::string>()), readRect(item)};
      if (collider.type == ColliderType::Corrupted &&
          collider.activeIn == ActiveIn::Both)
        return false;
      next.colliders_.push_back(std::move(collider));
    }
    for (const auto& item : gameplay.at("checkpoints"))
      next.checkpoints_.push_back({readId(item, ids), readRect(item)});
    for (const auto& item : gameplay.at("discoveries")) {
      Trigger discovery{readId(item, ids), readRect(item)};
      discovery.hintable = item.value("hintable", false);
      next.discoveries_.push_back(std::move(discovery));
    }
    next.exit_ = readRect(gameplay.at("exit"));

    const auto& spawn = gameplay.at("spawn");
    const auto world = readActiveIn(spawn.at("worldState").get<std::string>());
    if (world == ActiveIn::Both) return false;
    next.respawnX_ = spawn.at("x").get<float>();
    next.respawnY_ = spawn.at("y").get<float>();
    next.respawnWorld_ =
        world == ActiveIn::Dormant ? WorldState::Dormant : WorldState::Awake;
  } catch (const nlohmann::json::exception&) {
    return false;
  } catch (const std::invalid_argument&) {
    return false;
  }

  // A respawn position must never be inside a block, whatever the world state.
  const auto blocked = [&next](float x, float y) {
    const Rect box{x, y, kPlayerWidth, kPlayerHeight};
    return std::any_of(next.colliders_.begin(), next.colliders_.end(),
                       [&box](const Collider& collider) {
                         return collider.type != ColliderType::OneWay &&
                                overlaps(box, collider.box);
                       });
  };
  if (blocked(next.respawnX_, next.respawnY_)) return false;
  for (const auto& checkpoint : next.checkpoints_) {
    const Rect& box = checkpoint.box;
    if (blocked(box.x + (box.width - kPlayerWidth) / 2,
                box.y + box.height - kPlayerHeight))
      return false;
  }

  next.respawn();
  *this = std::move(next);
  return true;
}

void Engine::update(const Input& input) {
  const Input previous = std::exchange(previousInput_, input);
  if (completed_) return;
  if (input.restart && !previous.restart) {
    respawn();
    return;
  }
  if (player_.dead) {
    if (--deadTicks_ == 0) respawn();
    return;
  }

  if (input.switchWorld && !previous.switchWorld) switchWorld();

  if (player_.grounded)
    coyote_ = kCoyoteTicks;
  else if (coyote_ > 0)
    --coyote_;
  if (input.jump && !previous.jump)
    jumpBuffer_ = kJumpBufferTicks;
  else if (jumpBuffer_ > 0)
    --jumpBuffer_;

  updateVelocity(input);
  moveHorizontally();
  moveVertically();
  resolveTriggers();
}

std::vector<Event> Engine::drainEvents() { return std::exchange(events_, {}); }

void Engine::switchWorld() {
  const WorldState target =
      world_ == WorldState::Dormant ? WorldState::Awake : WorldState::Dormant;
  const Rect box = playerBox();
  for (const auto& collider : colliders_) {
    if (isSolid(collider, target) && overlaps(box, collider.box)) {
      emit(EventType::WorldSwitchRejected, collider.id);
      return;
    }
  }
  world_ = target;
  // The ground may have just disappeared.
  player_.grounded = false;
  const Rect below{box.x, box.y + 1, box.width, box.height};
  for (const auto& collider : colliders_) {
    const bool supports =
        isSolid(collider, world_) || (collider.type == ColliderType::OneWay &&
                                      isActive(collider.activeIn, world_) &&
                                      box.y + box.height <= collider.box.y);
    if (supports && overlaps(below, collider.box)) player_.grounded = true;
  }
  emit(EventType::WorldSwitchSucceeded);
}

void Engine::updateVelocity(const Input& input) {
  const int direction =
      static_cast<int>(input.right) - static_cast<int>(input.left);
  float rate = player_.grounded ? kGroundAcceleration : kAirAcceleration;
  if (direction == 0)
    rate = player_.grounded ? kGroundDeceleration : kAirDeceleration;
  player_.vx = approach(
      player_.vx, static_cast<float>(direction) * kMaxRunSpeed, rate * kTick);

  if (jumpBuffer_ > 0 && coyote_ > 0) {
    player_.vy = -kJumpSpeed;
    player_.grounded = false;
    jumpBuffer_ = 0;
    coyote_ = 0;
    emit(EventType::PlayerJumped);
  }
  if (!input.jump) player_.vy = std::max(player_.vy, -kJumpReleaseSpeed);
  player_.vy = std::min(player_.vy + kGravity * kTick, kMaxFallSpeed);
}

void Engine::moveHorizontally() {
  player_.x = std::clamp(player_.x + player_.vx * kTick, 0.0f,
                         levelWidth_ - kPlayerWidth);
  for (const auto& collider : colliders_) {
    if (!isSolid(collider, world_) || !overlaps(playerBox(), collider.box))
      continue;
    player_.x = player_.vx > 0 ? collider.box.x - kPlayerWidth
                               : collider.box.x + collider.box.width;
    player_.vx = 0;
  }
}

void Engine::moveVertically() {
  const bool wasGrounded = player_.grounded;
  const float previousBottom = player_.y + kPlayerHeight;
  player_.y += player_.vy * kTick;
  player_.grounded = false;
  for (const auto& collider : colliders_) {
    const bool landsOnOneWay = collider.type == ColliderType::OneWay &&
                               isActive(collider.activeIn, world_) &&
                               player_.vy > 0 &&
                               previousBottom <= collider.box.y;
    if (!(isSolid(collider, world_) || landsOnOneWay) ||
        !overlaps(playerBox(), collider.box))
      continue;
    if (player_.vy > 0) {
      player_.y = collider.box.y - kPlayerHeight;
      player_.grounded = true;
    } else {
      player_.y = collider.box.y + collider.box.height;
    }
    player_.vy = 0;
  }
  if (player_.grounded && !wasGrounded) emit(EventType::PlayerLanded);
}

void Engine::resolveTriggers() {
  const Rect box = playerBox();
  if (player_.y > levelHeight_) {
    die();
    return;
  }
  for (const auto& collider : colliders_) {
    if (isHazard(collider, world_) && overlaps(box, collider.box)) {
      die();
      return;
    }
  }
  for (const auto& checkpoint : checkpoints_) {
    if (checkpoint.id == checkpointId_ || !overlaps(box, checkpoint.box))
      continue;
    checkpointId_ = checkpoint.id;
    respawnX_ = checkpoint.box.x + (checkpoint.box.width - kPlayerWidth) / 2;
    respawnY_ = checkpoint.box.y + checkpoint.box.height - kPlayerHeight;
    respawnWorld_ = world_;
    emit(EventType::CheckpointReached, checkpoint.id);
  }
  for (const auto& discovery : discoveries_) {
    if (!overlaps(box, discovery.box) ||
        std::find(found_.begin(), found_.end(), discovery.id) != found_.end())
      continue;
    found_.push_back(discovery.id);
    emit(EventType::DiscoveryFound, discovery.id);
  }
  if (overlaps(box, exit_)) {
    completed_ = true;
    emit(EventType::LevelCompleted);
  }
}

void Engine::die() {
  player_.dead = true;
  deadTicks_ = kRespawnTicks;
  emit(EventType::PlayerDied);
}

void Engine::respawn() {
  player_ = Player{respawnX_, respawnY_};
  world_ = respawnWorld_;
  coyote_ = 0;
  jumpBuffer_ = 0;
  deadTicks_ = 0;
}

void Engine::emit(EventType type, const std::string& entityId) {
  events_.push_back({nextSeq_++, type, entityId});
}

Rect Engine::playerBox() const {
  return {player_.x, player_.y, kPlayerWidth, kPlayerHeight};
}

}  // namespace origins
