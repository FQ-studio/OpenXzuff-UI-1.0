use gravity_allocator_tests::{
    memory::MemoryMap,
    page_alloc::{AllocError, PageAllocator, PageKind, PageOwner},
};

fn allocator() -> PageAllocator {
    let mut map = MemoryMap::new();
    map.add(0x8000_0000, 0x8000_8000).unwrap();
    let mut pages = PageAllocator::new();
    assert_eq!(pages.init(&map), Ok(8));
    pages
}

#[test]
fn owned_page_records_owner_kind_and_single_reference() {
    let mut pages = allocator();
    let owner = PageOwner::Process(7);
    let kind = PageKind::PageTable(0);
    let page = pages.alloc_owned(owner, kind).unwrap();
    assert_eq!(pages.metadata(page), Some(gravity_allocator_tests::page_alloc::PageMetadata {
        owner, kind, ref_count: 1, allocated: true,
    }));
    assert!(pages.is_allocated(page));
}

#[test]
fn owned_release_rejects_wrong_owner_and_wrong_kind_without_mutation() {
    let mut pages = allocator();
    let owner = PageOwner::Process(7);
    let kind = PageKind::Data;
    let page = pages.alloc_owned(owner, kind).unwrap();
    let available = pages.available_pages();
    assert_eq!(pages.release_owned(page, PageOwner::Process(8), kind), Err(AllocError::WrongOwner));
    assert_eq!(pages.release_owned(page, owner, PageKind::PageTable(0)), Err(AllocError::WrongKind));
    assert_eq!(pages.available_pages(), available);
    assert!(pages.is_allocated(page));
    assert_eq!(pages.metadata(page).unwrap().ref_count, 1);
}

#[test]
fn shared_owned_page_returns_to_pool_only_after_last_release() {
    let mut pages = allocator();
    let owner = PageOwner::Shared(3);
    let kind = PageKind::PageTable(1);
    let page = pages.alloc_owned(owner, kind).unwrap();
    assert_eq!(pages.retain_owned(page, owner, kind), Ok(2));
    assert_eq!(pages.release_owned(page, owner, kind), Ok(1));
    assert!(pages.is_allocated(page));
    assert_eq!(pages.release_owned(page, owner, kind), Ok(0));
    assert!(!pages.is_allocated(page));
    assert_eq!(pages.release_owned(page, owner, kind), Err(AllocError::DoubleFree));
}

#[test]
fn legacy_free_cannot_release_an_explicitly_owned_page() {
    let mut pages = allocator();
    let page = pages.alloc_owned(PageOwner::Kernel, PageKind::Data).unwrap();
    let available = pages.available_pages();
    assert_eq!(pages.free(page), Err(AllocError::WrongOwner));
    assert_eq!(pages.available_pages(), available);
    assert!(pages.is_allocated(page));
}

#[test]
fn range_allocation_is_registered_as_a_legacy_owned_page() {
    let mut pages = allocator();
    let page = pages.alloc_in_range(0x8000_2000, 0x8000_6000).unwrap();
    assert!(pages.is_allocated(page));
    assert_eq!(pages.metadata(page).unwrap().owner, PageOwner::Legacy);
    assert_eq!(pages.metadata(page).unwrap().kind, PageKind::Data);
}
