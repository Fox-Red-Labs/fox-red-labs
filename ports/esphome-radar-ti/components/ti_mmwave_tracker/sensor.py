# SPDX-License-Identifier: BSD-3-Clause
import esphome.codegen as cg
from esphome.components import sensor
import esphome.config_validation as cv
from esphome import final_validate as fv
from esphome.const import (
    CONF_X,
    CONF_Y,
    CONF_DISTANCE,
    CONF_ID,
    ICON_COUNTER,
    STATE_CLASS_MEASUREMENT,
    UNIT_METER,
)

from . import CONF_MAX_TARGETS, CONF_TI_MMWAVE_TRACKER_ID, TiMmwaveTracker

DEPENDENCIES = ["ti_mmwave_tracker"]

CONF_TARGET_COUNT = "target_count"
CONF_TARGETS = "targets"
CONF_FRAMES_DROPPED = "frames_dropped"
CONF_STREAM_LOST = "stream_lost"

_METRE = dict(unit_of_measurement=UNIT_METER, accuracy_decimals=2, state_class=STATE_CLASS_MEASUREMENT)

TARGET_SCHEMA = cv.Schema(
    {
        cv.Optional(CONF_X): sensor.sensor_schema(icon="mdi:axis-x-arrow", **_METRE),
        cv.Optional(CONF_Y): sensor.sensor_schema(icon="mdi:axis-y-arrow", **_METRE),
        cv.Optional(CONF_DISTANCE): sensor.sensor_schema(icon="mdi:ruler", **_METRE),
    }
)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.GenerateID(CONF_TI_MMWAVE_TRACKER_ID): cv.use_id(TiMmwaveTracker),
        cv.Optional(CONF_TARGET_COUNT): sensor.sensor_schema(
            icon=ICON_COUNTER, accuracy_decimals=0, state_class=STATE_CLASS_MEASUREMENT
        ),
        cv.Optional(CONF_FRAMES_DROPPED): sensor.sensor_schema(
            icon="mdi:alert-circle-outline", accuracy_decimals=0, entity_category="diagnostic"
        ),
        cv.Optional(CONF_STREAM_LOST): sensor.sensor_schema(
            icon="mdi:lan-disconnect", accuracy_decimals=0, entity_category="diagnostic"
        ),
        # One entry per target slot. Slot 1 is the target with the lowest tracker id, slot 2 the next, and so on.
        cv.Optional(CONF_TARGETS): cv.All(cv.ensure_list(TARGET_SCHEMA), cv.Length(min=1, max=8)),
    }
)


def _final(config):
    cfg = fv.full_config.get()
    hub = next(c for c in cfg["ti_mmwave_tracker"] if c[CONF_ID] == config[CONF_TI_MMWAVE_TRACKER_ID])
    n = len(config.get(CONF_TARGETS, []))
    if n > hub[CONF_MAX_TARGETS]:
        raise cv.Invalid(f"{n} target entries but the ti_mmwave_tracker hub has max_targets: {hub[CONF_MAX_TARGETS]}")
    return config


FINAL_VALIDATE_SCHEMA = _final


async def to_code(config):
    hub = await cg.get_variable(config[CONF_TI_MMWAVE_TRACKER_ID])
    if c := config.get(CONF_TARGET_COUNT):
        cg.add(hub.set_target_count_sensor(await sensor.new_sensor(c)))
    if c := config.get(CONF_FRAMES_DROPPED):
        cg.add(hub.set_frames_dropped_sensor(await sensor.new_sensor(c)))
    if c := config.get(CONF_STREAM_LOST):
        cg.add(hub.set_stream_lost_sensor(await sensor.new_sensor(c)))
    for i, t in enumerate(config.get(CONF_TARGETS, [])):
        for key, setter in ((CONF_X, hub.set_target_x_sensor), (CONF_Y, hub.set_target_y_sensor),
                            (CONF_DISTANCE, hub.set_target_distance_sensor)):
            if c := t.get(key):
                cg.add(setter(i, await sensor.new_sensor(c)))
