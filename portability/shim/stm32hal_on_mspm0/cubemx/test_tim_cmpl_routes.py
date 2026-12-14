"""Host tests for the complementary (CHxN) and break (BKIN) routes: a TIM CHxN pin goes to the CCPn_CMPL pad of the TIMA the timer was placed on, a BKIN pin to a FAULT0
pad, the generated routes carry them (FR_ST_TIM_ROUTES_V2), every pad and function pair is in TI's device header, and a project with neither is emitted as before.
No board, no build.

  python3 -m pytest portability/shim/stm32hal_on_mspm0/cubemx/test_tim_cmpl_routes.py -q"""
import os
import re
import sys

import pytest

HERE = os.path.dirname(os.path.abspath(__file__))
LAYER = os.path.dirname(HERE)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(LAYER, "port"))
import ioc2ti  # noqa: E402

SDK = os.environ.get("MSPM0_SDK", "/Applications/ti/mspm0_sdk_2_11_00_07")
HDRS = {"mspm0g3507": "mspm0g350x.h", "mspm0g3519": "mspm0g351x.h", "mspm0l2228": "mspm0l222x.h"}
IOC_HEAD = "Mcu.Family=STM32G4\nMcu.UserName=STM32G474RETx\n"
HALF = ["PA8.Signal=TIM1_CH1", "PA9.Signal=TIM1_CH2"]
BRIDGE = ["PA8.Signal=TIM1_CH1", "PC13.Signal=TIM1_CH1N", "PA9.Signal=TIM1_CH2", "PB14.Signal=TIM1_CH2N", "PB12.Signal=TIM1_BKIN"]


def convert(tmp_path, lines, board):
    ioc = tmp_path / "t.ioc"
    ioc.write_text(IOC_HEAD + "".join(l + "\n" for l in lines) + "TIM1.Prescaler=0\nTIM1.Period=999\n")
    res, syscfg, header, report = ioc2ti.convert(str(ioc), board, str(tmp_path / "out"), "t")
    return res, syscfg, header, report


def hdr_text(board):
    p = os.path.join(SDK, "source", "ti", "devices", "msp", "m0p", HDRS[board])
    return open(p, errors="replace").read() if os.path.exists(p) else None


@pytest.mark.parametrize("board", sorted(HDRS))
def test_bridge_pins_get_cmpl_and_fault_pads(tmp_path, board):
    res, syscfg, header, _ = convert(tmp_path, BRIDGE, board)
    ent = [r for r in res["tim_routes"] if r["st"] == "TIM1"][0]
    assert ent["block"].startswith("TIMA"), "an advanced timer is needed for CHxN"
    assert [c[0] for c in ent["cmpl"]] == [1, 2]
    for k, pin, cc, sig, c in ent["cmpl"]:
        assert sig == f"CCP{cc}_CMPL"
        assert cc == [p for p in ent["pins"] if p[0] == k][0][2], "the complement is the CMPL of the channel's own compare index"
    assert "FR_ST_TIM_ROUTES_V2" in header and "brk_n" in header
    assert "ccIndexCmpl" in syscfg
    mapped = {m["st_signal"]: m for m in res["mapped"]}
    assert mapped["TIM1_CH1N"]["ti_fn"].endswith("_CMPL") and mapped["TIM1_BKIN"]["ti_fn"].endswith("FAULT0")
    assert not [u for u in res["unmapped"] if u["code"] in ("tim-complementary", "tim-trigger")]
    pads = {m["ti_pin"] for m in mapped.values()}
    assert len(pads) == 5, "the two channel pads, the two CMPL pads and the fault pad are all different"


@pytest.mark.parametrize("board", sorted(HDRS))
def test_every_new_pad_function_pair_is_in_ti_device_header(tmp_path, board):
    hdr = hdr_text(board)
    if hdr is None:
        pytest.skip("the MSPM0 SDK is not installed")
    res, _, header, _ = convert(tmp_path, BRIDGE, board)
    names = set(re.findall(r"IOMUX_PINCM\d+_PF_\w+", header))
    have = set(re.findall(r"#define\s+(IOMUX_PINCM\d+_PF_\w+)\s", hdr))
    new = {n for n in names if "_CMPL" in n or "FAULT0" in n}
    assert len(new) == 3
    assert new <= have, sorted(new - have)


def test_project_without_them_is_emitted_as_before(tmp_path):
    res, syscfg, header, _ = convert(tmp_path, HALF, "mspm0g3519")
    assert "FR_ST_TIM_ROUTES_V2" not in header and "ccIndexCmpl" not in syscfg
    assert "cmpl_cm" not in header


def test_board_without_timer_routes_keeps_the_unsupported_entries(tmp_path):
    res, syscfg, header, _ = convert(tmp_path, BRIDGE, "mspm0g5187")
    codes = {u["code"] for u in res["unmapped"]}
    assert "tim-complementary" in codes and "tim-trigger" in codes
    assert "FR_ST_TIM_ROUTES_V2" not in header


def test_cmpl_without_a_channel_pin_of_the_timer_stays_unsupported(tmp_path):
    res, _, header, _ = convert(tmp_path, ["PB14.Signal=TIM1_CH2N"], "mspm0g3519")
    u = [x for x in res["unmapped"] if x["st_signal"] == "TIM1_CH2N"]
    assert u and "no channel pin" in u[0]["reason"]
