#pragma once
#include <string>

#include "esphome/components/uart/uart.h"
#include "esphome/components/web_server_base/web_server_base.h"
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"

#include "sem_decoder.h"
#include "sem_format.h"

namespace esphome::sem_meter {

// Réglages d'un capteur, en flash. Ajouter un champ = nouvelle clé de préférence.
struct SemConfig {
  char name[SEM_TEXT_SIZE];
  char location[SEM_TEXT_SIZE];
  float gain_v;  // %, phases seulement : les pinces prennent la tension de main_1
  float gain_a;  // %
  float gain_w;  // %
  float max_a;   // seuil de surcharge, 0 = désactivé
};

// Accès réglés depuis /capteurs, en flash. Champ vide = valeur de sem-meter.yaml.
struct SemAccess {
  char broker[64];
  char user[64];
  char password[64];
  char web_password[64];
  uint16_t port;
};

class SemMeter : public Component, public uart::UARTDevice {
 public:
  void set_meter_id(const char *id) { this->meter_id_ = id; }
  void set_version(const char *version) { this->version_ = version; }
  void set_first_wifi(const char *ssid, const char *password) {
    this->first_ssid_ = ssid;
    this->first_password_ = password;
  }

  void setup() override;
  void loop() override;
  void dump_config() override;
  void on_safe_shutdown() override { this->save_energy_(); }
  // Avant le WiFi (250) : les démarrages rapprochés effacent le réseau mémorisé
  float get_setup_priority() const override { return setup_priority::DATA; }

  bool is_online() const { return this->online_; }
  // Tension d'une source (0 = A, 1 = B, 2 = C), 0 si absente ou AT32 muet
  float source_voltage(int phase) const { return this->online_ ? this->values_[SEM_FIRST_MAIN + phase].v : 0.0f; }
  bool overload() const;
  std::string overload_names() const;
  // Vrai quand l'AT32 n'a pas pu calculer les pinces avec la seule tension de main_1
  bool doubtful_reference() const;
  uint8_t quick_boots() const { return this->quick_boots_; }

  const SemConfig &config(int i) const { return this->config_[i]; }
  const SemValues &values(int i) const { return this->values_[i]; }
  const SemFrame &frame() const { return this->decoder_.frame(); }
  uint32_t frame_errors() const { return this->decoder_.errors(); }
  const SemAccess &access() const { return this->access_; }
  static std::string sensor_id(int i);

  // À appeler depuis la boucle principale
  void apply_config(int i, SemConfig config);
  // Enregistre puis redémarre
  void apply_access(SemAccess access);
  void reset_web_password();
  void reset_wifi();
  void reset_all();

 protected:
  void load_access_();
  void save_first_wifi_();
  void check_quick_boots_();
  void erase_wifi_();
  void on_frame_(uint32_t now);
  void check_overload_(int i, uint32_t now);
  void save_energy_();
  void publish_step_(uint32_t now);
  std::string topic_(int i, const char *leaf) const;
  void publish_info_(int i);
  void publish_discovery_(int i);

  const char *meter_id_{""};
  const char *version_{""};
  const char *first_ssid_{nullptr};
  const char *first_password_{nullptr};
  SemDecoder decoder_;
  SemConfig config_[SEM_CHANNELS];
  SemValues values_[SEM_CHANNELS];
  uint64_t energy_mwh_[SEM_CHANNELS]{};
  uint64_t energy_saved_[SEM_CHANNELS]{};
  uint32_t overload_since_[SEM_CHANNELS]{};
  bool overload_[SEM_CHANNELS]{};
  ESPPreferenceObject config_pref_[SEM_CHANNELS];
  SemAccess access_{};
  ESPPreferenceObject access_pref_;
  ESPPreferenceObject energy_pref_;
  ESPPreferenceObject boot_pref_;

  uint32_t last_frame_ms_{0};
  uint32_t last_save_ms_{0};
  uint32_t last_state_ms_{0};
  uint32_t last_announce_ms_{0};
  uint32_t announce_{0};  // capteurs dont info + découverte sont à publier (bits)
  uint32_t alert_{0};     // capteurs dont l'état de surcharge est à publier (bits)
  int next_state_{SEM_CHANNELS};
  uint8_t quick_boots_{0};
  bool online_{false};
  bool mqtt_connected_{false};
};

// Pages /capteurs (noms, calibration, maintenance) et /diagnostic (champs bruts de l'AT32)
class SemWeb : public Component, public AsyncWebHandler {
 public:
  SemWeb(web_server_base::WebServerBase *base, SemMeter *meter) : base_(base), meter_(meter) {}
  void setup() override {
    this->base_->init();
    this->base_->add_handler(this);
  }
  float get_setup_priority() const override { return setup_priority::WIFI - 1.0f; }
  bool canHandle(AsyncWebServerRequest *request) const override;
  void handleRequest(AsyncWebServerRequest *request) override;

 protected:
  void send_page_(AsyncWebServerRequest *request);
  void send_diagnostic_(AsyncWebServerRequest *request);
  void save_(AsyncWebServerRequest *request);
  void save_access_(AsyncWebServerRequest *request);
  void action_(AsyncWebServerRequest *request);

  web_server_base::WebServerBase *base_;
  SemMeter *meter_;
};

}  // namespace esphome::sem_meter
