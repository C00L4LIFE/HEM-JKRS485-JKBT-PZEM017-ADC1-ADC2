#pragma once
// Trame de l'AT32F421 du SEM-METER (W338). Sans dépendance ESPHome : testé sur PC
// (tests/sem_meter).
//
// Format établi d'après le code de l'AT32 (github.com/tinic/semmeter-nem, constructeur de
// trame 0x08004422) et vérifié sur une trame capturée (github.com/quky/sem-meter-esphome) :
//   5A 01 01 01 <crc8> <longueur u16 = 440> puis 440 octets, gros-boutiste :
//     u32 compteur
//     3 x phase     : état u8, tension u16 (0,1 V), angle i16 (0,1 °), fréquence u8
//     19 x capteur  : id u8, état u8, phase de référence u8, courant u16 (0,01 A),
//                     tension u16 (0,1 V), angle u16 (0,1 °), VA u32 (0,01),
//                     W u32 (0,01), Wh u32, fréquence u8
//   crc8 : polynôme 0x31, départ 0xFF, sur les 440 octets.
//   Les "marqueurs" 0xFF / 0x3B / 0x3C des autres projets sont l'octet de fréquence de
//   l'enregistrement précédent (absente / 59 Hz / 60 Hz).
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace esphome::sem_meter {

constexpr size_t SEM_HEADER_SIZE = 7;
constexpr size_t SEM_PAYLOAD_SIZE = 440;
constexpr size_t SEM_FRAME_SIZE = SEM_HEADER_SIZE + SEM_PAYLOAD_SIZE;
constexpr int SEM_PHASES = 3;
constexpr int SEM_CHANNELS = 19;  // 0-15 : pinces, 16-18 : phases A, B, C
constexpr int SEM_FIRST_MAIN = 16;
constexpr uint8_t SEM_STATUS_VALID = 0x04;

struct SemPhase {
  uint8_t status{0};
  float voltage{0};
  float angle{0};
  uint8_t frequency{0};
  bool present() const { return (this->status & SEM_STATUS_VALID) != 0; }
};

struct SemRecord {
  uint8_t status{0};
  uint8_t reference{0};  // phase dont la tension a servi au calcul (0 = A)
  float current{0};
  float voltage{0};
  float angle{0};
  float apparent{0};
  float power{0};
  uint32_t energy_wh{0};
  uint8_t frequency{0};
  bool active() const { return (this->status & SEM_STATUS_VALID) != 0; }
};

struct SemFrame {
  SemPhase phases[SEM_PHASES];
  SemRecord channels[SEM_CHANNELS];
};

inline uint8_t sem_crc8(const uint8_t *data, size_t len) {
  uint8_t crc = 0xFF;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (int b = 0; b < 8; b++)
      crc = (crc & 0x80) ? (uint8_t) ((crc << 1) ^ 0x31) : (uint8_t) (crc << 1);
  }
  return crc;
}

class SemDecoder {
 public:
  // Vrai quand `data` termine une trame valide, alors disponible dans frame().
  bool feed(uint8_t data) {
    this->buffer_[this->size_++] = data;
    while (this->size_ > 0) {
      if (!this->header_ok_()) {
        this->resync_();
        continue;
      }
      if (this->size_ < SEM_FRAME_SIZE)
        return false;
      if (sem_crc8(this->buffer_ + SEM_HEADER_SIZE, SEM_PAYLOAD_SIZE) == this->buffer_[4] && this->parse_()) {
        this->size_ = 0;
        return true;
      }
      this->errors_++;
      this->resync_();
    }
    return false;
  }

  const SemFrame &frame() const { return this->frame_; }
  uint32_t errors() const { return this->errors_; }

 protected:
  bool header_ok_() const {
    // L'octet 4 (crc) est libre
    static const int16_t EXPECTED[SEM_HEADER_SIZE] = {0x5A, 0x01, 0x01, 0x01, -1, 0x01, 0xB8};
    for (size_t i = 0; i < SEM_HEADER_SIZE && i < this->size_; i++) {
      if (EXPECTED[i] >= 0 && this->buffer_[i] != EXPECTED[i])
        return false;
    }
    return true;
  }

  // Abandonne le premier octet et repart du 0x5A suivant
  void resync_() {
    size_t i = 1;
    while (i < this->size_ && this->buffer_[i] != 0x5A)
      i++;
    this->size_ -= i;
    memmove(this->buffer_, this->buffer_ + i, this->size_);
  }

  static uint16_t u16_(const uint8_t *p) { return (uint16_t) ((p[0] << 8) | p[1]); }
  static uint32_t u32_(const uint8_t *p) { return ((uint32_t) u16_(p) << 16) | u16_(p + 2); }
  static uint8_t hz_(uint8_t raw) { return raw == 0xFF ? 0 : raw; }

  bool parse_() {
    SemFrame f;
    const uint8_t *p = this->buffer_ + SEM_HEADER_SIZE + 4;
    for (SemPhase &phase : f.phases) {
      phase.status = p[0];
      phase.voltage = u16_(p + 1) / 10.0f;
      phase.angle = (int16_t) u16_(p + 3) / 10.0f;
      phase.frequency = hz_(p[5]);
      p += 6;
    }
    for (int i = 0; i < SEM_CHANNELS; i++, p += 22) {
      if (p[0] != i)
        return false;
      SemRecord &r = f.channels[i];
      r.status = p[1];
      r.reference = p[2];
      r.current = u16_(p + 3) / 100.0f;
      r.voltage = u16_(p + 5) / 10.0f;
      r.angle = u16_(p + 7) / 10.0f;
      r.apparent = u32_(p + 9) / 100.0f;
      r.power = u32_(p + 13) / 100.0f;
      r.energy_wh = u32_(p + 17);
      r.frequency = hz_(p[21]);
    }
    this->frame_ = f;
    return true;
  }

  uint8_t buffer_[SEM_FRAME_SIZE];
  size_t size_{0};
  uint32_t errors_{0};
  SemFrame frame_;
};

}  // namespace esphome::sem_meter
