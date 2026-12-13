## Overview

This ESPHome component is designed to control compatible Hitachi air conditioners using serial H-Link protocol. It serves as a replacement for proprietary cloud-based [SPX-WFGXX cloud adapters](https://www.hitachiaircon.com/ranges/iot-apps-controllers/ac-wifi-adapter-aircloud-home), enabling native Home Assistant climate integration through ESPHome. The list of supported AC units appears to be quite extensive. Several examples of this project's adoption can be found in the [hardware implementation examples list](#hardware-implementation-examples).

## Table of Contents

- [H-link protocol](#h-link-protocol)
- [Hardware](#hardware)
- [ESPHome configuration](#esphome-configuration)
  - [Room temperature compensation](#room-temperature-compensation)
  - [LibreTiny configuration](#libretiny-configuration)
  - [Supported features](#supported-features)
- [H-link protocol reverse engineering](#h-link-protocol-reverse-engineering)
  - [Debug sensors](#debug-sensors)
  - [Debug discovery sensor](#debug-discovery-sensor)
  - [Actions and triggers](#actions-and-triggers)
- [Building locally](#building-locally)
- [Credits](#credits)
- [Hardware implementation examples](#hardware-implementation-examples)

## H-link protocol

H-link is a serial protocol designed to enable communication between climate units and external adapters, such as a central station managing multiple climate devices in commercial buildings or SPX-WFGXX cloud adapters. It allows reading the status of a climate unit and send commands to control it.

The protocol supports two types of communication frames:
1. Status inquiry from adapter, initiated with the `MT` prefix:
```
>> MT P=XXXX C=YYYY
<< OK P=XXXX C=YYYY
```
where `MT P=XXXX` is 16-bit numerical command and `C=YYYY` is a 16-bit XOR checksum. The AC unit returns `OK P=XXXX`, where `XXXX` is the dynamic-length value of the requested "feature" (e.g. power state, climate mode, swing mode etc).

2. Status change request, initiated with the `ST` prefix:
```
>> ST P=XXXX,XX(XX) C=YYYY
<< OK
``` 
where `P=XXXX,XX(XX)` specifies the function to modify and the new value, `C=YYYY` - 16-bit XOR checksum. The response `OK` confirms successful execution.

## Hardware

For my Hitachi RAK-25PEC, I used the Lolin D32 ESP32 dev board.

The H-Link port, often referred to as `CN7` in Hitachi manuals, operates at 5V logic levels and provides a 12V power line. Therefore, you need to step down the 12V power lane to 5V for the ESP dev board 5V input and use a 3.3V-to-5V logic level shifter for the Tx/Rx communication lines:

<img width="350" alt="hlink_connector" src="https://github.com/user-attachments/assets/fbedf5c1-f7b6-42a3-8e0d-7b35d1b10b6c" />

An example of wiring diagram with cheapo aliexpress building blocks that worked for me (pay attention to the h-link control line on pin 6, it should be connected to ground):

<img width="500" alt="wiring_diagram" src="https://github.com/user-attachments/assets/2cb0cb2e-880b-4b07-accb-a8271d7da15c" />

H-link connector is a JST 6-pin PA-6P-TOP with 2.0 mm pitch. 

<img width="135" alt="image" src="https://github.com/user-attachments/assets/7b9b47dd-26e3-4733-a2ff-2601d4fdb389" />

If you're struggling to find a female connector in your local shop (like I did), you can find a similar 6-pin connector with 2.0mm pitch and do some shaping with a needle file. I managed to adapt a HY2.0 plug:

<img width="360" alt="image" src="https://github.com/user-attachments/assets/c3a940ff-2fc4-4db0-8c6e-d144ddded614" />

My AC unit had more than enough space to fit the dev board inside.

<img width="250" alt="image" src="https://github.com/user-attachments/assets/55a9ab5a-a88e-4778-b0ce-15a5f2e5225c" />
<img width="299" alt="image" src="https://github.com/user-attachments/assets/035ad807-4ec6-48c6-948b-3311f392a0a6" />
<img width="236" alt="image" src="https://github.com/user-attachments/assets/af76570f-3b65-477b-97b3-73b63646a645" />

**Be very careful when working with wiring. Always disconnect the AC from the mains before performing any manipulations. Double-check the pinout and voltages to prevent damage to the electronics.**

## ESPHome configuration

```yml
esphome:
  name: "hitachi-ac"

esp32:
  board: XXXX # Replace with the valid board.
  framework:
    type: esp-idf

uart:
  id: hitachi_bus
  tx_pin: GPIOXX
  rx_pin: GPIOXX
  baud_rate: 9600
  parity: ODD

external_components:
  - source:
      type: git
      url: https://github.com/lumixen/esphome-hlink-ac.git
      ref: 2026.11.0
    components: [hlink_ac]

climate:
  - platform: hlink_ac
    name: "SNXXXXXX"
    hvac_actions: true # Optional. Enables HVAC actions. Defaults to false.
    supported_presets: # Optional. Disabled by default. Remove this if your AC does not support Leave Home mode.
      - AWAY
    supported_swing_modes: # Optional. By default only vertical mode is exposed. Remove if your AC does not support horizontal swinging.
      - "OFF"
      - VERTICAL
      - HORIZONTAL
      - BOTH
    reference_temperature: 25 # Optional. Center point (°C) for target temperature in HEAT_COOL (auto) mode. Settable range is ±3°C around this value. Defaults to 25.
    remember_target_temperatures: false # Optional. Defaults to false. Remembers the last target temperature set by the user per mode and writes it back when the AC is turned on.
    current_temperature_offset: 0 # Optional. Defaults to 0. Correction in °C (-10..10) added to the climate current temperature reported by the AC (e.g. -3 if the indoor unit sensor reads 3°C warmer than the room). The indoor_temperature sensor keeps the raw reading; it does not change how the AC regulates.

switch:
  - platform: hlink_ac
    remote_lock:
      name: Remote Lock
    beeper:
      name: Beeper

sensor:
  - platform: hlink_ac
    indoor_temperature:
      name: Indoor Temperature # Available when the climate reports room temperature
    outdoor_temperature:
      name: Outdoor Temperature # Available only when device is active
    ac_target_temperature:
      name: AC Target Temperature # Optional, diagnostic. Target actually set on the AC (shifted by room compensation)

binary_sensor:
  - platform: hlink_ac
    air_filter_warning:
      name: Air Filter Cleaning Required

button:
  - platform: hlink_ac
    reset_air_filter_warning:
      name: "Reset Air Filter Warning"

text_sensor:
  - platform: hlink_ac
    model_name:
      name: Model
```

Without additional configuration the `hlink_ac` climate device provides all features supported by h-link protocol. If your device does not support some climate traits, you can adjust the ESPHome configuration explicitly:

```yml
climate:
  - platform: hlink_ac
    name: "SNXXXXXX"
    supported_modes:
      - "OFF"
      - COOL
    supported_swing_modes:
      - "OFF"
      - VERTICAL
      - HORIZONTAL
      - BOTH
    supported_fan_modes:
      - AUTO
      - LOW
      - HIGH
    visual:
      min_temperature: 16.0
      max_temperature: 28.0
```

### Room temperature compensation

The AC regulates on the sensor inside the indoor unit, which is often influenced by the air blown by the unit itself and reads warmer than the room. An inverter AC modulates its compressor on the gap between its target and that sensor. With `room_temperature_sensor` the component reads the real room temperature from another sensor (for example one in Home Assistant) and uses the room error to choose that gap ("boost"):

```
room error = target set by the user - room temperature      (sign inverted in COOL)

  error >= boost_threshold          -> boost +1   (+2 from boost_threshold + 0.7, ... up to max_boost)
  -stop_threshold < error < boost_threshold
                                    -> boost  0   (the compressor runs at minimum power, without stopping)
  error <= -stop_threshold          -> boost -1   (the room is past the target: the compressor stops)

target sent to the AC = indoor unit sensor + boost   (within target set by the user +- max_offset)
```

On a Hitachi inverter the compressor reacts to the gap within about 10 s: a gap of 0 keeps it at minimum power, +1 drives it near full power, a negative gap stops it within about a minute (and a stop costs 2.5-3 min of anti-cycle pause). So the target follows the indoor unit sensor within seconds:
- with a room sensor, the indoor unit sensor is re-read between every other polled feature (about every 0.3 s instead of once per polling cycle);
- the target is evaluated on every reading and sent once two consecutive readings agree on it, with commands at least 5 s apart;
- the boost level changes at most every `level_hold_time`, with a 0.2°C hysteresis on the thresholds.

H-Link reports the indoor unit sensor in whole degrees, after the AC itself has seen the change: this is why the gap never goes negative while the room is near the target.

A target set from Home Assistant is applied at once.

```yaml
sensor:
  - platform: homeassistant
    id: room_temperature
    entity_id: sensor.bedroom_temperature

climate:
  - platform: hlink_ac
    name: "AC"
    status_update_interval: 500 # A short pause between polling cycles helps the compensation
    room_temperature_sensor: room_temperature # Optional. Enables the compensation.
    room_compensation: # Optional, all keys optional
      max_offset: 6 # The target sent never leaves the user target +- max_offset (°C, 0..10). Defaults to 6.
      max_boost: 1 # Largest gap (°C, 1..5) given to the AC when the room is far from the target. Defaults to 1.
      boost_threshold: 1.0 # Room error (°C short of the target, 0.1..3) from which the gap is +1. Defaults to 1.0.
      stop_threshold: 0.2 # Room error (°C past the target, 0..2) from which the gap is -1. Defaults to 0.2.
      level_hold_time: 3min # Minimum time between two boost level changes (min 30s). Defaults to 3min.
```

With the compensation the climate target is the wanted room temperature and is never sent as is, so it may use a fractional step (the AC always gets a whole degree):

```yaml
climate:
  - platform: hlink_ac
    room_temperature_sensor: room_temperature
    visual:
      temperature_step:
        target_temperature: 0.1 # Allowed only with room_temperature_sensor
        current_temperature: 0.1
```

Behaviour:
- Active only in `HEAT` and `COOL` with the AC on. In `DRY`, `FAN_ONLY`, `HEAT_COOL`, with the `AWAY` preset or when the AC is off the target is passed through unchanged.
- The climate entity shows the target set by the user and the room temperature. The `indoor_temperature` sensor shows the raw indoor unit reading.
- The optional diagnostic sensor `ac_target_temperature` (sensor platform `hlink_ac`) shows the target actually set on the AC: the gap is `ac_target_temperature - indoor_temperature`.
- A target changed on the IR remote becomes the new user target.
- Automatic corrections do not trigger the beeper.
- If the room sensor is unavailable, the user target is sent rounded to a whole degree. A fractional target set in another mode (`DRY`, `HEAT_COOL`) is rounded too.
- With `remember_target_temperatures`, the user target (not the shifted one) is remembered.

The climate `current_temperature_offset` can also be set from Home Assistant with the number platform (stored on the device; the climate key is the initial value). It applies to the climate current temperature only, when it shows the indoor unit sensor:

```yaml
number:
  - platform: hlink_ac
    current_temperature_offset:
      name: Current Temperature Offset
```

### LibreTiny configuration

As of mid-2025, LibreTiny is known to have issues with its serial stack implementation, which may [completely corrupt the UART RX buffer](https://github.com/lumixen/esphome-hlink-ac/issues/25). A possible workaround is to use the patched `RingBuffer` implementation:
```yml
esphome:
  name: hitachi-ac
  friendly_name: hitachi-ac
  platformio_options:
    platform_packages:
      - framework-arduino-api @ https://github.com/hn/ArduinoCore-API#RingBufferFix
      # https://github.com/libretiny-eu/libretiny/issues/154
```

### Supported features:
1. Climate
    - HVAC mode:
      - `OFF`
      - `HEAT`
      - `COOL`
      - `DRY`
      - `FAN_ONLY`
      - `HEAT_COOL`
    - Fan mode:
      - `QUIET`
      - `LOW`
      - `MEDIUM`
      - `HIGH`
      - `AUTO`
    - Swing mode:
      - `OFF`
      - `VERTICAL`
      - `HORIZONTAL`
      - `BOTH`
    - HVAC actions:
      - `OFF`
      - `COOLING`
      - `HEATING`
      - `DRYING`
      - `FAN`
    - Presets:
      - `AWAY`  
2. Switch
    - Remote IR control lock
    - Beeper sounds
3. Sensor
    - Indoor temperature
    - Outdoor temperature
4. Binary Sensor
    - Indoor unit air filter cleaning reminder
5. Text sensor
    - Model name
    - Debug
    - Debug discovery
6. Button
    - Reset indoor unit air filter cleaning reminder

## H-link protocol reverse engineering

The H-link specifications are not publicly available, and this component was developed using reverse-engineered data. As a result, it may not cover all possible scenarios and combinations of features offered by different Hitachi climate devices.

If you are interested in exploring the protocol communication on your own, this component provides several text sensors to help monitor H-link addresses dynamically. 

### Debug sensors

For instance, you can add multiple `debug` text sensors that will be polled repeatedly:

```yaml
text_sensor:
  - platform: hlink_ac
    debug:
      name: P0005
      address: 0x0005
  - platform: hlink_ac
    debug:
      name: P0201
      address: 0x0201
```

Each sensor sends an `MT P=address C=XXXX` request. If the unit returns an `OK` response with a payload, it will be rendered as a text sensor value. For example, the address `0201` most likely returns [error codes](https://github.com/lumixen/esphome-hlink-ac/blob/main/docs/hlink_alarm_codes.csv) if something is wrong with the AC. However, I haven't yet seen reliable proof to add it as an established sensor (fortunately I guess). Debug sensors can help monitor unknown addresses and their behavior throughout the Hitachi unit lifecycle.

### Debug discovery sensor

Another helpful debug text sensor is called `debug_discovery`. It repeatedly scans the entire range of addresses (0-65535) and prints every non-NG response as a text sensor value (e.g., `0001:8010`/`0304:00000000`/`0302:00`), where the value before the colon is the polled address (P=XXXX), and the value after the colon is the response from the AC. The full range scan takes more than a few hours.

```yaml
text_sensor:
  - platform: hlink_ac
    debug_discovery:
      id: debug_discovery_sensor
      name: H-link addresses scanner
```

Since scanning should not begin before the device connects to Home Assistant, debug discovery must be started using the `text_sensor.hlink_ac.start_debug_discovery` action and can be stopped with the `text_sensor.hlink_ac.stop_debug_discovery` action. You can tie these actions to Wi-Fi connection events or control them manually through template buttons, for example:

```yaml
button:
  - platform: template
    name: "Start debug discovery"
    on_press:
      then:
        - text_sensor.hlink_ac.start_debug_discovery:
            id: debug_discovery_sensor
  - platform: template
    name: "Stop debug discovery"
    on_press:
      then:
        - text_sensor.hlink_ac.stop_debug_discovery:
            id: debug_discovery_sensor
```

### Actions and triggers

Debug sensors can be paired with the `hlink_ac.send_hlink_cmd` action, which allows you to directly send `MT P=address C=XXXX` or `ST P=address,value C=XXXX` frames to AC. Below is an example of an ESPHome configuration that connects to an MQTT broker and sends H-link commands upon receiving JSON MQTT messages like:
```json
{
  "messages": [
    {"cmd_type": "ST", "address": "0006", "data": "01"},
    {"cmd_type": "MT", "address": "0006"}
  ]
}
```
 in the `hlink_ac/send_hlink_frame` topic:
```yaml
mqtt:
  broker: 1.1.1.1
  ...
  on_json_message:
    topic: hlink_ac/send_hlink_frame
    then:
      - lambda: |-
          if (x["messages"].is<JsonArrayConst>()) {
            for (auto message : x["messages"].as<JsonArrayConst>()) {
              std::string cmd_type = "";
              std::string address = "";
              optional<std::string> data = {};
              if (message["cmd_type"].is<const char*>()) {
                cmd_type = std::string(message["cmd_type"].as<const char*>());
              }
              if (message["address"].is<const char*>()) {
                address = std::string(message["address"].as<const char*>());
              }
              if (message["data"].is<const char*>()) {
                data = std::string(message["data"].as<const char*>());
              }
              id(hitachi_ac).send_hlink_cmd(cmd_type, address, data);
            }
          }
```

The `send_hlink_cmd` results can be handled using the `on_send_hlink_cmd_result` trigger. For example with MQTT you can use the hlink device essentially as a low level proxy for h-link communication:
```yaml
climate:
  - platform: hlink_ac
    ...
    on_send_hlink_cmd_result:
      then:
        - mqtt.publish:
            topic: hlink_ac/send_hlink_frame_result
            payload: !lambda |-
              JsonDocument doc;
              doc["result_status"] = result.result_status;
              doc["request_address"] = result.request_address;
              if (result.request_data.has_value())
                doc["request_data"] = result.request_data.value();
              if (result.response_data.has_value())
                doc["response_data"] = result.response_data.value();
              std::string out;
              serializeJson(doc, out);
              return out;
```

H-link UART serial communication could be monitored using this snippet:

```yaml
uart:
  id: hitachi_bus
  tx_pin: GPIOXX
  rx_pin: GPIOXX
  baud_rate: 9600
  parity: ODD
  debug:
    direction: BOTH
    dummy_receiver: false
    after:
      delimiter: "\n"
    sequence:
      - lambda: UARTDebug::log_string(direction, bytes);
```

## Building locally

Project includes a test [dev configurations](build/) that can be used for compilation.
Run from the project root folder (docker is required):
```bash
cd build/
./compile
```

## Credits

- Florian did a fantastic detective investigation to reverse engineer H-Link connection in his [Let me control you: Hitachi air conditioner](https://hackaday.io/project/168959-let-me-control-you-hitachi-air-conditioner) hackaday project.
- More protocol sniffing in Vince's [hackaday project](https://hackaday.io/project/179797-hitachi-hvac-controler-for-homeassistant-esp8266)
- [hi-arduino project](https://github.com/farom57/hi-arduino/)

## Hardware implementation examples
- [RAS-70YHA2](https://github.com/shardshunt/H-Link-Docks)
- [RAK-DJ18RHAE](https://github.com/lumixen/esphome-hlink-ac/discussions/10#discussioncomment-13095591)
- [Flashing native Hitachi AirHome 400 module RAK-DJ18RH/RAK-DJ50RH](https://github.com/clsergent/hitachi_altwifi)
- [RAK-25PEC](#hardware)
- [RAK-18RPD](https://github.com/lumixen/esphome-hlink-ac/discussions/24)
- [RAK-18RPE](https://community.home-assistant.io/t/hitachi-ac-h-link-with-esphome/869303/11)
- [RAF-50RXE](https://community.home-assistant.io/t/hitachi-ac-h-link-with-esphome/869303/12)
