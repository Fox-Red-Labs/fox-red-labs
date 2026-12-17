# SPDX-License-Identifier: BSD-3-Clause
"""ESPHome hub for a TI mmWave people-tracking radar (IWRL6432BOOST class) on a UART."""
import esphome.codegen as cg
from esphome.components import uart
import esphome.config_validation as cv
from esphome import final_validate as fv
from esphome.const import CONF_ID, CONF_TIMEOUT

DEPENDENCIES = ["uart"]
CODEOWNERS = []
MULTI_CONF = True

CONF_MAX_TARGETS = "max_targets"
CONF_TI_MMWAVE_TRACKER_ID = "ti_mmwave_tracker_id"
MAX_TARGETS_LIMIT = 8  # tracker_core.h keeps targets in a small fixed array; raise TI_MMWAVE_MAX_TARGETS with it

ti_mmwave_ns = cg.esphome_ns.namespace("ti_mmwave_tracker")
TiMmwaveTracker = ti_mmwave_ns.class_("TiMmwaveTracker", cg.Component, uart.UARTDevice)

CONFIG_SCHEMA = (
    cv.Schema(
        {
            cv.GenerateID(): cv.declare_id(TiMmwaveTracker),
            cv.Optional(CONF_MAX_TARGETS, default=4): cv.int_range(min=1, max=MAX_TARGETS_LIMIT),
            cv.Optional(CONF_TIMEOUT, default="5s"): cv.positive_time_period_milliseconds,
        }
    )
    .extend(uart.UART_DEVICE_SCHEMA)
    .extend(cv.COMPONENT_SCHEMA)
)

# Parity and stop bits of the radar's application UART: 8N1.
_UART_FINAL = uart.final_validate_device_schema(
    "ti_mmwave_tracker", require_rx=True, parity="NONE", stop_bits=1, data_bits=8
)


def _same_max_targets(config):
    # TI_MMWAVE_MAX_TARGETS is one compile-time define for the whole program, so every hub must ask for the same value.
    hubs = fv.full_config.get().get("ti_mmwave_tracker", [])
    values = sorted({h[CONF_MAX_TARGETS] for h in hubs})
    if len(values) > 1:
        raise cv.Invalid(
            "ti_mmwave_tracker hubs have different max_targets values %s; the limit is one setting for the whole "
            "program, so give every hub the same value" % values
        )
    return config


FINAL_VALIDATE_SCHEMA = cv.All(_UART_FINAL, _same_max_targets)


async def to_code(config):
    cg.add_define("TI_MMWAVE_MAX_TARGETS", config[CONF_MAX_TARGETS])
    var = cg.new_Pvariable(config[CONF_ID])
    await cg.register_component(var, config)
    await uart.register_uart_device(var, config)
    cg.add(var.set_stale_timeout(config[CONF_TIMEOUT]))
