//! Pure Sv39 MMIO page-range planning shared by the kernel mapper and host tests.
//!
//! Identity-mapped device resources are supported throughout the lower
//! canonical Sv39 virtual-address half (0..2^38), subject to the kernel's
//! bounded intermediate-page-table pool.

pub const PAGE_SIZE: u64 = 4096;
pub const LEVEL1_SPAN: u64 = 2 * 1024 * 1024;
pub const SV39_LOW_WINDOW_END: u64 = 1 << 38;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum MmioMapPlanError {
    Empty,
    AddressOverflow,
    OutsideLowWindow,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct MmioMapPlan {
    /// Sv39 root-page-table slot (VPN[2]).
    pub root_index: usize,
    pub page_start: u64,
    pub page_end: u64,
    /// Global 2 MiB table indexes, useful for diagnostics and host tests.
    pub first_level1_index: usize,
    pub last_level1_index: usize,
    pub page_count: usize,
    pub table_count: usize,
}

/// Round a checked physical resource out to 4 KiB pages and identify the
/// 2 MiB Sv39 level-0 tables needed for an identity mapping.
pub fn plan(base: u64, size: u64) -> Result<MmioMapPlan, MmioMapPlanError> {
    if size == 0 {
        return Err(MmioMapPlanError::Empty);
    }
    let end = base.checked_add(size).ok_or(MmioMapPlanError::AddressOverflow)?;
    let page_start = base & !(PAGE_SIZE - 1);
    let rounded_end = end.checked_add(PAGE_SIZE - 1)
        .ok_or(MmioMapPlanError::AddressOverflow)? & !(PAGE_SIZE - 1);

    if page_start >= SV39_LOW_WINDOW_END
        || rounded_end > SV39_LOW_WINDOW_END
        || page_start >= rounded_end
    {
        return Err(MmioMapPlanError::OutsideLowWindow);
    }

    let root_index = usize::try_from(page_start >> 30)
        .map_err(|_| MmioMapPlanError::OutsideLowWindow)?;
    let first_level1_index = usize::try_from(page_start / LEVEL1_SPAN)
        .map_err(|_| MmioMapPlanError::OutsideLowWindow)?;
    let last_level1_index = usize::try_from((rounded_end - 1) / LEVEL1_SPAN)
        .map_err(|_| MmioMapPlanError::OutsideLowWindow)?;
    let page_count = usize::try_from((rounded_end - page_start) / PAGE_SIZE)
        .map_err(|_| MmioMapPlanError::AddressOverflow)?;

    Ok(MmioMapPlan {
        root_index,
        page_start,
        page_end: rounded_end,
        first_level1_index,
        last_level1_index,
        page_count,
        table_count: last_level1_index - first_level1_index + 1,
    })
}


pub const SPARSE_TABLE_POOL_CAPACITY: usize = 8;
const UNUSED_TABLE_SLOT: usize = usize::MAX;
const SV39_ROOT_ENTRIES: usize = 512;
const SV39_LEVEL1_ENTRIES: usize = 512;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SparseTablePlanError {
    InvalidPlan,
    InvalidInventory,
    PoolExhausted,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct RootTableReservation {
    pub slot: usize,
    pub root_index: usize,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Level0TableReservation {
    pub slot: usize,
    pub root_index: usize,
    pub level1_index: usize,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct SparseTableReservations {
    pub roots: [RootTableReservation; SPARSE_TABLE_POOL_CAPACITY],
    pub root_count: usize,
    pub level0: [Level0TableReservation; SPARSE_TABLE_POOL_CAPACITY],
    pub level0_count: usize,
}

/// Preflight every sparse Sv39 table slot required by a mapping before the VM
/// mutates a page table. Existing inventories are read-only; on any error no
/// reservation is returned and callers can leave all PTEs untouched.
pub fn reserve_sparse_tables(
    plan: &MmioMapPlan,
    existing_roots: &[usize],
    existing_keys: &[(usize, usize)],
) -> Result<SparseTableReservations, SparseTablePlanError> {
    if existing_roots.len() != SPARSE_TABLE_POOL_CAPACITY
        || existing_keys.len() != SPARSE_TABLE_POOL_CAPACITY
        || plan.page_start >= plan.page_end
        || plan.page_start % PAGE_SIZE != 0
        || plan.page_end % PAGE_SIZE != 0
        || plan.page_end > SV39_LOW_WINDOW_END
    {
        return Err(SparseTablePlanError::InvalidPlan);
    }

    let expected_root = usize::try_from(plan.page_start >> 30)
        .map_err(|_| SparseTablePlanError::InvalidPlan)?;
    let expected_first = usize::try_from(plan.page_start / LEVEL1_SPAN)
        .map_err(|_| SparseTablePlanError::InvalidPlan)?;
    let expected_last = usize::try_from((plan.page_end - 1) / LEVEL1_SPAN)
        .map_err(|_| SparseTablePlanError::InvalidPlan)?;
    let expected_pages = usize::try_from((plan.page_end - plan.page_start) / PAGE_SIZE)
        .map_err(|_| SparseTablePlanError::InvalidPlan)?;
    if plan.root_index != expected_root
        || plan.first_level1_index != expected_first
        || plan.last_level1_index != expected_last
        || plan.page_count != expected_pages
        || plan.table_count != expected_last - expected_first + 1
    {
        return Err(SparseTablePlanError::InvalidPlan);
    }

    for slot in 0..SPARSE_TABLE_POOL_CAPACITY {
        let root = existing_roots[slot];
        if root != UNUSED_TABLE_SLOT {
            if root >= (SV39_LOW_WINDOW_END >> 30) as usize
                || existing_roots[..slot].contains(&root)
            {
                return Err(SparseTablePlanError::InvalidInventory);
            }
        }

        let key = existing_keys[slot];
        let empty = key == (UNUSED_TABLE_SLOT, UNUSED_TABLE_SLOT);
        if !empty {
            if key.0 == UNUSED_TABLE_SLOT
                || key.1 == UNUSED_TABLE_SLOT
                || key.0 >= (SV39_LOW_WINDOW_END >> 30) as usize
                || key.1 >= SV39_LEVEL1_ENTRIES
                || !existing_roots.contains(&key.0)
                || existing_keys[..slot].contains(&key)
            {
                return Err(SparseTablePlanError::InvalidInventory);
            }
        }
    }

    const EMPTY_ROOT: RootTableReservation = RootTableReservation {
        slot: UNUSED_TABLE_SLOT,
        root_index: UNUSED_TABLE_SLOT,
    };
    const EMPTY_LEVEL0: Level0TableReservation = Level0TableReservation {
        slot: UNUSED_TABLE_SLOT,
        root_index: UNUSED_TABLE_SLOT,
        level1_index: UNUSED_TABLE_SLOT,
    };
    let mut reservations = SparseTableReservations {
        roots: [EMPTY_ROOT; SPARSE_TABLE_POOL_CAPACITY],
        root_count: 0,
        level0: [EMPTY_LEVEL0; SPARSE_TABLE_POOL_CAPACITY],
        level0_count: 0,
    };

    let mut reserved_root_slots = [false; SPARSE_TABLE_POOL_CAPACITY];
    let last_root = usize::try_from((plan.page_end - 1) >> 30)
        .map_err(|_| SparseTablePlanError::InvalidPlan)?;
    for root_index in plan.root_index..=last_root {
        if existing_roots.contains(&root_index) {
            continue;
        }
        let slot = (0..SPARSE_TABLE_POOL_CAPACITY)
            .find(|&candidate| {
                existing_roots[candidate] == UNUSED_TABLE_SLOT
                    && !reserved_root_slots[candidate]
            })
            .ok_or(SparseTablePlanError::PoolExhausted)?;
        reserved_root_slots[slot] = true;
        reservations.roots[reservations.root_count] = RootTableReservation { slot, root_index };
        reservations.root_count += 1;
    }

    let mut reserved_level0_slots = [false; SPARSE_TABLE_POOL_CAPACITY];
    for global_index in plan.first_level1_index..=plan.last_level1_index {
        let key = (
            global_index / SV39_ROOT_ENTRIES,
            global_index % SV39_ROOT_ENTRIES,
        );
        if existing_keys.contains(&key) {
            continue;
        }
        let slot = (0..SPARSE_TABLE_POOL_CAPACITY)
            .find(|&candidate| {
                existing_keys[candidate] == (UNUSED_TABLE_SLOT, UNUSED_TABLE_SLOT)
                    && !reserved_level0_slots[candidate]
            })
            .ok_or(SparseTablePlanError::PoolExhausted)?;
        reserved_level0_slots[slot] = true;
        reservations.level0[reservations.level0_count] = Level0TableReservation {
            slot,
            root_index: key.0,
            level1_index: key.1,
        };
        reservations.level0_count += 1;
    }

    Ok(reservations)
}

#[cfg(test)]
mod tests {
    use super::{plan, MmioMapPlanError};

    #[test]
    fn qemu_virt_plic_uses_three_level0_tables() {
        let plan = plan(0x0c00_0000, 0x0060_0000).unwrap();
        assert_eq!(plan.root_index, 0);
        assert_eq!(plan.page_start, 0x0c00_0000);
        assert_eq!(plan.page_end, 0x0c60_0000);
        assert_eq!(plan.first_level1_index, 96);
        assert_eq!(plan.last_level1_index, 98);
        assert_eq!(plan.page_count, 1536);
        assert_eq!(plan.table_count, 3);
    }

    #[test]
    fn qemu_virt_uart_uses_one_page() {
        let plan = plan(0x1000_0000, 0x100).unwrap();
        assert_eq!(plan.root_index, 0);
        assert_eq!(plan.page_start, 0x1000_0000);
        assert_eq!(plan.page_end, 0x1000_1000);
        assert_eq!(plan.first_level1_index, 128);
        assert_eq!(plan.last_level1_index, 128);
        assert_eq!(plan.page_count, 1);
        assert_eq!(plan.table_count, 1);
    }

    #[test]
    fn high_physical_resource_inside_sv39_low_half_is_supported() {
        // Representative high MMIO window (well above the first GiB).
        let plan = plan(0x0fd8_0000_00, 0x0040_0000).unwrap();
        assert_eq!(plan.root_index, 63);
        assert_eq!(plan.page_start, 0x0fd8_0000_00);
        assert_eq!(plan.page_count, 1024);
    }

    #[test]
    fn resource_crossing_a_one_gib_root_boundary_is_planned() {
        let plan = plan(0x3fff_f000, 0x3000).unwrap();
        assert_eq!(plan.root_index, 0);
        assert_eq!(plan.page_start, 0x3fff_f000);
        assert_eq!(plan.page_end, 0x4000_2000);
        assert_eq!(plan.first_level1_index, 511);
        assert_eq!(plan.last_level1_index, 512);
        assert_eq!(plan.table_count, 2);
    }

    #[test]
    fn unaligned_register_window_maps_only_its_covering_page() {
        let plan = plan(0x1000_0004, 0x100).unwrap();
        assert_eq!(plan.page_start, 0x1000_0000);
        assert_eq!(plan.page_end, 0x1000_1000);
        assert_eq!(plan.page_count, 1);
    }

    #[test]
    fn overflowing_resource_is_rejected() {
        assert_eq!(
            plan(u64::MAX - 0x7ff, 0x1000),
            Err(MmioMapPlanError::AddressOverflow),
        );
    }

    #[test]
    fn resource_outside_sv39_low_canonical_window_is_rejected() {
        assert_eq!(
            plan(0x4000_0000_0000, 0x1000),
            Err(MmioMapPlanError::OutsideLowWindow),
        );
    }
}


#[cfg(test)]
mod sparse_table_tests {
    use super::*;

    const EMPTY_ROOTS: [usize; SPARSE_TABLE_POOL_CAPACITY] = [usize::MAX; SPARSE_TABLE_POOL_CAPACITY];
    const EMPTY_KEYS: [(usize, usize); SPARSE_TABLE_POOL_CAPACITY] =
        [(usize::MAX, usize::MAX); SPARSE_TABLE_POOL_CAPACITY];

    #[test]
    fn preflight_reserves_every_root_and_level0_table_across_a_root_boundary() {
        let plan = plan(0x3fff_f000, 0x3000).unwrap();
        let reservations = reserve_sparse_tables(&plan, &EMPTY_ROOTS, &EMPTY_KEYS).unwrap();

        assert_eq!(reservations.root_count, 2);
        assert_eq!(reservations.roots[0].root_index, 0);
        assert_eq!(reservations.roots[1].root_index, 1);
        assert_eq!(reservations.level0_count, 2);
        assert_eq!(
            (reservations.level0[0].root_index, reservations.level0[0].level1_index),
            (0, 511)
        );
        assert_eq!(
            (reservations.level0[1].root_index, reservations.level0[1].level1_index),
            (1, 0)
        );
    }

    #[test]
    fn preflight_reuses_existing_root_and_level0_tables() {
        let mut roots = EMPTY_ROOTS;
        roots[4] = 0;
        let mut keys = EMPTY_KEYS;
        keys[6] = (0, 128);

        let plan = plan(0x1000_0000, 0x100).unwrap();
        let reservations = reserve_sparse_tables(&plan, &roots, &keys).unwrap();

        assert_eq!(reservations.root_count, 0);
        assert_eq!(reservations.level0_count, 0);
    }

    #[test]
    fn root_pool_exhaustion_is_reported_before_any_inventory_mutation() {
        let roots = [0, 1, 2, 3, 4, 5, 6, 7];
        let keys = EMPTY_KEYS;
        let plan = plan(0x2_0000_0000, 0x1000).unwrap();

        assert_eq!(
            reserve_sparse_tables(&plan, &roots, &keys),
            Err(SparseTablePlanError::PoolExhausted)
        );
        assert_eq!(roots, [0, 1, 2, 3, 4, 5, 6, 7]);
        assert_eq!(keys, EMPTY_KEYS);
    }

    #[test]
    fn level0_pool_exhaustion_is_reported_before_any_inventory_mutation() {
        let mut roots = EMPTY_ROOTS;
        roots[0] = 0;
        let keys = [
            (0, 0), (0, 1), (0, 2), (0, 3),
            (0, 4), (0, 5), (0, 6), (0, 7),
        ];
        let plan = plan(0x1000_0000, 0x100).unwrap();

        assert_eq!(
            reserve_sparse_tables(&plan, &roots, &keys),
            Err(SparseTablePlanError::PoolExhausted)
        );
    }

    #[test]
    fn duplicate_or_orphan_table_inventory_is_rejected() {
        let mut duplicate_roots = EMPTY_ROOTS;
        duplicate_roots[0] = 0;
        duplicate_roots[1] = 0;
        let plan = plan(0x1000_0000, 0x100).unwrap();
        assert_eq!(
            reserve_sparse_tables(&plan, &duplicate_roots, &EMPTY_KEYS),
            Err(SparseTablePlanError::InvalidInventory)
        );

        let mut orphan_keys = EMPTY_KEYS;
        orphan_keys[0] = (1, 7);
        assert_eq!(
            reserve_sparse_tables(&plan, &EMPTY_ROOTS, &orphan_keys),
            Err(SparseTablePlanError::InvalidInventory)
        );
    }

    #[test]
    fn accepts_last_page_of_lower_sv39_window_and_rejects_past_end() {
        let mapping = plan(SV39_LOW_WINDOW_END - PAGE_SIZE, PAGE_SIZE).unwrap();
        assert_eq!(mapping.root_index, 255);
        assert_eq!(mapping.first_level1_index, 131_071);
        assert_eq!(mapping.last_level1_index, 131_071);
        assert_eq!(mapping.page_count, 1);
        assert_eq!(mapping.table_count, 1);

        let reservations = reserve_sparse_tables(&mapping, &EMPTY_ROOTS, &EMPTY_KEYS).unwrap();
        assert_eq!(reservations.root_count, 1);
        assert_eq!(reservations.roots[0].root_index, 255);
        assert_eq!(reservations.level0_count, 1);
        assert_eq!(
            (reservations.level0[0].root_index, reservations.level0[0].level1_index),
            (255, 511)
        );

        assert_eq!(
            plan(SV39_LOW_WINDOW_END, PAGE_SIZE),
            Err(MmioMapPlanError::OutsideLowWindow)
        );
        assert_eq!(
            plan(SV39_LOW_WINDOW_END - PAGE_SIZE, PAGE_SIZE + 1),
            Err(MmioMapPlanError::OutsideLowWindow)
        );
    }

    #[test]
    fn forged_sparse_plans_are_rejected_before_reservation() {
        let valid = plan(0x1000_0000, 0x100).unwrap();
        let mut forged = [valid; 6];
        forged[0].root_index += 1;
        forged[1].first_level1_index += 1;
        forged[2].last_level1_index += 1;
        forged[3].page_count += 1;
        forged[4].table_count += 1;
        forged[5].page_end += PAGE_SIZE;

        for candidate in forged {
            assert_eq!(
                reserve_sparse_tables(&candidate, &EMPTY_ROOTS, &EMPTY_KEYS),
                Err(SparseTablePlanError::InvalidPlan)
            );
        }
    }

    #[test]
    fn malformed_sparse_inventory_entries_are_rejected() {
        let mapping = plan(0x1000_0000, 0x100).unwrap();

        let mut roots_out_of_range = EMPTY_ROOTS;
        roots_out_of_range[0] = 256;
        assert_eq!(
            reserve_sparse_tables(&mapping, &roots_out_of_range, &EMPTY_KEYS),
            Err(SparseTablePlanError::InvalidInventory)
        );

        let mut duplicate_keys = EMPTY_KEYS;
        duplicate_keys[0] = (0, 128);
        duplicate_keys[1] = (0, 128);
        let mut root_zero = EMPTY_ROOTS;
        root_zero[0] = 0;
        assert_eq!(
            reserve_sparse_tables(&mapping, &root_zero, &duplicate_keys),
            Err(SparseTablePlanError::InvalidInventory)
        );

        let mut invalid_level1 = EMPTY_KEYS;
        invalid_level1[0] = (0, 512);
        assert_eq!(
            reserve_sparse_tables(&mapping, &root_zero, &invalid_level1),
            Err(SparseTablePlanError::InvalidInventory)
        );

        let mut partial_empty_key = EMPTY_KEYS;
        partial_empty_key[0] = (usize::MAX, 0);
        assert_eq!(
            reserve_sparse_tables(&mapping, &EMPTY_ROOTS, &partial_empty_key),
            Err(SparseTablePlanError::InvalidInventory)
        );
    }

    #[test]
    fn full_level0_pool_can_be_reused_without_extra_reservations() {
        let mut roots = EMPTY_ROOTS;
        roots[0] = 0;
        let mut keys = EMPTY_KEYS;
        for (slot, level1_index) in (128..136).enumerate() {
            keys[slot] = (0, level1_index);
        }

        let mapping = plan(0x1000_0000, 0x0100_0000).unwrap();
        let reservations = reserve_sparse_tables(&mapping, &roots, &keys).unwrap();
        assert_eq!(reservations.root_count, 0);
        assert_eq!(reservations.level0_count, 0);
    }

}
