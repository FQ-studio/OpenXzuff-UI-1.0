use gravity_allocator_tests::{
    memory::MemoryMap,
    page_alloc::{AllocError, PageAllocator},
};

#[test]
fn failed_reinitialization_is_empty_and_recoverable() {
    let mut valid = MemoryMap::new();
    valid.add(0x1000, 0x5000).unwrap();

    let mut allocator = PageAllocator::new();
    assert_eq!(allocator.init(&valid), Ok(4));
    let allocated = allocator.alloc().expect("initial allocator has a page");
    assert!(allocator.is_allocated(allocated));

    let mut malformed = MemoryMap::new();
    malformed.add(0x8000, 0xc000).unwrap();
    malformed
        .add(usize::MAX - 0x100, usize::MAX)
        .unwrap();

    assert_eq!(
        allocator.init(&malformed),
        Err(AllocError::InvalidAddress)
    );
    assert_eq!(allocator.managed_pages(), 0);
    assert_eq!(allocator.available_pages(), 0);
    assert_eq!(allocator.alloc(), None);

    // A failed init must not poison a later valid initialization.
    assert_eq!(allocator.init(&valid), Ok(4));
    assert_eq!(allocator.managed_pages(), 4);
    assert_eq!(allocator.available_pages(), 4);
}
