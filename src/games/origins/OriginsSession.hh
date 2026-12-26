#pragma once

#include <nlohmann/json.hpp>
#include <string>

#include "games/origins/OriginsEngine.hh"

namespace origins {

inline constexpr float kViewWidth = 320.0f;
inline constexpr float kViewHeight = 180.0f;

struct Point {
  float x = 0, y = 0;
};

/**
 * One played level: the simulation plus what is only needed to draw and save it
 * (camera, animation state). Exchanges JSON with TypeScript.
 */
class Session {
 public:
  bool initialize(const std::string& levelJson);
  void update(const Input& input);
  nlohmann::json snapshot() const;
  /** Returns and removes the pending events. */
  nlohmann::json drainEvents();
  std::string saveState() const;
  bool loadState(const std::string& state);

 private:
  void resetView();
  void updateCamera();
  void updateAnimation(bool wasGrounded);

  Engine engine_;
  nlohmann::json level_;
  std::string levelId_;
  std::uint32_t tick_ = 0;
  Point previousPlayer_, previousCamera_, camera_;
  std::string animation_ = "idle";
  int landTicks_ = 0;
  bool facingLeft_ = false;
};

}  // namespace origins
