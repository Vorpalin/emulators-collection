#pragma once

#include <cstdint>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

// Simulation of PortalByte Origins. It knows nothing about rendering or the
// browser. Values come from docs/games/origins.md.
namespace origins {

inline constexpr float kTick = 1.0f / 60.0f;
inline constexpr float kPlayerWidth = 10.0f;
inline constexpr float kPlayerHeight = 14.0f;
inline constexpr float kMaxRunSpeed = 96.0f;
inline constexpr float kGroundAcceleration = 720.0f;
inline constexpr float kGroundDeceleration = 960.0f;
inline constexpr float kAirAcceleration = 540.0f;
inline constexpr float kAirDeceleration = 360.0f;
inline constexpr float kGravity = 900.0f;
inline constexpr float kJumpSpeed = 270.0f;
inline constexpr float kJumpReleaseSpeed = 170.0f;
inline constexpr float kMaxFallSpeed = 300.0f;
inline constexpr int kCoyoteTicks = 6;
inline constexpr int kJumpBufferTicks = 6;
inline constexpr int kRespawnTicks = 24;

enum class WorldState { Dormant, Awake };
enum class ActiveIn { Dormant, Awake, Both };
enum class ColliderType { Solid, OneWay, Spikes, Corrupted };

struct Rect {
  float x = 0, y = 0, width = 0, height = 0;
};

struct Collider {
  std::string id;
  ColliderType type;
  ActiveIn activeIn;
  Rect box;
};

struct Trigger {
  std::string id;
  Rect box;
  bool hintable = false;
};

/** Held actions; the engine detects new presses itself. */
struct Input {
  bool left = false;
  bool right = false;
  bool jump = false;
  bool switchWorld = false;
  bool restart = false;
};

enum class EventType {
  PlayerJumped,
  PlayerLanded,
  PlayerDied,
  WorldSwitchSucceeded,
  WorldSwitchRejected,
  CheckpointReached,
  DiscoveryFound,
  LevelCompleted,
};

struct Event {
  std::uint32_t seq;
  EventType type;
  std::string entityId;
};

struct Player {
  float x = 0, y = 0, vx = 0, vy = 0;
  bool grounded = true;
  bool dead = false;
};

/** What survives a save: play resumes from the last checkpoint. */
struct Progress {
  std::string checkpointId;
  WorldState world = WorldState::Dormant;
  std::vector<std::string> found;
  bool completed = false;
};

class Engine {
 public:
  /** Replaces the level. On invalid data, returns false and changes nothing. */
  bool loadLevel(const nlohmann::json& level);
  /** Runs one fixed tick. */
  void update(const Input& input);
  std::vector<Event> drainEvents();

  const Player& player() const { return player_; }
  WorldState worldState() const { return world_; }
  bool completed() const { return completed_; }
  std::size_t discoveryCount() const { return found_.size(); }
  float levelWidth() const { return levelWidth_; }
  float levelHeight() const { return levelHeight_; }
  const std::vector<Collider>& colliders() const { return colliders_; }
  const std::vector<Trigger>& checkpoints() const { return checkpoints_; }
  const std::vector<Trigger>& discoveries() const { return discoveries_; }
  const Rect& exit() const { return exit_; }
  Progress progress() const;
  /**
   * Resumes a freshly loaded level. Returns false and changes nothing if the
   * progress does not belong to this level.
   */
  bool restore(const Progress& progress);

 private:
  void switchWorld();
  void updateVelocity(const Input& input);
  void moveHorizontally();
  void moveVertically();
  void resolveTriggers();
  void die();
  void respawn();
  void emit(EventType type, const std::string& entityId = "");
  Rect playerBox() const;

  float levelWidth_ = 0, levelHeight_ = 0;
  std::vector<Collider> colliders_;
  std::vector<Trigger> checkpoints_, discoveries_;
  Rect exit_;

  Player player_;
  WorldState world_ = WorldState::Dormant;
  float respawnX_ = 0, respawnY_ = 0;
  WorldState respawnWorld_ = WorldState::Dormant;
  std::string checkpointId_;
  std::vector<std::string> found_;
  Input previousInput_;
  int coyote_ = 0, jumpBuffer_ = 0, deadTicks_ = 0;
  bool completed_ = false;
  std::uint32_t nextSeq_ = 1;
  std::vector<Event> events_;
};

}  // namespace origins
