#[path = "../../src/process.rs"]
mod process;
#[path = "../../src/scheduler.rs"]
mod scheduler;
#[path = "../../src/task_manager.rs"]
mod task_manager;

use process::ProcessState;
use task_manager::{TaskManager, TaskManagerError};

#[test]
fn runtime_tasks_keep_their_supplied_address_space_roots_across_switches() {
    let mut manager = TaskManager::new();
    assert_eq!(
        manager.create_runtime_task_in_address_space(0),
        Err(TaskManagerError::InvalidAddressSpaceRoot)
    );
    assert_eq!(
        manager.create_runtime_task_in_address_space(0x8000_0001),
        Err(TaskManagerError::InvalidAddressSpaceRoot)
    );

    let kernel_task = manager.create_runtime_task_in_address_space(0x8000_0000).unwrap();
    let second_kernel_task = manager.create_runtime_task_in_address_space(0x8000_0000).unwrap();
    let user_task = manager.create_runtime_task_in_address_space(0x8000_4000).unwrap();

    let kernel_process = manager.process_for_task(kernel_task).unwrap();
    let second_kernel_process = manager.process_for_task(second_kernel_task).unwrap();
    let user_process = manager.process_for_task(user_task).unwrap();

    assert_eq!(manager.get(kernel_process).unwrap().address_space_root, 0x8000_0000);
    assert_eq!(manager.get(second_kernel_process).unwrap().address_space_root, 0x8000_0000);
    assert_eq!(manager.get(user_process).unwrap().address_space_root, 0x8000_4000);

    assert_eq!(manager.runtime_schedule_next(), Some(kernel_task));
    assert_eq!(manager.runtime_schedule_next(), Some(second_kernel_task));
    assert_eq!(manager.runtime_yield_current(), Ok(Some(user_task)));

    assert_eq!(manager.get(user_process).unwrap().state, ProcessState::Running);
    assert_eq!(manager.get(kernel_process).unwrap().state, ProcessState::Ready);
    assert_eq!(manager.get(user_process).unwrap().address_space_root, 0x8000_4000);
}

#[test]
fn process_roots_are_not_rewritten_when_a_task_blocks_and_wakes() {
    let mut manager = TaskManager::new();
    let first = manager.create_runtime_task_in_address_space(0x8020_0000).unwrap();
    let second = manager.create_runtime_task_in_address_space(0x8040_0000).unwrap();
    let first_process = manager.process_for_task(first).unwrap();
    let second_process = manager.process_for_task(second).unwrap();

    assert_eq!(manager.runtime_schedule_next(), Some(first));
    assert_eq!(manager.runtime_schedule_next(), Some(second));
    assert_eq!(manager.block_current(), Ok(Some(first_process)));
    assert_eq!(manager.get(second_process).unwrap().state, ProcessState::Blocked);
    manager.wake(second_process).unwrap();

    assert_eq!(manager.get(first_process).unwrap().address_space_root, 0x8020_0000);
    assert_eq!(manager.get(second_process).unwrap().address_space_root, 0x8040_0000);
}

#[test]
fn runtime_tasks_reject_roots_outside_the_sv39_satp_ppn_width() {
    let mut manager = TaskManager::new();
    let first_unrepresentable = 1usize << 56;
    assert_eq!(
        manager.create_runtime_task_in_address_space(first_unrepresentable),
        Err(TaskManagerError::InvalidAddressSpaceRoot)
    );

    // The highest page-aligned address encodable by SATP's 44-bit PPN is
    // accepted by the metadata API; physical ownership is still the caller's.
    let highest_encodable = ((1u64 << 56) - 4096) as usize;
    let task = manager.create_runtime_task_in_address_space(highest_encodable).unwrap();
    let process = manager.process_for_task(task).unwrap();
    assert_eq!(
        manager.get(process).unwrap().address_space_root,
        highest_encodable
    );
}
