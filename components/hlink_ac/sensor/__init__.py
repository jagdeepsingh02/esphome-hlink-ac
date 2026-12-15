import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import sensor
from esphome.const import (
    DEVICE_CLASS_TEMPERATURE,
    ENTITY_CATEGORY_DIAGNOSTIC,
    STATE_CLASS_TOTAL_INCREASING,
    ICON_RADIATOR,
    ICON_THERMOMETER,
    STATE_CLASS_MEASUREMENT,
    UNIT_CELSIUS,
)
from ..climate import (
    CONF_HLINK_AC_ID,
    HlinkAc,
    hlink_ac_ns,
)

CODEOWNERS = ["@lumixen"]
SensorTypeEnum = hlink_ac_ns.enum("SensorType", True)

OUTDOOR_TEMPERATURE = "outdoor_temperature"
INDOOR_TEMPERATURE = "indoor_temperature"
AC_TARGET_TEMPERATURE = "ac_target_temperature"
HLINK_TIMEOUTS = "hlink_timeouts"
HLINK_ERRORS = "hlink_errors"
COMPENSATION_LEVEL = "compensation_level"

ICON_TIMER_ALERT = "mdi:timer-alert-outline"
ICON_ALERT_CIRCLE = "mdi:alert-circle-outline"
ICON_GAUGE = "mdi:gauge"

SENSOR_TYPES = {
    INDOOR_TEMPERATURE: sensor.sensor_schema(
        unit_of_measurement=UNIT_CELSIUS,
        icon=ICON_THERMOMETER,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_TEMPERATURE,
        state_class=STATE_CLASS_MEASUREMENT,
    ),
    # Target temperature actually set on the AC over H-Link. With room compensation it is the shifted target,
    # while the climate entity shows the target set by the user.
    AC_TARGET_TEMPERATURE: sensor.sensor_schema(
        unit_of_measurement=UNIT_CELSIUS,
        icon=ICON_THERMOMETER,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_TEMPERATURE,
        state_class=STATE_CLASS_MEASUREMENT,
        entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
    ),
    OUTDOOR_TEMPERATURE: sensor.sensor_schema(
        unit_of_measurement=UNIT_CELSIUS,
        icon=ICON_RADIATOR,
        accuracy_decimals=0,
        device_class=DEVICE_CLASS_TEMPERATURE,
        state_class=STATE_CLASS_MEASUREMENT,
        entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
    ),
    # Requests the AC did not answer, since boot (published at most once a minute)
    HLINK_TIMEOUTS: sensor.sensor_schema(
        icon=ICON_TIMER_ALERT,
        accuracy_decimals=0,
        state_class=STATE_CLASS_TOTAL_INCREASING,
        entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
    ),
    # NG and invalid replies, since boot (published at most once a minute)
    HLINK_ERRORS: sensor.sensor_schema(
        icon=ICON_ALERT_CIRCLE,
        accuracy_decimals=0,
        state_class=STATE_CLASS_TOTAL_INCREASING,
        entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
    ),
    # Room compensation level: -1 stop, 0 normal, +1.. boost; unknown while the compensation is inactive
    COMPENSATION_LEVEL: sensor.sensor_schema(
        icon=ICON_GAUGE,
        accuracy_decimals=0,
        state_class=STATE_CLASS_MEASUREMENT,
        entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
    ),
}

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_HLINK_AC_ID): cv.use_id(HlinkAc),
    }
).extend({cv.Optional(type_): schema for type_, schema in SENSOR_TYPES.items()})


async def to_code(config):
    parent = await cg.get_variable(config[CONF_HLINK_AC_ID])

    for type_ in SENSOR_TYPES:
        if conf := config.get(type_):
            sens = await sensor.new_sensor(conf)
            sensor_type = getattr(SensorTypeEnum, type_.upper())
            cg.add(parent.set_sensor(sensor_type, sens))
