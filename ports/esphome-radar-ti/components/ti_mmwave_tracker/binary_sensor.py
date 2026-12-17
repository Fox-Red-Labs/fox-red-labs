# SPDX-License-Identifier: BSD-3-Clause
import esphome.codegen as cg
from esphome.components import binary_sensor
import esphome.config_validation as cv
from esphome.const import CONF_ID

from . import CONF_TI_MMWAVE_TRACKER_ID, TiMmwaveTracker

DEPENDENCIES = ["ti_mmwave_tracker"]

CONF_HAS_TARGET = "has_target"
CONF_ZONES = "zones"
CONF_X_MIN, CONF_X_MAX, CONF_Y_MIN, CONF_Y_MAX, CONF_HOLD = "x_min", "x_max", "y_min", "y_max", "hold"


def _box(config):
    if config[CONF_X_MIN] >= config[CONF_X_MAX] or config[CONF_Y_MIN] >= config[CONF_Y_MAX]:
        raise cv.Invalid("a zone needs x_min < x_max and y_min < y_max (metres; x to the right, y away from the radar)")
    return config


ZONE_SCHEMA = cv.All(
    binary_sensor.binary_sensor_schema(device_class="occupancy").extend(
        {
            cv.Required(CONF_X_MIN): cv.float_,
            cv.Required(CONF_X_MAX): cv.float_,
            cv.Required(CONF_Y_MIN): cv.float_,
            cv.Required(CONF_Y_MAX): cv.float_,
            cv.Optional(CONF_HOLD, default="5s"): cv.positive_time_period_milliseconds,
        }
    ),
    _box,
)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_TI_MMWAVE_TRACKER_ID): cv.use_id(TiMmwaveTracker),
        cv.Optional(CONF_HAS_TARGET): binary_sensor.binary_sensor_schema(device_class="occupancy"),
        cv.Optional(CONF_ZONES): cv.All(cv.ensure_list(ZONE_SCHEMA), cv.Length(max=8)),
    }
)


async def to_code(config):
    hub = await cg.get_variable(config[CONF_TI_MMWAVE_TRACKER_ID])
    if c := config.get(CONF_HAS_TARGET):
        cg.add(hub.set_has_target_sensor(await binary_sensor.new_binary_sensor(c)))
    for z in config.get(CONF_ZONES, []):
        s = await binary_sensor.new_binary_sensor(z)
        cg.add(hub.add_zone(s, z[CONF_X_MIN], z[CONF_X_MAX], z[CONF_Y_MIN], z[CONF_Y_MAX], z[CONF_HOLD]))
