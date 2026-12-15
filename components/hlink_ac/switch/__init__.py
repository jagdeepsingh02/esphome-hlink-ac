import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import switch
from esphome.const import (
    CONF_BEEPER,
    ENTITY_CATEGORY_CONFIG,
)
from ..climate import (
    CONF_HLINK_AC_ID,
    HlinkAc,
    hlink_ac_ns,
)

CODEOWNERS = ["@lumixen"]
RemoteLockSwitch = hlink_ac_ns.class_("RemoteLockSwitch", switch.Switch)
BeeperSwitch = hlink_ac_ns.class_("BeeperSwitch", switch.Switch)
CompensationPowerOffSwitch = hlink_ac_ns.class_(
    "CompensationPowerOffSwitch", switch.Switch, cg.Component
)

CONF_REMOTE_LOCK = "remote_lock"
CONF_COMPENSATION_POWER_OFF = "compensation_power_off"

ICON_REMOTE = "mdi:remote"
ICON_MUTE = "mdi:volume-medium"
ICON_POWER_OFF = "mdi:power-sleep"

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_HLINK_AC_ID): cv.use_id(HlinkAc),
        cv.Optional(CONF_REMOTE_LOCK): switch.switch_schema(
            RemoteLockSwitch,
            icon=ICON_REMOTE,
            entity_category=ENTITY_CATEGORY_CONFIG,
            default_restore_mode="DISABLED",
        ),
        cv.Optional(CONF_BEEPER): switch.switch_schema(
            BeeperSwitch,
            icon=ICON_MUTE,
            entity_category=ENTITY_CATEGORY_CONFIG,
            default_restore_mode="DISABLED",
        ),
        # Room compensation power off: the compensation may switch the AC off while the room stays past the target
        cv.Optional(CONF_COMPENSATION_POWER_OFF): switch.switch_schema(
            CompensationPowerOffSwitch,
            icon=ICON_POWER_OFF,
            entity_category=ENTITY_CATEGORY_CONFIG,
            default_restore_mode="RESTORE_DEFAULT_OFF",
        ).extend(cv.COMPONENT_SCHEMA),
    }
)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_HLINK_AC_ID])

    for switch_type in [CONF_REMOTE_LOCK, CONF_BEEPER]:
        if conf := config.get(switch_type):
            sw_var = await switch.new_switch(conf)
            await cg.register_parented(sw_var, parent)
            cg.add(getattr(parent, f"set_{switch_type}_switch")(sw_var))

    if conf := config.get(CONF_COMPENSATION_POWER_OFF):
        sw_var = await switch.new_switch(conf)
        await cg.register_component(sw_var, conf)
        await cg.register_parented(sw_var, parent)
        cg.add(parent.set_compensation_power_off_switch(sw_var))
