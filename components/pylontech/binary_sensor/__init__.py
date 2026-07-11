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

def validate_binary_sensor_config(config):
    if CONF_BATTERY_ONLINE in config and CONF_BATTERY not in config:
        raise cv.Invalid("battery is required when declaring battery_online")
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
