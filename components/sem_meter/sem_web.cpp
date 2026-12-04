#include <cinttypes>
#include <cstdlib>

#include "esphome/core/application.h"
#include "sem_meter.h"

namespace esphome::sem_meter {

static const char PAGE_HEAD[] = R"html(<!doctype html><html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>SEM-METER</title><style>
:root{color-scheme:light dark}body{font:15px system-ui,sans-serif;margin:16px;max-width:980px}
a{margin-right:12px}form{display:flex;flex-wrap:wrap;gap:8px;align-items:end;padding:10px 0;border-top:1px solid #8886}
label{display:flex;flex-direction:column;font-size:12px}input{font:inherit;width:74px;padding:5px}
input.t{width:170px}b{min-width:62px}button{font:inherit;padding:6px 12px}i{font-style:normal;min-width:150px}
</style></head><body><h1>SEM-METER</h1><p><a href="/">Interface</a><a href="/diagnostic">Diagnostic</a></p>
<p>Gains de calibration en %. Surcharge en A, 0 = désactivée. La tension des circuits est celle de main_1.</p>)html";

static const char PAGE_TAIL[] = R"html(<h2>Maintenance</h2><p>
<button onclick="act('restart','Redémarrer le compteur ?')">Redémarrer</button>
<button onclick="act('wifi','Oublier le réseau Wi-Fi ? Il faudra le choisir à nouveau par le point d\'accès du compteur.')">Réinitialiser le Wi-Fi</button>
<button onclick="all_()">Réinitialisation complète</button></p><script>
async function post(u,b){const r=await fetch(u,{method:'POST',headers:{'X-SEM':'1'},body:new URLSearchParams(b)});
alert(await r.text());return r.ok}
document.querySelectorAll('form').forEach(f=>f.onsubmit=async e=>{e.preventDefault();
const u=f.dataset.u;
if(await post(u||'/capteurs',new FormData(f))&&!u)location.reload()});
function act(a,q){if(confirm(q))post('/maintenance',{action:a})}
function all_(){const c=prompt('Noms, calibrations, cumuls d\'énergie et Wi-Fi seront effacés définitivement. Taper EFFACER pour confirmer.');
if(c)post('/maintenance',{action:'reset',confirm:c})}
</script></body></html>)html";

static std::string html_escape(const char *in) {
  std::string out;
  for (; *in; in++) {
    switch (*in) {
      case '<':
        out += "&lt;";
        break;
      case '&':
        out += "&amp;";
        break;
      case '"':
        out += "&quot;";
        break;
      default:
        out += *in;
    }
  }
  return out;
}

bool SemWeb::canHandle(AsyncWebServerRequest *request) const {
  char buffer[AsyncWebServerRequest::URL_BUF_SIZE];
  const StringRef url = request->url_to(buffer);
  if (request->method() == HTTP_GET)
    return url == "/capteurs" || url == "/diagnostic";
  return request->method() == HTTP_POST && (url == "/capteurs" || url == "/acces" || url == "/maintenance");
}

void SemWeb::handleRequest(AsyncWebServerRequest *request) {
  char buffer[AsyncWebServerRequest::URL_BUF_SIZE];
  const StringRef url = request->url_to(buffer);
  if (request->method() == HTTP_GET) {
    if (url == "/diagnostic") {
      this->send_diagnostic_(request);
    } else {
      this->send_page_(request);
    }
    return;
  }
  // Un autre site ne peut pas ajouter cet en-tête : pas de commande à l'insu de l'utilisateur
  if (!request->hasHeader("X-SEM")) {
    request->send(400, "text/plain; charset=utf-8", "Refusé");
    return;
  }
  if (url == "/capteurs") {
    this->save_(request);
  } else if (url == "/acces") {
    this->save_access_(request);
  } else {
    this->action_(request);
  }
}

void SemWeb::send_page_(AsyncWebServerRequest *request) {
  AsyncResponseStream *s = request->beginResponseStream("text/html; charset=utf-8");
  s->print(PAGE_HEAD);
  for (int n = 0; n < SEM_CHANNELS; n++) {
    const int i = (n + SEM_FIRST_MAIN) % SEM_CHANNELS;  // les 3 arrivées d'abord
    const SemConfig &c = this->meter_->config(i);
    const SemValues &v = this->meter_->values(i);
    s->printf("<form><input type=hidden name=i value=%d><b>%s</b>", i, SemMeter::sensor_id(i).c_str());
    s->print("<label>Nom<input class=t name=name maxlength=31 required value=\"");
    s->print(html_escape(c.name));
    s->print("\"></label><label>Emplacement<input class=t name=location maxlength=31 value=\"");
    s->print(html_escape(c.location));
    s->print("\"></label>");
    if (i >= SEM_FIRST_MAIN)
      s->printf("<label>Tension %%<input name=gv type=number step=0.01 value=%.2f></label>", c.gain_v);
    s->printf("<label>Courant %%<input name=ga type=number step=0.01 value=%.2f></label>"
              "<label>Puissance %%<input name=gw type=number step=0.01 value=%.2f></label>"
              "<label>Surcharge A<input name=max type=number step=0.1 value=%.1f></label>",
              c.gain_a, c.gain_w, c.max_a);
    s->printf("<button>Enregistrer</button><i>%.1f V, %.2f A, %.0f W<br>%" PRIu32 " Wh</i></form>", v.v, v.a, v.w, v.wh);
  }
  const SemAccess &a = this->meter_->access();
  s->print("<h2>Accès</h2><p>Un mot de passe laissé vide reste inchangé. Le compteur redémarre après l'enregistrement.</p>"
           "<form data-u=/acces><b>MQTT</b><label>Adresse du broker<input class=t name=broker maxlength=63 "
           "placeholder=\"par défaut\" value=\"");
  s->print(html_escape(a.broker));
  s->printf("\"></label><label>Port<input name=port type=number min=1 max=65535 value=%u></label>",
            a.port ? a.port : 1883);
  s->print("<label>Utilisateur<input class=t name=user maxlength=63 placeholder=\"par défaut\" autocomplete=off value=\"");
  s->print(html_escape(a.user));
  s->print("\"></label><label>Mot de passe<input class=t name=pass type=password maxlength=63 "
           "autocomplete=new-password></label><button>Enregistrer</button></form>"
           "<form data-u=/acces><b>Page web</b><label>Nouveau mot de passe (admin)<input class=t name=web type=password "
           "minlength=8 maxlength=63 required autocomplete=new-password></label><button>Enregistrer</button></form>");
  s->print(PAGE_TAIL);
  request->send(s);
}

void SemWeb::send_diagnostic_(AsyncWebServerRequest *request) {
  AsyncResponseStream *s = request->beginResponseStream("text/plain; charset=utf-8");
  const SemFrame &f = this->meter_->frame();
  s->printf("AT32 : %s, trames refusées : %" PRIu32 "\n", this->meter_->is_online() ? "actif" : "MUET",
            this->meter_->frame_errors());
  s->print("Champs bruts de la dernière trame, avant calibration.\n\n");
  for (int i = 0; i < SEM_PHASES; i++) {
    const SemPhase &p = f.phases[i];
    s->printf("Phase %c : état 0x%02X  %6.1f V  angle %7.1f  %u Hz\n", 'A' + i, p.status, p.voltage, p.angle,
              p.frequency);
  }
  s->print("\ncapteur  état  réf.       V       A        VA         W   angle   Hz        Wh AT32\n");
  for (int i = 0; i < SEM_CHANNELS; i++) {
    const SemRecord &r = f.channels[i];
    s->printf("%-7s  0x%02X  %c     %6.1f  %6.2f  %8.2f  %8.2f  %6.1f  %3u  %14" PRIu32 "\n",
              SemMeter::sensor_id(i).c_str(), r.status, r.active() && r.reference < SEM_PHASES ? 'A' + r.reference : '-',
              r.voltage, r.current, r.apparent, r.power, r.angle, r.frequency, r.energy_wh);
  }
  request->send(s);
}

static bool read_float(AsyncWebServerRequest *request, const char *name, float min, float max, float *out) {
  if (!request->hasArg(name))
    return true;
  const std::string text = request->arg(name);
  char *end = nullptr;
  const float value = strtof(text.c_str(), &end);
  if (end == text.c_str() || !(value >= min && value <= max))
    return false;
  *out = value;
  return true;
}

void SemWeb::save_(AsyncWebServerRequest *request) {
  const std::string index = request->arg("i");
  char *end = nullptr;
  const long i = strtol(index.c_str(), &end, 10);
  if (end == index.c_str() || i < 0 || i >= SEM_CHANNELS) {
    request->send(400, "text/plain; charset=utf-8", "Capteur inconnu");
    return;
  }
  SemConfig c = this->meter_->config(i);
  sem_clean_text(c.name, request->arg("name").c_str());
  sem_clean_text(c.location, request->arg("location").c_str());
  if (!c.name[0] || !read_float(request, "gv", 50, 150, &c.gain_v) || !read_float(request, "ga", 50, 150, &c.gain_a) ||
      !read_float(request, "gw", 50, 150, &c.gain_w) || !read_float(request, "max", 0, 1000, &c.max_a)) {
    request->send(400, "text/plain; charset=utf-8", "Nom vide ou valeur hors limites (gains : 50 à 150 %)");
    return;
  }
  // Serveur web = autre tâche : flash et MQTT depuis la boucle principale
  this->defer([this, i, c]() { this->meter_->apply_config(i, c); });
  request->send(200, "text/plain; charset=utf-8", "Enregistré");
}

// Faux si le texte est trop long : un mot de passe tronqué serait refusé sans explication
static bool read_text(AsyncWebServerRequest *request, const char *name, char (&out)[64], bool keep_if_empty) {
  if (!request->hasArg(name))
    return true;
  const std::string text = request->arg(name);
  if (text.size() >= sizeof(out))
    return false;
  if (text.empty() && keep_if_empty)
    return true;
  memset(out, 0, sizeof(out));
  memcpy(out, text.data(), text.size());
  return true;
}

void SemWeb::save_access_(AsyncWebServerRequest *request) {
  SemAccess a = this->meter_->access();
  float port = a.port ? a.port : 1883;
  if (!read_text(request, "broker", a.broker, false) || !read_text(request, "user", a.user, false) ||
      !read_text(request, "pass", a.password, true) || !read_text(request, "web", a.web_password, true) ||
      !read_float(request, "port", 1, 65535, &port) ||
      (request->hasArg("web") && request->arg("web").size() < 8)) {
    request->send(400, "text/plain; charset=utf-8",
                  "Valeur refusée (63 caractères au plus, 8 au moins pour la page web, port 1 à 65535)");
    return;
  }
  a.port = (uint16_t) port;
  request->send(200, "text/plain; charset=utf-8", "Enregistré, le compteur redémarre");
  SemMeter *meter = this->meter_;
  this->defer([this, meter, a]() { this->set_timeout(500, [meter, a]() { meter->apply_access(a); }); });
}

void SemWeb::action_(AsyncWebServerRequest *request) {
  const std::string action = request->arg("action");
  void (*run)(SemMeter *) = nullptr;
  if (action == "restart") {
    run = [](SemMeter *) { App.safe_reboot(); };
  } else if (action == "wifi") {
    run = [](SemMeter *meter) { meter->reset_wifi(); };
  } else if (action == "reset" && request->arg("confirm") == "EFFACER") {
    run = [](SemMeter *meter) { meter->reset_all(); };
  }
  if (run == nullptr) {
    request->send(400, "text/plain; charset=utf-8", "Commande non confirmée");
    return;
  }
  request->send(200, "text/plain; charset=utf-8", "Le compteur redémarre");
  SemMeter *meter = this->meter_;
  this->defer([this, meter, run]() { this->set_timeout(500, [meter, run]() { run(meter); }); });
}

}  // namespace esphome::sem_meter
