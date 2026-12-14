"""The middleware corpus for run_coverage.py (--suite middleware): ST's Applications/FreeRTOS, Applications/FatFs and
Applications/LwIP projects from STM32CubeG0, STM32CubeF4 and STM32CubeF7, compiled unchanged. The folder given as --corpus
is the one st_middleware/fetch.sh fills. Suites: m1 FreeRTOS, m2 FatFs, m3 LwIP (Nucleo boards, the same rule for all three),
m4 LwIP on the other boards (they pull in board support packages). Each project is one app; every Src/*.c counts except
system_stm32*, start-up and syscalls files.
"""
import glob, os, re

HERE = os.path.dirname(os.path.abspath(__file__))
LAYER = os.path.dirname(HERE)
MWDIR = os.path.join(os.path.dirname(LAYER), "st_middleware")
SKIP = re.compile(r"^(system_stm32|startup_|syscalls|sysmem)")
CUBES = {"G0": "STM32CubeG0", "F4": "STM32CubeF4", "F7": "STM32CubeF7"}
DEVICE = {  # board folder -> device define; the layer ignores it, the application's own headers use it
    "NUCLEO-G031K8": "STM32G031xx", "NUCLEO-G070RB": "STM32G070xx", "NUCLEO-G071RB": "STM32G071xx", "NUCLEO-G0B1RE": "STM32G0B1xx",
    "STM32F413ZH-Nucleo": "STM32F413xx", "STM32F412ZG-Nucleo": "STM32F412Zx", "STM32F429ZI-Nucleo": "STM32F429xx", "STM32F446ZE-Nucleo": "STM32F446xx",
    "STM32F722ZE-Nucleo": "STM32F722xx", "STM32F746ZG-Nucleo": "STM32F746xx", "STM32F767ZI-Nucleo": "STM32F767xx",
}

EXTRA_LAYER_SRCS = [os.path.join(MWDIR, "fatfs", "sd_io_hal_spi.c")]   # compiled for the link check beside the layer's own sources: what a project links when it uses the middleware glue

def device_define(board, fam):
    if board in DEVICE: return DEVICE[board]
    m = re.match(r"STM32(F\d{3})", board) or re.match(r"STM32(G\d{3})", board)
    return ("STM32%sxx" % m.group(1)) if m else {"G0": "STM32G071xx", "F4": "STM32F429xx", "F7": "STM32F746xx"}[fam]

def mw_incs(corpus, cube, fam, kernel, v2=False):
    """include folders of the middleware an ST project brings: ST's wrapper headers, the kernel (TI's) and the other packages"""
    inc = [os.path.join(MWDIR, "freertos", "include")] if not v2 else [os.path.join(MWDIR, "freertos", "include", "port_only")]   # the layer's wrappers over ST's cmsis_os.h and the port's portmacro.h (kernel 11 names)
    fr = os.path.join(corpus, "mw", cube + "-FreeRTOS", "Source")
    inc += [os.path.join(fr, "CMSIS_RTOS_V2" if v2 else "CMSIS_RTOS")] + [kernel + "/include", kernel + "/portable/TI_ARM_CLANG/ARM_CM0"]
    inc += [os.path.join(corpus, "mw", cube + "-FatFs", "src"), os.path.join(corpus, "mw", cube + "-FatFs", "src", "drivers")]
    lw = os.path.join(corpus, "mw", cube + "-LwIP")
    inc += [lw + "/src/include", lw + "/system", lw + "/src/include/lwip", lw + "/src/include/netif"]
    inc += [os.path.join(corpus, "mw", cube + "-USBD", "Core", "Inc")] + glob.glob(os.path.join(corpus, "mw", cube + "-USBD", "Class", "*", "Inc"))
    bsp = os.path.join(corpus, cube, "Drivers", "BSP")
    inc += sorted(glob.glob(os.path.join(bsp, "Components", "*"))) + sorted(glob.glob(os.path.join(bsp, "*Nucleo*")))   # ethernetif.c includes ../Components/lan8742/lan8742.h from a BSP board folder
    return [i for i in inc if os.path.isdir(i)]

def discover(corpus, kernel):
    """returns [(suite, project, family, [files], [include dirs], extra defines)] like run_coverage.discover"""
    projs = []
    for fam, cube in CUBES.items():
        for main in sorted(glob.glob(os.path.join(corpus, cube, "Projects", "*", "Applications", "*", "*", "Src", "main.c"))):
            proj = os.path.dirname(os.path.dirname(main)); parts = proj.split(os.sep)
            board, kind = parts[-4], parts[-2]
            if kind not in ("FreeRTOS", "FatFs", "LwIP"): continue
            nucleo = "nucleo" in board.lower()
            suite = {"FreeRTOS": "m1", "FatFs": "m2", "LwIP": "m3" if nucleo else "m4"}[kind]
            if not nucleo and kind != "LwIP": continue
            files = [f for f in sorted(glob.glob(os.path.join(proj, "Src", "*.c"))) if not SKIP.match(os.path.basename(f))]
            conf = {"G0": "stm32g0xx_hal_conf.h", "F4": "stm32f4xx_hal_conf.h", "F7": "stm32f7xx_hal_conf.h"}[fam]
            defs = ["-D" + device_define(board, fam), "-DSTM32" + fam, "-DUSE_HAL_DRIVER", '-DFR_APP_HAL_CONF="%s"' % conf]   # the project's own hal_conf.h, as ST's HAL header includes it
            v2 = any(re.search(r"osThreadNew|osKernelInitialize|cmsis_os2\.h|osMutexNew", open(f, errors="replace").read()) for f in files)   # an application written for CMSIS-RTOS v2
            incs = [os.path.join(proj, "Inc")] + mw_incs(corpus, cube, fam, kernel, v2)
            ada = os.path.join(corpus, cube, "Drivers", "BSP", "Adafruit_Shield")
            if kind == "FatFs" and os.path.isdir(ada) and any("stm32_adafruit_sd.h" in open(f, errors="replace").read() for f in files + glob.glob(os.path.join(proj, "Inc", "*.h"))):
                files = files + [os.path.join(ada, "stm32_adafruit_sd.c")]; incs.append(ada)     # ST's SD driver for the Adafruit shield (SPI): part of the application, over the layer's SD_IO_* functions
            bspn = os.path.join(corpus, cube, "Drivers", "BSP", board)
            if os.path.isdir(bspn): incs.append(bspn)
            projs.append((suite, f"{fam}/{board}/{kind}/{parts[-1]}", fam, files, incs, defs))
    return projs
