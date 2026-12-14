=========
LP-AM243
=========

.. tags:: chip:am243x, arch:armv7-r, vendor:ti

The `LP-AM243 <https://www.ti.com/tool/LP-AM243>`__ is a LaunchPad
development kit from Texas Instruments built around the AM2434 (Sitara)
microcontroller, with four Cortex-R5F cores, one Cortex-M4F core and an
on-board XDS110 debug probe. NuttX runs on R5F core 0 of the first cluster
(R5FSS0-0), at 800 MHz, loaded into the on-chip RAM.

- `Board user guide <https://www.ti.com/lit/pdf/spruj12>`__
- `Technical reference manual <https://www.ti.com/lit/pdf/spruim2>`__

Features
========

* TI AM2434 microcontroller, R5FSS0 core 0 used by NuttX
* Serial console on UART0, through the serial port of the on-board XDS110
  debug probe (115200 baud, 8N1)
* System tick: 1 kHz from TIMER9 (25 MHz clock)
* Heap of about 1.1 MB, in 1344 kB of the on-chip RAM that starts at
  0x70080000 (the share of the on-chip RAM that this layout gives to core 0)
* ``ostest`` and the NuttShell run (see `Test results`_)

.. warning::

   This port is new and minimal. Only the serial console and the system tick
   are implemented and tested; none of the other cores, GPIO, SPI, I2C,
   Ethernet, flash, the user LEDs and buttons, timers other than the tick,
   or floating point is supported. The image has been loaded into RAM
   through the debugger only; booting it from the board's flash was not
   tried. The board's pin-mux and power set-up are not done by NuttX: UART0
   and TIMER9 must already be powered and UART0's pads connected by earlier
   software (the firmware in the board's flash does this).
   ``CONFIG_BOARD_LOOPSPERMSEC`` is a guess and not calibrated, so
   ``up_udelay()`` is not accurate; ``sleep()`` and ``usleep()`` use the tick.

Serial console
==============

UART0 is the console (16550 driver, registers at 0x02800000, 32-bit
register spacing, 48 MHz clock, interrupt 210). On the LP-AM243 it appears
as the first serial port of the XDS110 probe, at 115200 baud.

Loading
=======

NuttX is built as an ELF file (``nuttx``). The image is loaded and started
with a debugger: stop R5FSS0-0, reset that core only, write the loadable
segments of the ELF and run from the entry point (the vector table at
address 0, in the core's TCM). Nothing is written to the board's flash, and
a power cycle returns the board to the firmware in its flash.

Installation
============

The :code:`arm-none-eabi-gcc` toolchain builds NuttX for the Cortex-R5F
(GNU Arm Embedded Toolchain 14.3.rel1 was used).

.. code:: console

   $ ./tools/configure.sh lp-am243:nsh
   $ make

or, with CMake:

.. code:: console

   $ cmake -B build -DBOARD_CONFIG=lp-am243:nsh -GNinja
   $ cmake --build build

Configurations
==============

nsh
---

Configures the NuttShell (nsh) located at examples/nsh, with ``ostest``
(testing/ostest) and procfs. The serial console is on UART0. The idle stack
is 2 KB, the interrupt stack 4 KB and the tick 1000 microseconds. Optimisation
is the NuttX default (``-Os``), floating point is off.

Test results
============

Checked on NuttX 13.1.1, one LP-AM243, loaded into RAM with a debugger:

* The NuttShell prompt appears about 0.2 s after the load. ``help``,
  ``uname``, ``echo``, ``ps``, ``free``, ``cat /proc/uptime`` and ``sleep``
  work. The tick agrees with a host clock to 0.02 percent over 30 s.
* ``ostest`` runs its 30 sections for this configuration and exits with
  status 0, in 3 of 3 runs (134 s each).
* Seven more sections, which need options that this configuration leaves
  off, were run one at a time and each exited with status 0: priority
  inheritance (``CONFIG_PRIORITY_INHERITANCE``), round robin
  (``CONFIG_RR_INTERVAL=200``), the sporadic scheduler
  (``CONFIG_SCHED_SPORADIC``), named semaphores
  (``CONFIG_FS_NAMED_SEMAPHORES``), thread-local storage
  (``CONFIG_TLS_NELEM=4``), setjmp (``CONFIG_ARCH_SETJMP_H``) and scheduler
  events (``CONFIG_SCHED_EVENTS``). None of them is in the ``nsh``
  configuration.
* The floating point section was not run.
* The Make build and the CMake build both finish. The CMake build needs one
  line changed in ``arch/arm/src/armv7-r/CMakeLists.txt`` (``am243x`` added
  next to ``tms570`` in the condition that adds ``arm_gicv2.c``). The CMake
  image was built but not run.
* Thread switch time with the PMU cycle counter, two threads of equal
  priority: 330.8 cycles (0.413 us at 800 MHz) for ``sched_yield()`` and
  about 422 cycles (0.528 us) through a semaphore.
