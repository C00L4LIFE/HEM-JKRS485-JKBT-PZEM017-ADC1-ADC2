#pragma once
// Contrat MQTT avec le relay board RMMBS (modules/energie/sem-meter.md de ce projet) :
// toute modification oblige à modifier les deux côtés. Sans dépendance ESPHome.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace esphome::sem_meter {

constexpr size_t SEM_TEXT_SIZE = 32;  // NUL compris : 31 octets UTF-8 au plus

struct SemValues {
  bool ok{false};
  float v{0}, a{0}, w{0}, pf{0}, hz{0};
  uint32_t wh{0};
};

// Retire " \ et les caractères de contrôle, coupe à 31 octets sans casser un caractère UTF-8
inline void sem_clean_text(char *out, const char *in) {
  size_t n = 0;
  size_t i = 0;
  while (in[i] == ' ')
    i++;
  while (in[i]) {
    const uint8_t c = (uint8_t) in[i];
    const size_t len = c < 0x80 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 0;
    bool valid = len > 0 && !(len == 1 && (c < 0x20 || c == 0x7F || c == '"' || c == '\\'));
    for (size_t k = 1; valid && k < len; k++)
      valid = ((uint8_t) in[i + k] & 0xC0) == 0x80;
    if (!valid) {
      i++;
      continue;
    }
    if (n + len >= SEM_TEXT_SIZE)
      break;
    memcpy(out + n, in + i, len);
    n += len;
    i += len;
  }
  while (n > 0 && out[n - 1] == ' ')
    n--;
  out[n] = '\0';
}

inline float sem_safe(float x) { return std::isfinite(x) && x > 0 ? x : 0.0f; }

inline int sem_state_json(char *out, size_t size, const SemValues &s) {
  // AT32 muet : aucune mesure, jamais une ancienne valeur
  if (!s.ok)
    return snprintf(out, size, "{\"ok\":0}");
  return snprintf(out, size, "{\"ok\":1,\"v\":%.1f,\"a\":%.2f,\"w\":%.1f,\"pf\":%.2f,\"hz\":%.1f,\"wh\":%lu}",
                  sem_safe(s.v), sem_safe(s.a), sem_safe(s.w), sem_safe(s.pf), sem_safe(s.hz), (unsigned long) s.wh);
}

}  // namespace esphome::sem_meter
