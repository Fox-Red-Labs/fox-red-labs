// SPDX-License-Identifier: BSD-3-Clause
use probe_rs::config::{Registry, MemoryRegion};
fn main() {
    let args: Vec<String> = std::env::args().skip(1).collect();
    let yaml = std::fs::read_to_string(&args[0]).expect("read");
    let mut reg = Registry::from_builtin_families();
    reg.add_target_family_from_yaml(&yaml).expect("yaml loads and validates");
    println!("loaded {}", args[0]);
    for name in &args[1..] {
        let t = reg.get_target_by_name(name).expect("target lookup");
        println!("chip {} core {:?}", t.name, t.cores.iter().map(|c| c.core_type).collect::<Vec<_>>());
        for r in &t.memory_map {
            match r {
                MemoryRegion::Nvm(n) => println!("  Nvm     {:#012x}..{:#012x} {:?} boot={} write={}", n.range.start, n.range.end, n.name, n.is_boot_memory(), n.access.map(|a| a.write).unwrap_or(true)),
                MemoryRegion::Ram(n) => println!("  Ram     {:#012x}..{:#012x} {:?}", n.range.start, n.range.end, n.name),
                MemoryRegion::Generic(n) => println!("  Generic {:#012x}..{:#012x} {:?}", n.range.start, n.range.end, n.name),
            }
        }
        for a in t.flash_algorithms.iter() {
            let len = a.instructions.len();
            println!("  algo {} blob={}B load={:?} init={:?} uninit={:?} prog={:?} erase_sector={:?} erase_all={:?} range={:#x}..{:#x} page={:#x} sectors={:?}",
              a.name, len, a.load_address, a.pc_init, a.pc_uninit, a.pc_program_page, a.pc_erase_sector, a.pc_erase_all,
              a.flash_properties.address_range.start, a.flash_properties.address_range.end, a.flash_properties.page_size,
              a.flash_properties.sectors.iter().map(|s| (s.size, s.address)).collect::<Vec<_>>());
        }
    }
}
