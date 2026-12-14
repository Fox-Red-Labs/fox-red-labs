"""Host tests for the UART, I2C and SPI routes of the LP-MSPM0G5187 (UNICOMM blocks): placement, the pad table against TI's device header, the generated
st_pinmap.h, and that the other boards' routes and the timer and ADC routes are unchanged. No board, no build.

  python3 -m pytest portability/shim/stm32hal_on_mspm0/cubemx/test_g5187_routes.py -q

The pad and function pairs come from afdb/mspm0g5187.json (TI's SysConfig device data, read by gen_afdb.py); the first test checks every one of them against the
IOMUX_PINCMn_PF_UCx_<signal> macros in the SDK's device header, so a pair that is not in a file TI ships fails here."""
import json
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
HDR = os.path.join(SDK, "source", "ti", "devices", "msp", "m0p", "mspm0g518x.h")
BOARD = "mspm0g5187"

IOC_HEAD = "Mcu.Family=STM32F4\nMcu.UserName=STM32F407VGTx\n"
PINS = {  # ST instance -> (role lines); distinct ST pins so groups never collide
    "USART1": ["PA9.Signal=USART1_TX", "PA10.Signal=USART1_RX"],
    "USART2": ["PA2.Signal=USART2_TX", "PA3.Signal=USART2_RX"],
    "USART6": ["PC6.Signal=USART6_TX", "PC7.Signal=USART6_RX"],
    "I2C1": ["PB6.Signal=I2C1_SCL", "PB7.Signal=I2C1_SDA"],
    "I2C2": ["PB10.Signal=I2C2_SCL", "PB11.Signal=I2C2_SDA"],
    "I2C3": ["PA8.Signal=I2C3_SCL", "PC9.Signal=I2C3_SDA"],
    "SPI1": ["PA5.Signal=SPI1_SCK", "PA6.Signal=SPI1_MISO", "PA7.Signal=SPI1_MOSI"],
    "SPI2": ["PB13.Signal=SPI2_SCK", "PB14.Signal=SPI2_MISO", "PB15.Signal=SPI2_MOSI"],
    "SPI3": ["PC10.Signal=SPI3_SCK", "PC11.Signal=SPI3_MISO", "PC12.Signal=SPI3_MOSI"],
}


def convert(tmp_path, insts, board=BOARD, vcp="USART1", extra=""):
    ioc = tmp_path / "t.ioc"
    ioc.write_text(IOC_HEAD + "".join(l + "\n" for i in insts for l in PINS[i]) + extra)
    out = tmp_path / "out"
    res, syscfg, header, report = ioc2ti.convert(str(ioc), board, str(out), "t", vcp=vcp)
    return res, header, report


def sub(p, name):
    d = p / name
    d.mkdir()
    return d


def blocks_of(res):
    return {r["st"]: r["block"] for r in res["routes"]}


# ---------------------------------------------------------------------------------------- the pad table against TI's own header
@pytest.mark.skipif(not os.path.exists(HDR), reason="the MSPM0 SDK is not installed")
def test_every_pad_function_pair_is_in_ti_device_header():
    db = ioc2ti.load_board(BOARD)
    cm = ioc2ti.pincm_table(BOARD)
    hdr = open(HDR, errors="replace").read()
    have = set(re.findall(r"#define\s+(IOMUX_PINCM\d+_PF_UC\d_\w+)\s", hdr))
    missing = []
    n = 0
    for pin, d in db["pins"].items():
        for kind, inst, sig in d["f"]:
            if kind in ("uart", "i2c", "spi"):
                n += 1
                if pin not in cm or f"IOMUX_PINCM{cm[pin]}_PF_{inst}_{sig}" not in have:
                    missing.append((pin, kind, inst, sig))
    assert n > 100
    assert not missing, missing[:10]


@pytest.mark.skipif(not os.path.exists(HDR), reason="the MSPM0 SDK is not installed")
def test_block_modes_match_ti_device_header():
    """UC0 and UC1 have UART and I2C, UC2 has SPI only, UC3 has UART and SPI: the header's own structure initialisers."""
    hdr = open(HDR, errors="replace").read()
    mode = {}
    for m in re.finditer(r"\.inst = \(\(UNICOMM_Regs \*\) (UC\d)_BASE\),(.*?)\}", hdr, re.S):
        body = m.group(2)
        mode[m.group(1)] = {k for k in ("uart", "i2cc", "spi") if re.search(r"\." + k + r" =", body)}
    assert mode == {"UC0": {"uart", "i2cc"}, "UC1": {"uart", "i2cc"}, "UC2": {"spi"}, "UC3": {"uart", "spi"}}
    db = ioc2ti.load_board(BOARD)
    assert sorted(db["insts"]["uart"]) == ["UC0", "UC1", "UC3"]
    assert sorted(db["insts"]["i2c"]) == ["UC0", "UC1"]
    assert sorted(db["insts"]["spi"]) == ["UC2", "UC3"]


# ---------------------------------------------------------------------------------------- placement
def test_two_uarts_get_two_blocks_and_the_console_is_on_the_probe_pins(tmp_path):
    res, header, _ = convert(tmp_path, ["USART1", "USART2"])
    b = blocks_of(res)
    assert set(b) == {"USART1", "USART2"} and len(set(b.values())) == 2
    assert not res["unmapped"]
    usart1 = next(r for r in res["routes"] if r["st"] == "USART1")
    assert [p[1] for p in usart1["pins"]] == ["PA10", "PA11"]      # TX and RX on the backchannel pads


def test_uart_i2c_spi_each_get_their_own_block_in_a_mode_that_block_has(tmp_path):
    res, _, _ = convert(tmp_path, ["USART1", "USART2", "I2C1", "SPI1"])
    b = blocks_of(res)
    assert len(set(b.values())) == 4 and not res["unmapped"]
    db = ioc2ti.load_board(BOARD)
    for r in res["routes"]:
        assert r["block"] in db["insts"][r["kind"]], r
    pads = [p[1] for r in res["routes"] for p in r["pins"]]
    assert len(pads) == len(set(pads))                               # no pad twice


def test_every_chosen_pad_carries_its_function_on_that_block(tmp_path):
    res, _, _ = convert(tmp_path, ["USART1", "USART2", "I2C1", "SPI1"])
    db = ioc2ti.load_board(BOARD)
    for r in res["routes"]:
        for role, pin, sig, cm in r["pins"]:
            if pin:
                assert [r["kind"], r["block"], sig] in db["pins"][pin]["f"], (r["st"], role, pin, sig)


def test_a_third_i2c_bus_is_refused_and_says_who_has_the_blocks(tmp_path):
    res, _, report = convert(tmp_path, ["I2C1", "I2C2", "I2C3"], vcp=None)
    assert len(res["routes"]) == 2
    lost = [u for u in res["unmapped"] if u["code"] == "no-fit"]
    assert lost and all(u["st_signal"].startswith("I2C") for u in lost)
    why = lost[0]["reason"]
    assert why.startswith("I2C") and "could not be placed" in why
    assert "an I2C bus can use UC0, UC1" in why
    assert "UC0 by I2C" in why and "UC1 by I2C" in why


def test_seven_instances_for_four_blocks_name_the_instances_that_stay_out(tmp_path):
    res, _, report = convert(tmp_path, ["USART1", "USART2", "USART6", "I2C1", "SPI1", "SPI2"])
    assert len(res["routes"]) == 4                                   # four blocks, four instances
    placed = {r["st"] for r in res["routes"]}
    lost = {re.match(r"(\w+?\d)_", u["st_signal"]).group(1) for u in res["unmapped"] if u["code"] == "no-fit"}
    assert len(lost) == 2 and not (lost & placed)
    for u in res["unmapped"]:
        assert "UNICOMM block is one UART, I2C bus or SPI bus" in u["reason"] and "4 (UC0, UC1, UC2, UC3)" in u["reason"]
    assert "could not be placed" in report


def test_three_spi_buses_stop_at_the_two_blocks_that_have_spi(tmp_path):
    res, _, _ = convert(tmp_path, ["SPI1", "SPI2", "SPI3"], vcp=None)
    assert sorted(blocks_of(res).values()) == ["UC2", "UC3"]
    assert any(u["code"] == "no-fit" and "a SPI bus can use UC2, UC3" in u["reason"] for u in res["unmapped"])


def test_uart_candidates_do_not_all_sit_on_one_block(tmp_path):
    """A second UART used to find no candidate on a block the first had taken: the best 60 pad combinations were all one block's."""
    db = ioc2ti.load_board(BOARD)
    ioc = tmp_path / "t.ioc"
    ioc.write_text(IOC_HEAD + "".join(l + "\n" for l in PINS["USART2"]))
    groups = ioc2ti.extract(ioc2ti.Ioc(str(ioc)))[0]
    cands = ioc2ti.candidates(db, groups[0], None)
    assert {c[1] for c in cands} == {"UC0", "UC1", "UC3"}


# ---------------------------------------------------------------------------------------- the generated header
def test_header_has_routes_with_the_unicomm_names(tmp_path):
    res, header, _ = convert(tmp_path, ["USART1", "USART2", "I2C1", "SPI1"])
    assert "#define FR_ST_ROUTES 1" in header
    assert "#define FR_DLUART(i) fr_uc_block((uintptr_t)(i) + UC_UART_OFFSET)" in header
    assert "#define FR_DLSPI(i) fr_uc_block((uintptr_t)(i))" in header
    assert "static inline UNICOMM_Inst_Regs *fr_uc_block(uintptr_t b) { return b == UC0_BASE ? UC0 : b == UC1_BASE ? UC1 : b == UC2_BASE ? UC2 : UC3; }" in header
    for r in res["routes"]:
        base = f"{r['block']}_UART_BASE" if r["kind"] == "uart" else f"{r['block']}_BASE"
        assert f"#define {r['st']} (({'USART' if r['kind'] == 'uart' else r['kind'].upper()}_TypeDef *){base})" in header
        assert f"{{{base}, {r['block']}_INT_IRQn," in header
        if r["kind"] == "uart":
            assert f"DMA_{r['block']}_TX_BD_TRIG, DMA_{r['block']}_RX_BD_TRIG" in header
        for role, pin, sig, cm in r["pins"]:
            assert f"IOMUX_PINCM{cm}_PF_{r['block']}_{sig}" in header
    assert "fr_st_tim_routes" not in header and "fr_st_adc_routes" not in header     # timers and ADC keep the layer's own pins on this board


def test_a_name_the_project_does_not_use_points_at_a_block_that_cannot_be_that_kind(tmp_path):
    res, header, _ = convert(tmp_path, ["USART1", "I2C1", "SPI1"])
    assert "#define USART3 ((USART_TypeDef *)UC2_BASE)" in header      # UC2 has no UART
    assert "#define I2C2 ((I2C_TypeDef *)UC2_BASE)" in header         # UC2 has no I2C
    assert "#define SPI2 ((SPI_TypeDef *)UC0_BASE)" in header         # UC0 has no SPI
    used = {r["block"] for r in res["routes"] if r["kind"] == "uart"}
    assert "UC2" not in used


def test_the_console_routes_first_when_the_program_prints_on_it(tmp_path):
    res, _, _ = convert(tmp_path, ["USART1", "USART2"], vcp="USART2")
    usart2 = next(r for r in res["routes"] if r["st"] == "USART2")
    assert [p[1] for p in usart2["pins"]] == ["PA10", "PA11"]


# ---------------------------------------------------------------------------------------- nothing else moved
def test_timer_and_adc_routes_stay_on_the_three_boards_that_had_them(tmp_path):
    assert ioc2ti.TIM_ADC_ROUTED == ("mspm0g3507", "mspm0g3519", "mspm0l2228")
    assert set(ioc2ti.ROUTED_BOARDS) == set(ioc2ti.TIM_ADC_ROUTED) | {BOARD}
    assert ioc2ti.UNICOMM_ROUTED == (BOARD,)
    res, header, _ = convert(tmp_path, ["USART1"], extra="PE9.Signal=S_TIM1_CH1\nTIM1.Prescaler=31\nTIM1.Period=999\n")
    assert res["tim_routes"] == [] and res["adc_routes"] == []


def test_other_boards_keep_their_block_names_and_get_no_unicomm_lines(tmp_path):
    for board in ("mspm0g3507", "mspm0g3519", "mspm0l2228"):
        res, header, _ = convert(sub(tmp_path, board), ["USART1", "I2C1", "SPI1"], board=board)
        assert "UC_UART_OFFSET" not in header and "_BD_TRIG" not in header and "FR_DLUART" not in header
        assert re.search(r"DMA_UART\d_TX_TRIG", header) and "_UART_BASE" not in header
    for board in ("mspm33c321a", "mspm0l1306", "mspm0c1104"):          # no routes at all
        res, header, _ = convert(sub(tmp_path, "x" + board), ["USART1", "I2C1", "SPI1"], board=board)
        assert res["routes"] == [] and "FR_ST_ROUTES" not in header


# ---------------------------------------------------------------------------------------- frl port's instance warning
def test_instance_warning_lists_only_what_was_not_placed(tmp_path):
    import frl_port
    res, _, _ = convert(tmp_path, ["USART1", "USART2", "USART6", "I2C1", "SPI1", "SPI2"])
    pj = {"props": {f"Mcu.IP{n}": i for n, i in enumerate(["USART1", "USART2", "USART6", "I2C1", "SPI1", "SPI2"])}}
    shared = frl_port.shared_instances(pj, res["routes"], None)
    lost = {i for s in shared for i in s["instances"]}
    placed = {r["st"] for r in res["routes"]}
    assert len(lost) == 2 and not (lost & placed) and all(s["unrouted"] for s in shared)
    # everything placed: no warning at all
    res2, _, _ = convert(sub(tmp_path, "ok"), ["USART1", "USART2", "I2C1", "SPI1"])
    pj2 = {"props": {f"Mcu.IP{n}": i for n, i in enumerate(["USART1", "USART2", "I2C1", "SPI1"])}}
    assert frl_port.shared_instances(pj2, res2["routes"], None) == []
