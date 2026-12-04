// Test du décodeur SEM-METER sur PC (aucune carte requise). Depuis ce dossier :
//   cl /std:c++17 /EHsc /utf-8 /I ..\..\components\sem_meter test.cpp && test
//   g++ -std=c++17 -I ../../components/sem_meter test.cpp -o test && ./test
// trame_001.hex : trame réelle publiée par github.com/quky/sem-meter-esphome (licence MIT).
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

#include "sem_decoder.h"
#include "sem_format.h"

using namespace esphome::sem_meter;

static int failures = 0;
#define CHECK(c) \
  do { \
    if (!(c)) { \
      printf("ECHEC ligne %d : %s\n", __LINE__, #c); \
      failures++; \
    } \
  } while (0)
static bool near(float a, float b) { return std::fabs(a - b) < 0.011f; }

static int feed(SemDecoder &d, const std::vector<uint8_t> &data) {
  int frames = 0;
  for (uint8_t b : data)
    frames += d.feed(b);
  return frames;
}

int main() {
  std::ifstream file("trame_001.hex");
  std::vector<uint8_t> frame;
  for (std::string h; file >> h;)
    frame.push_back((uint8_t) strtoul(h.c_str(), nullptr, 16));
  CHECK(frame.size() == SEM_FRAME_SIZE);

  SemDecoder d;
  CHECK(feed(d, frame) == 1);
  const SemFrame &f = d.frame();
  CHECK(near(f.phases[0].voltage, 119.9f) && near(f.phases[1].voltage, 119.9f));
  CHECK(near(f.phases[1].angle, -178.4f) && f.phases[0].frequency == 59);
  CHECK(f.phases[0].present() && f.phases[1].present() && !f.phases[2].present());
  CHECK(near(f.channels[2].current, 4.10f) && near(f.channels[2].power, 443.40f));
  CHECK(near(f.channels[2].apparent, 492.29f) && f.channels[2].energy_wh == 455);
  CHECK(f.channels[2].reference == 1 && f.channels[2].active() && !f.channels[4].active());
  CHECK(near(f.channels[16].current, 18.66f) && near(f.channels[16].power, 2290.54f));

  // Bruit avant, trame tronquée, trame corrompue : on se resynchronise sans trame fausse
  std::vector<uint8_t> noise = {0x00, 0x5A, 0x5A, 0x01, 0xFF};
  noise.insert(noise.end(), frame.begin(), frame.end());
  CHECK(feed(d, noise) == 1);
  std::vector<uint8_t> cut(frame.begin(), frame.begin() + 300);
  cut.insert(cut.end(), frame.begin(), frame.end());
  cut.insert(cut.end(), frame.begin(), frame.end());
  CHECK(feed(d, cut) == 2);
  std::vector<uint8_t> bad = frame;
  bad[100] ^= 0x10;
  CHECK(feed(d, bad) == 0);
  CHECK(feed(d, frame) == 1);

  char text[SEM_TEXT_SIZE];
  sem_clean_text(text, "  Frigo \"bleu\"\\\n ");
  CHECK(std::string(text) == "Frigo bleu");
  sem_clean_text(text, "éééééééééééééééééééé");
  CHECK(strlen(text) == 30);

  char json[256];
  SemValues s;
  sem_state_json(json, sizeof(json), s);
  CHECK(std::string(json) == "{\"ok\":0}");
  s = {true, 121.7f, 1.23f, 148.2f, 0.98f, 60.0f, 4294967295u};
  sem_state_json(json, sizeof(json), s);
  CHECK(std::string(json) == "{\"ok\":1,\"v\":121.7,\"a\":1.23,\"w\":148.2,\"pf\":0.98,\"hz\":60.0,\"wh\":4294967295}");
  s.w = NAN;
  s.v = -3;
  sem_state_json(json, sizeof(json), s);
  CHECK(strstr(json, "\"w\":0.0") && strstr(json, "\"v\":0.0"));

  printf(failures ? "%d echec(s)\n" : "Tous les tests passent\n", failures);
  return failures != 0;
}
