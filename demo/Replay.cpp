#include <Foundation/Configuration/Startup.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <locale>
#include <stdexcept>
#include <string>
#include <vector>
#include "PlayerHair.h"

struct Groom {
  plVec3 head = plVec3::MakeZero();
  std::vector<plVec4> mesh;
  std::vector<plVec4> segments;
};

Groom ReadGroom(const char* path) {
  std::ifstream input(path, std::ios::binary);
  std::array<uint32_t, 8> header{};
  input.read(reinterpret_cast<char*>(header.data()), sizeof(header));
  const auto [magic, version, joints, corners, segments, a, b, c] = header;
  const bool layout = (version == 1 && joints == 16) ||
                      (version == 2 && joints == 22) ||
                      (version == 3 && joints == 60);
  if (!input || magic != 0x594e5553 || !layout || corners % 3 || corners > 2000000 ||
      segments % 32 || !segments || segments > 2097152) {
    throw std::runtime_error("Unsupported Sunny groom header");
  }
  static_assert(sizeof(plVec3) == 12 && sizeof(plVec4) == 16);
  Groom groom;
  std::vector<plVec3> rest(joints);
  input.read(reinterpret_cast<char*>(rest.data()), joints * sizeof(plVec3));
  groom.head = rest[3];
  groom.mesh.resize(corners * 4);
  input.read(reinterpret_cast<char*>(groom.mesh.data()), groom.mesh.size() * sizeof(plVec4));
  groom.segments.resize(segments * 4);
  input.read(reinterpret_cast<char*>(groom.segments.data()), groom.segments.size() * sizeof(plVec4));
  if (!input || !groom.head.IsValid()) throw std::runtime_error("Truncated Sunny groom");
  return groom;
}

Groom MakeFixture() {
  Groom groom;
  for (int group = 0; group < 3; ++group) {
    const int lock = 24 + group;
    for (int lane = 0; lane < 16; ++lane) {
      auto point = [group, lane](int station) {
        const float t = station / 32.f;
        const float spread = (lane - 7.5f) * .002f * (1 + t);
        return plVec4((group - 1) * .065f + spread + .024f * sinf(6 * t + group) * t,
                      -.08f - .07f * sinf(2 * t) - .017f * t,
                      .095f - (.44f + .042f * group) * t, 0.f);
      };
      for (int segment = 0; segment < 32; ++segment) {
        groom.segments.push_back(point(segment));
        groom.segments.push_back(point(segment + 1));
        groom.segments.emplace_back(0.f, 1.f, 0.f, -1.f - lock - lane / 16.f);
        groom.segments.emplace_back(1.f, 0.f, 0.f, .00012f);
      }
    }
  }
  return groom;
}

using Pose = std::array<plVec4, PlayerHair::Nodes>;

void Step(PlayerHair& hair, Pose& pose, int frame, plVec3 origin) {
  const float time = frame / 60.f;
  const float run = plMath::Clamp(time - .2f, 0.f, .65f);
  const float turn = plMath::Clamp((time - 1.3f) * 5.f, 0.f, .85f);
  const float landing = plMath::Clamp(time - 2.f, 0.f, .52f);
  const plVec3 center = origin + plVec3(0, 6 * run, 4.9f * landing * (.52f - landing));
  std::array<plVec4, 49> rows;
  rows.fill(plVec4::MakeZero());
  rows[9] = plVec4(cosf(turn), -sinf(turn), 0, 0);
  rows[10] = plVec4(sinf(turn), cosf(turn), 0, 0);
  rows[11] = plVec4(0, 0, 1, 0);
  std::copy_n(rows.begin() + 9, 3, rows.begin() + 6);
  rows[48] = center.GetAsVec4(time);
  if (!hair.Step(rows.data(), center, pose.data())) throw std::runtime_error("Guide step rejected");
  for (int i = 0; i < PlayerHair::Nodes; ++i) {
    const auto delta = pose[i].GetAsVec3();
    if (!delta.IsValid() || (i % 9 == 0 && delta.GetLengthSquared() != 0) ||
        delta.GetLength() > hair.Extent() + .00001f) {
      throw std::runtime_error("Guide validity, root pin or travel check failed");
    }
  }
}

void WritePoint(std::ostream& out, plVec3 p) {
  out << '[' << p.x << ',' << p.y << ',' << p.z << ']';
}

int Run(const char* destination, const char* input) {
  const auto groom = input ? ReadGroom(input) : MakeFixture();
  PlayerHair hair;
  if (!hair.Build(groom.mesh.data(), int(groom.mesh.size() / 4), groom.segments.data(),
                  int(groom.segments.size() / 4), groom.head)) {
    throw std::runtime_error("Groom must contain contiguous 32-segment strands with lock IDs");
  }

  std::vector<int> rear;
  std::array<std::vector<size_t>, 64> paths;
  for (size_t i = 0; i < groom.segments.size(); i += 128) {
    int lock = int(-1 - groom.segments[i + 2].w) % 128;
    paths.at(lock).push_back(i);
  }
  for (int lock = 0; lock < 64; ++lock) {
    const auto tip = hair.GuideRest(lock * 9 + 8);
    if (hair.HasGuide(lock) && tip.y < 0 && tip.z < -.16f) rear.push_back(lock);
  }
  if (rear.size() < 3) throw std::runtime_error("Replay requires at least three long rear locks");
  std::sort(rear.begin(), rear.end(), [&hair](int a, int b) {
    return hair.GuideRest(a * 9 + 8).x < hair.GuideRest(b * 9 + 8).x;
  });
  const std::array<int, 3> visible{rear.front(), rear[rear.size() / 2], rear.back()};

  std::ofstream out(destination);
  out.imbue(std::locale::classic());
  out << std::fixed << std::setprecision(6);
  out << "const HAIR_TRACE={\"label\":\"" << (input ? "Vela / sampled rear locks" : "Procedural fixture")
      << "\",\"fps\":30,\"segments\":" << groom.segments.size() / 4 << ",\"longLocks\":" << rear.size()
      << ",\"locks\":[";
  for (size_t g = 0; g < visible.size(); ++g) {
    if (g) out << ',';
    const auto id = visible[g];
    const auto& strands = paths[id];
    out << "{\"id\":" << id << ",\"count\":" << strands.size() << ",\"rest\":[";
    for (int node = 0; node < 9; ++node) {
      if (node) out << ',';
      WritePoint(out, hair.GuideRest(id * 9 + node));
    }
    out << "],\"planes\":[";
    for (int node = 0; node < 9; ++node) {
      if (node) out << ',';
      out << hair.GuideStops(id * 9 + node).size();
    }
    out << "],\"strands\":[";
    const size_t samples = std::min<size_t>(strands.size(), 16);
    for (size_t sample = 0; sample < samples; ++sample) {
      if (sample) out << ',';
      const auto base = strands[sample * (strands.size() - 1) / std::max<size_t>(1, samples - 1)];
      out << '[';
      for (int point = 0; point <= 32; ++point) {
        if (point) out << ',';
        const auto vert = base + (point == 32 ? 125 : point * 4);
        WritePoint(out, groom.segments[vert].GetAsVec3() - groom.head);
      }
      out << ']';
    }
    out << "]}";
  }

  float peak = 0;
  Pose pose;
  pose.fill(plVec4::MakeZero());
  out << "],\"frames\":[";
  for (int frame = 0; frame <= 180; ++frame) {
    Step(hair, pose, frame, plVec3::MakeZero());
    peak = std::max(peak, hair.SwingPeak());
    if (frame == 60) {
      const auto paused = pose;
      Step(hair, pose, frame, plVec3::MakeZero());
      if (paused != pose) throw std::runtime_error("Repeated timestamp changed the output");
    }
    if (frame % 2) continue;
    if (frame) out << ',';
    out << '[';
    for (size_t g = 0; g < visible.size(); ++g) {
      if (g) out << ',';
      out << '[';
      for (int node = 0; node < 9; ++node) {
        if (node) out << ',';
        WritePoint(out, pose[visible[g] * 9 + node].GetAsVec3());
      }
      out << ']';
    }
    out << ']';
  }
  if (peak < .001f) throw std::runtime_error("Replay never moved");
  Step(hair, pose, 181, plVec3(100, 0, 0));
  if (hair.SwingPeak() != 0) throw std::runtime_error("Teleport did not reset inertial motion");
  out << "],\"peakMm\":" << peak * 1000.f << "};\n";
  out.close();
  if (!out) throw std::runtime_error("Replay could not be written");
  std::cout << "181 steps at 60 Hz, 91 snapshots, root pins, pause, bounds and teleport passed. Peak swing "
            << peak * 1000.f << " mm.\n";
  return 0;
}

int main(int argc, char** argv) {
  if (argc < 2 || argc > 3) {
    std::cerr << "Usage: Replay.exe trace.js [Player.sunny]\n";
    return 2;
  }
  plStartup::StartupCoreSystems();
  int code = 1;
  try {
    code = Run(argv[1], argc == 3 ? argv[2] : nullptr);
  } catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
  }
  plStartup::ShutdownCoreSystems();
  return code;
}
