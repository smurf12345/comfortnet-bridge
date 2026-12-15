"""Climate platform: the thermostat as a Home Assistant climate entity.

    climate:
      - platform: comfortnet_diag
        name: None   # the entity takes the device's name: climate.<device name>

Reports in degrees F, the thermostat's bus unit. Needs ESPHome 2026.11 or later.
"""

import esphome.codegen as cg
from esphome.components import climate
import esphome.config_validation as cv
from esphome.const import UNIT_FAHRENHEIT

DEPENDENCIES = ["comfortnet_diag"]

comfortnet_diag_ns = cg.esphome_ns.namespace("comfortnet_diag")
BridgeClimate = comfortnet_diag_ns.class_(
    "BridgeClimate", climate.Climate, cg.Component
)

PRESETS = ["Schedule", "Hold"]

CONFIG_SCHEMA = climate.climate_schema(
    BridgeClimate, fixed_temperature_unit=UNIT_FAHRENHEIT
).extend(cv.COMPONENT_SCHEMA)


async def to_code(config):
    cg.add_global(
        cg.RawStatement(
            '#include "esphome/components/comfortnet_diag/bridge_climate.h"'
        )
    )
    var = await climate.new_climate(config)
    await cg.register_component(var, config)
    climate.set_custom_presets(var, PRESETS)
