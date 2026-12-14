# pyOCD user script: let pyOCD find the core on MSPM0 parts whose debug access port reports
# "no ROM table" (BASE bit 0 clear) although a valid ROM table is there (seen on the MSPM0L1306: BASE = 0xF0000002).
# Use:  pyocd <command> --script pyocd_user.py ...    (or keep it as pyocd_user.py in the working folder)
# It changes nothing on a part whose BASE has bit 0 set, and it checks that a ROM table really is at the
# address before using it. It only reads.
from pyocd.coresight.ap import MEM_AP, MEM_AP_BASE

def _base_fixup(target):
    for ap in target.dp.aps.values():
        if not isinstance(ap, MEM_AP) or ap.has_rom_table:
            continue
        base = ap.read_reg(ap._reg_offset + MEM_AP_BASE)
        if (base & 0x3) != 0x2:             # format bit set, present bit clear
            continue
        addr = base & 0xFFFFFFFC
        try:
            cid = ap.read_memory_block32(addr + 0xFF0, 4)
        except Exception as e:              # nothing readable there: leave the access port alone
            print("base fixup: %s BASE=0x%08x, no component ID readable (%s)" % (ap.short_description, base, e))
            continue
        preamble = (cid[0] & 0xFF) | ((cid[1] & 0xFF) << 8) | ((cid[2] & 0xFF) << 16) | ((cid[3] & 0xFF) << 24)
        if preamble == 0xB105100D:          # CoreSight preamble, class 1 = ROM table
            ap.has_rom_table = True
            ap.rom_addr = addr
            print("base fixup: %s BASE=0x%08x has the present bit clear; ROM table found at 0x%08x, using it" % (ap.short_description, base, addr))
        else:
            print("base fixup: %s BASE=0x%08x, component ID 0x%08x is not a ROM table; left alone" % (ap.short_description, base, preamble))

def will_init_target(target, init_sequence):
    def discovery():
        seq = target._discoverer.discover()
        seq.insert_before('find_components', ('mem_ap_base_fixup', lambda: _base_fixup(target)))
        return seq
    init_sequence.replace_task('discovery', discovery)
