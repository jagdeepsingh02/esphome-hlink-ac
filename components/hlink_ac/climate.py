from esphome import automation
import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import climate, sensor, uart
from esphome.components.climate import (
    CONF_CURRENT_TEMPERATURE,
    ClimateMode,
    ClimatePreset,
    ClimateSwingMode,
    ClimateFanMode,
)
from esphome.const import (
    CONF_ADDRESS,
    CONF_DATA,
    CONF_SUPPORTED_MODES,
    CONF_SUPPORTED_SWING_MODES,
    CONF_SUPPORTED_FAN_MODES,
    CONF_SUPPORTED_PRESETS,
    CONF_ID,
    CONF_VISUAL,
    CONF_MIN_TEMPERATURE,
    CONF_MAX_TEMPERATURE,
    CONF_TEMPERATURE_STEP,
    CONF_TARGET_TEMPERATURE,
    CONF_TRIGGER_ID,
)

CODEOWNERS = ["@lumixen"]
DEPENDENCIES = ["climate", "uart"]

hlink_ac_ns = cg.esphome_ns.namespace("hlink_ac")
HlinkAc = hlink_ac_ns.class_("HlinkAc", cg.Component, uart.UARTDevice, climate.Climate)
SendHlinkCmdResult = hlink_ac_ns.struct("SendHlinkCmdResult")
SendHlinkCmdResultConstRef = SendHlinkCmdResult.operator("ref").operator("const")

CONF_HLINK_AC_ID = "hlink_ac_id"
CONF_STATUS_UPDATE_INTERVAL = "status_update_interval"
CONF_HLINK_TIMEOUT = "hlink_timeout"
CONF_REFERENCE_TEMPERATURE = "reference_temperature"
CONF_REMEMBER_TARGET_TEMPERATURES = "remember_target_temperatures"
CONF_CURRENT_TEMPERATURE_OFFSET = "current_temperature_offset"
CONF_ROOM_TEMPERATURE_SENSOR = "room_temperature_sensor"
CONF_ROOM_COMPENSATION = "room_compensation"
CONF_MAX_OFFSET = "max_offset"
CONF_MAX_BOOST = "max_boost"
CONF_BOOST_THRESHOLD = "boost_threshold"
CONF_STOP_THRESHOLD = "stop_threshold"
CONF_LEVEL_HOLD_TIME = "level_hold_time"
CONF_STOP_GAP = "stop_gap"
CONF_POWER_OFF_THRESHOLD = "power_off_threshold"
CONF_POWER_ON_THRESHOLD = "power_on_threshold"
CONF_POWER_OFF_DELAY = "power_off_delay"
CONF_POWER_OFF_MIN_TIME = "power_off_min_time"
CONF_POWER_OFF_PLACEHOLDER = "power_off_placeholder"
CONF_REQUEST = "request"
CONF_ON_SEND_HLINK_CMD_RESULT = "on_send_hlink_cmd_result"

PROTOCOL_MIN_TEMPERATURE = 16.0
PROTOCOL_MAX_TEMPERATURE = 32.0
PROTOCOL_TARGET_TEMPERATURE_STEP = 1.0
PROTOCOL_CURRENT_TEMPERATURE_STEP = 1.0

SUPPORT_HVAC_ACTIONS = "hvac_actions"

SUPPORTED_CLIMATE_MODES_OPTIONS = {
    "OFF": ClimateMode.CLIMATE_MODE_OFF,
    "COOL": ClimateMode.CLIMATE_MODE_COOL,
    "HEAT": ClimateMode.CLIMATE_MODE_HEAT,
    "DRY": ClimateMode.CLIMATE_MODE_DRY,
    "FAN_ONLY": ClimateMode.CLIMATE_MODE_FAN_ONLY,
    "HEAT_COOL": ClimateMode.CLIMATE_MODE_HEAT_COOL,
}

SUPPORTED_SWING_MODES_OPTIONS = {
    "OFF": ClimateSwingMode.CLIMATE_SWING_OFF,
    "VERTICAL": ClimateSwingMode.CLIMATE_SWING_VERTICAL,
    "HORIZONTAL": ClimateSwingMode.CLIMATE_SWING_HORIZONTAL,
    "BOTH": ClimateSwingMode.CLIMATE_SWING_BOTH,
}

DEFAULT_SWING_MODE_OPTIONS = [
    "OFF",
    "VERTICAL",
]

SUPPORTED_FAN_MODES_OPTIONS = {
    "AUTO": ClimateFanMode.CLIMATE_FAN_AUTO,
    "LOW": ClimateFanMode.CLIMATE_FAN_LOW,
    "MEDIUM": ClimateFanMode.CLIMATE_FAN_MEDIUM,
    "HIGH": ClimateFanMode.CLIMATE_FAN_HIGH,
    "QUIET": ClimateFanMode.CLIMATE_FAN_QUIET,
}

SUPPORTED_CLIMATE_PRESETS_OPTIONS = {
    "AWAY": ClimatePreset.CLIMATE_PRESET_AWAY,
}

# Actions

HlinkAcSendHlinkCmdAction = hlink_ac_ns.class_("HlinkAcSendHlinkCmd", automation.Action)
ResetAirFilterCleanWarningAction = hlink_ac_ns.class_(
    "ResetAirFilterCleanWarning", automation.Action
)
HlinkAcProbeAction = hlink_ac_ns.class_("HlinkAcProbe", automation.Action)

HLINK_BASE_ACTION_SCHEMA = automation.maybe_simple_id(
    {
        cv.GenerateID(): cv.use_id(HlinkAc),
    }
)

# Triggers

SendHlinkCmdResultTrigger = hlink_ac_ns.class_(
    "SendHlinkCmdResultTrigger",
    automation.Trigger.template(SendHlinkCmdResultConstRef),
)


@automation.register_action(
    "climate.hlink_ac.send_hlink_cmd",
    HlinkAcSendHlinkCmdAction,
    cv.Schema(
        {
            cv.GenerateID(): cv.use_id(HlinkAc),
            cv.Required(CONF_ADDRESS): cv.templatable(cv.string),
            cv.Required(CONF_DATA): cv.templatable(cv.string),
        }
    ),
    synchronous=True,
)
async def send_hlink_cmd_to_code(config, action_id, template_arg, args):
    var = cg.new_Pvariable(action_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])

    address_template = await cg.templatable(config[CONF_ADDRESS], args, cg.std_string)
    data_template = await cg.templatable(config[CONF_DATA], args, cg.std_string)

    cg.add(var.set_address(address_template))
    cg.add(var.set_data(data_template))

    return var


@automation.register_action(
    "climate.hlink_ac.reset_air_filter_clean_warning",
    ResetAirFilterCleanWarningAction,
    HLINK_BASE_ACTION_SCHEMA,
    synchronous=True,
)
async def reset_air_filter_clean_warning_to_code(config, action_id, template_arg, args):
    var = cg.new_Pvariable(action_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    return var


# Register probe: reads (MT only) of the listed addresses, e.g. "0007,0008,0202@10" (every 10 s), "stop" to cancel.
# One read per second at most, only while the bus is idle.
@automation.register_action(
    "climate.hlink_ac.probe",
    HlinkAcProbeAction,
    cv.Schema(
        {
            cv.GenerateID(): cv.use_id(HlinkAc),
            cv.Required(CONF_REQUEST): cv.templatable(cv.string),
        }
    ),
    synchronous=True,
)
async def probe_to_code(config, action_id, template_arg, args):
    var = cg.new_Pvariable(action_id, template_arg)
    await cg.register_parented(var, config[CONF_ID])
    request_template = await cg.templatable(config[CONF_REQUEST], args, cg.std_string)
    cg.add(var.set_request(request_template))
    return var


def validate_room_compensation(config):
    compensation = config.get(CONF_ROOM_COMPENSATION, {})
    if compensation.get(CONF_POWER_ON_THRESHOLD, 0.0) >= compensation.get(
        CONF_POWER_OFF_THRESHOLD, 0.5
    ):
        raise cv.Invalid(
            f"{CONF_POWER_ON_THRESHOLD} must be lower than {CONF_POWER_OFF_THRESHOLD}"
        )
    return config


def validate_visual(config):
    if CONF_VISUAL in config:
        visual_config = config[CONF_VISUAL]
        if CONF_MIN_TEMPERATURE in visual_config:
            min_temp = visual_config[CONF_MIN_TEMPERATURE]
            if min_temp < PROTOCOL_MIN_TEMPERATURE:
                raise cv.Invalid(
                    f"Configured visual minimum temperature {min_temp} is lower than supported by H-Link protocol is {PROTOCOL_MIN_TEMPERATURE}"
                )
        else:
            config[CONF_VISUAL][CONF_MIN_TEMPERATURE] = PROTOCOL_MIN_TEMPERATURE
        if CONF_MAX_TEMPERATURE in visual_config:
            max_temp = visual_config[CONF_MAX_TEMPERATURE]
            if max_temp > PROTOCOL_MAX_TEMPERATURE:
                raise cv.Invalid(
                    f"Configured visual maximum temperature {max_temp} is higher than supported by H-Link protocol is {PROTOCOL_MAX_TEMPERATURE}"
                )
        else:
            config[CONF_VISUAL][CONF_MAX_TEMPERATURE] = PROTOCOL_MAX_TEMPERATURE
        if CONF_TEMPERATURE_STEP in visual_config:
            temp_step = config[CONF_VISUAL][CONF_TEMPERATURE_STEP][
                CONF_TARGET_TEMPERATURE
            ]
            # H-Link targets are whole degrees. With the room compensation the climate target is the wanted room
            # temperature, never sent as is (the AC gets a rounded, compensated target), so it may have decimals.
            if temp_step % 1 != 0 and CONF_ROOM_TEMPERATURE_SENSOR not in config:
                raise cv.Invalid(
                    f"Configured visual temperature step {temp_step} is wrong, it should be a multiple of 1 "
                    f"(a fractional step needs {CONF_ROOM_TEMPERATURE_SENSOR})"
                )
        else:
            config[CONF_VISUAL][CONF_TEMPERATURE_STEP] = {
                CONF_TARGET_TEMPERATURE: PROTOCOL_TARGET_TEMPERATURE_STEP,
                CONF_CURRENT_TEMPERATURE: PROTOCOL_CURRENT_TEMPERATURE_STEP,
            }
    else:
        config[CONF_VISUAL] = {
            CONF_MIN_TEMPERATURE: PROTOCOL_MIN_TEMPERATURE,
            CONF_MAX_TEMPERATURE: PROTOCOL_MAX_TEMPERATURE,
            CONF_TEMPERATURE_STEP: {
                CONF_TARGET_TEMPERATURE: PROTOCOL_TARGET_TEMPERATURE_STEP,
                CONF_CURRENT_TEMPERATURE: PROTOCOL_CURRENT_TEMPERATURE_STEP,
            },
        }
    return config


CONFIG_SCHEMA = cv.All(
    climate.climate_schema(HlinkAc)
    .extend(
        {
            cv.GenerateID(): cv.declare_id(HlinkAc),
            cv.Optional(
                CONF_SUPPORTED_MODES,
                default=list(SUPPORTED_CLIMATE_MODES_OPTIONS.keys()),
            ): cv.ensure_list(cv.enum(SUPPORTED_CLIMATE_MODES_OPTIONS, upper=True)),
            cv.Optional(
                CONF_SUPPORTED_SWING_MODES,
                default=DEFAULT_SWING_MODE_OPTIONS,
            ): cv.ensure_list(cv.enum(SUPPORTED_SWING_MODES_OPTIONS, upper=True)),
            cv.Optional(
                CONF_SUPPORTED_FAN_MODES,
                default=list(SUPPORTED_FAN_MODES_OPTIONS.keys()),
            ): cv.ensure_list(cv.enum(SUPPORTED_FAN_MODES_OPTIONS, upper=True)),
            cv.Optional(
                CONF_SUPPORTED_PRESETS,
                default=[],
            ): cv.ensure_list(cv.enum(SUPPORTED_CLIMATE_PRESETS_OPTIONS, upper=True)),
            cv.Optional(
                SUPPORT_HVAC_ACTIONS,
                default=False,
            ): cv.boolean,
            cv.Optional(
                CONF_REFERENCE_TEMPERATURE,
                default=25,
            ): cv.All(cv.int_, cv.Range(min=PROTOCOL_MIN_TEMPERATURE, max=PROTOCOL_MAX_TEMPERATURE)),
            cv.Optional(
                CONF_REMEMBER_TARGET_TEMPERATURES,
                default=False,
            ): cv.boolean,
            cv.Optional(
                CONF_CURRENT_TEMPERATURE_OFFSET,
                default=0.0,
            ): cv.All(cv.float_, cv.Range(min=-10.0, max=10.0)),
            # Room temperature compensation: the inverter AC modulates its compressor on the gap between its target
            # and the sensor inside the indoor unit. When a room sensor is given, the room error chooses that gap
            # ("boost") and the target sent to the AC follows the indoor unit sensor within seconds:
            # target = sensor + boost. Gap 0 keeps the compressor at minimum power, +1 near full power.
            cv.Optional(CONF_ROOM_TEMPERATURE_SENSOR): cv.use_id(sensor.Sensor),
            cv.Optional(CONF_ROOM_COMPENSATION, default={}): cv.Schema(
                {
                    # The target sent never leaves desired +- max_offset
                    cv.Optional(CONF_MAX_OFFSET, default=6.0): cv.All(
                        cv.float_, cv.Range(min=0.0, max=10.0)
                    ),
                    # Largest gap given to the AC when the room is far from the target
                    cv.Optional(CONF_MAX_BOOST, default=1): cv.All(
                        cv.int_, cv.Range(min=1, max=5)
                    ),
                    # Room error (degrees short of the target) from which the gap becomes +1
                    cv.Optional(CONF_BOOST_THRESHOLD, default=1.0): cv.All(
                        cv.float_, cv.Range(min=0.1, max=3.0)
                    ),
                    # Room error (degrees past the target) from which the stop level (gap -stop_gap) is used
                    cv.Optional(CONF_STOP_THRESHOLD, default=0.2): cv.All(
                        cv.float_, cv.Range(min=0.0, max=2.0)
                    ),
                    # Minimum time between two boost level changes
                    cv.Optional(
                        CONF_LEVEL_HOLD_TIME, default="3min"
                    ): cv.All(
                        cv.positive_time_period_milliseconds,
                        cv.Range(min=cv.TimePeriod(seconds=30)),
                    ),
                    # Distance from the indoor unit sensor at the stop level. H-Link reports the sensor in whole
                    # degrees and the unit stops at its target + ~1 C: 2 always gets past it. Also settable from HA
                    # (number `compensation_stop_gap`).
                    cv.Optional(CONF_STOP_GAP, default=2): cv.All(
                        cv.int_, cv.Range(min=1, max=3)
                    ),
                    # Power off (enabled by the switch `compensation_power_off`): after power_off_delay at the stop
                    # level with the room still power_off_threshold past the target, the AC is switched off; back on
                    # when the room is within power_on_threshold of the target, after at least power_off_min_time.
                    cv.Optional(CONF_POWER_OFF_THRESHOLD, default=0.5): cv.All(
                        cv.float_, cv.Range(min=0.1, max=3.0)
                    ),
                    cv.Optional(CONF_POWER_ON_THRESHOLD, default=0.0): cv.All(
                        cv.float_, cv.Range(min=0.0, max=2.0)
                    ),
                    cv.Optional(
                        CONF_POWER_OFF_DELAY, default="10min"
                    ): cv.All(
                        cv.positive_time_period_milliseconds,
                        cv.Range(min=cv.TimePeriod(minutes=1)),
                    ),
                    cv.Optional(
                        CONF_POWER_OFF_MIN_TIME, default="5min"
                    ): cv.All(
                        cv.positive_time_period_milliseconds,
                        cv.Range(min=cv.TimePeriod(minutes=3)),
                    ),
                    # Placeholder target (30 heat, 18 cool) written before switching off, so that an IR remote key
                    # pressed while the AC is kept off is always recognised
                    cv.Optional(CONF_POWER_OFF_PLACEHOLDER, default=True): cv.boolean,
                }
            ),
            cv.Optional(
                CONF_STATUS_UPDATE_INTERVAL,
                default="5000",
            ): cv.All(cv.uint32_t, cv.Range(min=100, max=60000)),
            # H-Link watchdog: with no reply from the AC for this long, the binary sensor hlink_connected turns off
            # and the values read from the AC are shown as unknown
            cv.Optional(CONF_HLINK_TIMEOUT, default="2min"): cv.All(
                cv.positive_time_period_milliseconds,
                cv.Range(min=cv.TimePeriod(seconds=30), max=cv.TimePeriod(minutes=60)),
            ),
            cv.Optional(CONF_ON_SEND_HLINK_CMD_RESULT): automation.validate_automation(
                {
                    cv.GenerateID(CONF_TRIGGER_ID): cv.declare_id(
                        SendHlinkCmdResultTrigger
                    ),
                }
            ),
        }
    )
    .extend(uart.UART_DEVICE_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA),
    validate_visual,
    validate_room_compensation,
)


# H-Link requires 9600 8O1 on a bus with both TX and RX. Validated at config time
# (replaces the deprecated runtime UARTDevice::check_uart_settings()).
FINAL_VALIDATE_SCHEMA = uart.final_validate_device_schema(
    "hlink_ac",
    baud_rate=9600,
    require_tx=True,
    require_rx=True,
    data_bits=8,
    parity="ODD",
    stop_bits=1,
)


async def to_code(config):
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)
    await climate.register_climate(var, config)

    cg.add(var.set_status_update_interval(config[CONF_STATUS_UPDATE_INTERVAL]))
    cg.add(var.set_hlink_timeout(config[CONF_HLINK_TIMEOUT]))
    cg.add(var.set_reference_temperature(config[CONF_REFERENCE_TEMPERATURE]))
    cg.add(var.set_remember_target_temperatures(config[CONF_REMEMBER_TARGET_TEMPERATURES]))
    cg.add(var.set_current_temperature_offset(config[CONF_CURRENT_TEMPERATURE_OFFSET]))

    if CONF_ROOM_TEMPERATURE_SENSOR in config:
        room_sensor = await cg.get_variable(config[CONF_ROOM_TEMPERATURE_SENSOR])
        compensation = config[CONF_ROOM_COMPENSATION]
        cg.add(
            var.set_room_temperature_sensor(
                room_sensor,
                compensation[CONF_MAX_OFFSET],
                compensation[CONF_MAX_BOOST],
                compensation[CONF_BOOST_THRESHOLD],
                compensation[CONF_STOP_THRESHOLD],
                compensation[CONF_LEVEL_HOLD_TIME],
            )
        )
        cg.add(var.set_compensation_stop_gap(compensation[CONF_STOP_GAP]))
        cg.add(
            var.set_compensation_power_off(
                compensation[CONF_POWER_OFF_THRESHOLD],
                compensation[CONF_POWER_ON_THRESHOLD],
                compensation[CONF_POWER_OFF_DELAY],
                compensation[CONF_POWER_OFF_MIN_TIME],
                compensation[CONF_POWER_OFF_PLACEHOLDER],
            )
        )

    if CONF_SUPPORTED_MODES in config:
        cg.add(var.set_supported_climate_modes(config[CONF_SUPPORTED_MODES]))
    if CONF_SUPPORTED_SWING_MODES in config:
        cg.add(var.set_supported_swing_modes(config[CONF_SUPPORTED_SWING_MODES]))
    if CONF_SUPPORTED_FAN_MODES in config:
        cg.add(var.set_supported_fan_modes(config[CONF_SUPPORTED_FAN_MODES]))
    if CONF_SUPPORTED_PRESETS in config:
        cg.add(var.set_supported_climate_presets(config[CONF_SUPPORTED_PRESETS]))
    if SUPPORT_HVAC_ACTIONS in config:
        cg.add(var.set_support_hvac_actions(config[SUPPORT_HVAC_ACTIONS]))

    for conf in config.get(CONF_ON_SEND_HLINK_CMD_RESULT, []):
        trigger = cg.new_Pvariable(conf[CONF_TRIGGER_ID], var)
        await automation.build_automation(
            trigger, [(SendHlinkCmdResultConstRef, "result")], conf
        )
