//! Host-side tests for the exact allocator and FDT modules used by the RV64 kernel.
#[path = "../../src/fdt.rs"]
pub mod fdt;
#[path = "../../src/mmio.rs"]
pub mod mmio;
#[path = "../../src/mmio_map.rs"]
pub mod mmio_map;
#[path = "../../src/plic.rs"]
pub mod plic;
#[path = "../../src/irq.rs"]
pub mod irq;
#[path = "../../src/byte_queue.rs"]
pub mod byte_queue;
#[path = "../../src/uart16550.rs"]
pub mod uart16550;
#[path = "../../src/memory.rs"]
pub mod memory;
#[path = "../../src/page_alloc.rs"]
pub mod page_alloc;
#[path = "../../src/heap_alloc.rs"]
pub mod heap_alloc;
#[path = "../../src/process.rs"]
pub mod process;
#[path = "../../src/vfs.rs"]
pub mod vfs;
#[path = "../../src/handle.rs"]
pub mod handle;
#[path = "../../src/process_io.rs"]
pub mod process_io;

#[cfg(test)]
mod tests {
    use super::{memory::MemoryMap, page_alloc::{AllocError, PageAllocator, PAGE_SIZE}};

    #[test]
    fn reserved_pages_are_never_allocated() {
        let mut map = MemoryMap::new();
        map.add(0x8000_0000, 0x8000_8000).unwrap();
        map.reserve(0x8000_2000, 0x8000_4000).unwrap();
        let mut p = PageAllocator::new();
        assert_eq!(p.init(&map).unwrap(), 6);
        while let Some(addr) = p.alloc() {
            assert!(addr < 0x8000_2000 || addr >= 0x8000_4000);
        }
        assert_eq!(p.available_pages(), 0);
        assert_eq!(p.alloc(), None);
    }

    #[test]
    fn alloc_in_range_only_returns_direct_mapped_pages() {
        let mut map = MemoryMap::new();
        map.add(0x8000_0000, 0x8000_8000).unwrap();
        let mut pages = PageAllocator::new();
        assert_eq!(pages.init(&map).unwrap(), 8);

        for _ in 0..4 {
            let page = pages.alloc_in_range(0x8000_2000, 0x8000_6000).unwrap();
            assert!((0x8000_2000..0x8000_6000).contains(&page));
        }
        assert_eq!(pages.alloc_in_range(0x8000_2000, 0x8000_6000), None);
        assert_eq!(pages.available_pages(), 4);
    }

    #[test]
    fn alloc_free_restores_capacity() {
        let mut map = MemoryMap::new();
        map.add(0x1000, 0x5000).unwrap();
        let mut p = PageAllocator::new();
        assert_eq!(p.init(&map).unwrap(), 4);
        let before = p.available_pages();
        let addr = p.alloc().unwrap();
        assert_eq!(addr % PAGE_SIZE, 0);
        assert_eq!(p.available_pages(), before - 1);
        p.free(addr).unwrap();
        assert_eq!(p.available_pages(), before);
    }

    #[test]
    fn allocation_state_tracks_alloc_and_free() {
        let mut map = MemoryMap::new(); map.add(0x1000, 0x3000).unwrap();
        let mut p = PageAllocator::new(); p.init(&map).unwrap();
        let addr = p.alloc().unwrap(); assert!(p.is_allocated(addr));
        p.free(addr).unwrap(); assert!(!p.is_allocated(addr));
    }
    #[test]
    fn ranged_allocation_never_returns_a_page_outside_the_window() {
        let mut map = MemoryMap::new(); map.add(0x1000, 0x9000).unwrap();
        let mut p = PageAllocator::new(); p.init(&map).unwrap();
        let page = p.alloc_in_range(0x4000, 0x8000).unwrap();
        assert!((0x4000..0x8000).contains(&page)); assert!(p.is_allocated(page));
    }
    #[test]
    fn double_free_is_rejected() {
        let mut map = MemoryMap::new();
        map.add(0x1000, 0x3000).unwrap();
        let mut p = PageAllocator::new();
        p.init(&map).unwrap();
        let addr = p.alloc().unwrap();
        p.free(addr).unwrap();
        assert_eq!(p.free(addr), Err(AllocError::DoubleFree));
    }

    #[test]
    fn unaligned_and_unmanaged_addresses_are_rejected() {
        let mut map = MemoryMap::new();
        map.add(0x1000, 0x3000).unwrap();
        let mut p = PageAllocator::new();
        p.init(&map).unwrap();
        assert_eq!(p.free(0x1001), Err(AllocError::InvalidAddress));
        assert_eq!(p.free(0x9000), Err(AllocError::InvalidAddress));
    }

    #[test]
    fn overlapping_ram_ranges_do_not_duplicate_pages() {
        let mut map = MemoryMap::new();
        map.add(0x1000, 0x5000).unwrap();
        map.add(0x3000, 0x7000).unwrap();
        let mut p = PageAllocator::new();
        assert_eq!(p.init(&map).unwrap(), 6);
        assert_eq!(p.managed_pages(), 6);
    }

    #[test]
    fn bounded_allocator_map_caps_total_ram_across_discontiguous_ranges() {
        let mut map = MemoryMap::new();
        map.add(0x1000, 0x9000).unwrap(); // 8 pages
        map.add(0x20000, 0x30000).unwrap(); // 16 pages
        map.reserve(0x2000, 0x3000).unwrap();

        let bounded = map.bounded_ram_bytes(12 * PAGE_SIZE).unwrap();
        let mut pages = PageAllocator::new();
        assert_eq!(pages.init(&bounded), Ok(11));
        assert_eq!(pages.managed_pages(), 11);
        while let Some(page) = pages.alloc() {
            assert!(page < 0x9000 || (0x20000..0x24000).contains(&page));
            assert_ne!(page, 0x2000);
        }
    }

    #[test]
    fn bounded_allocator_map_handles_qemu_128mib_ram_without_truncation() {
        let mut map = MemoryMap::new();
        map.add(0x8000_0000, 0x8800_0000).unwrap();
        let bounded = map.bounded_ram_bytes(super::page_alloc::MAX_MANAGED_BYTES).unwrap();
        let mut pages = PageAllocator::new();
        assert_eq!(pages.init(&bounded), Ok(16_384));
        assert_eq!(pages.managed_pages(), 16_384);
    }

    #[test]
    fn invalid_reinitialization_preserves_the_existing_allocator_pool() {
        let mut valid = MemoryMap::new();
        valid.add(0x1000, 0x5000).unwrap();
        let mut pages = PageAllocator::new();
        assert_eq!(pages.init(&valid), Ok(4));
        let held = pages.alloc().unwrap();
        let available_before = pages.available_pages();
        assert!(pages.is_allocated(held));

        let mut invalid = MemoryMap::new();
        invalid.add(0x1000, 0x5000).unwrap();
        invalid.add(usize::MAX - 0x100, usize::MAX).unwrap();
        assert_eq!(pages.init(&invalid), Err(AllocError::InvalidAddress));

        assert_eq!(pages.managed_pages(), 4);
        assert_eq!(pages.available_pages(), available_before);
        assert!(pages.is_allocated(held));
        let next = pages.alloc().unwrap();
        assert_ne!(next, held);
    }

    #[test]
    fn page_inventory_capacity_failure_preserves_the_existing_pool() {
        let mut bounded = MemoryMap::new();
        bounded.add(0x8000_0000, 0x8000_2000).unwrap();
        let mut pages = PageAllocator::new();
        assert_eq!(pages.init(&bounded), Ok(2));
        let held = pages.alloc().unwrap();
        let available_before = pages.available_pages();

        let mut oversized = MemoryMap::new();
        oversized.add(0x1000, 0x1000 + 16_385 * PAGE_SIZE).unwrap();
        assert_eq!(pages.init(&oversized), Err(AllocError::Capacity));

        assert_eq!(pages.managed_pages(), 2);
        assert_eq!(pages.available_pages(), available_before);
        assert!(pages.is_allocated(held));
        assert_ne!(pages.alloc().unwrap(), held);
    }
}

#[cfg(test)]
mod heap_tests {
    use super::heap_alloc::{HeapAllocator, HeapError};

    #[repr(align(16))]
    struct Arena([u8; 1024]);

    #[test]
    fn heap_alloc_free_and_reuse() {
        let mut arena = Arena([0; 1024]);
        let mut heap = HeapAllocator::new();
        unsafe { heap.init(arena.0.as_mut_ptr(), arena.0.len()).unwrap(); }
        let before = heap.available_bytes();
        let a = heap.alloc(100).unwrap();
        assert_eq!((a as usize) % 16, 0);
        assert!(heap.available_bytes() < before);
        heap.free(a).unwrap();
        assert_eq!(heap.available_bytes(), before);
    }

    #[test]
    fn heap_coalesces_adjacent_freed_blocks() {
        let mut arena = Arena([0; 1024]);
        let mut heap = HeapAllocator::new();
        unsafe { heap.init(arena.0.as_mut_ptr(), arena.0.len()).unwrap(); }
        let a = heap.alloc(128).unwrap();
        let b = heap.alloc(128).unwrap();
        heap.free(a).unwrap();
        heap.free(b).unwrap();
        assert_eq!(heap.available_bytes(), 1024);
        assert!(heap.alloc(900).is_some());
    }

    #[test]
    fn heap_rejects_invalid_and_double_free() {
        let mut arena = Arena([0; 1024]);
        let mut heap = HeapAllocator::new();
        unsafe { heap.init(arena.0.as_mut_ptr(), arena.0.len()).unwrap(); }
        let a = heap.alloc(32).unwrap();
        assert_eq!(heap.free(unsafe { a.add(1) }), Err(HeapError::InvalidPointer));
        heap.free(a).unwrap();
        assert_eq!(heap.free(a), Err(HeapError::DoubleFree));
    }

    #[test]
    fn heap_exhaustion_returns_none() {
        let mut arena = Arena([0; 1024]);
        let mut heap = HeapAllocator::new();
        unsafe { heap.init(arena.0.as_mut_ptr(), arena.0.len()).unwrap(); }
        assert!(heap.alloc(2048).is_none());
        assert!(heap.alloc(0).is_none());
    }
}

#[cfg(test)]
mod fdt_tests {
    use super::{fdt::{self, FdtError}, memory::{MemoryMap, Range}};

    const BEGIN_NODE: u32 = 1;
    const END_NODE: u32 = 2;
    const PROP: u32 = 3;
    const END: u32 = 9;

    fn push_be32(out: &mut Vec<u8>, value: u32) {
        out.extend_from_slice(&value.to_be_bytes());
    }

    fn push_be64(out: &mut Vec<u8>, value: u64) {
        out.extend_from_slice(&value.to_be_bytes());
    }

    fn pad4(out: &mut Vec<u8>) {
        while out.len() % 4 != 0 { out.push(0); }
    }

    fn begin_node(out: &mut Vec<u8>, name: &[u8]) {
        push_be32(out, BEGIN_NODE);
        out.extend_from_slice(name);
        out.push(0);
        pad4(out);
    }

    fn property(out: &mut Vec<u8>, name_offset: u32, value: &[u8]) {
        push_be32(out, PROP);
        push_be32(out, value.len() as u32);
        push_be32(out, name_offset);
        out.extend_from_slice(value);
        pad4(out);
    }

    fn string_offset(strings: &[u8], name: &[u8]) -> u32 {
        strings.windows(name.len() + 1)
            .position(|window| window == [name, &[0]].concat())
            .expect("property name exists in FDT strings block") as u32
    }

    fn valid_fdt_with_timebase(timebase: Option<&[u8]>) -> Vec<u8> {
        valid_fdt_with_timebase_and_memory_status(timebase, None)
    }

    pub(super) fn valid_fdt_with_timebase_and_memory_status(
        timebase: Option<&[u8]>, memory_status: Option<&[u8]>,
    ) -> Vec<u8> {
        let strings = b"#address-cells\0#size-cells\0device_type\0reg\0timebase-frequency\0compatible\0status\0";
        let address_cells = string_offset(strings, b"#address-cells");
        let size_cells = string_offset(strings, b"#size-cells");
        let device_type = string_offset(strings, b"device_type");
        let reg = string_offset(strings, b"reg");
        let timebase_frequency = string_offset(strings, b"timebase-frequency");
        let compatible = string_offset(strings, b"compatible");
        let status = string_offset(strings, b"status");
        let mut structure = Vec::new();
        begin_node(&mut structure, b"");
        property(&mut structure, address_cells, &2u32.to_be_bytes());
        property(&mut structure, size_cells, &2u32.to_be_bytes());
        begin_node(&mut structure, b"cpus");
        if let Some(value) = timebase { property(&mut structure, timebase_frequency, value); }
        push_be32(&mut structure, END_NODE);
        begin_node(&mut structure, b"memory@80000000");
        property(&mut structure, device_type, b"memory\0");
        property(&mut structure, compatible, b"test,first-uart\0ns16550a\0");
        if let Some(value) = memory_status { property(&mut structure, status, value); }
        let mut memory_reg = Vec::new();
        for cell in [1u32, 0x8000_0000, 1, 0x0002_0000] { push_be32(&mut memory_reg, cell); }
        property(&mut structure, reg, &memory_reg);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END);
        const RESERVE_OFFSET: u32 = 40;
        const STRUCT_OFFSET: u32 = 72;
        let strings_offset = STRUCT_OFFSET + structure.len() as u32;
        let total_size = strings_offset + strings.len() as u32;
        let mut blob = Vec::with_capacity(total_size as usize);
        for value in [0xd00d_feed,total_size,STRUCT_OFFSET,strings_offset,RESERVE_OFFSET,17,16,0,strings.len() as u32,structure.len() as u32] {
            push_be32(&mut blob, value);
        }
        push_be64(&mut blob, 0x1_8000_2000);
        push_be64(&mut blob, 0x1000);
        push_be64(&mut blob, 0);
        push_be64(&mut blob, 0);
        blob.extend_from_slice(&structure);
        blob.extend_from_slice(strings);
        assert_eq!(blob.len(), total_size as usize);
        blob
    }

    pub(super) fn valid_fdt() -> Vec<u8> {
        valid_fdt_with_timebase(Some(&10_000_000u32.to_be_bytes()))
    }

    #[test]
    fn fdt_timebase_frequency_reads_32_and_64_bit_values() {
        let narrow = valid_fdt();
        assert_eq!(fdt::timebase_frequency(&narrow), Ok(10_000_000));

        let wide_value = 0x1_0000_0000u64;
        let wide = valid_fdt_with_timebase(Some(&wide_value.to_be_bytes()));
        assert_eq!(fdt::timebase_frequency(&wide), Ok(wide_value as usize));
    }

    #[test]
    fn fdt_timebase_frequency_rejects_zero_bad_width_and_missing_property() {
        let zero = valid_fdt_with_timebase(Some(&0u32.to_be_bytes()));
        assert_eq!(fdt::timebase_frequency(&zero), Err(FdtError::Timebase));

        let bad_width = valid_fdt_with_timebase(Some(&[0, 1, 2]));
        assert_eq!(fdt::timebase_frequency(&bad_width), Err(FdtError::Timebase));

        let missing = valid_fdt_with_timebase(None);
        assert_eq!(fdt::timebase_frequency(&missing), Err(FdtError::Timebase));
    }

    fn fdt_with_second_root(blob: Vec<u8>) -> Vec<u8> {
        let read = |offset: usize, bytes: &[u8]| {
            u32::from_be_bytes(bytes[offset..offset + 4].try_into().unwrap())
        };
        let structure_start = read(8, &blob) as usize;
        let structure_size = read(36, &blob) as usize;
        let structure_end = structure_start + structure_size;
        let end_token = structure_end - 4;
        assert_eq!(read(end_token, &blob), END);

        // Replace the original FDT_END with a second, empty root followed by
        // FDT_END. The structure grows by 12 bytes and the later strings block
        // moves accordingly.
        let mut malformed = Vec::with_capacity(blob.len() + 12);
        malformed.extend_from_slice(&blob[..end_token]);
        for token in [BEGIN_NODE, 0, 0, 0, END_NODE, END] {
            malformed.extend_from_slice(&token.to_be_bytes());
        }
        malformed.extend_from_slice(&blob[structure_end..]);

        let total = read(4, &blob) + 12;
        let strings_offset = read(12, &blob) + 12;
        let new_structure_size = read(36, &blob) + 12;
        malformed[4..8].copy_from_slice(&total.to_be_bytes());
        malformed[12..16].copy_from_slice(&strings_offset.to_be_bytes());
        malformed[36..40].copy_from_slice(&new_structure_size.to_be_bytes());
        malformed
    }

    #[test]
    fn fdt_timebase_and_memory_parsers_reject_incomplete_structure_blocks() {
        fn replace_final_structure_token(blob: &mut [u8], token: u32) {
            let start = u32::from_be_bytes(blob[8..12].try_into().unwrap()) as usize;
            let size = u32::from_be_bytes(blob[36..40].try_into().unwrap()) as usize;
            let end = start + size;
            blob[end - 4..end].copy_from_slice(&token.to_be_bytes());
        }

        // A valid timebase appears before this token. The parser must still
        // validate the complete structure instead of returning early.
        let mut missing_end = valid_fdt();
        replace_final_structure_token(&mut missing_end, 4); // NOP, no FDT_END
        assert_eq!(fdt::timebase_frequency(&missing_end), Err(FdtError::Structure));
        assert_eq!(
            fdt::parse_memory(&missing_end, &mut MemoryMap::new()),
            Err(FdtError::Structure)
        );

        // An extra END_NODE after the root has closed is structurally invalid.
        let mut unbalanced = valid_fdt();
        replace_final_structure_token(&mut unbalanced, END_NODE);
        assert_eq!(fdt::timebase_frequency(&unbalanced), Err(FdtError::Structure));
        assert_eq!(
            fdt::parse_memory(&unbalanced, &mut MemoryMap::new()),
            Err(FdtError::Structure)
        );
    }

    #[test]
    fn all_fdt_metadata_scanners_reject_a_second_root_node() {
        let malformed = fdt_with_second_root(valid_fdt());
        assert_eq!(fdt::timebase_frequency(&malformed), Err(FdtError::Structure));
        assert_eq!(
            fdt::parse_memory(&malformed, &mut MemoryMap::new()),
            Err(FdtError::Structure)
        );
        assert_eq!(fdt::has_compatible(&malformed, b"ns16550a"), Err(FdtError::Structure));
        assert_eq!(
            fdt::find_compatible_node(&malformed, b"ns16550a"),
            Err(FdtError::Structure)
        );
    }

    fn fdt_with_reserved_memory(child_status: Option<&[u8]>, ranges: &[u8], duplicate_reg: bool) -> Vec<u8> {
        let strings = b"#address-cells\0#size-cells\0device_type\0reg\0ranges\0status\0";
        let address_cells = string_offset(strings, b"#address-cells");
        let size_cells = string_offset(strings, b"#size-cells");
        let device_type = string_offset(strings, b"device_type");
        let reg = string_offset(strings, b"reg");
        let ranges_name = string_offset(strings, b"ranges");
        let status = string_offset(strings, b"status");
        let mut structure = Vec::new();
        begin_node(&mut structure, b"");
        property(&mut structure, address_cells, &2u32.to_be_bytes());
        property(&mut structure, size_cells, &2u32.to_be_bytes());
        begin_node(&mut structure, b"memory@180000000");
        property(&mut structure, device_type, b"memory\0");
        let mut memory_reg = Vec::new();
        for cell in [1u32, 0x8000_0000, 1, 0x0002_0000] { push_be32(&mut memory_reg, cell); }
        property(&mut structure, reg, &memory_reg);
        push_be32(&mut structure, END_NODE);
        begin_node(&mut structure, b"reserved-memory");
        property(&mut structure, address_cells, &2u32.to_be_bytes());
        property(&mut structure, size_cells, &2u32.to_be_bytes());
        property(&mut structure, ranges_name, ranges);
        begin_node(&mut structure, b"framebuffer@180004000");
        if let Some(value) = child_status { property(&mut structure, status, value); }
        let mut reserved_reg = Vec::new();
        for cell in [1u32, 0x8000_4000, 0, 0x2000] { push_be32(&mut reserved_reg, cell); }
        property(&mut structure, reg, &reserved_reg);
        if duplicate_reg { property(&mut structure, reg, &reserved_reg); }
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END);
        const RESERVE_OFFSET: u32 = 40;
        const STRUCT_OFFSET: u32 = 72;
        let strings_offset = STRUCT_OFFSET + structure.len() as u32;
        let total_size = strings_offset + strings.len() as u32;
        let mut blob = Vec::with_capacity(total_size as usize);
        for value in [0xd00d_feed,total_size,STRUCT_OFFSET,strings_offset,RESERVE_OFFSET,17,16,0,strings.len() as u32,structure.len() as u32] {
            push_be32(&mut blob, value);
        }
        push_be64(&mut blob, 0x1_8000_2000);
        push_be64(&mut blob, 0x1000);
        push_be64(&mut blob, 0);
        push_be64(&mut blob, 0);
        blob.extend_from_slice(&structure);
        blob.extend_from_slice(strings);
        assert_eq!(blob.len(), total_size as usize);
        blob
    }

    #[test]
    fn fdt_parser_reserves_static_reserved_memory_reg_tuples() {
        let blob = fdt_with_reserved_memory(None, b"", false);
        let mut map = MemoryMap::new();
        assert_eq!(fdt::parse_memory(&blob, &mut map), Ok(blob.len()));
        let reserved = map.reserved_ranges().collect::<Vec<_>>();
        assert!(reserved.contains(&Range { start: 0x1_8000_4000, end: 0x1_8000_6000 }));
        assert!(reserved.contains(&Range { start: 0x1_8000_2000, end: 0x1_8000_3000 }));
        let mut pages = super::page_alloc::PageAllocator::new();
        let bounded = map.bounded_ram_bytes(super::page_alloc::MAX_MANAGED_BYTES).unwrap();
        pages.init(&bounded).unwrap();
        while let Some(page) = pages.alloc() {
            assert!(page < 0x1_8000_4000 || page >= 0x1_8000_6000);
        }
    }

    #[test]
    fn fdt_parser_skips_disabled_reserved_memory_children() {
        let blob = fdt_with_reserved_memory(Some(b"disabled\0"), b"", false);
        let mut map = MemoryMap::new();
        assert_eq!(fdt::parse_memory(&blob, &mut map), Ok(blob.len()));
        let reserved = map.reserved_ranges().collect::<Vec<_>>();
        assert!(!reserved.contains(&Range { start: 0x1_8000_4000, end: 0x1_8000_6000 }));
        assert!(reserved.contains(&Range { start: 0x1_8000_2000, end: 0x1_8000_3000 }));
    }


    #[test]
    fn fdt_parser_rejects_duplicate_reserved_memory_reg_property() {
        let blob = fdt_with_reserved_memory(None, b"", true);
        let mut map = MemoryMap::new();
        assert_eq!(fdt::parse_memory(&blob, &mut map), Err(FdtError::ReservedMemory));
    }

    #[test]
    fn fdt_parser_rejects_nonempty_reserved_memory_ranges() {
        let blob = fdt_with_reserved_memory(None, &0x8000_0000u32.to_be_bytes(), false);
        let mut map = MemoryMap::new();
        assert_eq!(fdt::parse_memory(&blob, &mut map), Err(FdtError::ReservedMemory));
    }

    #[test]
    fn fdt_parser_failure_does_not_partially_mutate_memory_map() {
        let blob = fdt_with_reserved_memory(None, &0x8000_0000u32.to_be_bytes(), false);
        let mut map = MemoryMap::new();
        map.add(0x4000, 0x9000).unwrap();
        map.reserve(0x5000, 0x6000).unwrap();
        let before_ram = map.ram_ranges().collect::<Vec<_>>();
        let before_reserved = map.reserved_ranges().collect::<Vec<_>>();

        assert_eq!(fdt::parse_memory(&blob, &mut map), Err(FdtError::ReservedMemory));
        assert_eq!(map.ram_ranges().collect::<Vec<_>>(), before_ram);
        assert_eq!(map.reserved_ranges().collect::<Vec<_>>(), before_reserved);
    }

    #[test]
    fn fdt_parser_extracts_ram_and_memreserve_ranges() {
        let blob = valid_fdt();
        let mut map = MemoryMap::new();
        assert_eq!(fdt::parse_memory(&blob, &mut map), Ok(blob.len()));
        assert_eq!(
            map.ram_ranges().collect::<Vec<_>>(),
            vec![Range { start: 0x1_8000_0000, end: 0x2_8002_0000 }]
        );
        assert_eq!(
            map.reserved_ranges().collect::<Vec<_>>(),
            vec![Range { start: 0x1_8000_2000, end: 0x1_8000_3000 }]
        );
    }

    #[test]
    fn fdt_parser_ignores_memory_nodes_with_disabled_or_non_ready_status() {
        for status in [b"disabled\0".as_slice(), b"reserved\0".as_slice()] {
            let blob = valid_fdt_with_timebase_and_memory_status(Some(&10_000_000u32.to_be_bytes()), Some(status));
            let mut map = MemoryMap::new();
            assert_eq!(fdt::parse_memory(&blob, &mut map), Err(FdtError::Memory));
            assert_eq!(map.ram_count(), 0);
        }
    }

    #[test]
    fn fdt_parser_accepts_okay_memory_status() {
        for status in [b"okay\0".as_slice(), b"ok\0".as_slice()] {
            let blob = valid_fdt_with_timebase_and_memory_status(Some(&10_000_000u32.to_be_bytes()), Some(status));
            let mut map = MemoryMap::new();
            assert_eq!(fdt::parse_memory(&blob, &mut map), Ok(blob.len()));
            assert_eq!(map.ram_count(), 1);
        }
    }

    fn fdt_with_disabled_parent_and_compatible_child() -> Vec<u8> {
        let strings = b"compatible\0status\0";
        let compatible = string_offset(strings, b"compatible");
        let status = string_offset(strings, b"status");
        let mut structure = Vec::new();
        begin_node(&mut structure, b"");
        begin_node(&mut structure, b"soc");
        property(&mut structure, status, b"disabled\0");
        begin_node(&mut structure, b"serial@1000");
        property(&mut structure, compatible, b"test,serial\0");
        property(&mut structure, status, b"okay\0");
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END);

        const RESERVE_OFFSET: u32 = 40;
        const STRUCT_OFFSET: u32 = 56;
        let strings_offset = STRUCT_OFFSET + structure.len() as u32;
        let total_size = strings_offset + strings.len() as u32;
        let mut blob = Vec::with_capacity(total_size as usize);
        for value in [0xd00d_feed, total_size, STRUCT_OFFSET, strings_offset,
            RESERVE_OFFSET, 17, 16, 0, strings.len() as u32, structure.len() as u32] {
            push_be32(&mut blob, value);
        }
        push_be64(&mut blob, 0);
        push_be64(&mut blob, 0);
        blob.extend_from_slice(&structure);
        blob.extend_from_slice(strings);
        assert_eq!(blob.len(), total_size as usize);
        blob
    }

    #[test]
    fn compatible_matches_only_available_nodes() {
        for status in [None, Some(b"okay\0".as_slice()), Some(b"ok\0".as_slice())] {
            let blob = valid_fdt_with_timebase_and_memory_status(
                Some(&10_000_000u32.to_be_bytes()), status);
            assert_eq!(fdt::has_compatible(&blob, b"test,first-uart"), Ok(true));
        }
        for status in [b"disabled\0".as_slice(), b"reserved\0".as_slice(), b"fail\0".as_slice()] {
            let blob = valid_fdt_with_timebase_and_memory_status(
                Some(&10_000_000u32.to_be_bytes()), Some(status));
            assert_eq!(fdt::has_compatible(&blob, b"test,first-uart"), Ok(false));
        }
    }

    #[test]
    fn compatible_rejects_malformed_status_and_inherits_disabled_parent() {
        let malformed = valid_fdt_with_timebase_and_memory_status(
            Some(&10_000_000u32.to_be_bytes()), Some(b"okay"));
        assert_eq!(fdt::has_compatible(&malformed, b"test,first-uart"), Err(FdtError::Structure));
        assert_eq!(fdt::parse_memory(&malformed, &mut MemoryMap::new()), Err(FdtError::Structure));

        let child_of_disabled_bus = fdt_with_disabled_parent_and_compatible_child();
        assert_eq!(fdt::has_compatible(&child_of_disabled_bus, b"test,serial"), Ok(false));
    }

    #[test]
    fn fdt_parser_rejects_bad_magic_and_out_of_bounds_structure() {
        let mut bad_magic = valid_fdt();
        bad_magic[0..4].copy_from_slice(&0u32.to_be_bytes());
        assert_eq!(fdt::parse_memory(&bad_magic, &mut MemoryMap::new()), Err(FdtError::Header));

        let mut bad_structure = valid_fdt();
        bad_structure[8..12].copy_from_slice(&u32::MAX.to_be_bytes());
        assert_eq!(fdt::parse_memory(&bad_structure, &mut MemoryMap::new()), Err(FdtError::Bounds));
    }

    #[test]
    fn fdt_parser_rejects_truncated_reservation_map() {
        let mut truncated = valid_fdt();
        let reserve_offset = (truncated.len() - 8) as u32;
        truncated[16..20].copy_from_slice(&reserve_offset.to_be_bytes());
        assert_eq!(
            fdt::parse_memory(&truncated, &mut MemoryMap::new()),
            Err(FdtError::Reservation)
        );
    }
}

#[path = "../../src/scheduler.rs"]
pub mod scheduler;

#[cfg(test)]
mod scheduler_tests {
    use super::scheduler::{Scheduler, SchedulerError, TaskId, TaskState, MAX_TASKS};

    #[test]
    fn round_robin_yield_rotates_ready_tasks() {
        let mut s = Scheduler::new();
        let a=s.create_task().unwrap(); let b=s.create_task().unwrap(); let c=s.create_task().unwrap();
        assert_eq!(s.schedule_next(),Some(a));
        assert_eq!(s.yield_current(),Ok(Some(b)));
        assert_eq!(s.yield_current(),Ok(Some(c)));
        assert_eq!(s.yield_current(),Ok(Some(a)));
        assert_eq!(s.state(a),Ok(TaskState::Running));
        assert_eq!(s.state(b),Ok(TaskState::Ready));
        assert_eq!(s.state(c),Ok(TaskState::Ready));
    }
    #[test]
    fn blocked_task_is_skipped_until_woken() {
        let mut s=Scheduler::new(); let a=s.create_task().unwrap(); let b=s.create_task().unwrap();
        assert_eq!(s.schedule_next(),Some(a));
        assert_eq!(s.block_current(),Ok(Some(b)));
        assert_eq!(s.state(a),Ok(TaskState::Blocked));
        assert_eq!(s.wake(a),Ok(()));
        assert_eq!(s.yield_current(),Ok(Some(a)));
    }
    #[test]
    fn exited_task_is_not_scheduled_again() {
        let mut s=Scheduler::new(); let a=s.create_task().unwrap(); let b=s.create_task().unwrap();
        assert_eq!(s.schedule_next(),Some(a));
        assert_eq!(s.exit_current(),Ok(Some(b)));
        assert_eq!(s.exit_current(),Ok(None));
        assert_eq!(s.state(a),Ok(TaskState::Exited));
        assert_eq!(s.schedule_next(),None);
    }
    #[test]
    fn sole_ready_task_can_yield_to_itself() {
        let mut s=Scheduler::new(); let a=s.create_task().unwrap();
        assert_eq!(s.schedule_next(),Some(a));
        assert_eq!(s.yield_current(),Ok(Some(a)));
    }
    #[test]
    fn rejects_invalid_operations_and_capacity_overflow() {
        let mut s=Scheduler::new();
        assert_eq!(s.yield_current(),Err(SchedulerError::NoCurrentTask));
        assert_eq!(s.state(TaskId(MAX_TASKS)),Err(SchedulerError::InvalidTask));
        let a=s.create_task().unwrap();
        assert_eq!(s.wake(a),Err(SchedulerError::NotBlocked));
        for _ in 1..MAX_TASKS { s.create_task().unwrap(); }
        assert_eq!(s.create_task(),Err(SchedulerError::Full));
    }
}


#[path = "../../src/ipc.rs"]
pub mod ipc;
#[path = "../../src/syscall_abi.rs"]
pub mod syscall_abi;
#[path = "../../src/vm_policy.rs"]
pub mod vm_policy;

#[cfg(test)]
mod ipc_tests {
    use super::ipc::{IpcError, MailboxSet, IPC_QUEUE_CAPACITY};
    use super::scheduler::{TaskId, MAX_TASKS};

    #[test]
    fn mailboxes_deliver_fifo_messages_with_sender_identity() {
        let mut mailboxes = MailboxSet::new();
        let sender = TaskId(2);
        let receiver = TaskId(0);
        mailboxes.send(sender, receiver, 0x1111).unwrap();
        mailboxes.send(TaskId(1), receiver, 0x2222).unwrap();
        assert_eq!(mailboxes.pending(receiver), Ok(2));
        assert_eq!(mailboxes.receive(receiver).unwrap(), Some(super::ipc::Message { sender, payload: 0x1111 }));
        assert_eq!(mailboxes.receive(receiver).unwrap(), Some(super::ipc::Message { sender: TaskId(1), payload: 0x2222 }));
        assert_eq!(mailboxes.receive(receiver).unwrap(), None);
    }

    #[test]
    fn mailboxes_are_isolated_per_receiver() {
        let mut mailboxes = MailboxSet::new();
        mailboxes.send(TaskId(0), TaskId(1), 0xAAAA).unwrap();
        mailboxes.send(TaskId(0), TaskId(2), 0xBBBB).unwrap();
        assert_eq!(mailboxes.receive(TaskId(1)).unwrap().unwrap().payload, 0xAAAA);
        assert_eq!(mailboxes.receive(TaskId(2)).unwrap().unwrap().payload, 0xBBBB);
        assert_eq!(mailboxes.pending(TaskId(0)), Ok(0));
    }

    #[test]
    fn bounded_mailbox_reports_full_and_recovers_after_receive() {
        let mut mailboxes = MailboxSet::new();
        for value in 0..IPC_QUEUE_CAPACITY {
            mailboxes.send(TaskId(1), TaskId(0), value).unwrap();
        }
        assert_eq!(mailboxes.send(TaskId(1), TaskId(0), 99), Err(IpcError::QueueFull));
        assert_eq!(mailboxes.receive(TaskId(0)).unwrap().unwrap().payload, 0);
        mailboxes.send(TaskId(1), TaskId(0), 99).unwrap();
        assert_eq!(mailboxes.pending(TaskId(0)), Ok(IPC_QUEUE_CAPACITY));
    }

    #[test]
    fn mailbox_rejects_task_ids_outside_scheduler_capacity() {
        let mut mailboxes = MailboxSet::new();
        let invalid = TaskId(MAX_TASKS);
        assert_eq!(mailboxes.send(TaskId(0), invalid, 1), Err(IpcError::InvalidTask));
        assert_eq!(mailboxes.receive(invalid), Err(IpcError::InvalidTask));
        assert_eq!(mailboxes.pending(invalid), Err(IpcError::InvalidTask));
    }
}

#[cfg(test)]
mod syscall_abi_tests {
    use super::syscall_abi;

    #[test]
    fn public_syscall_numbers_match_win32_gravity_abi_v1() {
        assert_eq!(
            [
                syscall_abi::EXIT,
                syscall_abi::SEND_MESSAGE,
                syscall_abi::RECEIVE_MESSAGE,
                syscall_abi::MAP_MEMORY,
                syscall_abi::YIELD,
                syscall_abi::UNMAP_MEMORY,
                syscall_abi::PROTECT_MEMORY,
            ],
            [0, 1, 2, 3, 4, 7, 8]
        );
    }

    #[test]
    fn errno_values_match_the_c_host_abi() {
        assert_eq!(
            [
                syscall_abi::EAGAIN,
                syscall_abi::EFAULT,
                syscall_abi::ENOMEM,
                syscall_abi::ENOSYS,
                syscall_abi::EINVAL,
            ],
            [-11, -14, -12, -38, -22]
        );
    }
}


#[cfg(test)]
mod fdt_compatible_tests {
    use super::fdt;
    #[test]
    fn compatible_matches_exact_nul_delimited_entries() {
        let blob = super::fdt_tests::valid_fdt();
        assert_eq!(fdt::has_compatible(&blob, b"test,first-uart"), Ok(true));
        assert_eq!(fdt::has_compatible(&blob, b"ns16550a"), Ok(true));
        assert_eq!(fdt::has_compatible(&blob, b"16550"), Ok(false));
        assert_eq!(fdt::has_compatible(&blob, b"missing,device"), Ok(false));
    }
    #[test]
    fn compatible_rejects_invalid_query_and_bad_header() {
        let blob = super::fdt_tests::valid_fdt();
        assert_eq!(fdt::has_compatible(&blob, b""), Err(fdt::FdtError::Structure));
        assert_eq!(fdt::has_compatible(&blob, b"bad\0query"), Err(fdt::FdtError::Structure));
        let mut corrupt = blob;
        corrupt[0..4].copy_from_slice(&0u32.to_be_bytes());
        assert_eq!(fdt::has_compatible(&corrupt, b"ns16550a"), Err(fdt::FdtError::Header));
    }
}


#[cfg(test)]
mod process_tests {
    use super::process::{ProcessError, ProcessState, ProcessTable, MAX_PROCESSES};
    #[test]
    fn creates_process_with_parent_and_address_space_metadata() {
        let mut t=ProcessTable::new(); let p=t.create(None,0x1000,0x2000).unwrap();
        let c=t.create(Some(p),0x3000,0x4000).unwrap(); let i=t.get(c).unwrap();
        assert_eq!(i.parent,Some(p)); assert_eq!(i.state,ProcessState::Ready);
        assert_eq!(i.entry_pc,0x3000); assert_eq!(i.address_space_root,0x4000);
    }
    #[test]
    fn lifecycle_transitions_reject_invalid_edges() {
        let mut t=ProcessTable::new(); let id=t.create(None,1,2).unwrap();
        assert_eq!(t.transition(id,ProcessState::Running),Ok(()));
        assert_eq!(t.transition(id,ProcessState::Blocked),Ok(()));
        assert_eq!(t.transition(id,ProcessState::Ready),Ok(()));
        assert_eq!(t.transition(id,ProcessState::Exited),Err(ProcessError::InvalidTransition));
    }
    #[test]
    fn wait_reports_running_child_then_reaps_exit_status() {
        let mut t=ProcessTable::new(); let p=t.create(None,1,2).unwrap();
        let c=t.create(Some(p),3,4).unwrap();
        assert_eq!(t.wait(p,Some(c)),Err(ProcessError::WouldBlock));
        t.exit(c,37).unwrap(); assert_eq!(t.wait(p,Some(c)),Ok((c,37)));
        assert_eq!(t.get(c),Err(ProcessError::InvalidProcess));
    }
    #[test]
    fn stale_generation_cannot_access_reused_slot() {
        let mut t=ProcessTable::new(); let old=t.create(None,1,2).unwrap();
        t.exit(old,0).unwrap(); t.reap(old).unwrap(); let new=t.create(None,3,4).unwrap();
        assert_eq!(old.slot,new.slot); assert_ne!(old.generation,new.generation);
        assert_eq!(t.get(old),Err(ProcessError::InvalidProcess)); assert!(t.get(new).is_ok());
    }
    #[test]
    fn exit_orphans_children_and_capacity_is_bounded() {
        let mut t=ProcessTable::new(); let p=t.create(None,1,2).unwrap();
        let c=t.create(Some(p),3,4).unwrap(); t.exit(p,0).unwrap();
        assert_eq!(t.get(c).unwrap().parent,None);
        for _ in 2..MAX_PROCESSES { t.create(None,1,2).unwrap(); }
        assert_eq!(t.create(None,1,2),Err(ProcessError::Full));
    }
}


#[cfg(test)]
mod handle_tests {
    use super::handle::{HandleError, HandleTable, ObjectKind, Rights, MAX_HANDLES};
    use super::process::ProcessId;

    fn process(slot: u16) -> ProcessId { ProcessId { slot, generation: 1 } }

    #[test]
    fn handle_lookup_enforces_owner_type_and_rights() {
        let mut table = HandleTable::new();
        let owner = process(0);
        let id = table.insert(owner, ObjectKind::File, 0x55, Rights::READ.union(Rights::WRITE)).unwrap();
        assert_eq!(table.get(owner, id, Some(ObjectKind::File), Rights::READ).unwrap().object_id, 0x55);
        assert_eq!(table.get(process(1), id, None, Rights::READ), Err(HandleError::WrongOwner));
        assert_eq!(table.get(owner, id, Some(ObjectKind::Device), Rights::READ), Err(HandleError::WrongType));
        assert_eq!(table.get(owner, id, None, Rights::EXECUTE), Err(HandleError::AccessDenied));
    }

    #[test]
    fn duplicate_can_only_reduce_rights_and_changes_owner() {
        let mut table = HandleTable::new();
        let a = process(0); let b = process(1);
        let source = table.insert(a, ObjectKind::Channel, 9, Rights::READ.union(Rights::WRITE).union(Rights::DUPLICATE)).unwrap();
        let copy = table.duplicate(a, source, b, Rights::READ).unwrap();
        assert_eq!(table.get(b, copy, Some(ObjectKind::Channel), Rights::READ).unwrap().object_id, 9);
        assert_eq!(table.get(b, copy, None, Rights::WRITE), Err(HandleError::AccessDenied));
        assert_eq!(table.get(a, copy, None, Rights::NONE), Err(HandleError::WrongOwner));
        assert_eq!(table.duplicate(a, source, b, Rights::ALL), Err(HandleError::AccessDenied));
    }

    #[test]
    fn close_invalidates_stale_generation_and_reuses_slot() {
        let mut table = HandleTable::new(); let owner = process(2);
        let old = table.insert(owner, ObjectKind::Event, 1, Rights::WAIT).unwrap();
        table.close(owner, old).unwrap();
        let new = table.insert(owner, ObjectKind::Event, 2, Rights::WAIT).unwrap();
        assert_eq!(old.slot, new.slot); assert_ne!(old.generation, new.generation);
        assert_eq!(table.get(owner, old, None, Rights::NONE), Err(HandleError::InvalidHandle));
    }

    #[test]
    fn handle_capacity_and_per_owner_count_are_bounded() {
        let mut table = HandleTable::new(); let owner = process(3);
        for i in 0..MAX_HANDLES { table.insert(owner, ObjectKind::Memory, i as u64, Rights::READ).unwrap(); }
        assert_eq!(table.open_count(owner), MAX_HANDLES);
        assert_eq!(table.insert(owner, ObjectKind::Memory, 0, Rights::READ), Err(HandleError::Full));
    }
}


#[cfg(test)]
mod vfs_tests {
    use super::vfs::{NodeKind, RamFs, VfsError, MAX_FILE_BYTES, MAX_NODES};

    #[test]
    fn creates_and_resolves_nested_directories_and_files() {
        let mut fs=RamFs::new();
        fs.create_dir(b"/system").unwrap();
        fs.create_dir(b"/system/bin").unwrap();
        let (id,kind)=fs.lookup(b"/system/bin").unwrap();
        assert_eq!(kind,NodeKind::Directory);
        assert_eq!(fs.lookup(b"/system").unwrap().1,NodeKind::Directory);
        assert_eq!(fs.node_count(),3);
        assert!(id.generation>0);
    }

    #[test]
    fn file_reads_and_writes_support_offsets_and_eof() {
        let mut fs=RamFs::new(); fs.create_file(b"/hello").unwrap();
        assert_eq!(fs.write(b"/hello",2,b"world"),Ok(5));
        let mut data=[0u8;8];
        assert_eq!(fs.read(b"/hello",0,&mut data),Ok(7));
        assert_eq!(&data[..7],b"\0\0world");
        assert_eq!(fs.read(b"/hello",7,&mut data),Ok(0));
    }

    #[test]
    fn rejects_traversal_invalid_names_and_non_absolute_paths() {
        let mut fs=RamFs::new();
        assert_eq!(fs.lookup(b"relative"),Err(VfsError::InvalidPath));
        assert_eq!(fs.lookup(b"/../escape"),Err(VfsError::InvalidPath));
        assert_eq!(fs.lookup(b"/a\0b"),Err(VfsError::InvalidPath));
        assert_eq!(fs.create_file(b"/this-name-is-far-too-long-for-a-node"),Err(VfsError::NameTooLong));
        assert_eq!(fs.create_file(b"/trailing/"),Err(VfsError::InvalidPath));
        assert_eq!(fs.create_dir(b"/"),Err(VfsError::InvalidPath));
    }

    #[test]
    fn enforces_directory_file_type_and_duplicate_rules() {
        let mut fs=RamFs::new(); fs.create_dir(b"/dir").unwrap();
        assert_eq!(fs.create_file(b"/dir"),Err(VfsError::AlreadyExists));
        assert_eq!(fs.create_file(b"/missing/file"),Err(VfsError::NotFound));
        assert_eq!(fs.create_file(b"/dir/file").unwrap().generation,1);
        let mut out=[0u8;4];
        assert_eq!(fs.read(b"/dir",0,&mut out),Err(VfsError::IsDirectory));
    }

    #[test]
    fn remove_requires_empty_directory_and_invalidates_stale_inode() {
        let mut fs=RamFs::new();
        let dir=fs.create_dir(b"/d").unwrap();
        let file=fs.create_file(b"/d/f").unwrap();
        assert_eq!(fs.remove(b"/d"),Err(VfsError::NotEmpty));
        fs.remove(b"/d/f").unwrap();
        assert_eq!(fs.kind_by_id(file),Err(VfsError::InvalidNode));
        assert_eq!(fs.lookup(b"/d/f"),Err(VfsError::NotFound));
        fs.remove(b"/d").unwrap();
        let replacement=fs.create_file(b"/new").unwrap();
        assert_eq!(replacement.slot,dir.slot);
        assert_ne!(replacement.generation,dir.generation);
        assert_eq!(fs.kind_by_id(dir),Err(VfsError::InvalidNode));
        assert_eq!(fs.kind_by_id(replacement),Ok(NodeKind::File));
    }

    #[test]
    fn file_size_and_filesystem_capacity_are_bounded() {
        let mut fs=RamFs::new(); fs.create_file(b"/f").unwrap();
        let full=[7u8;MAX_FILE_BYTES];
        assert_eq!(fs.write(b"/f",0,&full),Ok(MAX_FILE_BYTES));
        assert_eq!(fs.write(b"/f",MAX_FILE_BYTES,&[1]),Err(VfsError::FileTooLarge));
        for i in 1..(MAX_NODES-1) {
            let name=[b'/', b'x', b'0'+(i%10) as u8, b'a'+(i/10) as u8];
            let _=fs.create_file(&name);
        }
        assert!(fs.node_count()<=MAX_NODES);
    }
}


#[cfg(test)]
mod vfs_inode_tests {
    use super::vfs::{RamFs, VfsError};

    #[test]
    fn generation_safe_inode_io_and_removal_reject_stale_handles() {
        let mut fs = RamFs::new();
        let inode = fs.create_file(b"/capability-file").unwrap();
        assert_eq!(fs.write_node(inode, 0, b"gravity"), Ok(7));
        let mut bytes = [0u8; 7];
        assert_eq!(fs.read_node(inode, 0, &mut bytes), Ok(7));
        assert_eq!(&bytes, b"gravity");
        fs.remove_node(inode).unwrap();
        assert_eq!(fs.read_node(inode, 0, &mut bytes), Err(VfsError::InvalidNode));
        assert_eq!(fs.write_node(inode, 0, b"stale"), Err(VfsError::InvalidNode));
        assert_eq!(fs.remove_node(inode), Err(VfsError::InvalidNode));
    }
}



#[cfg(test)]
mod process_io_tests {
    use super::{
        handle::{HandleError, Rights, MAX_HANDLES},
        process::ProcessId,
        process_io::{ProcessIo, ProcessIoError},
        vfs::VfsError,
    };

    fn process(slot: u16) -> ProcessId {
        ProcessId { slot, generation: 1 }
    }

    #[test]
    fn process_owned_file_io_enforces_owner_and_reduced_duplicate_rights() {
        let owner = process(0);
        let recipient = process(1);
        let mut io = ProcessIo::new();
        let rights = Rights::READ.union(Rights::WRITE).union(Rights::DUPLICATE);
        let file = io.create_file(owner, b"/boot.log", rights).unwrap();

        assert_eq!(io.write(owner, file, 0, b"gravity"), Ok(7));
        let mut original = [0u8; 7];
        assert_eq!(io.read(owner, file, 0, &mut original), Ok(7));
        assert_eq!(&original, b"gravity");

        let mut denied = [0u8; 7];
        assert_eq!(
            io.read(recipient, file, 0, &mut denied),
            Err(ProcessIoError::Handle(HandleError::WrongOwner))
        );

        let shared = io.duplicate(owner, file, recipient, Rights::READ).unwrap();
        let mut copied = [0u8; 7];
        assert_eq!(io.read(recipient, shared, 0, &mut copied), Ok(7));
        assert_eq!(&copied, b"gravity");
        assert_eq!(
            io.write(recipient, shared, 0, b"tamper"),
            Err(ProcessIoError::Handle(HandleError::AccessDenied))
        );

        io.close(recipient, shared).unwrap();
        assert_eq!(
            io.read(recipient, shared, 0, &mut copied),
            Err(ProcessIoError::Handle(HandleError::InvalidHandle))
        );
        io.close(owner, file).unwrap();
        assert_eq!(io.open_count(owner), 0);
        assert_eq!(io.open_count(recipient), 0);
    }

    #[test]
    fn process_io_rejects_directory_open_and_rolls_back_inode_when_handles_are_full() {
        let owner = process(2);
        let mut io = ProcessIo::new();
        assert_eq!(
            io.open_file(owner, b"/", Rights::READ),
            Err(ProcessIoError::Vfs(VfsError::IsDirectory))
        );

        io.create_file(owner, b"/seed", Rights::READ).unwrap();
        for _ in 1..MAX_HANDLES {
            io.open_file(owner, b"/seed", Rights::READ).unwrap();
        }
        assert_eq!(io.open_count(owner), MAX_HANDLES);
        assert_eq!(
            io.create_file(owner, b"/rollback", Rights::READ),
            Err(ProcessIoError::Handle(HandleError::Full))
        );
        assert_eq!(
            io.open_file(owner, b"/rollback", Rights::READ),
            Err(ProcessIoError::Vfs(VfsError::NotFound))
        );
    }
}

#[path = "../../src/task_manager.rs"]
pub mod task_manager;

#[cfg(test)]
mod task_manager_tests {
    use super::process::{ProcessId, ProcessState};
    use super::task_manager::{TaskManager, TaskManagerError};

    #[test]
    fn scheduler_and_process_states_advance_together() {
        let mut manager = TaskManager::new();
        let parent = manager.spawn(None, 0x1000, 0x8000).unwrap();
        let child = manager.spawn(Some(parent), 0x2000, 0x9000).unwrap();
        assert_eq!(manager.get(parent).unwrap().state, ProcessState::Ready);
        assert_eq!(manager.schedule_next_process().unwrap(), Some(parent));
        assert_eq!(manager.get(parent).unwrap().state, ProcessState::Running);
        assert_eq!(manager.yield_current_process().unwrap(), Some(child));
        assert_eq!(manager.get(parent).unwrap().state, ProcessState::Ready);
        assert_eq!(manager.get(child).unwrap().state, ProcessState::Running);
    }

    #[test]
    fn blocking_waking_and_exiting_are_reflected_in_process_table() {
        let mut manager = TaskManager::new();
        let first = manager.spawn(None, 0x1000, 0x8000).unwrap();
        let second = manager.spawn(None, 0x2000, 0x9000).unwrap();
        assert_eq!(manager.schedule_next_process().unwrap(), Some(first));
        assert_eq!(manager.block_current().unwrap(), Some(second));
        assert_eq!(manager.get(first).unwrap().state, ProcessState::Blocked);
        assert_eq!(manager.get(second).unwrap().state, ProcessState::Running);
        manager.wake(first).unwrap();
        assert_eq!(manager.get(first).unwrap().state, ProcessState::Ready);
        assert_eq!(manager.exit_current_with_code(17).unwrap(), Some(first));
        assert_eq!(manager.get(second).unwrap().state, ProcessState::Exited);
        assert_eq!(manager.get(second).unwrap().exit_code, Some(17));
    }

    #[test]
    fn wait_reaps_child_and_invalidates_its_process_id() {
        let mut manager = TaskManager::new();
        let parent = manager.spawn(None, 0x1000, 0x8000).unwrap();
        let child = manager.spawn(Some(parent), 0x2000, 0x9000).unwrap();
        manager.schedule_next_process().unwrap();
        manager.yield_current_process().unwrap();
        manager.exit_current_with_code(23).unwrap();
        assert_eq!(manager.wait(parent, Some(child)).unwrap(), (child, 23));
        assert_eq!(manager.get(child), Err(TaskManagerError::Process(
            super::process::ProcessError::InvalidProcess
        )));
        assert_eq!(manager.active_processes(), 1);
    }

    #[test]
    fn unknown_process_cannot_be_woken() {
        let mut manager = TaskManager::new();
        let unknown = ProcessId { slot: 31, generation: 99 };
        assert_eq!(manager.wake(unknown), Err(TaskManagerError::MissingTask));
    }
}


#[cfg(test)]
mod runtime_process_integration_tests {
    use super::process::ProcessState;
    use super::scheduler::TaskId;
    use super::task_manager::TaskManager;

    #[test]
    fn live_runtime_scheduler_updates_process_metadata_and_exit_code() {
        let mut manager = TaskManager::new();
        let first_task = manager.create_runtime_task().unwrap();
        let second_task = manager.create_runtime_task().unwrap();
        let first_process = manager.process_for_task(first_task).unwrap();
        let second_process = manager.process_for_task(second_task).unwrap();

        assert_eq!(manager.runtime_schedule_next(), Some(first_task));
        assert_eq!(manager.get(first_process).unwrap().state, ProcessState::Running);
        assert_eq!(manager.runtime_yield_current(), Ok(Some(second_task)));
        assert_eq!(manager.get(first_process).unwrap().state, ProcessState::Ready);
        assert_eq!(manager.get(second_process).unwrap().state, ProcessState::Running);
        assert_eq!(manager.runtime_exit_current_with_code(42), Ok(Some(first_task)));
        let exited = manager.get(second_process).unwrap();
        assert_eq!(exited.state, ProcessState::Exited);
        assert_eq!(exited.exit_code, Some(42));
        assert_eq!(manager.runtime_current(), Some(TaskId(first_task.0)));
    }
}


#[cfg(test)]
mod task_manager_capacity_tests {
    use super::process::ProcessState;
    use super::task_manager::{TaskManager, TaskManagerError};
    use super::scheduler::MAX_TASKS;

    #[test]
    fn failed_spawn_when_scheduler_is_full_rolls_back_process_slot() {
        let mut manager = TaskManager::new();
        for index in 0..MAX_TASKS {
            manager.spawn(None, 0x1000 + index * 4, 0).unwrap();
        }
        assert_eq!(manager.active_processes(), MAX_TASKS);
        assert_eq!(
            manager.spawn(None, 0x9000, 0),
            Err(TaskManagerError::Scheduler(
                super::scheduler::SchedulerError::Full
            ))
        );
        assert_eq!(manager.active_processes(), MAX_TASKS);
        let first = manager.process_for_task(super::scheduler::TaskId(0)).unwrap();
        assert_eq!(manager.get(first).unwrap().state, ProcessState::Ready);
    }
}


#[cfg(test)]
mod fdt_node_discovery_tests {
    use super::fdt::{self, FdtError, FdtMappedNode, FdtNode, FdtRegion};
    use super::mmio::MmioRegion;
    use super::plic::PlicLayout;

    const BEGIN_NODE: u32 = 1;
    const END_NODE: u32 = 2;
    const PROP: u32 = 3;
    const END: u32 = 9;

    fn push_be32(out: &mut Vec<u8>, value: u32) {
        out.extend_from_slice(&value.to_be_bytes());
    }

    fn push_be64(out: &mut Vec<u8>, value: u64) {
        out.extend_from_slice(&value.to_be_bytes());
    }

    fn pad4(out: &mut Vec<u8>) {
        while out.len() % 4 != 0 { out.push(0); }
    }

    fn begin_node(out: &mut Vec<u8>, name: &[u8]) {
        push_be32(out, BEGIN_NODE);
        out.extend_from_slice(name);
        out.push(0);
        pad4(out);
    }

    fn property(out: &mut Vec<u8>, name_offset: u32, value: &[u8]) {
        push_be32(out, PROP);
        push_be32(out, value.len() as u32);
        push_be32(out, name_offset);
        out.extend_from_slice(value);
        pad4(out);
    }

    fn string_offset(strings: &[u8], name: &[u8]) -> u32 {
        strings.windows(name.len() + 1)
            .position(|window| window == [name, &[0]].concat())
            .expect("FDT property name exists") as u32
    }

    fn device_tree(
        parent_status: Option<&[u8]>,
        child_status: Option<&[u8]>,
        address_cells: u32,
        size_cells: u32,
        reg_cells: Option<&[u32]>,
        compatible: &[u8],
    ) -> Vec<u8> {
        let strings = b"#address-cells\0#size-cells\0compatible\0status\0reg\0";
        let address = string_offset(strings, b"#address-cells");
        let size = string_offset(strings, b"#size-cells");
        let compatible_name = string_offset(strings, b"compatible");
        let status = string_offset(strings, b"status");
        let reg = string_offset(strings, b"reg");

        let mut structure = Vec::new();
        begin_node(&mut structure, b"");
        property(&mut structure, address, &2u32.to_be_bytes());
        property(&mut structure, size, &1u32.to_be_bytes());
        begin_node(&mut structure, b"soc");
        property(&mut structure, address, &address_cells.to_be_bytes());
        property(&mut structure, size, &size_cells.to_be_bytes());
        if let Some(value) = parent_status { property(&mut structure, status, value); }
        begin_node(&mut structure, b"serial@1000");
        property(&mut structure, compatible_name, compatible);
        if let Some(value) = child_status { property(&mut structure, status, value); }
        if let Some(values) = reg_cells {
            let mut raw = Vec::new();
            for value in values { push_be32(&mut raw, *value); }
            property(&mut structure, reg, &raw);
        }
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);
        // An unrelated PCIe-like bus may use three address cells. Discovery
        // of the serial node must not reject this unselected bus.
        begin_node(&mut structure, b"pcie@30000000");
        property(&mut structure, address, &3u32.to_be_bytes());
        property(&mut structure, size, &2u32.to_be_bytes());
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END);

        const RESERVE_OFFSET: u32 = 40;
        const STRUCT_OFFSET: u32 = 56;
        let strings_offset = STRUCT_OFFSET + structure.len() as u32;
        let total_size = strings_offset + strings.len() as u32;
        let mut blob = Vec::with_capacity(total_size as usize);
        for value in [
            0xd00d_feed, total_size, STRUCT_OFFSET, strings_offset,
            RESERVE_OFFSET, 17, 16, 0, strings.len() as u32, structure.len() as u32,
        ] {
            push_be32(&mut blob, value);
        }
        push_be64(&mut blob, 0);
        push_be64(&mut blob, 0);
        blob.extend_from_slice(&structure);
        blob.extend_from_slice(strings);
        assert_eq!(blob.len(), total_size as usize);
        blob
    }

    #[test]
    fn compatible_node_returns_parent_bus_address_and_size() {
        let blob = device_tree(
            None, None, 1, 1, Some(&[0x1000, 0x100]), b"test,serial\0ns16550a\0",
        );
        assert_eq!(
            fdt::find_compatible_node(&blob, b"ns16550a"),
            Ok(Some(FdtNode {
                name: b"serial@1000",
                reg: Some(FdtRegion { bus_address: 0x1000, size: Some(0x100) }),
            }))
        );
    }

    #[test]
    fn compatible_node_reads_two_cell_64_bit_addresses() {
        let blob = device_tree(
            None, None, 2, 2,
            Some(&[1, 0x2345, 0, 0x100]),
            b"test,serial\0",
        );
        assert_eq!(
            fdt::find_compatible_node(&blob, b"test,serial"),
            Ok(Some(FdtNode {
                name: b"serial@1000",
                reg: Some(FdtRegion {
                    bus_address: 0x1_0000_2345,
                    size: Some(0x100),
                }),
            }))
        );
    }

    #[test]
    fn compatible_node_honours_disabled_ancestors_and_default_status() {
        let disabled = device_tree(
            Some(b"disabled\0"), Some(b"okay\0"), 1, 1,
            Some(&[0x1000, 0x100]), b"test,serial\0",
        );
        assert_eq!(fdt::find_compatible_node(&disabled, b"test,serial"), Ok(None));

        let enabled = device_tree(
            None, None, 1, 1, Some(&[0x1000, 0x100]), b"test,serial\0",
        );
        assert_eq!(
            fdt::find_compatible_node(&enabled, b"test,serial"),
            Ok(Some(FdtNode {
                name: b"serial@1000",
                reg: Some(FdtRegion { bus_address: 0x1000, size: Some(0x100) }),
            }))
        );
    }

    #[test]
    fn compatible_node_reports_missing_reg_and_zero_size_cells() {
        let missing = device_tree(None, None, 1, 1, None, b"test,serial\0");
        assert_eq!(
            fdt::find_compatible_node(&missing, b"test,serial"),
            Ok(Some(FdtNode { name: b"serial@1000", reg: None }))
        );

        let address_only = device_tree(
            None, None, 1, 0, Some(&[0x2000]), b"test,serial\0",
        );
        assert_eq!(
            fdt::find_compatible_node(&address_only, b"test,serial"),
            Ok(Some(FdtNode {
                name: b"serial@1000",
                reg: Some(FdtRegion { bus_address: 0x2000, size: None }),
            }))
        );
    }

    #[test]
    fn compatible_node_rejects_malformed_reg_and_compatible_lists() {
        let bad_reg = device_tree(
            None, None, 1, 1, Some(&[0x1000]), b"test,serial\0",
        );
        assert_eq!(
            fdt::find_compatible_node(&bad_reg, b"test,serial"),
            Err(FdtError::Cells)
        );

        let bad_compatible = device_tree(
            None, None, 1, 1, Some(&[0x1000, 0x100]), b"test,serial\0\0",
        );
        assert_eq!(
            fdt::find_compatible_node(&bad_compatible, b"test,serial"),
            Err(FdtError::Structure)
        );
    }
    fn mapped_device_tree(ranges_cells: Option<&[u32]>, reg_cells: &[u32]) -> Vec<u8> {
        let strings = b"#address-cells\0#size-cells\0compatible\0reg\0ranges\0";
        let address = string_offset(strings, b"#address-cells");
        let size = string_offset(strings, b"#size-cells");
        let compatible = string_offset(strings, b"compatible");
        let reg = string_offset(strings, b"reg");
        let ranges = string_offset(strings, b"ranges");

        let mut structure = Vec::new();
        begin_node(&mut structure, b"");
        property(&mut structure, address, &2u32.to_be_bytes());
        property(&mut structure, size, &1u32.to_be_bytes());
        begin_node(&mut structure, b"soc");
        property(&mut structure, address, &1u32.to_be_bytes());
        property(&mut structure, size, &1u32.to_be_bytes());
        if let Some(cells) = ranges_cells {
            let mut raw = Vec::new();
            for cell in cells { push_be32(&mut raw, *cell); }
            property(&mut structure, ranges, &raw);
        }
        begin_node(&mut structure, b"serial@1100");
        property(&mut structure, compatible, b"test,serial\0");
        let mut raw_reg = Vec::new();
        for cell in reg_cells { push_be32(&mut raw_reg, *cell); }
        property(&mut structure, reg, &raw_reg);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END);

        const RESERVE_OFFSET: u32 = 40;
        const STRUCT_OFFSET: u32 = 56;
        let strings_offset = STRUCT_OFFSET + structure.len() as u32;
        let total_size = strings_offset + strings.len() as u32;
        let mut blob = Vec::with_capacity(total_size as usize);
        for value in [
            0xd00d_feed, total_size, STRUCT_OFFSET, strings_offset,
            RESERVE_OFFSET, 17, 16, 0, strings.len() as u32, structure.len() as u32,
        ] {
            push_be32(&mut blob, value);
        }
        push_be64(&mut blob, 0);
        push_be64(&mut blob, 0);
        blob.extend_from_slice(&structure);
        blob.extend_from_slice(strings);
        assert_eq!(blob.len(), total_size as usize);
        blob
    }

    fn nested_mapped_device_tree() -> Vec<u8> {
        let strings = b"#address-cells\0#size-cells\0compatible\0reg\0ranges\0";
        let address = string_offset(strings, b"#address-cells");
        let size = string_offset(strings, b"#size-cells");
        let compatible = string_offset(strings, b"compatible");
        let reg = string_offset(strings, b"reg");
        let ranges = string_offset(strings, b"ranges");

        let mut structure = Vec::new();
        begin_node(&mut structure, b"");
        property(&mut structure, address, &2u32.to_be_bytes());
        property(&mut structure, size, &1u32.to_be_bytes());
        begin_node(&mut structure, b"soc");
        property(&mut structure, address, &1u32.to_be_bytes());
        property(&mut structure, size, &1u32.to_be_bytes());
        let mut soc_ranges = Vec::new();
        for cell in [0x2000, 0, 0x8000, 0x2000] { push_be32(&mut soc_ranges, cell); }
        property(&mut structure, ranges, &soc_ranges);
        begin_node(&mut structure, b"bridge@2000");
        property(&mut structure, address, &1u32.to_be_bytes());
        property(&mut structure, size, &1u32.to_be_bytes());
        let mut bridge_ranges = Vec::new();
        for cell in [0x1000, 0x2000, 0x1000] { push_be32(&mut bridge_ranges, cell); }
        property(&mut structure, ranges, &bridge_ranges);
        begin_node(&mut structure, b"serial@1100");
        property(&mut structure, compatible, b"test,serial\0");
        let mut raw_reg = Vec::new();
        for cell in [0x1100, 0x100] { push_be32(&mut raw_reg, cell); }
        property(&mut structure, reg, &raw_reg);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END);

        const RESERVE_OFFSET: u32 = 40;
        const STRUCT_OFFSET: u32 = 56;
        let strings_offset = STRUCT_OFFSET + structure.len() as u32;
        let total_size = strings_offset + strings.len() as u32;
        let mut blob = Vec::with_capacity(total_size as usize);
        for value in [
            0xd00d_feed, total_size, STRUCT_OFFSET, strings_offset,
            RESERVE_OFFSET, 17, 16, 0, strings.len() as u32, structure.len() as u32,
        ] {
            push_be32(&mut blob, value);
        }
        push_be64(&mut blob, 0);
        push_be64(&mut blob, 0);
        blob.extend_from_slice(&structure);
        blob.extend_from_slice(strings);
        assert_eq!(blob.len(), total_size as usize);
        blob
    }

    #[test]
    fn translated_node_treats_explicit_empty_ranges_as_identity() {
        let blob = mapped_device_tree(Some(&[]), &[0x1000, 0x100]);
        assert_eq!(
            fdt::find_compatible_node_translated(&blob, b"test,serial"),
            Ok(Some(FdtMappedNode {
                name: b"serial@1100",
                bus_reg: Some(FdtRegion { bus_address: 0x1000, size: Some(0x100) }),
                root_reg: Some(FdtRegion { bus_address: 0x1000, size: Some(0x100) }),
            }))
        );
    }

    #[test]
    fn translated_node_applies_child_to_parent_ranges_offset() {
        let blob = mapped_device_tree(
            Some(&[0x1000, 0, 0x8000, 0x1000]),
            &[0x1100, 0x100],
        );
        assert_eq!(
            fdt::find_compatible_node_translated(&blob, b"test,serial"),
            Ok(Some(FdtMappedNode {
                name: b"serial@1100",
                bus_reg: Some(FdtRegion { bus_address: 0x1100, size: Some(0x100) }),
                root_reg: Some(FdtRegion { bus_address: 0x8100, size: Some(0x100) }),
            }))
        );
    }

    #[test]
    fn translated_node_walks_multiple_ancestor_ranges() {
        let blob = nested_mapped_device_tree();
        let node = fdt::find_compatible_node_translated(&blob, b"test,serial")
            .unwrap().unwrap();
        assert_eq!(node.bus_reg, Some(FdtRegion { bus_address: 0x1100, size: Some(0x100) }));
        assert_eq!(node.root_reg, Some(FdtRegion { bus_address: 0x8100, size: Some(0x100) }));
    }

    #[test]
    fn translated_node_fails_closed_when_ranges_is_absent() {
        let blob = mapped_device_tree(None, &[0x1100, 0x100]);
        assert_eq!(
            fdt::find_compatible_node(&blob, b"test,serial").unwrap().unwrap().reg,
            Some(FdtRegion { bus_address: 0x1100, size: Some(0x100) })
        );
        assert_eq!(
            fdt::find_compatible_node_translated(&blob, b"test,serial"),
            Err(FdtError::Translation)
        );
    }

    #[test]
    fn translated_node_rejects_resources_outside_ranges_and_malformed_tuples() {
        let outside = mapped_device_tree(
            Some(&[0x1000, 0, 0x8000, 0x100]),
            &[0x10f0, 0x20],
        );
        assert_eq!(
            fdt::find_compatible_node_translated(&outside, b"test,serial"),
            Err(FdtError::Translation)
        );

        let malformed = mapped_device_tree(
            Some(&[0x1000, 0, 0x8000]),
            &[0x1100, 0x100],
        );
        assert_eq!(
            fdt::find_compatible_node_translated(&malformed, b"test,serial"),
            Err(FdtError::Cells)
        );
    }

    #[test]
    fn translated_node_rejects_ambiguous_overlapping_ranges() {
        let blob = mapped_device_tree(
            Some(&[
                0x1000, 0, 0x8000, 0x1000,
                0x1000, 0, 0x9000, 0x1000,
            ]),
            &[0x1100, 0x100],
        );
        assert_eq!(
            fdt::find_compatible_node_translated(&blob, b"test,serial"),
            Err(FdtError::Translation)
        );
    }
    #[test]
    fn translated_node_rejects_child_window_exceeding_one_cell_address_space() {
        let blob = mapped_device_tree(
            Some(&[0xffff_fff0, 0, 0, 0x20]),
            &[0xffff_fff0, 0x10],
        );
        assert_eq!(
            fdt::find_compatible_node_translated(&blob, b"test,serial"),
            Err(FdtError::Translation)
        );
    }

    #[test]
    fn translated_identity_rejects_resource_exceeding_child_address_width() {
        let blob = mapped_device_tree(
            Some(&[]),
            &[0xffff_fff0, 0x20],
        );
        assert_eq!(
            fdt::find_compatible_node_translated(&blob, b"test,serial"),
            Err(FdtError::Translation)
        );
    }

    #[test]
    fn translated_node_rejects_parent_window_u64_overflow() {
        let blob = mapped_device_tree(
            Some(&[0x1000, 0xffff_ffff, 0xffff_fff0, 0x20]),
            &[0x1000, 0x10],
        );
        assert_eq!(
            fdt::find_compatible_node_translated(&blob, b"test,serial"),
            Err(FdtError::Translation)
        );
    }

    fn plic_device_tree(
        extended_cells: &[u32],
        second_controller_cells: Option<u32>,
        plic_status: Option<&[u8]>,
        source_count: u32,
        compatible_list: &[u8],
    ) -> Vec<u8> {
        plic_device_tree_with_uart(
            extended_cells, second_controller_cells, plic_status, source_count,
            compatible_list, 4, &[10], true,
        )
    }

    fn plic_device_tree_with_uart(
        extended_cells: &[u32],
        second_controller_cells: Option<u32>,
        plic_status: Option<&[u8]>,
        source_count: u32,
        compatible_list: &[u8],
        uart_parent_phandle: u32,
        uart_interrupt_cells: &[u32],
        explicit_uart_parent: bool,
    ) -> Vec<u8> {
        let strings = b"#address-cells\0#size-cells\0compatible\0reg\0phandle\0#interrupt-cells\0interrupt-controller\0riscv,ndev\0interrupts-extended\0status\0device_type\0interrupt-parent\0interrupts\0";
        let address = string_offset(strings, b"#address-cells");
        let size = string_offset(strings, b"#size-cells");
        let compatible = string_offset(strings, b"compatible");
        let reg = string_offset(strings, b"reg");
        let phandle = string_offset(strings, b"phandle");
        let interrupt_cells = string_offset(strings, b"#interrupt-cells");
        let interrupt_controller = string_offset(strings, b"interrupt-controller");
        let ndev = string_offset(strings, b"riscv,ndev");
        let extended = string_offset(strings, b"interrupts-extended");
        let status = string_offset(strings, b"status");
        let device_type = string_offset(strings, b"device_type");
        let interrupt_parent = string_offset(strings, b"interrupt-parent");
        let interrupts = string_offset(strings, b"interrupts");

        let mut structure = Vec::new();
        begin_node(&mut structure, b"");
        property(&mut structure, address, &2u32.to_be_bytes());
        property(&mut structure, size, &2u32.to_be_bytes());
        begin_node(&mut structure, b"cpus");
        property(&mut structure, address, &1u32.to_be_bytes());
        property(&mut structure, size, &0u32.to_be_bytes());
        begin_node(&mut structure, b"cpu@0");
        property(&mut structure, device_type, b"cpu\0");
        property(&mut structure, reg, &0u32.to_be_bytes());
        begin_node(&mut structure, b"interrupt-controller");
        property(&mut structure, compatible, b"riscv,cpu-intc\0");
        property(&mut structure, phandle, &1u32.to_be_bytes());
        property(&mut structure, interrupt_cells, &1u32.to_be_bytes());
        property(&mut structure, interrupt_controller, &[]);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);
        begin_node(&mut structure, b"cpu@1");
        property(&mut structure, device_type, b"cpu\0");
        property(&mut structure, reg, &1u32.to_be_bytes());
        begin_node(&mut structure, b"interrupt-controller");
        property(&mut structure, compatible, b"riscv,cpu-intc\0");
        property(&mut structure, phandle, &2u32.to_be_bytes());
        if let Some(cells) = second_controller_cells {
            property(&mut structure, interrupt_cells, &cells.to_be_bytes());
        }
        property(&mut structure, interrupt_controller, &[]);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);

        begin_node(&mut structure, b"mswi@2000000");
        property(&mut structure, phandle, &3u32.to_be_bytes());
        property(&mut structure, interrupt_cells, &0u32.to_be_bytes());
        property(&mut structure, interrupt_controller, &[]);
        push_be32(&mut structure, END_NODE);

        begin_node(&mut structure, b"plic@c000000");
        property(&mut structure, compatible, compatible_list);
        property(&mut structure, phandle, &4u32.to_be_bytes());
        property(&mut structure, interrupt_cells, &1u32.to_be_bytes());
        property(&mut structure, interrupt_controller, &[]);
        let mut reg_cells = Vec::new();
        for value in [0, 0x0c00_0000, 0, 0x0060_0000] { push_be32(&mut reg_cells, value); }
        property(&mut structure, reg, &reg_cells);
        property(&mut structure, ndev, &source_count.to_be_bytes());
        let mut raw_extended = Vec::new();
        for value in extended_cells { push_be32(&mut raw_extended, *value); }
        property(&mut structure, extended, &raw_extended);
        if let Some(value) = plic_status { property(&mut structure, status, value); }
        push_be32(&mut structure, END_NODE);

        begin_node(&mut structure, b"soc");
        if !explicit_uart_parent {
            property(&mut structure, interrupt_parent, &uart_parent_phandle.to_be_bytes());
        }
        begin_node(&mut structure, b"serial@10000000");
        property(&mut structure, compatible, b"ns16550a\0");
        if explicit_uart_parent {
            property(&mut structure, interrupt_parent, &uart_parent_phandle.to_be_bytes());
        }
        let mut raw_interrupts = Vec::new();
        for value in uart_interrupt_cells { push_be32(&mut raw_interrupts, *value); }
        property(&mut structure, interrupts, &raw_interrupts);
        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END_NODE);

        push_be32(&mut structure, END_NODE);
        push_be32(&mut structure, END);

        const RESERVE_OFFSET: u32 = 40;
        const STRUCT_OFFSET: u32 = 56;
        let strings_offset = STRUCT_OFFSET + structure.len() as u32;
        let total_size = strings_offset + strings.len() as u32;
        let mut blob = Vec::with_capacity(total_size as usize);
        for value in [
            0xd00d_feed, total_size, STRUCT_OFFSET, strings_offset,
            RESERVE_OFFSET, 17, 16, 0, strings.len() as u32, structure.len() as u32,
        ] {
            push_be32(&mut blob, value);
        }
        push_be64(&mut blob, 0);
        push_be64(&mut blob, 0);
        blob.extend_from_slice(&structure);
        blob.extend_from_slice(strings);
        assert_eq!(blob.len(), total_size as usize);
        blob
    }

    #[test]
    fn plic_fdt_resolves_qemu_virt_resource_and_interrupt_contexts() {
        let blob = plic_device_tree(&[1, 11, 2, 9], Some(1), None, 95, b"sifive,plic-1.0.0\0riscv,plic0\0");
        let info = fdt::find_plic_info(&blob).unwrap().unwrap();
        assert_eq!(info.name, b"plic@c000000");
        assert_eq!(info.root_reg, FdtRegion {
            bus_address: 0x0c00_0000,
            size: Some(0x0060_0000),
        });
        assert_eq!(info.phandle, 4);
        assert_eq!(info.source_count, 95);
        assert_eq!(info.context_count, 2);
        assert_eq!(
            fdt::find_device_interrupt(&blob, b"ns16550a", info.phandle),
            Ok(Some(fdt::FdtDeviceInterrupt { controller_phandle: 4, source_id: 10 })),
        );

        let region = MmioRegion::from_translated_fdt_region(info.root_reg, 8, 4).unwrap();
        let layout = PlicLayout::new(region, info.source_count, info.context_count).unwrap();
        assert_eq!(layout.threshold_address(1), Ok(0x0c20_1000));
        assert_eq!(layout.claim_complete_address(1), Ok(0x0c20_1004));
    }

    #[test]
    fn uart_interrupt_parent_is_inherited_from_soc_bus() {
        let blob = plic_device_tree_with_uart(
            &[1, 11, 2, 9], Some(1), None, 95,
            b"sifive,plic-1.0.0\0", 4, &[10], false,
        );
        assert_eq!(
            fdt::find_device_interrupt(&blob, b"ns16550a", 4),
            Ok(Some(fdt::FdtDeviceInterrupt { controller_phandle: 4, source_id: 10 })),
        );
    }

    #[test]
    fn uart_interrupt_route_rejects_wrong_parent_and_bad_specifier_width() {
        let wrong_parent = plic_device_tree_with_uart(
            &[1, 11, 2, 9], Some(1), None, 95,
            b"sifive,plic-1.0.0\0", 3, &[10], true,
        );
        assert_eq!(
            fdt::find_device_interrupt(&wrong_parent, b"ns16550a", 4),
            Err(FdtError::Interrupts),
        );

        let two_cells = plic_device_tree_with_uart(
            &[1, 11, 2, 9], Some(1), None, 95,
            b"sifive,plic-1.0.0\0", 4, &[10, 1], true,
        );
        assert_eq!(
            fdt::find_device_interrupt(&two_cells, b"ns16550a", 4),
            Err(FdtError::Interrupts),
        );
    }

    #[test]
    fn uart_interrupt_route_rejects_unknown_parent_phandle() {
        let blob = plic_device_tree_with_uart(
            &[1, 11, 2, 9], Some(1), None, 95,
            b"sifive,plic-1.0.0\0", 99, &[10], true,
        );
        assert_eq!(
            fdt::find_device_interrupt(&blob, b"ns16550a", 4),
            Err(FdtError::Interrupts),
        );
    }

    #[test]
    fn plic_fdt_counts_opensbi_masked_machine_context() {
        let blob = plic_device_tree(
            &[1, u32::MAX, 1, 9],
            Some(1),
            None,
            95,
            b"sifive,plic-1.0.0\0riscv,plic0\0",
        );
        let info = fdt::find_plic_info(&blob).unwrap().unwrap();
        // OpenSBI masks M-mode IRQ 11 with 0xffffffff, but its register
        // context remains index 0; the S-mode context remains index 1.
        assert_eq!(info.context_count, 2);
    }

    #[test]
    fn plic_fdt_selects_smode_context_by_cpu_reg_hart_id() {
        let blob = plic_device_tree(
            &[1, 11, 1, 9, 2, 11, 2, 9],
            Some(1), None, 95, b"sifive,plic-1.0.0\0",
        );
        assert_eq!(fdt::find_plic_context_for_hart(&blob, 0),
            Ok(Some(fdt::FdtPlicContext { hart_id: 0, context_index: 1, cause: 9 })));
        assert_eq!(fdt::find_plic_context_for_hart(&blob, 1),
            Ok(Some(fdt::FdtPlicContext { hart_id: 1, context_index: 3, cause: 9 })));
        assert_eq!(fdt::find_plic_context_for_hart(&blob, 2), Ok(None));
    }

    #[test]
    fn plic_fdt_selects_smode_context_after_opensbi_masks_mmode_entry() {
        let blob = plic_device_tree(
            &[1, u32::MAX, 1, 9],
            Some(1), None, 95, b"sifive,plic-1.0.0\0",
        );
        assert_eq!(fdt::find_plic_context_for_hart(&blob, 0),
            Ok(Some(fdt::FdtPlicContext { hart_id: 0, context_index: 1, cause: 9 })));
    }

    #[test]
    fn plic_fdt_rejects_duplicate_smode_context_for_same_hart() {
        let blob = plic_device_tree(
            &[1, 9, 1, 9],
            Some(1), None, 95, b"sifive,plic-1.0.0\0",
        );
        assert_eq!(fdt::find_plic_context_for_hart(&blob, 0), Err(FdtError::Interrupts));
    }

    #[test]
    fn plic_fdt_keeps_context_order_when_boot_hart_has_no_smode_entry() {
        let blob = plic_device_tree(
            &[1, 11, 2, 9],
            Some(1), None, 95, b"sifive,plic-1.0.0\0",
        );
        assert_eq!(fdt::find_plic_context_for_hart(&blob, 0), Ok(None));
        assert_eq!(fdt::find_plic_context_for_hart(&blob, 1),
            Ok(Some(fdt::FdtPlicContext { hart_id: 1, context_index: 1, cause: 9 })));
    }

    #[test]
    fn plic_fdt_discovers_starfive_jh7110_compatible() {
        let blob = plic_device_tree(
            &[1, 11, 2, 9],
            Some(1),
            None,
            95,
            b"starfive,jh7110-plic\0",
        );
        let info = fdt::find_plic_info(&blob).unwrap().unwrap();
        assert_eq!(info.source_count, 95);
        assert_eq!(info.context_count, 2);
        assert_eq!(info.root_reg.bus_address, 0x0c00_0000);
    }

    #[test]
    fn plic_fdt_discovers_generic_riscv_compatible() {
        let blob = plic_device_tree(
            &[1, 11, 2, 9],
            Some(1),
            None,
            95,
            b"riscv,plic0\0",
        );
        let info = fdt::find_plic_info(&blob).unwrap().unwrap();
        assert_eq!(info.source_count, 95);
        assert_eq!(info.context_count, 2);
        assert_eq!(info.root_reg.size, Some(0x0060_0000));
    }

    #[test]
    fn plic_fdt_rejects_unknown_interrupt_controller_phandle() {
        let blob = plic_device_tree(&[1, 11, 99, 9], Some(1), None, 95, b"sifive,plic-1.0.0\0riscv,plic0\0");
        assert_eq!(fdt::find_plic_info(&blob), Err(FdtError::Interrupts));
    }

    #[test]
    fn plic_fdt_rejects_interrupt_controller_without_interrupt_cells() {
        let blob = plic_device_tree(&[1, 11, 2, 9], None, None, 95, b"sifive,plic-1.0.0\0riscv,plic0\0");
        assert_eq!(fdt::find_plic_info(&blob), Err(FdtError::Interrupts));
    }

    #[test]
    fn plic_fdt_skips_disabled_controller_node() {
        let blob = plic_device_tree(&[1, 11, 2, 9], Some(1), Some(b"disabled\0"), 95, b"sifive,plic-1.0.0\0riscv,plic0\0");
        assert_eq!(fdt::find_plic_info(&blob), Ok(None));
    }

    #[test]
    fn plic_fdt_rejects_non_external_interrupt_causes() {
        let invalid_machine = plic_device_tree(
            &[1, 3, 2, 9],
            Some(1),
            None,
            95,
            b"sifive,plic-1.0.0\0",
        );
        assert_eq!(fdt::find_plic_info(&invalid_machine), Err(FdtError::Interrupts));

        let invalid_supervisor = plic_device_tree(
            &[1, 11, 2, 3],
            Some(1),
            None,
            95,
            b"sifive,plic-1.0.0\0",
        );
        assert_eq!(fdt::find_plic_info(&invalid_supervisor), Err(FdtError::Interrupts));
    }

    #[test]
    fn plic_fdt_rejects_zero_cell_target_interrupt_controller() {
        let blob = plic_device_tree(
            &[3, 11],
            Some(1),
            None,
            95,
            b"sifive,plic-1.0.0\0",
        );
        assert_eq!(fdt::find_plic_info(&blob), Err(FdtError::Interrupts));
    }

    #[test]
    fn plic_fdt_rejects_multi_cell_cpu_interrupt_specifiers() {
        let blob = plic_device_tree(
            &[1, 11, 2, 9, 0],
            Some(2),
            None,
            95,
            b"sifive,plic-1.0.0\0",
        );
        assert_eq!(fdt::find_plic_info(&blob), Err(FdtError::Interrupts));
    }

    #[test]
    fn plic_fdt_rejects_malformed_context_list_and_source_count() {
        let truncated = plic_device_tree(&[1, 11, 2], Some(1), None, 95, b"sifive,plic-1.0.0\0riscv,plic0\0");
        assert_eq!(fdt::find_plic_info(&truncated), Err(FdtError::Interrupts));
        let invalid_sources = plic_device_tree(&[1, 11, 2, 9], Some(1), None, 1024, b"sifive,plic-1.0.0\0riscv,plic0\0");
        assert_eq!(fdt::find_plic_info(&invalid_sources), Err(FdtError::Interrupts));
    }

}


#[cfg(test)]
mod mmio_tests {
    use super::{fdt::FdtRegion, mmio::{MmioError, MmioRegion}};

    fn translated_region(base: u64, size: Option<u64>) -> FdtRegion {
        FdtRegion { bus_address: base, size }
    }

    #[test]
    fn mmio_region_accepts_translated_window_and_bounds_register_access() {
        let region = MmioRegion::from_translated_fdt_region(
            translated_region(0x1000, Some(0x100)), 4, 4,
        ).unwrap();
        assert_eq!(region.base(), 0x1000);
        assert_eq!(region.size(), 0x100);
        assert_eq!(region.end(), 0x1100);
        assert_eq!(region.alignment(), 4);
        assert_eq!(region.register_address(0, 4), Ok(0x1000));
        assert_eq!(region.register_address(0xfc, 4), Ok(0x10fc));
    }

    #[test]
    fn mmio_region_rejects_unknown_empty_and_short_resources() {
        assert_eq!(
            MmioRegion::from_translated_fdt_region(translated_region(0x1000, None), 4, 4),
            Err(MmioError::UnknownSize),
        );
        assert_eq!(
            MmioRegion::new(0x1000, 0, 4, 4),
            Err(MmioError::Empty),
        );
        assert_eq!(
            MmioRegion::new(0x1000, 3, 4, 4),
            Err(MmioError::TooSmall),
        );
        assert_eq!(
            MmioRegion::new(0x1000, 4, 0, 4),
            Err(MmioError::InvalidMinimumSize),
        );
    }

    #[test]
    fn mmio_region_requires_power_of_two_alignment_and_aligned_base() {
        assert_eq!(
            MmioRegion::new(0x1000, 0x100, 4, 0),
            Err(MmioError::InvalidAlignment),
        );
        assert_eq!(
            MmioRegion::new(0x1000, 0x100, 4, 3),
            Err(MmioError::InvalidAlignment),
        );
        assert_eq!(
            MmioRegion::new(0x1002, 0x100, 4, 4),
            Err(MmioError::MisalignedBase),
        );
    }

    #[test]
    fn mmio_region_rejects_exclusive_end_overflow() {
        assert_eq!(
            MmioRegion::new(u64::MAX - 3, 4, 4, 1),
            Err(MmioError::AddressOverflow),
        );
    }

    #[test]
    fn mmio_register_access_requires_supported_width_and_natural_alignment() {
        let region = MmioRegion::new(0x1000, 0x100, 4, 1).unwrap();
        assert_eq!(
            region.register_address(0, 3),
            Err(MmioError::UnsupportedAccessWidth),
        );
        assert_eq!(
            region.register_address(2, 4),
            Err(MmioError::MisalignedOffset),
        );
        assert_eq!(
            region.register_address(0, 8),
            Ok(0x1000),
        );
    }

    #[test]
    fn mmio_register_access_must_fit_entirely_inside_window() {
        let region = MmioRegion::new(0x1000, 0x100, 4, 4).unwrap();
        assert_eq!(
            region.register_address(0x100, 4),
            Err(MmioError::OutOfBounds),
        );
        assert_eq!(
            region.register_address(0xff, 4),
            Err(MmioError::OutOfBounds),
        );
        assert_eq!(
            region.register_address(u64::MAX, 8),
            Err(MmioError::OutOfBounds),
        );
    }

    #[test]
    fn mmio_region_contains_only_nonempty_nonoverflowing_subranges() {
        let region = MmioRegion::new(0x1000, 0x100, 4, 4).unwrap();
        assert!(region.contains_range(0x1000, 4));
        assert!(region.contains_range(0x10fc, 4));
        assert!(!region.contains_range(0x10fc, 8));
        assert!(!region.contains_range(0x1000, 0));
        assert!(!region.contains_range(u64::MAX - 1, 8));
    }
}


#[cfg(test)]
mod integrated_kernel_contract_tests {
    use super::{
        handle::{HandleError, HandleTable, ObjectKind, Rights},
        ipc::{IpcError, MailboxSet},
        process::{ProcessError, ProcessId, ProcessState, ProcessTable},
        scheduler::{TaskId, MAX_TASKS},
        task_manager::{TaskManager, TaskManagerError},
        vfs::{NodeKind, RamFs, VfsError},
        process_io::{ProcessIo, ProcessIoError},
    };

    #[test]
    fn process_exit_wait_reap_and_generation_prevent_stale_pid_reuse() {
        let mut table = ProcessTable::new();
        let parent = table.create(None, 0x1000, 0x9000).unwrap();
        let child = table.create(Some(parent), 0x2000, 0xa000).unwrap();
        table.transition(child, ProcessState::Running).unwrap();
        table.exit(child, 23).unwrap();
        assert_eq!(table.wait(parent, Some(child)), Ok((child, 23)));
        assert_eq!(table.get(child), Err(ProcessError::InvalidProcess));

        let replacement = table.create(Some(parent), 0x3000, 0xb000).unwrap();
        assert_eq!(replacement.slot, child.slot);
        assert_ne!(replacement.generation, child.generation);
        assert_eq!(table.get(child), Err(ProcessError::InvalidProcess));
    }

    #[test]
    fn task_manager_keeps_process_and_scheduler_states_in_sync() {
        let mut manager = TaskManager::new();
        let parent = manager.spawn(None, 0x1000, 0x9000).unwrap();
        assert_eq!(manager.schedule_next_process(), Ok(Some(parent)));

        let child = manager.spawn(Some(parent), 0x2000, 0xa000).unwrap();
        assert_eq!(manager.schedule_next_process(), Ok(Some(child)));
        assert_eq!(manager.get(parent).unwrap().state, ProcessState::Ready);
        assert_eq!(manager.get(child).unwrap().state, ProcessState::Running);

        assert_eq!(manager.block_current(), Ok(Some(parent)));
        assert_eq!(manager.get(child).unwrap().state, ProcessState::Blocked);
        assert_eq!(manager.get(parent).unwrap().state, ProcessState::Running);
        manager.wake(child).unwrap();
        assert_eq!(manager.schedule_next_process(), Ok(Some(child)));

        assert_eq!(manager.exit_current_with_code(7), Ok(Some(parent)));
        assert_eq!(manager.get(child).unwrap().state, ProcessState::Exited);
        assert_eq!(manager.wait(parent, Some(child)), Ok((child, 7)));
        assert_eq!(manager.get(child), Err(TaskManagerError::Process(ProcessError::InvalidProcess)));
    }

    #[test]
    fn process_handles_enforce_owner_type_rights_and_generation() {
        let owner = ProcessId { slot: 1, generation: 4 };
        let other = ProcessId { slot: 2, generation: 9 };
        let mut handles = HandleTable::new();
        let rights = Rights::READ.union(Rights::DUPLICATE);
        let original = handles.insert(owner, ObjectKind::File, 0x55, rights).unwrap();

        assert_eq!(handles.get(owner, original, Some(ObjectKind::File), Rights::READ).unwrap().object_id, 0x55);
        assert_eq!(handles.get(other, original, None, Rights::NONE), Err(HandleError::WrongOwner));
        assert_eq!(handles.get(owner, original, Some(ObjectKind::Device), Rights::NONE), Err(HandleError::WrongType));
        assert_eq!(handles.get(owner, original, None, Rights::WRITE), Err(HandleError::AccessDenied));

        let duplicate = handles.duplicate(owner, original, other, Rights::READ).unwrap();
        assert_eq!(handles.get(other, duplicate, Some(ObjectKind::File), Rights::READ).unwrap().object_id, 0x55);
        assert_eq!(handles.get(other, duplicate, None, Rights::DUPLICATE), Err(HandleError::AccessDenied));
        handles.close(owner, original).unwrap();
        assert_eq!(handles.get(owner, original, None, Rights::NONE), Err(HandleError::InvalidHandle));
        assert_eq!(handles.open_count(other), 1);
    }

    #[test]
    fn ram_vfs_supports_file_io_and_rejects_stale_inode_handles() {
        let mut fs = RamFs::new();
        let directory = fs.create_dir(b"/sys").unwrap();
        let file = fs.create_file(b"/sys/config").unwrap();
        assert_eq!(fs.kind_by_id(directory), Ok(NodeKind::Directory));
        assert_eq!(fs.write_node(file, 0, b"gravity").unwrap(), 7);
        let mut bytes = [0u8; 8];
        assert_eq!(fs.read(b"/sys/config", 0, &mut bytes).unwrap(), 7);
        assert_eq!(&bytes[..7], b"gravity");
        assert_eq!(fs.lookup(b"/sys/config").unwrap(), (file, NodeKind::File));
        assert_eq!(fs.remove_node(file), Ok(()));
        assert_eq!(fs.read_node(file, 0, &mut bytes), Err(VfsError::InvalidNode));

        let replacement = fs.create_file(b"/sys/config").unwrap();
        assert_eq!(replacement.slot, file.slot);
        assert_ne!(replacement.generation, file.generation);
        assert_eq!(fs.read_node(file, 0, &mut bytes), Err(VfsError::InvalidNode));
        assert_eq!(fs.lookup(b"/../sys"), Err(VfsError::InvalidPath));
    }

 
    #[test]
    fn process_exit_closes_all_owned_file_capabilities_and_invalidates_handles() {
        let owner = ProcessId { slot: 4, generation: 2 };
        let other = ProcessId { slot: 5, generation: 7 };
        let mut io = ProcessIo::new();
        let rights = Rights::READ.union(Rights::WRITE).union(Rights::DUPLICATE);
        let first = io.create_file(owner, b"/owner-a", rights).unwrap();
        let second = io.create_file(owner, b"/owner-b", rights).unwrap();
        let foreign = io.create_file(other, b"/foreign", rights).unwrap();
        assert_eq!(io.open_count(owner), 2);
        assert_eq!(io.open_count(other), 1);

        assert_eq!(io.close_all(owner), 2);
        assert_eq!(io.open_count(owner), 0);
        assert_eq!(io.open_count(other), 1);
        let mut bytes = [0u8; 4];
        assert_eq!(io.read(owner, first, 0, &mut bytes),
            Err(ProcessIoError::Handle(HandleError::InvalidHandle)));
        assert_eq!(io.read(owner, second, 0, &mut bytes),
            Err(ProcessIoError::Handle(HandleError::InvalidHandle)));
        assert_eq!(io.close(other, foreign), Ok(()));
        assert_eq!(io.close_all(owner), 0);
    }

    #[test]
    fn task_mailboxes_preserve_fifo_and_reject_overflow() {
        let mut mailboxes = MailboxSet::new();
        let sender = TaskId(1);
        let receiver = TaskId(2);
        for payload in 0..8 {
            mailboxes.send(sender, receiver, payload).unwrap();
        }
        assert_eq!(mailboxes.send(sender, receiver, 8), Err(IpcError::QueueFull));
        for payload in 0..8 {
            let message = mailboxes.receive(receiver).unwrap().unwrap();
            assert_eq!(message.sender, sender);
            assert_eq!(message.payload, payload);
        }
        assert_eq!(mailboxes.receive(receiver), Ok(None));
        assert_eq!(mailboxes.send(TaskId(MAX_TASKS), receiver, 1), Err(IpcError::InvalidTask));
    }
}
