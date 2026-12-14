=========
TI AM243x
=========

- **Processor** (`TI AM243x <https://www.ti.com/product/AM2434>`__)
   - Up to four Arm Cortex-R5F cores at up to 800 MHz, in two dual-core
     clusters (R5FSS0 and R5FSS1)
   - One Arm Cortex-M4F core
   - Two PRU-ICSSG subsystems
   - On-chip RAM (OCSRAM) and tightly coupled memory (TCM) per R5F core;
     no external RAM is needed

This port starts one Cortex-R5F core, R5FSS0 core 0, from its reset vector
at address 0, with NuttX running in the on-chip RAM. It is derived from the
:doc:`AM67 </platforms/arm/am67/index>` Cortex-R5F port: the same ARMv7-R
layer, the same vectored interrupt manager (VIM) at 0x2FFF0000, the generic
16550 UART driver and a TI DMTimer for the system tick.

.. warning::

   The port is a minimal one. It provides the serial console and the system
   tick only. There is no pin-mux code, no TI Security Controller (TISCI)
   client and no driver for any other peripheral, and only core 0 of cluster
   0 runs NuttX. NuttX relies on whatever started the chip earlier (the
   board's bootloader or flash firmware, or the debugger's start-up) to have
   powered and clocked UART0 and TIMER9 and to have connected the UART0 pads.
   All 512 VIM inputs are set to the same priority, so interrupts have no
   priority order.

Supported Boards
================

.. toctree::
   :glob:
   :maxdepth: 1

   boards/*/*
