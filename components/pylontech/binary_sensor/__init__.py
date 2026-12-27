import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import binary_sensor
from esphome.const import (
    CONF_ID,
    DEVICE_CLASS_CONNECTIVITY,
    ENTITY_CATEGORY_DIAGNOSTIC,
)

from .. import (
    CONF_BATTERY,
    CONF_PYLONTECH_ID,
    PYLONTECH_COMPONENT_SCHEMA,
    PylontechBattery,
    get_or_create_battery,
)

CONF_PROTOCOL_ONLINE = "protocol_online"
CONF_BATTERY_ONLINE = "battery_online"
CONF_EQUALIZING = "equalizing"
CONF_CHARGING_ALLOWED = "charging_allowed"
CONF_DISCHARGING_ALLOWED = "discharging_allowed"

def validate_binary_sensor_config(config):
    battery_keys = (
        CONF_BATTERY_ONLINE,
        CONF_EQUALIZING,
        CONF_CHARGING_ALLOWED,
        CONF_DISCHARGING_ALLOWED,
    )
    if any(key in config for key in battery_keys) and CONF_BATTERY not in config:
        raise cv.Invalid("battery is required when declaring battery binary sensors")
    return config


CONFIG_SCHEMA = cv.All(PYLONTECH_COMPONENT_SCHEMA.extend(
    {
        cv.GenerateID(): cv.declare_id(PylontechBattery),
        cv.Optional(CONF_PROTOCOL_ONLINE): binary_sensor.binary_sensor_schema(
            device_class=DEVICE_CLASS_CONNECTIVITY,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
        cv.Optional(CONF_BATTERY_ONLINE): binary_sensor.binary_sensor_schema(
            device_class=DEVICE_CLASS_CONNECTIVITY,
            entity_category=ENTITY_CATEGORY_DIAGNOSTIC,
        ),
        cv.Optional(CONF_EQUALIZING): binary_sensor.binary_sensor_schema(),
        cv.Optional(CONF_CHARGING_ALLOWED): binary_sensor.binary_sensor_schema(),
        cv.Optional(CONF_DISCHARGING_ALLOWED): binary_sensor.binary_sensor_schema(),
    }
), validate_binary_sensor_config)


async def to_code(config):
    parent = await cg.get_variable(config[CONF_PYLONTECH_ID])
    if CONF_PROTOCOL_ONLINE in config:
        sens = await binary_sensor.new_binary_sensor(config[CONF_PROTOCOL_ONLINE])
        cg.add(parent.set_protocol_online_binary_sensor(sens))
    if CONF_BATTERY_ONLINE in config:
        battery = await get_or_create_battery(config)
        sens = await binary_sensor.new_binary_sensor(config[CONF_BATTERY_ONLINE])
        cg.add(battery.set_online_binary_sensor(sens))
    if CONF_EQUALIZING in config:
        battery = await get_or_create_battery(config)
        sens = await binary_sensor.new_binary_sensor(config[CONF_EQUALIZING])
        cg.add(battery.set_equalizing_binary_sensor(sens))
    if CONF_CHARGING_ALLOWED in config:
        battery = await get_or_create_battery(config)
        sens = await binary_sensor.new_binary_sensor(config[CONF_CHARGING_ALLOWED])
        cg.add(battery.set_charging_allowed_binary_sensor(sens))
    if CONF_DISCHARGING_ALLOWED in config:
        battery = await get_or_create_battery(config)
        sens = await binary_sensor.new_binary_sensor(config[CONF_DISCHARGING_ALLOWED])
        cg.add(battery.set_discharging_allowed_binary_sensor(sens))
