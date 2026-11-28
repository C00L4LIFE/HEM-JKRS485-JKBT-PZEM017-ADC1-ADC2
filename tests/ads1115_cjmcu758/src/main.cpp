// Test ADS1115 + 2x CJMCU-758 (ACS758-100B) -- acces registres direct, aucune librairie.
//   A0 = tension PV1 (diviseur), A1 = intensite PV1 (OUT1)
//   A2 = tension PV2 (diviseur), A3 = intensite PV2 (OUT1)
// Une ligne par seconde (moyenne de 32 mesures par voie a 860 SPS).
// Commandes serie : 'z' = zero des intensites (SANS courant),
//                   'v' = A0/A2 en +/-4.096 V (mesure directe, sans diviseur).
#include <Arduino.h>
#include <Wire.h>

static const int SDA_PIN = 21;
static const int SCL_PIN = 22;
static const uint8_t ADS_ADDR = 0x48;

// --- Calibration ------------------------------------------------------------
// ACS758LCB-100B alimente en 3,3 V (ratiometrique) : 20 mV/A x 3,3/5 = 13,2 mV/A,
// zero = VCC/2 = 1650 mV. (Un 100U : 26,4 mV/A et zero ~400 mV sous 3,3 V.)
static const float CURRENT_MV_PER_A = 13.2f;
static float current_zero_mv[2] = {1650.0f, 1650.0f};  // remplace par 'z'
// Diviseur PV : 5 x 300k / 2,2k -> (1500 + 2,2) / 2,2 = 682,8 (theorique, a calibrer).
static const float VOLT_RATIO[2] = {682.8f, 682.8f};

static const int SAMPLES = 32;
// Gain par voie : tensions PV < 256 mV (85 V / 682,8 = 124 mV), capteurs 0-3,3 V.
struct Gain { uint8_t pga; float fs_mv; };
static const Gain GAIN_V = {5, 256.0f};   // +/-0.256 V
static const Gain GAIN_I = {1, 4096.0f};  // +/-4.096 V
static Gain CH_GAIN[4] = {GAIN_V, GAIN_I, GAIN_V, GAIN_I};  // 'v' : A0/A2 en +/-4.096 V

static bool write16(uint8_t reg, uint16_t v) {
  Wire.beginTransmission(ADS_ADDR);
  Wire.write(reg); Wire.write(v >> 8); Wire.write(v & 0xFF);
  return Wire.endTransmission() == 0;
}

static bool read16(uint8_t reg, uint16_t &v) {
  Wire.beginTransmission(ADS_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom(ADS_ADDR, (uint8_t)2) != 2) return false;
  v = (Wire.read() << 8) | Wire.read();
  return true;
}

// Mesure unique simple (AINx vs GND), 860 SPS.
static bool measure(uint8_t ch, float &mv) {
  uint16_t cfg = 0x8000 | ((4 + ch) << 12) | (CH_GAIN[ch].pga << 9) | 0x0100 | (7 << 5) | 0x0003;
  if (!write16(0x01, cfg)) return false;
  uint32_t t0 = millis();
  uint16_t st = 0;
  do {
    if (!read16(0x01, st)) return false;
    if (millis() - t0 > 20) return false;
  } while (!(st & 0x8000));
  uint16_t raw;
  if (!read16(0x00, raw)) return false;
  mv = (int16_t)raw * CH_GAIN[ch].fs_mv / 32768.0f;
  return true;
}

// Moyenne de SAMPLES mesures, NAN si erreur I2C.
static float average_mv(uint8_t ch) {
  float sum = 0, mv;
  int ok = 0;
  for (int i = 0; i < SAMPLES; i++)
    if (measure(ch, mv)) { sum += mv; ok++; }
  return ok ? sum / ok : NAN;
}

// Niveaux des lignes avant Wire.begin : une ligne reliee a un module alimente
// (pull-up externe) reste HAUTE meme avec le pull-down interne active.
static void check_lines() {
  for (int pin : {SDA_PIN, SCL_PIN}) {
    pinMode(pin, INPUT_PULLDOWN); delay(2);
    int pd = digitalRead(pin);
    pinMode(pin, INPUT);
    if (!pd) Serial.printf("GPIO%d (%s) sans pull-up : fil debranche ?\n",
                           pin, pin == SDA_PIN ? "SDA" : "SCL");
  }
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== ADS1115 + CJMCU-758 : A0=U1 A1=I1 A2=U2 A3=I2 ===");
  check_lines();
  Wire.begin(SDA_PIN, SCL_PIN, 400000);
  Wire.beginTransmission(ADS_ADDR);
  if (Wire.endTransmission() != 0)
    Serial.printf("ADS1115 absent en 0x%02X (SDA=%d SCL=%d)\n", ADS_ADDR, SDA_PIN, SCL_PIN);
  Serial.println("'z' = zero des intensites (sans courant), 'v' = A0/A2 en +/-4.096 V");
}

void loop() {
  uint32_t t0 = millis();

  float mv[4];
  for (int ch = 0; ch < 4; ch++) mv[ch] = average_mv(ch);

  while (Serial.available()) {
    char c = Serial.read();
    if (c == 'z' && !isnan(mv[1]) && !isnan(mv[3])) {
      current_zero_mv[0] = mv[1];
      current_zero_mv[1] = mv[3];
      Serial.printf("Zero : I1 = %.1f mV, I2 = %.1f mV\n", mv[1], mv[3]);
    }
    if (c == 'v') {
      bool direct = CH_GAIN[0].pga == GAIN_V.pga;
      CH_GAIN[0] = CH_GAIN[2] = direct ? GAIN_I : GAIN_V;
      Serial.printf("A0/A2 -> %s\n", direct ? "+/-4.096 V (mesure directe, U1/U2 en V = mV/1000 x 682,8 : ignorer)"
                                            : "+/-0.256 V (diviseur PV)");
    }
  }

  if (isnan(mv[0]) || isnan(mv[1]) || isnan(mv[2]) || isnan(mv[3])) {
    Serial.println("erreur I2C");
  } else {
    float u1 = mv[0] / 1000.0f * VOLT_RATIO[0];
    float i1 = (mv[1] - current_zero_mv[0]) / CURRENT_MV_PER_A;
    float u2 = mv[2] / 1000.0f * VOLT_RATIO[1];
    float i2 = (mv[3] - current_zero_mv[1]) / CURRENT_MV_PER_A;
    Serial.printf("U1 %6.2f V (%6.2f mV) | I1 %6.2f A (%6.1f mV) | "
                  "U2 %6.2f V (%6.2f mV) | I2 %6.2f A (%6.1f mV)\n",
                  u1, mv[0], i1, mv[1], u2, mv[2], i2, mv[3]);
  }

  uint32_t dt = millis() - t0;
  if (dt < 1000) delay(1000 - dt);
}
