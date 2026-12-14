import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import number
from esphome.const import (
    ENTITY_CATEGORY_CONFIG,
    UNIT_CELSIUS,
)
from ..climate import (
    CONF_HLINK_AC_ID,
    HlinkAc,
    hlink_ac_ns,
)

CODEOWNERS = ["@lumixen"]
CurrentTemperatureOffsetNumber = hlink_ac_ns.class_(
    "CurrentTemperatureOffsetNumber", number.Number, cg.Component
)

CompensationStopGapNumber = hlink_ac_ns.class_(
    "CompensationStopGapNumber", number.Number, cg.Component
)

CONF_CURRENT_TEMPERATURE_OFFSET = "current_temperature_offset"
CONF_COMPENSATION_STOP_GAP = "compensation_stop_gap"

ICON_THERMOMETER_OFFSET = "mdi:thermometer-plus"
ICON_STOP_GAP = "mdi:thermometer-minus"

# Offset applied to the climate current temperature (indoor unit sensor) when no room sensor is shown.
# The value set from Home Assistant is stored on the device; the climate `current_temperature_offset`
# key is the initial value.
CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_HLINK_AC_ID): cv.use_id(HlinkAc),
        cv.Optional(CONF_CURRENT_TEMPERATURE_OFFSET): number.number_schema(
            CurrentTemperatureOffsetNumber,
            icon=ICON_THERMOMETER_OFFSET,
            entity_category=ENTITY_CATEGORY_CONFIG,
            unit_of_measurement=UNIT_CELSIUS,
        ).extend(cv.COMPONENT_SCHEMA),
        # Room compensation: distance from the indoor unit sensor at the stop level (1-3). The value set from Home
        # Assistant is stored on the device; `room_compensation: stop_gap` is the initial value.
        cv.Optional(CONF_COMPENSATION_STOP_GAP): number.number_schema(
            CompensationStopGapNumber,
            icon=ICON_STOP_GAP,
            entity_category=ENTITY_CATEGORY_CONFIG,
            unit_of_measurement=UNIT_CELSIUS,
        ).extend(cv.COMPONENT_SCHEMA),
    }
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_HLINK_AC_ID])

    if conf := config.get(CONF_CURRENT_TEMPERATURE_OFFSET):
        num = await number.new_number(conf, min_value=-10.0, max_value=10.0, step=0.5)
        await cg.register_component(num, conf)
        await cg.register_parented(num, parent)

    if conf := config.get(CONF_COMPENSATION_STOP_GAP):
        num = await number.new_number(conf, min_value=1, max_value=3, step=1)
        await cg.register_component(num, conf)
        await cg.register_parented(num, parent)
