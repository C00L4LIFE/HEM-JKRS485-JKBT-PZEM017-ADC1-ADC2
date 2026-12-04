"""Compteur SEM-METER (Fusion Energy W338, 16 pinces + 3 phases) - voir sem-meter.yaml."""

import esphome.codegen as cg
from esphome.components import uart, web_server_base
from esphome.components.web_server_base import CONF_WEB_SERVER_BASE_ID
import esphome.config_validation as cv
from esphome.const import CONF_ID, CONF_PASSWORD, CONF_SSID, CONF_VERSION

DEPENDENCIES = ["uart", "mqtt", "wifi", "web_server"]
AUTO_LOAD = ["web_server_base"]

CONF_METER_ID = "meter_id"
CONF_WEB_ID = "web_id"
CONF_FIRST_WIFI = "first_wifi"

sem_meter_ns = cg.esphome_ns.namespace("sem_meter")
SemMeter = sem_meter_ns.class_("SemMeter", cg.Component, uart.UARTDevice)
SemWeb = sem_meter_ns.class_("SemWeb", cg.Component)

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(SemMeter),
            cv.GenerateID(CONF_WEB_ID): cv.declare_id(SemWeb),
            cv.GenerateID(CONF_WEB_SERVER_BASE_ID): cv.use_id(
                web_server_base.WebServerBase
            ),
            # Partie de tous les topics et identifiants : ne jamais la changer
            cv.Required(CONF_METER_ID): cv.All(
                cv.valid_name, cv.Length(min=1, max=15)
            ),
            cv.Required(CONF_VERSION): cv.string_strict,
            # Réseau du tout premier démarrage, remplaçable ensuite au portail
            cv.Optional(CONF_FIRST_WIFI): cv.Schema(
                {
                    cv.Required(CONF_SSID): cv.ssid,
                    cv.Required(CONF_PASSWORD): cv.All(
                        cv.string_strict, cv.Length(max=64)
                    ),
                }
            ),
        }
    )
    .extend(cv.COMPONENT_SCHEMA)
    .extend(uart.UART_DEVICE_SCHEMA)
)

FINAL_VALIDATE_SCHEMA = uart.final_validate_device_schema(
    "sem_meter", baud_rate=115200, require_rx=True, data_bits=8, parity="NONE", stop_bits=1
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)
    cg.add(var.set_meter_id(config[CONF_METER_ID]))
    cg.add(var.set_version(config[CONF_VERSION]))
    if wifi := config.get(CONF_FIRST_WIFI):
        cg.add(var.set_first_wifi(wifi[CONF_SSID], wifi[CONF_PASSWORD]))

    base = await cg.get_variable(config[CONF_WEB_SERVER_BASE_ID])
    web = cg.new_Pvariable(config[CONF_WEB_ID], base, var)
    await cg.register_component(web, {})
