//! Fixed-capacity physical page allocator for early RV64 bring-up.
//! 4 KiB pages; at most 16,384 pages (64 MiB) are managed.
use crate::memory::{MemoryMap, Range};

pub const PAGE_SIZE: usize = 4096;
const MAX_PAGES: usize = 16384;
pub const MAX_MANAGED_BYTES: usize = PAGE_SIZE * MAX_PAGES;
const MAX_RANGES: usize = 32;

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum AllocError { InvalidAddress, DoubleFree, Capacity }

pub struct PageAllocator {
    free_stack: [usize; MAX_PAGES],
    free_len: usize,
    ledger: [usize; MAX_PAGES],
    ledger_len: usize,
}

impl PageAllocator {
    pub const fn new() -> Self {
        Self { free_stack: [0; MAX_PAGES], free_len: 0,
            ledger: [0; MAX_PAGES], ledger_len: 0 }
    }

    /// Build the free-page pool, excluding every reserved-range overlap.
    /// The fixed pool intentionally caps managed RAM at 64 MiB.
    pub fn init(&mut self, map: &MemoryMap) -> Result<usize, AllocError> {
        // Collect and validate the complete inventory before touching live state.
        // A failed reinitialization must preserve the allocator's previous pool.
        let mut ram: [Option<Range>; MAX_RANGES] = [None; MAX_RANGES];
        let mut reserved: [Option<Range>; MAX_RANGES] = [None; MAX_RANGES];
        let mut nr = 0usize;
        let mut ns = 0usize;
        for r in map.ram_ranges() {
            if nr == MAX_RANGES { return Err(AllocError::Capacity); }
            ram[nr] = Some(r); nr += 1;
        }
        for r in map.reserved_ranges() {
            if ns == MAX_RANGES { return Err(AllocError::Capacity); }
            reserved[ns] = Some(r); ns += 1;
        }
        // Validate every align-up before populating either array. A malformed
        // later RAM range must not leave a partially initialized allocator.
        for r in ram[..nr].iter().flatten() {
            r.start.checked_add(PAGE_SIZE - 1)
                .ok_or(AllocError::InvalidAddress)?;
        }

        // Preflight the exact unique eligible-page count. This catches capacity
        // exhaustion before resetting the current allocator or writing entries.
        let mut required = 0usize;
        for index in 0..nr {
            let r = ram[index].ok_or(AllocError::InvalidAddress)?;
            let start = (r.start + PAGE_SIZE - 1) & !(PAGE_SIZE - 1);
            let end = r.end & !(PAGE_SIZE - 1);
            let mut addr = start;
            while addr < end {
                let next = addr + PAGE_SIZE; // aligned end bounds this addition
                let blocked = reserved[..ns].iter().flatten()
                    .any(|x| addr < x.end && x.start < next);
                let seen_in_prior_range = ram[..index].iter().flatten().any(|prior| {
                    let prior_start = (prior.start + PAGE_SIZE - 1) & !(PAGE_SIZE - 1);
                    let prior_end = prior.end & !(PAGE_SIZE - 1);
                    addr >= prior_start && addr < prior_end
                });
                if !blocked && !seen_in_prior_range {
                    required = required.checked_add(1).ok_or(AllocError::Capacity)?;
                    if required > MAX_PAGES { return Err(AllocError::Capacity); }
                }
                addr = next;
            }
        }

        // All validation and capacity checks have succeeded; commit the new pool.
        self.free_len = 0;
        self.ledger_len = 0;
        for r in ram[..nr].iter().flatten() {
            let start = (r.start + PAGE_SIZE - 1) & !(PAGE_SIZE - 1);
            let end = r.end & !(PAGE_SIZE - 1);
            let mut addr = start;
            while addr < end {
                let next = addr.checked_add(PAGE_SIZE).ok_or(AllocError::InvalidAddress)?;
                let blocked = reserved[..ns].iter().flatten()
                    .any(|x| addr < x.end && x.start < next);
                if !blocked {
                    // Avoid duplicate entries if firmware describes overlapping RAM.
                    if !self.ledger[..self.ledger_len].contains(&addr) {
                        if self.ledger_len == MAX_PAGES {
                            // Never report success for a silently truncated RAM map.
                            // Reset the staged inventory so callers cannot use a partial pool.
                            self.free_len = 0;
                            self.ledger_len = 0;
                            return Err(AllocError::Capacity);
                        }
                        self.ledger[self.ledger_len] = addr;
                        self.ledger_len += 1;
                        self.free_stack[self.free_len] = addr;
                        self.free_len += 1;
                    }
                }
                addr = next;
            }
        }
        Ok(self.free_len)
    }

    pub fn alloc(&mut self) -> Option<usize> {
        if self.free_len == 0 { return None; }
        self.free_len -= 1;
        Some(self.free_stack[self.free_len])
    }

    /// Allocate a page whose physical address is inside the kernel's
    /// identity-mapped 1 GiB direct-map window.
    pub fn alloc_in_range(&mut self, start: usize, end: usize) -> Option<usize> {
        if start >= end { return None; }
        let index = (0..self.free_len).rev()
            .find(|&i| self.free_stack[i] >= start && self.free_stack[i] < end)?;
        let page = self.free_stack[index];
        self.free_len -= 1;
        self.free_stack[index] = self.free_stack[self.free_len];
        Some(page)
    }

    pub fn free(&mut self, addr: usize) -> Result<(), AllocError> {
        if addr & (PAGE_SIZE - 1) != 0 || !self.ledger[..self.ledger_len].contains(&addr) {
            return Err(AllocError::InvalidAddress);
        }
        if self.free_stack[..self.free_len].contains(&addr) {
            return Err(AllocError::DoubleFree);
        }
        if self.free_len == MAX_PAGES { return Err(AllocError::Capacity); }
        self.free_stack[self.free_len] = addr;
        self.free_len += 1;
        Ok(())
    }

    pub fn is_allocated(&self, addr: usize) -> bool {
        addr & (PAGE_SIZE - 1) == 0 && self.ledger[..self.ledger_len].contains(&addr)
            && !self.free_stack[..self.free_len].contains(&addr)
    }
    pub fn available_pages(&self) -> usize { self.free_len }
    pub fn managed_pages(&self) -> usize { self.ledger_len }
}
