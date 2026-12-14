"""Tests for `frl port` (portability/shim/stm32hal_on_mspm0/port/frl_port.py): the host-only parts, no compiler, no board.

  python3 -m pytest tools/tests/test_frl_port.py
"""
import json
import os
import re
import sys
import tempfile
import unittest

PORT = os.path.join(os.path.dirname(__file__), "..", "..", "portability", "shim", "stm32hal_on_mspm0", "port")
sys.path.insert(0, PORT)
import frl_port  # noqa: E402

IOC = "Mcu.UserName=STM32F411RETx\nMcu.Family=STM32F4\nPA2.Signal=USART2_TX\nPA3.Signal=USART2_RX\n"
MAIN = """#include "main.h"
/* HAL_Fake_InComment(); */
int main(void) { HAL_Init(); HAL_UART_Transmit(&huart2, (uint8_t *)"HAL_InString()", 3, 10); __HAL_RCC_GPIOA_CLK_ENABLE();
  // LL_GPIO_Line();
  return 0; }
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h) { }
"""


def project(d, makefile=None, cproject=None):
    for rel, text in {"app.ioc": IOC, "Core/Src/main.c": MAIN, "Core/Src/unused.c": "int x;\n", "Core/Src/syscalls.c": "", "Core/Src/system_stm32f4xx.c": "",
                      "Core/Inc/main.h": "", "Core/Startup/startup_stm32f411retx.s": "", "STM32F411RETX_FLASH.ld": "",
                      "Drivers/STM32F4xx_HAL_Driver/Src/stm32f4xx_hal.c": "", "Drivers/CMSIS/Include/core_cm4.h": "", "Drivers/BSP/sensor/bme280.c": "",
                      "Drivers/BSP/sensor/bme280.h": "", "Middlewares/Third_Party/FreeRTOS/Source/tasks.c": "",
                      "Middlewares/Third_Party/FreeRTOS/Source/CMSIS_RTOS_V2/cmsis_os2.c": "", "Middlewares/Third_Party/FatFs/src/ff.c": "",
                      "Debug/Core/Src/main.c": "stale"}.items():
        p = os.path.join(d, rel); os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "w") as fh: fh.write(text)
    if makefile: open(os.path.join(d, "Makefile"), "w").write(makefile)
    if cproject: open(os.path.join(d, ".cproject"), "w").write(cproject)


class Intake(unittest.TestCase):
    def test_layout_only(self):
        with tempfile.TemporaryDirectory() as d:
            project(d)
            pj = frl_port.intake(d)
            names = sorted(os.path.relpath(s, pj["proj"]) for s in pj["srcs"])
            self.assertEqual(names, ["Core/Src/main.c", "Core/Src/unused.c", "Drivers/BSP/sensor/bme280.c", "Middlewares/Third_Party/FatFs/src/ff.c"])
            self.assertEqual(pj["middleware"], ["FATFS", "FREERTOS"])
            self.assertEqual(pj["rtos_wrap"], "v2st")
            self.assertEqual(pj["family"], "F4")
            self.assertIn("USE_HAL_DRIVER", pj["defs"])
            self.assertTrue(pj["device_define"].startswith("STM32F411"))
            self.assertTrue(any(i.endswith("Drivers/BSP/sensor") for i in pj["incs"]))
            self.assertFalse(any("CMSIS" in i for i in pj["incs"]))

    def test_makefile_lists_sources_and_defines(self):
        with tempfile.TemporaryDirectory() as d:
            project(d, makefile="C_SOURCES = \\\nCore/Src/main.c \\\nDrivers/BSP/sensor/bme280.c\n\nC_DEFS = -DUSE_HAL_DRIVER -DSTM32F411xE -DMY_FLAG\n")
            pj = frl_port.intake(d)
            self.assertEqual(sorted(os.path.basename(s) for s in pj["srcs"]), ["bme280.c", "main.c"])
            self.assertEqual(pj["device_define"], "STM32F411xE")
            self.assertIn("MY_FLAG", pj["defs"])
            self.assertEqual(sorted(os.path.basename(s) for s in pj["dropped"]), ["ff.c", "unused.c"])

    def test_cproject_defines(self):
        with tempfile.TemporaryDirectory() as d:
            project(d, cproject='<option superClass="com.st.tool.c.compiler.option.definedsymbols" valueType="definedSymbols">'
                                '<listOptionValue builtIn="false" value="DEBUG"/><listOptionValue builtIn="false" value="STM32F411xE"/>'
                                '<listOptionValue builtIn="false" value="FOO=3"/></option>')
            pj = frl_port.intake(d)
            self.assertEqual(pj["device_define"], "STM32F411xE")
            self.assertIn("FOO", pj["defs"]); self.assertNotIn("DEBUG", pj["defs"])

    def test_no_ioc_stops_with_a_reason(self):
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "Core", "Src"))
            with self.assertRaises(frl_port.Stop) as c: frl_port.intake(d)
            self.assertEqual(c.exception.step, "intake"); self.assertIn(".ioc", str(c.exception))

    def test_two_iocs_at_one_depth_stop(self):
        with tempfile.TemporaryDirectory() as d:
            project(d); open(os.path.join(d, "other.ioc"), "w").write(IOC)
            with self.assertRaises(frl_port.Stop): frl_port.intake(d)
            self.assertEqual(frl_port.intake(d, os.path.join(d, "app.ioc"))["mcu"], "STM32F411RETx")


class Shared(unittest.TestCase):
    def test_two_uarts_are_flagged(self):
        pj = {"props": {"Mcu.IP0": "USART1", "Mcu.IP1": "USART2", "Mcu.IP2": "I2C1", "Mcu.IP3": "TIM1", "Mcu.IP4": "TIM8", "Mcu.IPNb": "5"}}
        s = frl_port.shared_instances(pj)
        self.assertEqual([x["kind"] for x in s], ["UART", "timer"])
        self.assertEqual(s[0]["instances"], ["USART1", "USART2"])

    def test_routed_instances_are_not_flagged_and_an_unplaced_one_is(self):
        pj = {"props": {"Mcu.IP0": "USART1", "Mcu.IP1": "USART2", "Mcu.IP2": "I2C1", "Mcu.IP3": "SPI1"}}
        s = frl_port.shared_instances(pj, [{"st": "USART1"}, {"st": "USART2"}, {"st": "I2C1"}])
        self.assertEqual(s, [{"kind": "SPI", "instances": ["SPI1"], "unrouted": True}])


class Console(unittest.TestCase):
    def srcs(self, d, files):
        out = []
        for n, text in files.items():
            p = os.path.join(d, n); open(p, "w").write(text); out.append(p)
        return {"srcs": out}

    def test_the_uart_the_program_transmits_on(self):
        with tempfile.TemporaryDirectory() as d:
            pj = self.srcs(d, {"usart.c": "void a(void){ huart1.Instance = USART1; HAL_UART_Init(&huart1); huart2.Instance = USART2; HAL_UART_Init(&huart2); }",
                               "main.c": "int main(void){ LOG_Init(&huart1, 3); HAL_UART_Receive_IT(&huart2, b, 1); }"})
            self.assertEqual(frl_port.console_uart(pj), "USART1")

    def test_a_printf_retarget_wins(self):
        with tempfile.TemporaryDirectory() as d:
            pj = self.srcs(d, {"usart.c": "void a(void){ huart1.Instance = USART1; huart3.Instance = USART3; }",
                               "app.c": "void f(void){ HAL_UART_Transmit(&huart1, b, 1, 1); HAL_UART_Transmit(&huart1, b, 1, 1); }",
                               "retarget.c": "int __io_putchar(int c){ HAL_UART_Transmit(&huart3, &c, 1, 10); return c; }"})
            self.assertEqual(frl_port.console_uart(pj), "USART3")

    def test_no_evidence_is_none(self):
        with tempfile.TemporaryDirectory() as d:
            self.assertIsNone(frl_port.console_uart(self.srcs(d, {"usart.c": "void a(void){ huart1.Instance = USART1; HAL_UART_Init(&huart1); }"})))


class Calls(unittest.TestCase):
    def test_used_calls_skip_comments_and_strings(self):
        with tempfile.TemporaryDirectory() as d:
            project(d)
            used = frl_port.used_calls(frl_port.intake(d))
            self.assertEqual(sorted(used), ["HAL_Init", "HAL_UART_RxCpltCallback", "HAL_UART_Transmit", "__HAL_RCC_GPIOA_CLK_ENABLE"])
            self.assertEqual(used["HAL_Init"][0], ("Core/Src/main.c", 3))

    def test_header_kind(self):
        self.assertEqual(frl_port.header_kind("__HAL_RCC_PWR_CLK_ENABLE"), "no-effect")
        self.assertEqual(frl_port.header_kind("__HAL_RCC_GPIOA_CLK_ENABLE"), "real")   # the name header also has it; the real definition wins
        self.assertEqual(frl_port.header_kind("__HAL_RCC_TIM2_CLK_ENABLE"), "real")
        self.assertIsNone(frl_port.header_kind("HAL_NoSuchCallAnywhere_XYZ"))

    def test_hint_names_register_access(self):
        self.assertIn("register", frl_port.hint("no member named 'DR' in 'struct SPI_TypeDef'"))
        self.assertIn("layer does not have", frl_port.hint("implicit declaration of function 'HAL_FOO_Bar' is invalid in C99"))
        self.assertIn("#include", frl_port.hint("implicit declaration of function 'memcpy'"))

    def test_harmless_stand_ins_are_kept_out_of_the_list(self):
        sys.path.insert(0, os.path.dirname(frl_port.__file__))
        import regscan, verdict
        self.assertTrue(regscan.HARMLESS.match("__HAL_PWR_VOLTAGESCALING_CONFIG"))        # CubeMX writes it into every F4 project; the MSPM0 has no such setting
        self.assertTrue(regscan.HARMLESS.match("__HAL_RCC_GPIOC_CLK_ENABLE"))
        self.assertFalse(regscan.HARMLESS.match("__HAL_UART_GET_FLAG"))
        row = lambda n, h: {"call": n, "class": "stand-in", "why": "", "harmless": h, "ran_on_a_board": False}
        v = verdict.verdict({"board": "mspm0g3519", "calls": [row("__HAL_RCC_GPIOC_CLK_ENABLE", True), row("HAL_TIMEx_ConfigBreakDeadTime", False)]})
        left = " ".join(v["json"]["left"])
        self.assertIn("1 call the layer accepts", left); self.assertIn("HAL_TIMEx_ConfigBreakDeadTime", left)
        self.assertNotIn("`__HAL_RCC_GPIOC_CLK_ENABLE`", left); self.assertIn("1 more left out: clock enables", left)
        self.assertIn("advanced timer", frl_port.PARTIAL_MEANS["HAL_TIMEx_ConfigBreakDeadTime"])        # carried in part since 2026-12-11

    def test_calls_of_the_kick_images_count_as_run(self):
        w = frl_port.proven_calls()
        for n in ("HAL_Init", "HAL_Delay", "HAL_UART_Init", "HAL_UART_Transmit"): self.assertIn(n, w)
        self.assertNotIn("HAL_TIMEx_ConfigBreakDeadTime", w)

    def test_device_define_from_the_projects_family_header(self):
        with tempfile.TemporaryDirectory() as d:
            inc = os.path.join(d, "Drivers", "CMSIS", "Device", "ST", "STM32F1xx", "Include"); os.makedirs(inc)
            open(os.path.join(inc, "stm32f1xx.h"), "w").write("#if defined(STM32F103x6)\n#elif defined(STM32F103xB)\n#elif defined(STM32F103xE)\n#elif defined(STM32F105xC)\n#endif\n")
            self.assertEqual(frl_port._device_define(d, "STM32F103C8Tx", "F1"), "STM32F103xB")     # ST groups the x8 parts under xB
            self.assertEqual(frl_port._device_define(d, "STM32F103RETx", "F1"), "STM32F103xE")
            self.assertIsNone(frl_port._device_define(d, "STM32G431CBUx", "G4"))                 # no family header of that family in the project
            inc = os.path.join(d, "g4"); os.makedirs(inc)
            open(os.path.join(inc, "stm32g4xx.h"), "w").write("#if defined(STM32G431xx)\n#elif defined(STM32G474xx)\n#endif\n")
            self.assertEqual(frl_port._device_define(d, "STM32G431CBUx", "G4"), "STM32G431xx")

    def test_keil_project_file(self):
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "MDK-ARM")); os.makedirs(os.path.join(d, "Core", "Inc")); os.makedirs(os.path.join(d, "Drivers", "X"))
            open(os.path.join(d, "MDK-ARM", "a.uvprojx"), "w").write("<Project><Targets><Target><Cads><VariousControls><Define></Define><IncludePath></IncludePath></VariousControls></Cads>"
                "<Cads><VariousControls><Define>USE_HAL_DRIVER,STM32G474xx</Define><IncludePath>../Core/Inc;..\\Drivers\\X;../nowhere</IncludePath></VariousControls></Cads>"
                "<Files><File><FilePath>../Core/Src/main.c</FilePath></File><File><FilePath>..\\Core\\Src\\fan.c</FilePath></File><File><FilePath>startup.s</FilePath></File></Files></Target></Targets></Project>")
            srcs, defs, incs = frl_port._keil_project(d)
            self.assertEqual(srcs, {"main.c", "fan.c"}); self.assertEqual(defs, ["USE_HAL_DRIVER", "STM32G474xx"])
            self.assertEqual([os.path.relpath(i, d) for i in incs], [os.path.join("Core", "Inc"), os.path.join("Drivers", "X")])

    def test_names_a_project_uses_as_its_own(self):
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "Inc"))
            open(os.path.join(d, "Inc", "stm32f411xe.h"), "w").write("#define USART2 ((USART_TypeDef *) USART2_BASE)\n")
            src = os.path.join(d, "main.c"); open(src, "w").write('typedef struct { int w; } LCD_TypeDef;\nLCD_TypeDef LCD; /* CAN in a comment */ const char *s = "RNG";\n')
            pj = {"proj": d, "device_define": "STM32F411xE", "srcs": [src], "incs": [os.path.join(d, "Inc")]}
            self.assertEqual(frl_port.own_names(pj, d), ["LCD"])
            self.assertIn("#undef LCD", open(os.path.join(d, "fr_project_names.h")).read())
            pj["device_define"] = "STM32F999xx"                                                    # the chip header is not in the project: nothing is switched off
            self.assertEqual(frl_port.own_names(pj, d), [])

    def test_one_heap(self):
        names = lambda l: [os.path.basename(x) for x in l]
        pick = lambda *h: names(frl_port._one_heap(["a/tasks.c", *["m/" + x for x in h]]))
        self.assertEqual(pick("heap_3.c"), ["tasks.c", "heap_3.c"])                       # the only heap the project has stays
        self.assertEqual(pick("heap_1.c", "heap_2.c", "heap_4.c", "heap_5.c"), ["tasks.c", "heap_4.c"])
        self.assertEqual(pick("heap_1.c", "heap_2.c"), ["tasks.c", "heap_2.c"])
        self.assertEqual(pick(), ["tasks.c"])


CPP_FILES = {"Core/Src/app.cpp": "extern \"C\" void cpp_main(void) {}\n", "Core/Src/util.cc": "", "Core/Src/other.cxx": "", "Core/Inc/app.hpp": "", "Core/Inc/deep/ring.hpp": "",
             "Drivers/STM32F4xx_HAL_Driver/Src/vendored.cpp": ""}


def add_cpp(d):
    for rel, text in CPP_FILES.items():
        p = os.path.join(d, rel); os.makedirs(os.path.dirname(p), exist_ok=True)
        with open(p, "w") as fh: fh.write(text)


class CPlusPlus(unittest.TestCase):
    def names(self, pj, key): return sorted(os.path.relpath(s, pj["proj"]) for s in pj[key])

    def test_layout_finds_cpp_cc_cxx_and_hpp_folders(self):
        with tempfile.TemporaryDirectory() as d:
            project(d); add_cpp(d)
            pj = frl_port.intake(d)
            self.assertEqual(self.names(pj, "cpp"), ["Core/Src/app.cpp", "Core/Src/other.cxx", "Core/Src/util.cc"])
            self.assertTrue(set(self.names(pj, "cpp")) <= set(self.names(pj, "srcs")))          # one list: the check pass and the build take each file by its extension
            self.assertNotIn("Drivers/STM32F4xx_HAL_Driver/Src/vendored.cpp", self.names(pj, "srcs"))
            self.assertTrue(any(i.endswith("Core/Inc/deep") for i in pj["incs"]))                # a folder with only .hpp files is an include folder
            self.assertEqual(pj["cxxflags"], frl_port.CXX_DEFAULT)
            self.assertTrue(any(f.endswith("ring.hpp") for f in frl_port.project_files(pj)))     # the register scan reads the C++ headers too

    def test_a_c_project_has_no_cxx_flags(self):
        with tempfile.TemporaryDirectory() as d:
            project(d)
            pj = frl_port.intake(d)
            self.assertEqual(pj["cpp"], []); self.assertEqual(pj["cxxflags"], [])

    def test_makefile_cpp_sources(self):
        with tempfile.TemporaryDirectory() as d:
            project(d, makefile="C_SOURCES = \\\nCore/Src/main.c\n\nCPP_SOURCES = \\\nCore/Src/app.cpp\n\nC_DEFS = -DUSE_HAL_DRIVER -DSTM32F411xE\nCXXFLAGS = -std=gnu++20\n")
            add_cpp(d)
            pj = frl_port.intake(d)
            self.assertEqual(self.names(pj, "srcs"), ["Core/Src/app.cpp", "Core/Src/main.c"])
            self.assertEqual(self.names(pj, "cpp"), ["Core/Src/app.cpp"])
            self.assertEqual(sorted(os.path.relpath(s, pj["proj"]) for s in pj["dropped"]), ["Core/Src/other.cxx", "Core/Src/unused.c", "Core/Src/util.cc", "Drivers/BSP/sensor/bme280.c", "Middlewares/Third_Party/FatFs/src/ff.c"])
            self.assertEqual(pj["cxxflags"][0], "-std=gnu++20")

    def test_cproject_takes_every_cpp_file(self):
        with tempfile.TemporaryDirectory() as d:
            project(d, cproject='<option superClass="x.cpp.compiler.option.definedsymbols"><listOptionValue value="MY_CXX"/></option>')
            add_cpp(d)
            pj = frl_port.intake(d)
            self.assertEqual(len(pj["cpp"]), 3); self.assertIn("MY_CXX", pj["defs"])

    def test_keil_project_lists_cpp(self):
        with tempfile.TemporaryDirectory() as d:
            project(d); add_cpp(d)
            os.makedirs(os.path.join(d, "MDK-ARM"))
            open(os.path.join(d, "MDK-ARM", "a.uvprojx"), "w").write("<Project><Targets><Target><Cads><VariousControls><Define>USE_HAL_DRIVER,STM32F411xE</Define><IncludePath>../Core/Inc</IncludePath></VariousControls></Cads>"
                "<Files><File><FilePath>../Core/Src/main.c</FilePath></File><File><FilePath>..\\Core\\Src\\app.cpp</FilePath></File><File><FilePath>../Core/Src/util.cc</FilePath></File></Files></Target></Targets></Project>")
            srcs, defs, _ = frl_port._keil_project(d)
            self.assertEqual(srcs, {"main.c", "app.cpp", "util.cc"})
            pj = frl_port.intake(d)
            self.assertEqual(sorted(os.path.basename(s) for s in pj["srcs"]), ["app.cpp", "main.c", "util.cc"])
            self.assertEqual(sorted(os.path.basename(s) for s in pj["cpp"]), ["app.cpp", "util.cc"])

    def test_flags_read_the_project_files(self):
        def flags(**files):
            with tempfile.TemporaryDirectory() as d:
                for n, text in files.items():
                    p = os.path.join(d, n.replace("__", "/")); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, "w").write(text)
                return frl_port.cxx_flags(d)
        self.assertEqual(flags(), frl_port.CXX_DEFAULT)
        self.assertEqual(flags(**{"CMakeLists.txt": "set(CMAKE_CXX_STANDARD 17)\n"})[0], "-std=gnu++17")
        self.assertEqual(flags(Makefile="CXXFLAGS = -std=c++11 -O2\n")[0], "-std=c++11")
        self.assertEqual(flags(**{"cmake__tc.cmake": "set(CMAKE_CXX_FLAGS \"-fexceptions -frtti\")\n"}), ["-std=gnu++14", "-fno-threadsafe-statics"])
        self.assertEqual(flags(**{"CMakeLists.txt": "add_compile_options(-fno-exceptions)\n"}), frl_port.CXX_DEFAULT)      # saying the default again changes nothing

    def test_linkage_names_a_c_name_defined_with_c_plus_plus_linkage(self):
        nm = "00000000 T _Z34HAL_UART_AbortTransmitCpltCallbackP20__UART_HandleTypeDef\n00000000 T _Z15TIM7_IRQHandlerv\n00000000 T _Z3fooi\n00000000 T HAL_ok\n00000000 t _ZN12_GLOBAL__N_14Ring3putEh\n"
        real = frl_port.subprocess.run
        class R: stdout = nm
        frl_port.subprocess.run = lambda *a, **k: R()
        try: got = frl_port.cxx_linkage("/cc", "x.o")
        finally: frl_port.subprocess.run = real
        self.assertEqual(got, ["HAL_UART_AbortTransmitCpltCallback", "TIM7_IRQHandler"])

    def test_c_plus_plus_has_no_implicit_declarations(self):
        self.assertIn("C++ stops", frl_port.hint("use of undeclared identifier 'strnlen'"))
        self.assertEqual(frl_port.hint("use of undeclared identifier 'TIM_CCx_ENABLE'"), "name the layer does not define")


def write(d, rel, text=""):
    p = os.path.join(d, rel); os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "w") as fh: fh.write(text)
    return p


def err(f, line, msg, **kw): return {"file": f, "line": line, "msg": msg, "abs": "/p/" + f, **kw}


class IntakeFaults(unittest.TestCase):
    """The intake and counting fixes of 2026-12-11, on synthetic projects."""
    def test_makefile_list_is_matched_by_path_not_by_name(self):
        with tempfile.TemporaryDirectory() as d:
            project(d, makefile="C_SOURCES = \\\nCore/Src/main.c \\\nlib/arch/stm32/wrap.c\n\nC_DEFS = -DSTM32F411xE\n")
            for a in ("stm32", "at32", "pc"): write(d, f"lib/arch/{a}/wrap.c", "int w;\n")
            pj = frl_port.intake(d)
            self.assertEqual(sorted(os.path.relpath(x, pj["proj"]) for x in pj["srcs"]), ["Core/Src/main.c", "lib/arch/stm32/wrap.c"])
            self.assertEqual(pj["source_list"], "Makefile C_SOURCES")
            self.assertIn("lib/arch/at32/wrap.c", [os.path.relpath(x, pj["proj"]) for x in pj["dropped"]])

    def test_makefile_variables_and_wildcards_are_expanded(self):
        with tempfile.TemporaryDirectory() as d:
            project(d, makefile="SRC = Core/Src\nC_SOURCES = $(SRC)/main.c \\\n$(wildcard lib/*.c)\nC_DEFS = -DSTM32F411xE\n")
            write(d, "lib/a.c"); write(d, "lib/b.c"); write(d, "other/a.c")
            pj = frl_port.intake(d)
            self.assertEqual(sorted(os.path.relpath(x, pj["proj"]) for x in pj["srcs"]), ["Core/Src/main.c", "lib/a.c", "lib/b.c"])

    def test_keil_list_is_matched_by_path(self):
        with tempfile.TemporaryDirectory() as d:
            project(d); write(d, "lib/Core/Src/main.c", "int m;\n")
            write(d, "MDK-ARM/a.uvprojx", "<Project><Targets><Target><Cads><VariousControls><Define>USE_HAL_DRIVER,STM32F411xE</Define><IncludePath>../Core/Inc</IncludePath></VariousControls></Cads>"
                  "<Files><File><FilePath>..\\Core\\Src\\main.c</FilePath></File></Files></Target></Targets></Project>")
            pj = frl_port.intake(d)
            self.assertEqual([os.path.relpath(x, pj["proj"]) for x in pj["srcs"]], ["Core/Src/main.c"])
            self.assertEqual(pj["source_list"], "Keil project")

    def test_a_walk_is_said_in_one_line(self):
        with tempfile.TemporaryDirectory() as d:
            project(d)
            pj = frl_port.intake(d)
            self.assertEqual(pj["source_list"], "folder walk")
            line = frl_port.source_line(pj)
            self.assertIn("no explicit list", line); self.assertNotIn("\n", line)

    def test_a_list_that_names_nothing_found_falls_back_and_says_so(self):
        with tempfile.TemporaryDirectory() as d:
            project(d, makefile="C_SOURCES = nowhere/x.c\nC_DEFS = -DSTM32F411xE\n")
            pj = frl_port.intake(d)
            self.assertTrue(pj["source_list"].startswith("folder walk")); self.assertIn("names no file", frl_port.source_line(pj))

    def test_hidden_and_output_folders_are_never_read(self):
        with tempfile.TemporaryDirectory() as d:
            project(d)
            for rel in (".metadata/.plugins/org.eclipse.cdt.make.core/specs.c", ".metadata/specs.cpp", ".hidden/h.c", "cmake-build-debug/g.c", "Release/r.c", "build/b.c", ".vscode/v.c"): write(d, rel, "int z;\n")
            pj = frl_port.intake(d)
            names = [os.path.relpath(x, pj["proj"]) for x in pj["srcs"]]
            self.assertFalse([n for n in names if n.startswith((".", "cmake-build", "Release", "build"))], names)
            self.assertEqual(pj["cpp"], [])

    def test_check_uses_the_builds_warning_flags(self):
        import inspect
        src = inspect.getsource(frl_port.check)
        self.assertIn("CHECK_WARN", src); self.assertNotIn("-Wno-everything", src)
        build_sh = open(os.path.join(PORT, "..", "build.sh")).read()
        for f in frl_port.CHECK_WARN: self.assertIn(f, build_sh, f + " is not a flag of build.sh")

    def test_build_errors_are_parsed_and_the_tail_is_not_quoted(self):
        pj = {"proj": "/p"}
        log = ("/p/Core/Src/n.c:79:20: error: incompatible pointer to integer conversion passing 'void *' to parameter of type 'int' [-Wint-conversion]\n"
               "   79 |   memset(b, NULL, n);\n/p/Core/Src/n.c:471:10: warning: unused variable 'x' [-Wunused-variable]\n"
               "/p/Core/Src/n.c:79:20: error: incompatible pointer to integer conversion passing 'void *' to parameter of type 'int' [-Wint-conversion]\n"
               "/p/Core/Src/n.c:113:20: error: incompatible pointer to integer conversion passing 'void *' to parameter of type 'int' [-Wint-conversion]\n7 warnings and 2 errors generated.\n")
        es = frl_port.build_errors(pj, log)
        self.assertEqual([(e["file"], e["line"]) for e in es], [("Core/Src/n.c", 79), ("Core/Src/n.c", 113)])
        self.assertTrue(all(e["step"] == "build" for e in es))

    def test_lines_are_distinct_source_lines_not_messages(self):
        chk = [{"file": "/p/a.c", "errors": [err("a.c", 5, "x"), err("a.c", 5, "y"), err("a.c", 5, "x"), err("h.h", 9, "z")]},
               {"file": "/p/b.c", "errors": [err("h.h", 9, "z", repeat=True), err("b.c", 2, "w")]}]
        self.assertEqual(frl_port.n_errors(chk), 3)          # a.c:5, h.h:9, b.c:2
        self.assertEqual(frl_port.n_messages(chk), 5)        # the repeat of h.h:9 is not a message of its own
        self.assertEqual(frl_port.n_errors(chk, [err("c.c", 1, "q")]), 4)

    def test_the_verdict_says_lines_and_messages(self):
        import verdict
        chk = [{"file": "/p/a.c", "errors": [err("a.c", 5, "x"), err("a.c", 5, "y")]}]
        v = verdict.verdict({"chk": chk, "calls": [], "touches": None, "pins": None, "clock": None, "sizes": {}, "stop": None})
        self.assertEqual((v["json"]["lines_to_change"], v["json"]["messages"]), (1, 2))
        self.assertIn("Lines a person must change: 1 (2 compiler messages)", "\n".join(v["lines"]))
        v = verdict.verdict({"chk": [{"file": "/p/a.c", "errors": []}], "build_errors": [err("a.c", 7, "q", step="build")], "calls": [], "touches": None, "pins": None, "clock": None, "sizes": {}, "stop": None})
        self.assertEqual(v["json"]["lines_to_change"], 1); self.assertEqual(v["json"]["lines_from_build"], 1)

    def test_empty_submodule_folders_are_named(self):
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, ".git")); os.makedirs(os.path.join(d, "lib", "empty")); os.makedirs(os.path.join(d, "lib", "full"))
            write(d, "lib/full/x.c")
            write(d, ".gitmodules", '[submodule "lib/empty"]\n\tpath = lib/empty\n\turl = ../x.git\n[submodule "lib/full"]\n\tpath = lib/full\n\turl = ../y.git\n')
            os.makedirs(os.path.join(d, "fw"))
            self.assertEqual(frl_port.empty_submodules(os.path.join(d, "fw"), os.path.join(d, "fw")), ["lib/empty"])
            self.assertEqual(frl_port.empty_submodules(d, d), ["lib/empty"])
            pj = {"empty_submodules": ["lib/empty"]}
            self.assertIn("lib/empty", "\n".join(frl_port.read_first(pj)))

    def test_middleware_is_read_from_the_ioc_and_missing_sources_are_said(self):
        with tempfile.TemporaryDirectory() as d:
            ioc = IOC + "Mcu.IP0=ADC1\nMcu.IP1=FREERTOS\nMcu.IP2=USB_DEVICE\nMcu.IP3=FATFS\nMcu.IPNb=4\n"
            write(d, "ff/ff.h")
            props = dict(l.split("=", 1) for l in ioc.splitlines())
            named, missing = frl_port.ioc_middleware(props, d)
            self.assertEqual(named, ["FATFS", "FREERTOS", "USB_DEVICE"]); self.assertEqual(missing, ["FREERTOS", "USB_DEVICE"])
            top = "\n".join(frl_port.read_first({"mw_missing": missing}))
            self.assertIn("FreeRTOS is enabled in the CubeMX file but its sources are not in this repository; CubeMX regenerates them", top)

    def test_intake_reports_ioc_middleware_that_the_repository_lacks(self):
        with tempfile.TemporaryDirectory() as d:
            project(d); open(os.path.join(d, "app.ioc"), "a").write("Mcu.IP0=USB_DEVICE\nMcu.IP1=FREERTOS\n")
            pj = frl_port.intake(d)
            self.assertEqual(pj["mw_missing"], ["USB_DEVICE"])           # FreeRTOS sources are in the folder
            self.assertEqual(frl_port.middleware_of(pj), ["FATFS", "FREERTOS", "USB_DEVICE"])

    def test_header_errors_of_missing_middleware_are_held_not_counted(self):
        pj = {"mw_missing": ["FREERTOS", "USB_DEVICE"]}
        self.assertEqual(frl_port.held_by(pj, err("m.c", 21, "'FreeRTOS.h' file not found")), "FREERTOS")
        self.assertEqual(frl_port.held_by(pj, err("m.c", 22, "'cmsis_os2.h' file not found")), "FREERTOS")
        self.assertEqual(frl_port.held_by(pj, err("u.h", 31, "'usbd_def.h' file not found")), "USB_DEVICE")
        self.assertIsNone(frl_port.held_by(pj, err("m.c", 23, "'mylib.h' file not found")))
        with tempfile.TemporaryDirectory() as d:        # the CubeMX file does not list the middleware: its own headers are held when the folder carries none of its files, and are not when it does
            self.assertEqual(frl_port.held_by({"mw_missing": [], "proj": d}, err("m.c", 21, "'FreeRTOS.h' file not found")), "FREERTOS")
            self.assertEqual(frl_port.held_by({"mw_missing": [], "proj": d}, err("p.c", 24, "'usbpd_core.h' file not found")), "USBPD")
            self.assertIsNone(frl_port.held_by({"mw_missing": [], "proj": d}, err("m.c", 23, "'task.h' file not found")))         # a common name: not taken for FreeRTOS
            self.assertIsNone(frl_port.held_by({"mw_missing": [], "proj": d}, err("m.c", 23, "'mylib.h' file not found")))
            open(os.path.join(d, "FreeRTOS.h"), "w").write("")
            self.assertIsNone(frl_port.held_by({"mw_missing": [], "proj": d}, err("m.c", 21, "'FreeRTOS.h' file not found")))
        chk = [{"file": "/p/m.c", "errors": [err("m.c", 21, "'FreeRTOS.h' file not found", held="FREERTOS"), err("m.c", 30, "no member named 'BSRR'")]}]
        self.assertEqual(frl_port.n_errors(chk), 1); self.assertEqual(len(frl_port.held_lines(chk)), 1)

    def test_no_empty_patch_is_written(self):
        class A: patch_context = 0; try_suggested = False
        with tempfile.TemporaryDirectory() as d:
            out = os.path.join(d, "out"); os.makedirs(out); proj = os.path.join(d, "proj"); os.makedirs(proj)
            pj = {"proj": proj, "root": proj, "srcs": [], "incs": []}
            p = os.path.join(out, "suggested.patch"); open(p, "w").write("")
            res = frl_port.suggest_step(A, pj, [{"file": proj + "/a.c", "errors": []}], out, None, None, "mspm0g3507", None)
            self.assertFalse(os.path.exists(p)); self.assertFalse(res["patch_written"])
            self.assertIn("No suggestion", "\n".join(frl_port.suggest_section(dict(res, person=[]))))


class RoundThree(unittest.TestCase):
    """The 2026-12-11 round-three changes: the cause of a message, lines of the project's own bug counted apart, the ST-side check, macro notes, the feature flags."""
    NULL = "incompatible pointer to integer conversion passing 'void *' to parameter of type 'int' [-Wint-conversion]"

    def test_cause_of_a_message(self):
        import verdict
        c = verdict.cause
        self.assertEqual(c(self.NULL), "null")
        self.assertEqual(c("no member named 'BSRR' in 'GPIO_Regs'"), "register")
        self.assertEqual(c("no member named 'CR' in 'FR_Opaque_TypeDef'"), "register")
        self.assertEqual(c("use of undeclared identifier 'TIM_SR_UIF'"), "register")
        self.assertEqual(c("'DR' is unavailable: no equivalent register on this chip: USART->DR"), "register")
        self.assertEqual(c("'arm_math.h' file not found"), "header")
        self.assertEqual(c("conflicting types for 'BSP_LED_Init'"), "collision")
        self.assertEqual(c("use of undeclared identifier 'malloc'"), "libc")
        self.assertEqual(c("implicit declaration of function 'memcpy'"), "libc")
        self.assertEqual(c("implicit declaration of function 'HAL_PWREx_EnableUltraLowPower'"), "name")
        self.assertEqual(c("use of undeclared identifier 'UID_BASE'"), "name")
        self.assertEqual(c("array initializer must be an initializer list or string literal"), "other")
        # look-alikes: a lower-case name that is not a C library name, and a macro that is not a register field
        self.assertEqual(c("use of undeclared identifier 'my_alloc'"), "name")
        self.assertEqual(c("use of undeclared identifier 'ADC_SAMPLETIME_1CYCLE_5'"), "name")
        self.assertEqual(c("incompatible pointer to integer conversion passing 'char *' to parameter of type 'int'"), "other")

    def test_own_bug_lines_are_counted_apart_and_not_hidden(self):
        import verdict
        chk = [{"file": "/p/a.c", "obj": None, "errors": [err("a.c", 5, self.NULL, own_bug=True, st_side="rejects"), err("a.c", 9, "no member named 'BSRR' in 'GPIO_Regs'"),
                                                           err("a.c", 12, "use of undeclared identifier 'HAL_X'")]}]
        self.assertEqual(frl_port.n_errors(chk), 2); self.assertEqual(len(frl_port.own_bug_lines(chk)), 1); self.assertEqual(frl_port.n_messages(chk), 2)
        v = verdict.verdict({"board": "mspm0g3507", "chk": chk, "calls": []})["json"]
        self.assertEqual((v["lines_to_change"], v["own_bug_lines"]), (2, 1)); self.assertEqual(v["lines_by_cause"], {"register": 1, "name": 1})
        left = " ".join(v["left"])
        self.assertIn("1 are direct register accesses", left); self.assertIn("1 use a call, type or constant the layer does not define", left); self.assertIn("1 line is the project's own bug", left)
        self.assertNotIn("each needs a HAL or LL call in its place;", left)                      # the old wording said every line was a register line
        self.assertIn("the project's own bug", verdict.lines_note(v))

    def test_a_null_line_the_st_side_accepts_stays_a_line_to_change(self):
        import verdict
        chk = [{"file": "/p/a.c", "obj": None, "errors": [err("a.c", 5, self.NULL, st_side="accepts")]}]
        self.assertEqual(frl_port.n_errors(chk), 1); self.assertEqual(len(frl_port.own_bug_lines(chk)), 0)
        self.assertIn("pass NULL where an integer goes", " ".join(verdict.verdict({"board": "b", "chk": chk, "calls": []})["json"]["left"]))

    def test_what_is_left_names_each_cause_once(self):
        import verdict
        chk = [{"file": "/p/a.c", "obj": None, "errors": [err("a.c", 1, "use of undeclared identifier 'free'"), err("a.c", 2, "'x.h' file not found"), err("a.c", 3, "conflicting types for 'putc'")]}]
        left = verdict.verdict({"board": "b", "chk": chk, "calls": []})["json"]["left"][0]
        for want in ("use a C library name without its header", "include a header that neither the project nor the layer provides", "declare a name that conflicts"): self.assertIn(want, left)
        self.assertNotIn("direct register", left)

    def test_feature_flags_mirror_build_sh(self):
        f = frl_port.feature_flags
        self.assertEqual(f(["HAL_UART_Init"]), [])
        self.assertEqual(f(["HAL_TIM_Encoder_Start"]), ["-DFR_WANT_ENC=1"]); self.assertEqual(f(["__HAL_TIM_IS_TIM_COUNTING_DOWN"]), ["-DFR_WANT_ENC=1"])
        self.assertEqual(f(["HAL_ADCEx_InjectedStart"]), ["-DFR_WANT_INJ=1", "-DFR_WANT_ADC_IRQ=1"])
        self.assertEqual(f(["HAL_TIMEx_MasterConfigSynchronization"]), ["-DFR_WANT_ADC_TRIG=1"])
        self.assertEqual(f(["HAL_TIM_Encoder_Init", "HAL_ADCEx_InjectedStart_IT"]), ["-DFR_WANT_ENC=1", "-DFR_WANT_INJ=1", "-DFR_WANT_ADC_IRQ=1"])
        self.assertEqual(f(["HAL_TIM_Base_Start", "HAL_ADC_Start"]), [])                 # look-alikes: other timer and ADC calls ask for nothing
        self.assertEqual(f(["HAL_SYSCFG_EnableVREFBUF"]), ["-DFR_WANT_VREFBUF=1"]); self.assertEqual(f(["HAL_SYSCFG_VREFBUF_VoltageScalingConfig"]), ["-DFR_WANT_VREFBUF=1"])
        for n in ("HAL_TIMEx_ConfigBreakDeadTime", "HAL_TIMEx_PWMN_Start", "HAL_TIMEx_OCN_Start", "__HAL_TIM_MOE_ENABLE"): self.assertEqual(f([n]), ["-DFR_WANT_BRK=1"])
        self.assertEqual(f(["HAL_SYSCFG_StrobeDBattpinsConfig", "HAL_TIMEx_PWMN_Stop"]), [])   # look-alikes
        layer = os.path.join(os.path.dirname(frl_port.__file__), "..")
        scan = open(os.path.join(layer, "feature_scan.sh")).read(); build_sh = open(os.path.join(layer, "build.sh")).read()
        self.assertIn("feature_scan.sh", build_sh); self.assertIn("FR_WANT_ADC_TRIG", build_sh)
        self.assertIn("feature_scan.sh", open(os.path.join(layer, "..", "st_middleware", "freertos", "build_rtos.sh")).read())   # the FreeRTOS build runs the same scan
        every = ["HAL_TIM_Encoder_Init", "HAL_ADCEx_InjectedStart", "HAL_SYSCFG_EnableVREFBUF", "HAL_TIMEx_PWMN_Start"]
        self.assertEqual(set(re.findall(r"-DFR_WANT_\w+=1", scan)), set(f(every)))   # the shell list and this one name the same flags, both ways

    def test_layer_alone_passes_the_flags_to_build_sh(self):
        import unittest.mock as mock
        seen = []
        with tempfile.TemporaryDirectory() as d, mock.patch.object(frl_port.subprocess, "run", lambda cmd, **kw: seen.append(cmd)):
            frl_port.layer_alone("mspm0g3507", "s.syscfg", d, "/pins", frl_port.feature_flags(["HAL_TIM_Encoder_Init"]))
            frl_port.layer_alone("mspm0g3507", "s.syscfg", d, "/pins")
        self.assertIn("-DFR_WANT_ENC=1", seen[0]); self.assertNotIn("-DFR_WANT_ENC=1", seen[1])

    def test_macro_notes_and_columns_are_read(self):
        m = frl_port.ERR.match("/p/a.c:10:5: error: no member named 'BSRR' in 'GPIO_Regs'")
        self.assertEqual((m.group("line"), m.group("col")), ("10", "5"))
        n = frl_port.NOTE_MACRO.match("/p/a.c:5:20: note: expanded from macro 'Set_RS'")
        self.assertEqual((n.group("file"), n.group("line"), n.group("name")), ("/p/a.c", "5", "Set_RS"))
        self.assertIsNone(frl_port.NOTE_MACRO.match("/p/a.c:5:20: note: previous declaration is here"))

    def test_the_st_side_check_marks_what_gcc_rejects(self):
        """A stand-in arm-none-eabi-gcc: it reports an error on line 5 of the file it is given, or none, or a fatal 'file not found'."""
        with tempfile.TemporaryDirectory() as d:
            proj = os.path.join(d, "proj"); os.makedirs(proj); bindir = os.path.join(d, "bin"); os.makedirs(bindir)
            src = os.path.join(proj, "a.c"); open(src, "w").write("x\n" * 9)
            script = '#!/bin/sh\ncase "$1" in -dumpversion) echo 14.3.1; exit 0;; esac\nf=$(for a in "$@"; do last=$a; done; echo $last)\ncase "$MODE" in rej) echo "$f:5:3: error: passing argument 2 of memset makes integer from pointer" >&2; exit 1;; fatal) echo "$f:1:10: fatal error: stm32f4xx_hal.h: No such file" >&2; exit 1;; *) exit 0;; esac\n'
            for n in ("arm-none-eabi-gcc", "arm-none-eabi-g++"):
                open(os.path.join(bindir, n), "w").write(script); os.chmod(os.path.join(bindir, n), 0o755)
            pj = {"proj": proj, "family": "F4", "defs": ["STM32F411xE"], "cxxflags": []}
            def run(mode):
                e = {"file": "a.c", "line": 5, "msg": self.NULL, "abs": src}; other = {"file": "a.c", "line": 7, "msg": self.NULL, "abs": src}
                chk = [{"file": src, "errors": [e, other]}]
                old = dict(os.environ)
                os.environ["PATH"] = bindir + os.pathsep + old["PATH"]; os.environ["MODE"] = mode
                try: frl_port.st_side(dict(pj), chk)
                finally: os.environ.clear(); os.environ.update(old)
                return e, other
            e, o = run("rej");   self.assertEqual((e.get("st_side"), e.get("own_bug"), o.get("st_side"), o.get("own_bug")), ("rejects", True, "accepts", None))
            e, o = run("ok");    self.assertEqual((e.get("st_side"), e.get("own_bug")), ("accepts", None))
            e, o = run("fatal"); self.assertEqual((e.get("st_side"), e.get("own_bug")), ("unknown", None))                   # the compile stopped before the line: no claim either way

    def test_the_st_side_check_only_asks_about_what_the_project_could_cause(self):
        chk = [{"file": "/p/a.c", "errors": [err("a.c", 3, "no member named 'BSRR' in 'GPIO_Regs'"), err("a.c", 4, "'x.h' file not found")]}]
        frl_port.st_side({"proj": "/p", "family": "F4", "defs": []}, chk)
        self.assertTrue(all("st_side" not in e for e in chk[0]["errors"]))

    def test_without_an_st_compiler_nothing_is_claimed(self):
        import unittest.mock as mock
        e = err("a.c", 3, self.NULL); chk = [{"file": "/p/a.c", "errors": [e]}]
        with mock.patch.object(frl_port.shutil, "which", lambda n: None): frl_port.st_side({"proj": "/p", "family": "F4", "defs": []}, chk)
        self.assertEqual(e["st_side"], "unknown"); self.assertNotIn("own_bug", e)


class PatchedStage(unittest.TestCase):
    """--try-suggested goes on to the build when every file compiles with the patch (check, build or image); the compiler and the build script are replaced here."""
    CODE = "int x;\nvoid f(void) { x = huart2.Instance->DR; }\n"
    ERRMSG = "'DR' is unavailable: no equivalent register on this chip: USART->DR: one address for both directions in ST"

    def setUp(self):
        self.d = tempfile.mkdtemp(); self.proj = os.path.join(self.d, "proj"); self.out = os.path.join(self.d, "out")
        os.makedirs(os.path.join(self.proj, "Core")); os.makedirs(self.out)
        self.src = os.path.join(self.proj, "Core", "a.c"); open(self.src, "w").write(self.CODE)
        self.pj = {"proj": self.proj, "root": self.proj, "srcs": [self.src], "incs": [os.path.join(self.proj, "Core")], "cpp": [], "mcu": "x", "device_define": "x", "dropped": [], "middleware": []}
        self.chk = [{"file": self.src, "errors": [{"file": "Core/a.c", "line": 2, "msg": self.ERRMSG, "abs": self.src}]}]
        self.calls = {}
        self.saved = {n: getattr(frl_port, n) for n in ("check", "build", "size_of")}
        frl_port.size_of = lambda tool, image: {"flash": 1234, "ram": 56}

    def tearDown(self):
        for n, f in self.saved.items(): setattr(frl_port, n, f)
        import shutil; shutil.rmtree(self.d, ignore_errors=True)

    def fake_check(self, ok=True):
        def check(pj, sdk, cc, board, out, extra, subst=None, tag=""):
            self.calls["check_subst"] = subst
            return [{"file": self.src, "errors": [] if ok else [{"file": "Core/a.c", "line": 2, "msg": "still wrong", "abs": self.src}]}]
        frl_port.check = check

    def step(self, syscfg="x.syscfg"):
        class A: patch_context = 0; try_suggested = True
        return frl_port.suggest_step(A, self.pj, self.chk, self.out, "sdk", "cc", "mspm0g3507", "pins", syscfg)

    def test_stage_names(self):
        self.assertEqual(frl_port.stage_of(None), "image")
        self.assertEqual([frl_port.stage_of(frl_port.Stop(s, "m")) for s in ("intake", "pins", "check", "build")], ["intake", "pins", "check", "build"])
        self.assertEqual(frl_port.STAGES, ("intake", "pins", "check", "build", "image"))

    def test_compiles_and_links(self):
        self.fake_check(True)
        def build(pj, board, syscfg, out, pinmap_dir, subst=None, name="build"):
            self.calls["build"] = (list(subst.items()), name)
            return os.path.join(out, name, "port", "port.out")
        frl_port.build = build
        res = self.step()
        pr = res["patched"]
        self.assertEqual((pr["stage"], pr["flash"], pr["ram"], pr["build_tried"]), ("image", 1234, 56, True))
        self.assertEqual(pr["image"], "build-patched/port/port.out")
        (orig, copy), name = self.calls["build"][0][0], self.calls["build"][1]
        self.assertEqual(orig, self.src); self.assertTrue(copy.startswith(os.path.join(self.out, "try")) and os.path.exists(copy)); self.assertEqual(name, "build-patched")
        self.assertIn("huart2.Instance->DR;", open(self.src).read())            # the project folder is not touched
        self.assertIn("RDR", open(copy).read())
        txt = "\n".join(frl_port.suggest_section(res))
        self.assertIn("### With the suggested patch applied to a copy", txt); self.assertIn("Stage reached with the patch: image", txt)
        self.assertIn("1,234 bytes of flash", txt); self.assertIn("nothing ran on a board", txt)

    def test_compiles_and_the_build_fails(self):
        self.fake_check(True)
        def build(pj, board, syscfg, out, pinmap_dir, subst=None, name="build"):
            s = frl_port.Stop("build", "the check passed, then the build stopped on 1 errors", [{"file": "Core/a.c", "line": 2, "msg": "boom", "abs": self.src, "step": "build"}])
            raise s
        frl_port.build = build
        res = self.step()
        pr = res["patched"]
        self.assertEqual(pr["stage"], "build"); self.assertEqual([(e["file"], e["line"], e["msg"]) for e in pr["errors"]], [("Core/a.c", 2, "boom")])
        txt = "\n".join(frl_port.suggest_section(res))
        self.assertIn("Stage reached with the patch: build", txt); self.assertIn("`Core/a.c:2` | boom", txt); self.assertIn("nothing ran on a board", txt)

    def test_a_link_failure_lists_the_names(self):
        self.fake_check(True)
        def build(pj, board, syscfg, out, pinmap_dir, subst=None, name="build"):
            s = frl_port.Stop("build", "the link needs 2 functions"); s.undefined = ["foo", "bar"]; raise s
        frl_port.build = build
        res = self.step()
        self.assertEqual(res["patched"]["undefined"], ["foo", "bar"])
        self.assertIn("`foo`, `bar`", "\n".join(frl_port.suggest_section(res)))

    def test_files_that_still_fail_are_not_built(self):
        self.fake_check(False)
        frl_port.build = lambda *a, **k: self.fail("no build while a file fails")
        res = self.step()
        self.assertEqual((res["patched"]["stage"], res["patched"]["build_tried"], res["patched"]["files_ok"]), ("check", False, 0))
        self.assertIn("still do not compile, so no build was tried", "\n".join(frl_port.suggest_section(res)))

    def test_no_suggestion_no_patched_block(self):
        self.chk = [{"file": self.src, "errors": [{"file": "Core/a.c", "line": 2, "msg": "something else entirely", "abs": self.src}]}]
        frl_port.check = frl_port.build = lambda *a, **k: self.fail("nothing to apply")
        res = self.step()
        self.assertIsNone(res["patched"])
        self.assertNotIn("applied to a copy", "\n".join(frl_port.suggest_section(res)))

    def test_cmsis4_core_headers_of_the_rtos_wrapper_are_answered(self):
        fr = os.path.join(self.d, "proj", "Middlewares", "Third_Party", "FreeRTOS"); w = os.path.join(fr, "Source", "CMSIS_RTOS"); os.makedirs(w); pins = os.path.join(self.d, "pins"); os.makedirs(pins)
        open(os.path.join(w, "cmsis_os.h"), "w").write('#include "core_cmFunc.h"\n')
        names = frl_port.chip_headers(dict(self.pj, rtos_wrap="v1", freertos_dir=fr), pins)
        self.assertEqual(names, ["core_cmFunc.h"]); self.assertIn("cmsis_compiler.h", open(os.path.join(pins, "core_cmFunc.h")).read())
        self.assertEqual(frl_port.chip_headers(dict(self.pj, rtos_wrap=None, freertos_dir=None), pins), [])

    def test_build_takes_the_copies_and_leaves_the_project(self):
        import subprocess
        copy = os.path.join(self.out, "try", "Core", "a.c"); hdr = os.path.join(self.out, "try", "Core", "h.h"); os.makedirs(os.path.dirname(copy))
        got = {}
        class R: returncode = 0; stdout = ""; stderr = ""
        def run(cmd, **kw): got["cmd"], got["env"] = cmd, kw["env"]; os.makedirs(os.path.join(self.out, "build-patched", "port")); open(os.path.join(self.out, "build-patched", "port", "port.out"), "w").write("x"); return R()
        real = subprocess.run; frl_port.subprocess.run = run
        try: img = frl_port.build(dict(self.pj, rtos_wrap=None, defs=[], cxxflags=[]), "mspm0g3507", "s.syscfg", self.out, "pins", subst={self.src: copy, os.path.join(self.proj, "Core", "h.h"): hdr}, name="build-patched")
        finally: frl_port.subprocess.run = real
        cmd = got["cmd"]
        ov = os.path.join(self.out, "try", "overlay.json")        # the originals are compiled; the overlay (as in the check pass) shows the copies at their paths, so a quoted include finds the patched neighbour too
        self.assertIn(self.src, cmd); self.assertNotIn(copy, cmd); self.assertIn("-ivfsoverlay" + ov, cmd)
        self.assertNotIn("-I" + os.path.dirname(hdr), cmd)
        roots = {r["name"]: {c["name"]: c["external-contents"] for c in r["contents"]} for r in json.load(open(ov))["roots"]}
        self.assertEqual(roots[os.path.dirname(self.src)][os.path.basename(self.src)], copy); self.assertEqual(roots[os.path.join(self.proj, "Core")]["h.h"], hdr)
        self.assertEqual(got["env"]["OUT"], os.path.join(self.out, "build-patched")); self.assertTrue(img.endswith("build-patched/port/port.out"))


if __name__ == "__main__":
    unittest.main()
