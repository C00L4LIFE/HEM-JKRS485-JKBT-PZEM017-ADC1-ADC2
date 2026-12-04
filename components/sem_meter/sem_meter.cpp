#include "sem_meter.h"

#include <algorithm>
#include <cinttypes>
#include <esp_system.h>
#include <nvs.h>

#include "esphome/components/mqtt/mqtt_client.h"
#include "esphome/components/wifi/wifi_component.h"
#include "esphome/core/application.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

namespace esphome::sem_meter {

static const char *const TAG = "sem_meter";

// Clés fixes : noms et cumuls survivent aux mises à jour
static constexpr uint32_t PREF_CONFIG = 0x53454D00;  // + numéro du capteur
static constexpr uint32_t PREF_ENERGY = 0x53454D80;
static constexpr uint32_t PREF_BOOTS = 0x53454D81;
static constexpr uint32_t PREF_ACCESS = 0x53454D82;
static constexpr uint32_t PREF_FIRST_WIFI = 0x53454D83;
// Clé du réseau choisi au portail (WiFiComponent::start, sans réseau dans le YAML)
static constexpr const char *WIFI_PREF_KEY = "88491487";
static constexpr uint32_t WIFI_PREF = 88491487UL;

static constexpr uint32_t OFFLINE_MS = 10000;
static constexpr uint32_t STATE_MS = 5000;
static constexpr uint32_t SAVE_MS = 60000;
static constexpr uint32_t OVERLOAD_MS = 10000;
static constexpr uint32_t QUICK_BOOT_MS = 10000;
static constexpr uint8_t QUICK_BOOT_MAX = 5;
static constexpr uint32_t ALL_CHANNELS = (1UL << SEM_CHANNELS) - 1;

std::string SemMeter::sensor_id(int i) {
  char id[20];
  if (i >= SEM_FIRST_MAIN) {
    snprintf(id, sizeof(id), "main_%d", i - SEM_FIRST_MAIN + 1);
  } else {
    snprintf(id, sizeof(id), "ct_%02d", i + 1);
  }
  return id;
}

static SemConfig default_config(int i) {
  SemConfig c{};
  static const char *const MAINS[] = {"Phase L1", "Phase L2", "Phase L3"};
  if (i >= SEM_FIRST_MAIN) {
    snprintf(c.name, sizeof(c.name), "%s", MAINS[i - SEM_FIRST_MAIN]);
  } else {
    snprintf(c.name, sizeof(c.name), "Circuit %d", i + 1);
    c.max_a = 40;  // pinces 50 A
  }
  c.gain_v = c.gain_a = c.gain_w = 100;
  return c;
}

void SemMeter::setup() {
  this->check_quick_boots_();
  this->load_access_();
  this->save_first_wifi_();
  for (int i = 0; i < SEM_CHANNELS; i++) {
    this->config_pref_[i] = global_preferences->make_preference<SemConfig>(PREF_CONFIG + i, true);
    if (!this->config_pref_[i].load(&this->config_[i]))
      this->config_[i] = default_config(i);
  }
  // Noms par défaut d'avant la 1.2.0, enregistrés en flash depuis /capteurs
  static const char *const OLD_MAINS[] = {"Inverter OUT", "Secteur IN (EDH)", "Générateur IN"};
  for (int i = SEM_FIRST_MAIN; i < SEM_CHANNELS; i++) {
    if (strcmp(this->config_[i].name, OLD_MAINS[i - SEM_FIRST_MAIN]) == 0)
      memcpy(this->config_[i].name, default_config(i).name, SEM_TEXT_SIZE);
  }
  this->energy_pref_ = global_preferences->make_preference<uint64_t[SEM_CHANNELS]>(PREF_ENERGY, true);
  if (!this->energy_pref_.load(&this->energy_mwh_))
    memset(this->energy_mwh_, 0, sizeof(this->energy_mwh_));
  memcpy(this->energy_saved_, this->energy_mwh_, sizeof(this->energy_mwh_));
}

// Avant le démarrage de MQTT et du serveur web (priorités plus basses)
void SemMeter::load_access_() {
  this->access_pref_ = global_preferences->make_preference<SemAccess>(PREF_ACCESS, true);
  SemAccess &a = this->access_;
  if (!this->access_pref_.load(&a)) {
    a = SemAccess{};
    return;
  }
  if (a.broker[0])
    mqtt::global_mqtt_client->set_broker_address(a.broker);
  if (a.port)
    mqtt::global_mqtt_client->set_broker_port(a.port);
  if (a.user[0])
    mqtt::global_mqtt_client->set_username(a.user);
  if (a.password[0])
    mqtt::global_mqtt_client->set_password(a.password);
  if (a.web_password[0])
    web_server_base::global_web_server_base->set_auth_password(a.web_password);
}

// Une seule fois : une réinitialisation du Wi-Fi ouvre ensuite le portail
void SemMeter::save_first_wifi_() {
  if (this->first_ssid_ == nullptr)
    return;
  auto done_pref = global_preferences->make_preference<uint8_t>(PREF_FIRST_WIFI, true);
  uint8_t done = 0;
  if (done_pref.load(&done) && done)
    return;
  auto wifi_pref = global_preferences->make_preference<wifi::SavedWifiSettings>(WIFI_PREF, true);
  wifi::SavedWifiSettings wifi{};
  if (!wifi_pref.load(&wifi)) {
    wifi = wifi::SavedWifiSettings{};
    strncpy(wifi.ssid, this->first_ssid_, sizeof(wifi.ssid) - 1);
    strncpy(wifi.password, this->first_password_, sizeof(wifi.password) - 1);
    wifi_pref.save(&wifi);
  }
  done = 1;
  done_pref.save(&done);
  global_preferences->sync();
}

void SemMeter::apply_access(SemAccess access) {
  // access_ reste inchangé : le serveur web lit encore son mot de passe dedans
  this->access_pref_.save(&access);
  global_preferences->sync();
  App.safe_reboot();
}

void SemMeter::reset_web_password() {
  SemAccess access = this->access_;
  memset(access.web_password, 0, sizeof(access.web_password));
  this->apply_access(access);
}

// Dernier recours sans bouton : 5 mises sous tension de moins de 10 s d'affilée
void SemMeter::check_quick_boots_() {
  this->boot_pref_ = global_preferences->make_preference<uint8_t>(PREF_BOOTS, true);
  uint8_t count = 0;
  this->boot_pref_.load(&count);
  if (esp_reset_reason() != ESP_RST_POWERON)
    return;
  count++;
  this->quick_boots_ = count;
  if (count >= QUICK_BOOT_MAX) {
    ESP_LOGW(TAG, "%u démarrages rapprochés : WiFi réinitialisé", count);
    this->erase_wifi_();
    count = 0;
  }
  this->boot_pref_.save(&count);
  global_preferences->sync();
  this->set_timeout(QUICK_BOOT_MS, [this]() {
    uint8_t zero = 0;
    this->boot_pref_.save(&zero);
    global_preferences->sync();
  });
}

void SemMeter::erase_wifi_() {
  nvs_handle_t handle;
  if (nvs_open("esphome", NVS_READWRITE, &handle) != ESP_OK)
    return;
  nvs_erase_key(handle, WIFI_PREF_KEY);
  nvs_commit(handle);
  nvs_close(handle);
}

void SemMeter::reset_wifi() {
  this->erase_wifi_();
  App.safe_reboot();
}

void SemMeter::reset_all() {
  global_preferences->reset();
  App.reboot();
}

void SemMeter::loop() {
  const uint32_t now = millis();
  uint8_t data[128];
  size_t len = std::min<size_t>(this->available(), sizeof(data));
  if (len > 0 && this->read_array(data, len)) {
    for (size_t i = 0; i < len; i++) {
      if (this->decoder_.feed(data[i]))
        this->on_frame_(now);
    }
  }
  if (this->online_ && now - this->last_frame_ms_ > OFFLINE_MS) {
    ESP_LOGW(TAG, "AT32 muet depuis 10 s");
    this->online_ = false;
    for (int i = 0; i < SEM_CHANNELS; i++) {
      this->values_[i] = SemValues{};
      this->overload_since_[i] = 0;
      if (this->overload_[i]) {
        this->overload_[i] = false;
        this->alert_ |= 1UL << i;
      }
    }
  }
  if (now - this->last_save_ms_ >= SAVE_MS) {
    this->last_save_ms_ = now;
    this->save_energy_();
  }
  this->publish_step_(now);
}

void SemMeter::on_frame_(uint32_t now) {
  const SemFrame &f = this->decoder_.frame();
  // Un trou dans les trames n'est pas facturé : la puissance y est inconnue
  const uint32_t elapsed = this->online_ ? now - this->last_frame_ms_ : 0;
  this->last_frame_ms_ = now;
  this->online_ = true;

  // Tension de main_1, commune aux 16 pinces
  const float voltage_a = f.phases[0].present() ? f.phases[0].voltage * this->config_[SEM_FIRST_MAIN].gain_v / 100 : 0;
  for (int i = 0; i < SEM_CHANNELS; i++) {
    const SemRecord &r = f.channels[i];
    const SemConfig &c = this->config_[i];
    const SemPhase &phase = f.phases[i >= SEM_FIRST_MAIN ? i - SEM_FIRST_MAIN : 0];
    SemValues s;
    s.ok = true;
    s.v = i >= SEM_FIRST_MAIN ? (phase.present() ? phase.voltage * c.gain_v / 100 : 0) : voltage_a;
    s.hz = phase.present() ? phase.frequency : 0;
    if (r.active()) {
      s.a = r.current * c.gain_a / 100;
      s.w = r.power * c.gain_w / 100;
      if (s.v * s.a > 0)
        s.pf = std::min(1.0f, s.w / (s.v * s.a));
    }
    this->energy_mwh_[i] += (uint64_t) (sem_safe(s.w) * elapsed / 3600.0f + 0.5f);
    s.wh = (uint32_t) (this->energy_mwh_[i] / 1000);
    this->values_[i] = s;
    this->check_overload_(i, now);
  }
}

void SemMeter::check_overload_(int i, uint32_t now) {
  const float max_a = this->config_[i].max_a;
  const bool over = max_a > 0 && this->values_[i].a > max_a;
  if (!over) {
    this->overload_since_[i] = 0;
  } else if (this->overload_since_[i] == 0) {
    this->overload_since_[i] = now | 1;
  }
  const bool alert = over && now - this->overload_since_[i] >= OVERLOAD_MS;
  if (alert != this->overload_[i]) {
    this->overload_[i] = alert;
    this->alert_ |= 1UL << i;
  }
}

bool SemMeter::overload() const {
  return std::any_of(this->overload_, this->overload_ + SEM_CHANNELS, [](bool o) { return o; });
}

std::string SemMeter::overload_names() const {
  std::string names;
  for (int i = 0; i < SEM_CHANNELS; i++) {
    if (!this->overload_[i])
      continue;
    if (!names.empty())
      names += ", ";
    names += this->config_[i].name;
  }
  return names;
}

bool SemMeter::doubtful_reference() const {
  if (!this->online_)
    return false;
  const SemFrame &f = this->decoder_.frame();
  // Avec plusieurs phases, l'AT32 moyenne leurs tensions et choisit seul la référence
  if (f.phases[1].present() || f.phases[2].present())
    return true;
  for (int i = 0; i < SEM_FIRST_MAIN; i++) {
    if (f.channels[i].active() && f.channels[i].reference != 0)
      return true;
  }
  return false;
}

void SemMeter::save_energy_() {
  bool changed = false;
  for (int i = 0; i < SEM_CHANNELS; i++)
    changed |= this->energy_mwh_[i] / 1000 != this->energy_saved_[i] / 1000;
  if (!changed)
    return;
  memcpy(this->energy_saved_, this->energy_mwh_, sizeof(this->energy_mwh_));
  this->energy_pref_.save(&this->energy_saved_);
  global_preferences->sync();
}

void SemMeter::apply_config(int i, SemConfig config) {
  this->config_[i] = config;
  this->config_pref_[i].save(&config);
  global_preferences->sync();
  this->announce_ |= 1UL << i;
}

std::string SemMeter::topic_(int i, const char *leaf) const {
  return std::string("semmeter/") + this->meter_id_ + "/" + sensor_id(i) + "/" + leaf;
}

// Un seul capteur par passage, pour ne pas bloquer la boucle
void SemMeter::publish_step_(uint32_t now) {
  const bool connected = mqtt::global_mqtt_client->is_connected();
  if (connected && !this->mqtt_connected_) {
    this->announce_ = ALL_CHANNELS;
    this->alert_ = ALL_CHANNELS;
  }
  this->mqtt_connected_ = connected;
  if (!connected)
    return;

  if (this->next_state_ < SEM_CHANNELS) {
    char json[160];
    sem_state_json(json, sizeof(json), this->values_[this->next_state_]);
    mqtt::global_mqtt_client->publish(this->topic_(this->next_state_, "state"), std::string(json), 0, false);
    this->next_state_++;
    return;
  }
  if (now - this->last_state_ms_ >= STATE_MS) {
    this->last_state_ms_ = now;
    this->next_state_ = 0;
    return;
  }
  if (this->alert_ != 0) {
    const int i = __builtin_ctz(this->alert_);
    if (mqtt::global_mqtt_client->publish(this->topic_(i, "alerte"), std::string(this->overload_[i] ? "ON" : "OFF"), 0,
                                          true))
      this->alert_ &= ~(1UL << i);
    return;
  }
  if (this->announce_ != 0 && now - this->last_announce_ms_ >= 100) {
    this->last_announce_ms_ = now;
    const int i = __builtin_ctz(this->announce_);
    this->announce_ &= ~(1UL << i);
    this->publish_info_(i);
    this->publish_discovery_(i);
  }
}

void SemMeter::publish_info_(int i) {
  // Textes déjà débarrassés de " et \ par sem_clean_text
  const std::string json = std::string("{\"name\":\"") + this->config_[i].name + "\",\"location\":\"" +
                           this->config_[i].location + "\"}";
  mqtt::global_mqtt_client->publish(this->topic_(i, "info"), json, 0, true);
}

// Découverte Home Assistant : un appareil par pince, rattaché au compteur. Les phases
// sont des mesures de l'appareil SEM-Meter lui-même (même identifiant : la MAC).
void SemMeter::publish_discovery_(int i) {
  struct Measure {
    const char *key, *name, *device_class, *unit, *state_class;
  };
  static const Measure MEASURES[] = {
      {"v", "Tension", "voltage", "V", "measurement"},
      {"a", "Courant", "current", "A", "measurement"},
      {"w", "Puissance", "power", "W", "measurement"},
      {"pf", "Facteur de puissance", "power_factor", "", "measurement"},
      {"hz", "Fréquence", "frequency", "Hz", "measurement"},
      {"wh", "Énergie", "energy", "Wh", "total_increasing"},
  };
  const SemConfig &c = this->config_[i];
  const std::string uid = std::string(this->meter_id_) + "_" + sensor_id(i);
  const std::string state = this->topic_(i, "state");
  char mac[MAC_ADDRESS_BUFFER_SIZE];
  get_mac_address_into_buffer(mac);

  std::string j;
  j.reserve(2600);
  const bool phase = i >= SEM_FIRST_MAIN;
  const std::string prefix = phase ? std::string(c.name) + " " : "";
  if (phase) {
    j += std::string("{\"device\":{\"identifiers\":[\"") + mac + "\"],\"name\":\"" + App.get_friendly_name().c_str() + "\"";
  } else {
    j += "{\"device\":{\"identifiers\":[\"" + uid + "\"],\"name\":\"" + c.name + "\",\"model\":\"SEM-METER " +
         sensor_id(i) + "\",\"via_device\":\"" + mac + "\"";
    if (c.location[0])
      j += std::string(",\"suggested_area\":\"") + c.location + "\"";
  }
  j += std::string("},\"origin\":{\"name\":\"sem-meter\",\"sw_version\":\"") + this->version_ + "\"},";
  j += std::string("\"availability_mode\":\"all\",\"availability\":[{\"topic\":\"semmeter/") + this->meter_id_ +
       "/status\"},{\"topic\":\"" + state +
       "\",\"value_template\":\"{{ 'online' if value_json.ok == 1 else 'offline' }}\"}],";
  j += "\"state_topic\":\"" + state + "\",\"components\":{";
  for (const Measure &m : MEASURES) {
    const std::string id = uid + "_" + m.key;
    j += std::string("\"") + m.key + "\":{\"platform\":\"sensor\",\"name\":\"" + prefix + m.name + "\",\"unique_id\":\"" + id +
         "\",\"default_entity_id\":\"sensor." + id + "\",\"device_class\":\"" + m.device_class +
         "\",\"state_class\":\"" + m.state_class + "\",\"expire_after\":30,\"value_template\":\"{{ value_json." +
         m.key + " if value_json.ok == 1 else none }}\"";
    if (m.unit[0])
      j += std::string(",\"unit_of_measurement\":\"") + m.unit + "\"";
    j += "},";
  }
  j += "\"alerte\":{\"platform\":\"binary_sensor\",\"name\":\"" + prefix + "Surcharge\",\"device_class\":\"problem\",\"unique_id\":\"" +
       uid + "_alerte\",\"default_entity_id\":\"binary_sensor." + uid + "_alerte\",\"state_topic\":\"" +
       this->topic_(i, "alerte") + "\"}}}";
  mqtt::global_mqtt_client->publish("homeassistant/device/" + uid + "/config", j, 0, true);
}

void SemMeter::dump_config() {
  ESP_LOGCONFIG(TAG, "SEM-METER %s (%d capteurs)", this->meter_id_, SEM_CHANNELS);
}

}  // namespace esphome::sem_meter
