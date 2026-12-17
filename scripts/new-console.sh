#!/usr/bin/env sh
set -eu

if [ "$#" -ne 1 ] || [ -z "$1" ]; then
  echo "Usage: sh scripts/new-console.sh \"Console Name\"" >&2
  exit 2
fi

name=$1
slug=$(printf '%s' "$name" | tr '[:upper:]' '[:lower:]' | sed -E 's/[^a-z0-9]+/-/g; s/^-//; s/-$//')
class_name=$(printf '%s' "$name" | awk '{
  for (i = 1; i <= NF; i++) {
    word = tolower($i)
    printf "%s", toupper(substr(word, 1, 1)) substr(word, 2)
  }
}')
case "$class_name" in
  [A-Za-z]*) ;;
  *)
    echo "Console name must produce a C++ identifier starting with a letter." >&2
    exit 2
    ;;
esac
if [ -z "$slug" ] || [ -z "$class_name" ]; then
  echo "Console name must contain at least one letter or digit." >&2
  exit 2
fi

source_dir="src/emulators/console/$slug"
test_dir="tests/$slug"
header="$source_dir/$class_name.hh"
source="$source_dir/$class_name.cc"
test_file="$test_dir/console_core.cc"

for path in "$header" "$source" "$test_file"; do
  if [ -e "$path" ]; then
    echo "Refusing to overwrite existing file: $path" >&2
    exit 1
  fi
done

mkdir -p "$source_dir" "$test_dir"

cat > "$header" <<EOF
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "emulators/console/Console.hh"

/**
 * Initial scaffold for $name.
 *
 * Replace the placeholder behavior with the system's CPU, memory, video,
 * audio, input and cartridge implementations before registering the console.
 */
class $class_name final : public Console {
 public:
  bool loadProgram(const uint8_t* data, std::size_t size) override;
  void reset() override;
  void stepFrame() override;
  bool isHalted() const override;
  void setKey(int key, bool pressed) override;
  int width() const override;
  int height() const override;
  const uint8_t* framebuffer() const override;
  void setAudioSampleRate(int hz) override;
  std::size_t audioFrameCount() const override;
  const float* audioSamples() const override;
  std::string saveState() const override;
  bool loadState(const std::string& json) override;
};
EOF

cat > "$source" <<EOF
#include "$class_name.hh"

bool $class_name::loadProgram(const uint8_t* data, std::size_t size) {
  (void)data;
  (void)size;
  return false;  // TODO: validate and load the system ROM.
}

void $class_name::reset() {
  // TODO: reset CPU and hardware state.
}

void $class_name::stepFrame() {
  // TODO: execute one deterministic video frame.
}

bool $class_name::isHalted() const {
  return true;  // TODO: report the actual CPU/system halt state.
}

void $class_name::setKey(int key, bool pressed) {
  (void)key;
  (void)pressed;
  // TODO: translate logical actions to the system controller.
}

int $class_name::width() const {
  return 0;  // TODO: return the active framebuffer width.
}

int $class_name::height() const {
  return 0;  // TODO: return the active framebuffer height.
}

const uint8_t* $class_name::framebuffer() const {
  return nullptr;  // TODO: expose an RGBA framebuffer.
}

void $class_name::setAudioSampleRate(int hz) {
  (void)hz;
  // TODO: configure the audio resampler.
}

std::size_t $class_name::audioFrameCount() const {
  return 0;  // TODO: return the generated stereo frame count.
}

const float* $class_name::audioSamples() const {
  return nullptr;  // TODO: expose interleaved stereo samples.
}

std::string $class_name::saveState() const {
  return "{}";  // TODO: serialize all state required for deterministic restore.
}

bool $class_name::loadState(const std::string& json) {
  (void)json;
  return false;  // TODO: validate and restore a serialized state.
}
EOF

cat > "$test_file" <<EOF
#include "emulators/console/$slug/$class_name.hh"

int main() {
  $class_name console;
  if (console.width() != 0 || console.height() != 0) return 1;
  if (console.framebuffer() != nullptr) return 1;
  if (console.loadProgram(nullptr, 0)) return 1;
  return 0;
}
EOF

printf 'Created scaffold for %s:\n  %s\n  %s\n  %s\n' "$name" "$header" "$source" "$test_file"
