#pragma once
// The same made-up ten seconds for our card and for the fork's (fork_painter.cpp)
#include <cmath>
#include <random>
struct SceneValue { float mean, spread; };
inline SceneValue sceneValue(int graph, int i) {
  const float wave = std::sin(i * 0.2f + graph), quick = std::sin(i * 1.7f + graph * 2);
  const float spike = i == 60 ? 1.0f : 0.0f, step = i > 70 ? 1.0f : 0.0f;
  switch (graph) {
    case 0: return {8.3f + quick * 0.4f + spike * 9, 1.2f + (i % 17 == 0 ? 3 : 0) + spike * 4};
    case 1: return {74 + wave * 9, 0};
    case 2: return {7 + step * 6, 0};
    case 3: return {1.5f + wave, 0};
    case 4: return {i == 30 || i == 61 ? 2.0f : 0, 0};
    case 5: return {8.3f + quick * 0.2f + spike * 6, 0.7f + spike * 3};
    case 6: return {4.4f + wave * 0.6f, 1.1f};
    case 7: return {1.9f + quick * 0.3f, 0.8f};
    case 8: return {float(i % 20 == 0), 0};
    case 9: return {i == 62 ? 1.0f : 0, 0};
    case 10: return {1.8f + 0.3f * wave, 0.6f};
    case 11: return {2.6f + 0.5f * quick, 0.9f};
    case 12: return {97.5f + wave, 0};
    case 13: return {31 + wave * 6, 8};
    case 14: return {i == 45 ? 2.0f : 0, 0};
    case 15: return {0.5f + quick * 0.2f, 0.4f};
    case 16: return {24 + wave * 2, 4};
    default: return {1.4f + quick * 0.3f, 0.7f};
  }
}
inline float sceneSecond(int graph, int i) {
  const float wave = std::sin(i * 0.2f + graph);
  switch (graph) {
    case 1: return 62 + wave * 8;
    case 15: return 1.2f + wave * 0.2f;
    case 13: return 30;
    case 14: return i == 45 ? 1.0f : 0;
    default: return 0;
  }
}
