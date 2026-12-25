//! Mixed S/U-mode runtime with SBI timer preemption and trap-frame context switching.
use core::arch::asm;
use core::sync::atomic::{AtomicBool, AtomicUsize, Ordering};

use crate::scheduler::TaskId;
use crate::task_manager::TaskManager;
use crate::trap::TrapFrame;

const TASK_COUNT: usize = 3;
const IPC_REQUEST: usize = 0x4752_4156;
const IPC_REPLY: usize = 0x5245_504c;
const STACK_SIZE: usize = 16 * 1024;
const SBI_EXT_TIME: usize = 0x5449_4d45;
const SBI_FID_SET_TIMER: usize = 0;
static TIMER_QUANTUM: AtomicUsize = AtomicUsize::new(100_000);
const SIE_STIE: usize = 1 << 5;
const SIE_SEIE: usize = 1 << 9;
const SSTATUS_SIE: usize = 1 << 1;

#[repr(align(16))]
struct TaskStack([u8; STACK_SIZE]);

static mut TASK0_STACK: TaskStack = TaskStack([0; STACK_SIZE]);
static mut TASK1_STACK: TaskStack = TaskStack([0; STACK_SIZE]);
static mut SCHEDULER: TaskManager = TaskManager::new();
static mut PROCESS_IO: crate::process_io::ProcessIo = crate::process_io::ProcessIo::new();
static mut TASK_FRAMES: [usize; TASK_COUNT] = [0; TASK_COUNT];
static TIMER_INTERRUPTS: AtomicUsize = AtomicUsize::new(0);
static TASK_A_TICKS: AtomicUsize = AtomicUsize::new(0);
static TASK_B_TICKS: AtomicUsize = AtomicUsize::new(0);
static TIMER_TEST_REPORTED: AtomicBool = AtomicBool::new(false);
static TASK_A_CONTEXT_OK: AtomicBool = AtomicBool::new(false);
static TASK_B_CONTEXT_OK: AtomicBool = AtomicBool::new(false);
static USER_TASK_EXITED: AtomicBool = AtomicBool::new(false);
static USER_EXIT_STATUS: AtomicUsize = AtomicUsize::new(usize::MAX);
static IPC_REQUEST_RECEIVED: AtomicBool = AtomicBool::new(false);
static USER_IPC_REPLY_RECEIVED: AtomicBool = AtomicBool::new(false);
static USER_IPC_EMPTY_OBSERVED: AtomicBool = AtomicBool::new(false);
static USER_TIMER_PREEMPTED: AtomicBool = AtomicBool::new(false);
static USER_VM_MAP_OBSERVED: AtomicBool = AtomicBool::new(false);
static USER_VM_PROTECT_OBSERVED: AtomicBool = AtomicBool::new(false);
static USER_VM_UNMAP_OBSERVED: AtomicBool = AtomicBool::new(false);
static USER_VM_WX_REJECTED: AtomicBool = AtomicBool::new(false);
static USER_FILE_OPEN_OBSERVED: AtomicBool = AtomicBool::new(false);
static USER_FILE_READ_OBSERVED: AtomicBool = AtomicBool::new(false);
static USER_FILE_WRITE_OBSERVED: AtomicBool = AtomicBool::new(false);
static USER_FILE_CLOSE_OBSERVED: AtomicBool = AtomicBool::new(false);

extern "C" {
    fn __gravity_s_trap_resume(frame: *mut TrapFrame) -> !;
}

fn read_time() -> usize {
    let value: usize;
    unsafe { asm!("rdtime {value}", value = out(reg) value, options(nomem, nostack)); }
    value
}

fn set_timer(deadline: usize) -> Result<(), usize> {
    let error: usize;
    unsafe {
        asm!(
            "ecall",
            inlateout("a0") deadline => error,
            lateout("a1") _,
            in("a6") SBI_FID_SET_TIMER,
            in("a7") SBI_EXT_TIME,
            options(nostack)
        );
    }
    if error == 0 { Ok(()) } else { Err(error) }
}

pub fn configure_timebase(frequency_hz: usize) -> Result<usize, ()> {
    let quantum = frequency_hz / 100;
    if quantum == 0 { return Err(()); }
    TIMER_QUANTUM.store(quantum, Ordering::Release);
    Ok(quantum)
}

fn activate_address_space(task: TaskId) {
    let root = unsafe {
        let manager = &*core::ptr::addr_of!(SCHEDULER);
        let process = match manager.process_for_task(task) {
            Ok(process) => process,
            Err(_) => {
                crate::console_write("Task address-space lookup: FAIL\n");
                crate::halt();
            }
        };
        match manager.get(process) {
            Ok(info) => info.address_space_root,
            Err(_) => {
                crate::console_write("Task address-space metadata: FAIL\n");
                crate::halt();
            }
        }
    };
    if !crate::vm::switch_to_root(root) || crate::vm::current_root_address() != root {
        crate::console_write("Task address-space switch: FAIL\n");
        crate::halt();
    }
}

/// Exercise process-owned VFS capabilities before entering the task scheduler.
fn process_io_boot_smoke(
    owner: crate::process::ProcessId,
    recipient: crate::process::ProcessId,
    exiting: crate::process::ProcessId,
) -> bool {
    use crate::handle::{HandleError, Rights};
    use crate::process_io::ProcessIoError;

    let io = unsafe { &mut *core::ptr::addr_of_mut!(PROCESS_IO) };
    let rights = Rights::READ.union(Rights::WRITE).union(Rights::DUPLICATE);
    let file = match io.create_file(owner, b"/boot.log", rights) {
        Ok(handle) => handle,
        Err(_) => return false,
    };
    if io.write(owner, file, 0, b"gravity") != Ok(7) {
        return false;
    }
    let mut original = [0u8; 7];
    if io.read(owner, file, 0, &mut original) != Ok(7) || original != *b"gravity" {
        return false;
    }

    let mut denied = [0u8; 7];
    if io.read(recipient, file, 0, &mut denied)
        != Err(ProcessIoError::Handle(HandleError::WrongOwner)) {
        return false;
    }
    let shared = match io.duplicate(owner, file, recipient, Rights::READ) {
        Ok(handle) => handle,
        Err(_) => return false,
    };
    let mut copied = [0u8; 7];
    if io.read(recipient, shared, 0, &mut copied) != Ok(7) || copied != *b"gravity" {
        return false;
    }
    if io.write(recipient, shared, 0, b"tamper")
        != Err(ProcessIoError::Handle(HandleError::AccessDenied)) {
        return false;
    }
    if io.close(recipient, shared).is_err()
        || io.read(recipient, shared, 0, &mut copied)
            != Err(ProcessIoError::Handle(HandleError::InvalidHandle))
        || io.close(owner, file).is_err()
    {
        return false;
    }
    // Leave multiple live capabilities for the U-mode process. Exit must
    // close every one, not assume a process owns exactly one file.
    let exit_file = match io.create_file(exiting, b"/exit-owned.log", Rights::READ.union(Rights::WRITE)) {
        Ok(handle) => handle,
        Err(_) => return false,
    };
    let second_exit_file = match io.create_file(exiting, b"/exit-owned-2.log", Rights::READ.union(Rights::WRITE)) {
        Ok(handle) => handle,
        Err(_) => return false,
    };
    io.write(exiting, exit_file, 0, b"cleanup") == Ok(7)
        && io.write(exiting, second_exit_file, 0, b"cleanup2") == Ok(8)
        && io.open_count(owner) == 0
        && io.open_count(recipient) == 0
        && io.open_count(exiting) == 2
}

fn arm_next_timer() {
    let quantum = TIMER_QUANTUM.load(Ordering::Acquire);
    if quantum == 0 || set_timer(read_time().wrapping_add(quantum)).is_err() {
        crate::console_write("SBI TIME set_timer: FAIL\n");
        crate::halt();
    }
}

unsafe fn make_initial_frame(stack: *mut TaskStack, entry: extern "C" fn() -> !) -> *mut TrapFrame {
    let base = core::ptr::addr_of_mut!((*stack).0).cast::<u8>();
    let top = base.add(STACK_SIZE) as usize;
    let frame = (top - core::mem::size_of::<TrapFrame>()) as *mut TrapFrame;
    let gp: usize;
    asm!("mv {gp}, gp", gp = out(reg) gp, options(nomem, nostack));
    frame.write(TrapFrame::new(entry as *const () as usize, top, gp));
    frame
}

extern "C" fn task_a() -> ! {
    let mut register_marker = 0xA11C_E000usize;
    let mut stack_canary = 0xA11C_E55Ausize;
    let stack_canary_ptr = &mut stack_canary as *mut usize;
    loop {
        unsafe { asm!("addi s2, s2, 0", inout("s2") register_marker, options(nomem, nostack)); }
        crate::report_uart_irq_if_ready();
        if register_marker != 0xA11C_E000
            || unsafe { core::ptr::read_volatile(stack_canary_ptr) } != 0xA11C_E55A {
            crate::console_write("Task A register/stack context: FAIL\n");
            crate::halt();
        }
        if USER_TASK_EXITED.load(Ordering::Acquire) {
            let status = USER_EXIT_STATUS.load(Ordering::Acquire);
            if status == 0 {
                crate::console_write("U-mode Exit syscall + scheduler task exit: PASS\n");
                crate::halt();
            }
            crate::console_write("U-mode Exit syscall status: FAIL\n");
            crate::halt();
        }
        match crate::ipc::receive(TaskId(0)) {
            Ok(Some(message)) => {
                if message.sender != TaskId(2) || message.payload != IPC_REQUEST {
                    crate::console_write("IPC request validation: FAIL\n");
                    crate::halt();
                }
                if crate::ipc::send(TaskId(0), TaskId(2), IPC_REPLY).is_err() {
                    crate::console_write("IPC reply enqueue: FAIL\n");
                    crate::halt();
                }
                IPC_REQUEST_RECEIVED.store(true, Ordering::Release);
            }
            Ok(None) => {}
            Err(_) => {
                crate::console_write("IPC mailbox receive: FAIL\n");
                crate::halt();
            }
        }
        TASK_A_TICKS.fetch_add(1, Ordering::Relaxed);
        if TIMER_INTERRUPTS.load(Ordering::Relaxed) >= 2 {
            TASK_A_CONTEXT_OK.store(true, Ordering::Release);
        }
        if TASK_B_TICKS.load(Ordering::Relaxed) != 0
            && TIMER_INTERRUPTS.load(Ordering::Relaxed) >= 2
            && !TIMER_TEST_REPORTED.swap(true, Ordering::AcqRel)
        {
            let ticks = TIMER_INTERRUPTS.load(Ordering::Relaxed);
            crate::console_write("RV64 timer preemption + stack context switch: PASS; interrupts=");
            crate::print_hex(ticks);
            crate::console_write("\n");
        }
        core::hint::spin_loop();
    }
}

extern "C" fn task_b() -> ! {
    let mut register_marker = 0xB11C_E000usize;
    let mut stack_canary = 0xB11C_E55Ausize;
    let stack_canary_ptr = &mut stack_canary as *mut usize;
    loop {
        unsafe { asm!("addi s2, s2, 0", inout("s2") register_marker, options(nomem, nostack)); }
        if register_marker != 0xB11C_E000
            || unsafe { core::ptr::read_volatile(stack_canary_ptr) } != 0xB11C_E55A {
            crate::console_write("Task B register/stack context: FAIL\n");
            crate::halt();
        }
        TASK_B_TICKS.fetch_add(1, Ordering::Relaxed);
        if TIMER_INTERRUPTS.load(Ordering::Relaxed) >= 3 {
            TASK_B_CONTEXT_OK.store(true, Ordering::Release);
        }
        core::hint::spin_loop();
    }
}

/// Create two S-mode tasks and one isolated U-mode task, then enter task A.
pub fn start() -> ! {
    let (a, b, user) = unsafe {
        let kernel_root = crate::vm::kernel_root_address();
        let user_root = crate::vm::user_root_address();
        if kernel_root == 0 || user_root == 0 || kernel_root == user_root {
            crate::console_write("Runtime address-space roots: FAIL\n");
            crate::halt();
        }
        let scheduler = core::ptr::addr_of_mut!(SCHEDULER);
        let a = (*scheduler).create_runtime_task_in_address_space(kernel_root)
            .unwrap_or_else(|_| crate::halt());
        let b = (*scheduler).create_runtime_task_in_address_space(kernel_root)
            .unwrap_or_else(|_| crate::halt());
        let user = (*scheduler).create_runtime_task_in_address_space(user_root)
            .unwrap_or_else(|_| crate::halt());
        let stack0 = core::ptr::addr_of_mut!(TASK0_STACK);
        let stack1 = core::ptr::addr_of_mut!(TASK1_STACK);
        let frame0 = make_initial_frame(stack0, task_a);
        let frame1 = make_initial_frame(stack1, task_b);
        let user_frame = crate::trap::create_user_task_frame(user.0);
        if user_frame.is_null() { crate::halt(); }
        TASK_FRAMES[a.0] = frame0 as usize;
        TASK_FRAMES[b.0] = frame1 as usize;
        TASK_FRAMES[user.0] = user_frame as usize;
        (a, b, user)
    };

    let (owner_process, recipient_process, exiting_process) = unsafe {
        let scheduler = core::ptr::addr_of_mut!(SCHEDULER);
        (
            (*scheduler).process_for_task(a).unwrap_or_else(|_| crate::halt()),
            (*scheduler).process_for_task(b).unwrap_or_else(|_| crate::halt()),
            (*scheduler).process_for_task(user).unwrap_or_else(|_| crate::halt()),
        )
    };
    if !process_io_boot_smoke(owner_process, recipient_process, exiting_process) {
        crate::console_write("Process-owned VFS handles: FAIL\n");
        crate::halt();
    }
    crate::console_write(
        "Process-owned VFS handles: PASS; owner-isolation=1; duplicate-read=1; stale-close=1\n",
    );

    let first = unsafe {
        let scheduler = core::ptr::addr_of_mut!(SCHEDULER);
        if (*scheduler).runtime_schedule_next() != Some(a) { crate::halt(); }
        if (*scheduler).runtime_state(b).is_err() || (*scheduler).runtime_state(user).is_err() {
            crate::halt();
        }
        TASK_FRAMES[a.0] as *mut TrapFrame
    };

    activate_address_space(a);
    arm_next_timer();
    unsafe {
        let mut enabled_interrupts = SIE_STIE;
        if crate::irq::has_registered_handlers() {
            enabled_interrupts |= SIE_SEIE;
        }
        asm!(
            "csrs sie, {sie}",
            "csrs sstatus, {sstatus}",
            sie = in(reg) enabled_interrupts,
            sstatus = in(reg) SSTATUS_SIE,
            options(nostack)
        );
        __gravity_s_trap_resume(first)
    }
}

/// Current scheduler task ID, used to validate ownership of U-mode trap storage.
pub(crate) fn current_task_id() -> Option<usize> {
    unsafe { (*core::ptr::addr_of!(SCHEDULER)).runtime_current().map(|id| id.0) }
}

/// Called by both S-origin and U-origin supervisor timer traps.
pub fn on_timer(frame: *mut TrapFrame) -> *mut TrapFrame {
    let current = unsafe { (*core::ptr::addr_of!(SCHEDULER)).runtime_current() };
    let current = match current {
        Some(id) => id,
        None => { crate::console_write("Scheduler timer: no current task\n"); crate::halt(); }
    };

    unsafe { TASK_FRAMES[current.0] = frame as usize; }
    if current.0 == 2 && unsafe { (*frame).sstatus & (1 << 8) == 0 } {
        USER_TIMER_PREEMPTED.store(true, Ordering::Release);
    }
    TIMER_INTERRUPTS.fetch_add(1, Ordering::Relaxed);
    arm_next_timer();

    let next: TaskId = unsafe {
        let scheduler = core::ptr::addr_of_mut!(SCHEDULER);
        match (*scheduler).runtime_schedule_next() {
            Some(id) => id,
            None => { crate::console_write("Scheduler timer: no runnable task\n"); crate::halt(); }
        }
    };
    activate_address_space(next);
    let next_frame = unsafe { TASK_FRAMES[next.0] as *mut TrapFrame };
    if next_frame.is_null() {
        crate::console_write("Scheduler timer: missing task context\n");
        crate::halt();
    }
    next_frame
}

/// Implement ABI v1 SendMessage=1: a0=destination task ID, a1=scalar payload.
pub fn on_user_send_message(frame: *mut TrapFrame) -> *mut TrapFrame {
    let current = unsafe { (*core::ptr::addr_of!(SCHEDULER)).runtime_current() };
    let sender = match current {
        Some(id) if id.0 == 2 => id,
        _ => { crate::console_write("SendMessage: invalid sender task\n"); crate::halt(); }
    };
    let destination = unsafe { (*frame).x[10] };
    let payload = unsafe { (*frame).x[11] };
    let result: isize = if destination >= crate::scheduler::MAX_TASKS {
        -22
    } else {
        let receiver = TaskId(destination);
        let active = unsafe {
            (*core::ptr::addr_of!(SCHEDULER)).runtime_state(receiver)
                .map(|state| state != crate::scheduler::TaskState::Exited)
                .unwrap_or(false)
        };
        if !active {
            -22
        } else {
            match crate::ipc::send(sender, receiver, payload) {
                Ok(()) => 0,
                Err(crate::ipc::IpcError::QueueFull) => -11,
                Err(crate::ipc::IpcError::InvalidTask) => -22,
            }
        }
    };
    unsafe {
        (*frame).x[10] = result as usize;
        (*frame).sepc = match (*frame).sepc.checked_add(4) {
            Some(next) => next,
            None => crate::halt(),
        };
    }
    frame
}

/// Implement non-blocking ABI v1 ReceiveMessage=2.
/// Success returns payload in a0 and sender task ID in a1; empty returns -EAGAIN.
pub fn on_user_receive_message(frame: *mut TrapFrame) -> *mut TrapFrame {
    let current = unsafe { (*core::ptr::addr_of!(SCHEDULER)).runtime_current() };
    let receiver = match current {
        Some(id) if id.0 == 2 => id,
        _ => { crate::console_write("ReceiveMessage: invalid receiver task\n"); crate::halt(); }
    };
    match crate::ipc::receive(receiver) {
        Ok(Some(message)) => unsafe {
            (*frame).x[10] = message.payload;
            (*frame).x[11] = message.sender.0;
            if message.sender == TaskId(0) && message.payload == IPC_REPLY {
                USER_IPC_REPLY_RECEIVED.store(true, Ordering::Release);
            }
        },
        Ok(None) => {
            USER_IPC_EMPTY_OBSERVED.store(true, Ordering::Release);
            unsafe { (*frame).x[10] = (-11isize) as usize; }
        },
        Err(_) => {
            crate::console_write("ReceiveMessage: invalid mailbox\n");
            crate::halt();
        }
    }
    unsafe {
        (*frame).sepc = match (*frame).sepc.checked_add(4) {
            Some(next) => next,
            None => crate::halt(),
        };
    }
    frame
}

pub fn ipc_empty_receive_observed() -> bool {
    USER_IPC_EMPTY_OBSERVED.load(Ordering::Acquire)
}

pub fn ipc_roundtrip_observed() -> bool {
    IPC_REQUEST_RECEIVED.load(Ordering::Acquire)
        && USER_IPC_REPLY_RECEIVED.load(Ordering::Acquire)
}

fn vm_error_to_errno(error: crate::vm::VmError) -> isize {
    match error {
        crate::vm::VmError::NoMemory => crate::syscall_abi::ENOMEM,
        crate::vm::VmError::AddressNotMapped => crate::syscall_abi::EFAULT,
        _ => crate::syscall_abi::EINVAL,
    }
}

fn finish_user_syscall(frame: *mut TrapFrame, result: isize) -> *mut TrapFrame {
    unsafe {
        (*frame).x[10] = result as usize;
        (*frame).sepc = match (*frame).sepc.checked_add(4) {
            Some(next) => next,
            None => crate::halt(),
        };
    }
    frame
}

/// ABI v1 MapMemory=3: a0=hint, a1=length, a2=protection; returns user VA.
pub fn on_user_map_memory(frame: *mut TrapFrame) -> *mut TrapFrame {
    if current_task_id() != Some(2) {
        return finish_user_syscall(frame, crate::syscall_abi::EINVAL);
    }
    let hint = unsafe { (*frame).x[10] };
    let length = unsafe { (*frame).x[11] };
    let protection = unsafe { (*frame).x[12] };
    if protection > u32::MAX as usize {
        return finish_user_syscall(frame, crate::syscall_abi::EINVAL);
    }
    let allocator = core::ptr::addr_of_mut!(crate::PAGE_ALLOCATOR);
    let result = unsafe {
        crate::vm::map_user_memory(&mut *allocator, hint, length, protection as u32)
    };
    match result {
        Ok(address) => { USER_VM_MAP_OBSERVED.store(true, Ordering::Release); finish_user_syscall(frame, address as isize) },
        Err(crate::vm::VmError::InvalidProtection) => {
            if crate::vm_policy::requests_write_execute(protection as u32) { USER_VM_WX_REJECTED.store(true, Ordering::Release); }
            finish_user_syscall(frame, crate::syscall_abi::EINVAL)
        }
        Err(error) => finish_user_syscall(frame, vm_error_to_errno(error)),
    }
}

/// ABI extension UnmapMemory=7: a0=user VA, a1=length.
pub fn on_user_unmap_memory(frame: *mut TrapFrame) -> *mut TrapFrame {
    if current_task_id() != Some(2) {
        return finish_user_syscall(frame, crate::syscall_abi::EINVAL);
    }
    let address = unsafe { (*frame).x[10] };
    let length = unsafe { (*frame).x[11] };
    let allocator = core::ptr::addr_of_mut!(crate::PAGE_ALLOCATOR);
    let result = unsafe {
        crate::vm::unmap_user_memory(&mut *allocator, address, length)
    };
    match result {
        Ok(()) => { USER_VM_UNMAP_OBSERVED.store(true, Ordering::Release); finish_user_syscall(frame, 0) },
        Err(error) => finish_user_syscall(frame, vm_error_to_errno(error)),
    }
}

/// ABI extension ProtectMemory=8: a0=user VA, a1=length, a2=protection.
pub fn on_user_protect_memory(frame: *mut TrapFrame) -> *mut TrapFrame {
    if current_task_id() != Some(2) {
        return finish_user_syscall(frame, crate::syscall_abi::EINVAL);
    }
    let address = unsafe { (*frame).x[10] };
    let length = unsafe { (*frame).x[11] };
    let protection = unsafe { (*frame).x[12] };
    if protection > u32::MAX as usize {
        return finish_user_syscall(frame, crate::syscall_abi::EINVAL);
    }
    match crate::vm::protect_user_memory(address, length, protection as u32) {
        Ok(()) => { USER_VM_PROTECT_OBSERVED.store(true, Ordering::Release); finish_user_syscall(frame, 0) },
        Err(crate::vm::VmError::InvalidProtection) => {
            if crate::vm_policy::requests_write_execute(protection as u32) { USER_VM_WX_REJECTED.store(true, Ordering::Release); }
            finish_user_syscall(frame, crate::syscall_abi::EINVAL)
        }
        Err(error) => finish_user_syscall(frame, vm_error_to_errno(error)),
    }
}

pub fn user_vm_roundtrip_observed() -> bool {
    USER_VM_MAP_OBSERVED.load(Ordering::Acquire)
        && USER_VM_PROTECT_OBSERVED.load(Ordering::Acquire)
        && USER_VM_UNMAP_OBSERVED.load(Ordering::Acquire)
        && USER_VM_WX_REJECTED.load(Ordering::Acquire)
}

/// Implement ABI v1 Yield=4 for the current U-mode task. Its saved frame is
/// retained on the dedicated supervisor trap stack and resumed after rotation.
pub fn on_user_yield(frame: *mut TrapFrame) -> *mut TrapFrame {
    let current = unsafe { (*core::ptr::addr_of!(SCHEDULER)).runtime_current() };
    let current = match current {
        Some(id) if id.0 < TASK_COUNT => id,
        _ => { crate::console_write("Yield syscall: no current task\n"); crate::halt(); }
    };
    unsafe {
        if (*core::ptr::addr_of!(SCHEDULER)).runtime_state(current) != Ok(crate::scheduler::TaskState::Running) {
            crate::console_write("Yield syscall: task is not running\n");
            crate::halt();
        }
        (*frame).x[10] = 0;
        (*frame).sepc = match (*frame).sepc.checked_add(4) {
            Some(next) => next,
            None => crate::halt(),
        };
        TASK_FRAMES[current.0] = frame as usize;
    }

    let next = unsafe {
        let scheduler = core::ptr::addr_of_mut!(SCHEDULER);
        match (*scheduler).runtime_yield_current() {
            Ok(Some(id)) => id,
            _ => { crate::console_write("Yield syscall: scheduler has no next task\n"); crate::halt(); }
        }
    };
    activate_address_space(next);
    let next_frame = unsafe { TASK_FRAMES[next.0] as *mut TrapFrame };
    if next_frame.is_null() {
        crate::console_write("Yield syscall: missing next context\n");
        crate::halt();
    }
    next_frame
}

pub fn register_context_observed() -> bool {
    TASK_A_CONTEXT_OK.load(Ordering::Acquire) && TASK_B_CONTEXT_OK.load(Ordering::Acquire)
}

/// Exit the current U-mode test task and schedule another runnable task.
pub fn on_user_exit(frame: *mut TrapFrame) -> *mut TrapFrame {
    let current = unsafe { (*core::ptr::addr_of!(SCHEDULER)).runtime_current() };
    let current = match current {
        Some(id) if id.0 == 2 => id,
        _ => { crate::console_write("Exit syscall: invalid current task\n"); crate::halt(); }
    };
    let status = unsafe { (*frame).x[10] };
    let process = unsafe {
        (*core::ptr::addr_of!(SCHEDULER)).process_for_task(current)
            .unwrap_or_else(|_| crate::halt())
    };
    let closed_handles = unsafe {
        (&mut *core::ptr::addr_of_mut!(PROCESS_IO)).close_all(process)
    };
    if closed_handles == 0 || unsafe {
        (&*core::ptr::addr_of!(PROCESS_IO)).open_count(process) != 0
    } {
        crate::console_write("Process exit handle cleanup: FAIL\n");
        crate::halt();
    }
    crate::console_write("Process exit handle cleanup: PASS; remaining=0\n");
    USER_EXIT_STATUS.store(status, Ordering::Release);
    USER_TASK_EXITED.store(true, Ordering::Release);

    let next = unsafe {
        let scheduler = core::ptr::addr_of_mut!(SCHEDULER);
        match (*scheduler).runtime_exit_current_with_code(status as i32) {
            Ok(Some(id)) => id,
            _ => { crate::console_write("Exit syscall: scheduler has no next task\n"); crate::halt(); }
        }
    };
    activate_address_space(next);
    let next_frame = unsafe { TASK_FRAMES[next.0] as *mut TrapFrame };
    if next_frame.is_null() {
        crate::console_write("Exit syscall: missing next context\n");
        crate::halt();
    }
    let _ = current;
    next_frame
}

const USER_IO_MAX_PATH: usize = 128;
const USER_IO_MAX_TRANSFER: usize = 256;

fn current_user_process() -> Option<crate::process::ProcessId> {
    let task = crate::scheduler::TaskId(current_task_id()?);
    unsafe { (*core::ptr::addr_of!(SCHEDULER)).process_for_task(task).ok() }
}

/// Copy user memory only after a PTE permission check. SUM is enabled for
/// the bounded copy instruction sequence and cleared immediately afterwards.
unsafe fn copy_from_user(source: usize, destination: *mut u8, length: usize) {
    let sum = 1usize << 18;
    core::arch::asm!("csrs sstatus, {sum}", sum = in(reg) sum, options(nostack));
    core::ptr::copy_nonoverlapping(source as *const u8, destination, length);
    core::arch::asm!("csrc sstatus, {sum}", sum = in(reg) sum, options(nostack));
}

unsafe fn copy_to_user(destination: usize, source: *const u8, length: usize) {
    let sum = 1usize << 18;
    core::arch::asm!("csrs sstatus, {sum}", sum = in(reg) sum, options(nostack));
    core::ptr::copy_nonoverlapping(source, destination as *mut u8, length);
    core::arch::asm!("csrc sstatus, {sum}", sum = in(reg) sum, options(nostack));
}

fn encode_user_handle(handle: crate::handle::HandleId) -> usize {
    ((handle.generation as usize) << 16) | handle.slot as usize
}

fn decode_user_handle(value: usize) -> Option<crate::handle::HandleId> {
    let slot = value & 0xffff;
    let generation = value >> 16;
    if slot >= crate::handle::MAX_HANDLES || generation == 0 || generation > u32::MAX as usize {
        return None;
    }
    Some(crate::handle::HandleId { slot: slot as u16, generation: generation as u32 })
}

/// ABI v1 Open=9: a0=NUL-terminated path, a1=rights (bit0 read, bit1 write).
pub fn on_user_open(frame: *mut TrapFrame) -> *mut TrapFrame {
    if current_task_id() != Some(2) { return finish_user_syscall(frame, crate::syscall_abi::EINVAL); }
    let path_ptr = unsafe { (*frame).x[10] };
    let rights_arg = unsafe { (*frame).x[11] };
    if rights_arg == 0 || rights_arg > 3 {
        return finish_user_syscall(frame, crate::syscall_abi::EINVAL);
    }
    if !crate::vm::validate_user_range(path_ptr, USER_IO_MAX_PATH, false) {
        return finish_user_syscall(frame, crate::syscall_abi::EFAULT);
    }
    let mut path_copy = [0u8; USER_IO_MAX_PATH];
    unsafe { copy_from_user(path_ptr, path_copy.as_mut_ptr(), USER_IO_MAX_PATH); }
    let path_len = match path_copy.iter().position(|byte| *byte == 0) {
        Some(length) if length > 0 => length,
        _ => return finish_user_syscall(frame, crate::syscall_abi::EINVAL),
    };
    let mut rights = crate::handle::Rights::NONE;
    if rights_arg & 1 != 0 { rights = rights.union(crate::handle::Rights::READ); }
    if rights_arg & 2 != 0 { rights = rights.union(crate::handle::Rights::WRITE); }
    let process = match current_user_process() {
        Some(process) => process,
        None => return finish_user_syscall(frame, crate::syscall_abi::EINVAL),
    };
    let result = unsafe {
        (&mut *core::ptr::addr_of_mut!(PROCESS_IO)).open_file(process, &path_copy[..path_len], rights)
    };
    match result {
        Ok(handle) => { USER_FILE_OPEN_OBSERVED.store(true, Ordering::Release); finish_user_syscall(frame, encode_user_handle(handle) as isize) },
        Err(_) => finish_user_syscall(frame, crate::syscall_abi::EINVAL),
    }
}

/// ABI v1 Read=10: a0=handle, a1=user buffer, a2=count, a3=file offset.
pub fn on_user_read(frame: *mut TrapFrame) -> *mut TrapFrame {
    if current_task_id() != Some(2) { return finish_user_syscall(frame, crate::syscall_abi::EINVAL); }
    let (handle_arg, buffer, length, offset) = unsafe {
        ((*frame).x[10], (*frame).x[11], (*frame).x[12], (*frame).x[13])
    };
    if length == 0 || length > USER_IO_MAX_TRANSFER {
        return finish_user_syscall(frame, crate::syscall_abi::EINVAL);
    }
    if !crate::vm::validate_user_range(buffer, length, true) {
        return finish_user_syscall(frame, crate::syscall_abi::EFAULT);
    }
    let handle = match decode_user_handle(handle_arg) {
        Some(handle) => handle,
        None => return finish_user_syscall(frame, crate::syscall_abi::EINVAL),
    };
    let process = match current_user_process() {
        Some(process) => process,
        None => return finish_user_syscall(frame, crate::syscall_abi::EINVAL),
    };
    let mut temporary = [0u8; USER_IO_MAX_TRANSFER];
    let result = unsafe {
        (&*core::ptr::addr_of!(PROCESS_IO)).read(process, handle, offset, &mut temporary[..length])
    };
    match result {
        Ok(count) => {
            USER_FILE_READ_OBSERVED.store(true, Ordering::Release);
            unsafe { copy_to_user(buffer, temporary.as_ptr(), count); }
            finish_user_syscall(frame, count as isize)
        }
        Err(_) => finish_user_syscall(frame, crate::syscall_abi::EINVAL),
    }
}

/// ABI v1 Write=11: a0=handle, a1=user buffer, a2=count, a3=file offset.
pub fn on_user_write(frame: *mut TrapFrame) -> *mut TrapFrame {
    if current_task_id() != Some(2) { return finish_user_syscall(frame, crate::syscall_abi::EINVAL); }
    let (handle_arg, buffer, length, offset) = unsafe {
        ((*frame).x[10], (*frame).x[11], (*frame).x[12], (*frame).x[13])
    };
    if length == 0 || length > USER_IO_MAX_TRANSFER {
        return finish_user_syscall(frame, crate::syscall_abi::EINVAL);
    }
    if !crate::vm::validate_user_range(buffer, length, false) {
        return finish_user_syscall(frame, crate::syscall_abi::EFAULT);
    }
    let handle = match decode_user_handle(handle_arg) {
        Some(handle) => handle,
        None => return finish_user_syscall(frame, crate::syscall_abi::EINVAL),
    };
    let process = match current_user_process() {
        Some(process) => process,
        None => return finish_user_syscall(frame, crate::syscall_abi::EINVAL),
    };
    let mut temporary = [0u8; USER_IO_MAX_TRANSFER];
    unsafe { copy_from_user(buffer, temporary.as_mut_ptr(), length); }
    let result = unsafe {
        (&mut *core::ptr::addr_of_mut!(PROCESS_IO)).write(process, handle, offset, &temporary[..length])
    };
    match result {
        Ok(count) => { USER_FILE_WRITE_OBSERVED.store(true, Ordering::Release); finish_user_syscall(frame, count as isize) },
        Err(_) => finish_user_syscall(frame, crate::syscall_abi::EINVAL),
    }
}

/// ABI v1 Close=12: a0=generation-tagged process-owned handle.
pub fn on_user_close(frame: *mut TrapFrame) -> *mut TrapFrame {
    if current_task_id() != Some(2) { return finish_user_syscall(frame, crate::syscall_abi::EINVAL); }
    let handle = match decode_user_handle(unsafe { (*frame).x[10] }) {
        Some(handle) => handle,
        None => return finish_user_syscall(frame, crate::syscall_abi::EINVAL),
    };
    let process = match current_user_process() {
        Some(process) => process,
        None => return finish_user_syscall(frame, crate::syscall_abi::EINVAL),
    };
    let result = unsafe { (&mut *core::ptr::addr_of_mut!(PROCESS_IO)).close(process, handle) };
    if result.is_ok() { USER_FILE_CLOSE_OBSERVED.store(true, Ordering::Release); finish_user_syscall(frame, 0) }
    else { finish_user_syscall(frame, crate::syscall_abi::EINVAL) }
}

pub fn user_file_io_roundtrip_observed() -> bool {
    USER_FILE_OPEN_OBSERVED.load(Ordering::Acquire)
        && USER_FILE_READ_OBSERVED.load(Ordering::Acquire)
        && USER_FILE_WRITE_OBSERVED.load(Ordering::Acquire)
        && USER_FILE_CLOSE_OBSERVED.load(Ordering::Acquire)
}

pub fn user_timer_preemption_observed() -> bool {
    USER_TIMER_PREEMPTED.load(Ordering::Acquire)
}

pub fn timer_preemption_observed() -> bool {
    TIMER_INTERRUPTS.load(Ordering::Acquire) >= 2
        && TASK_A_TICKS.load(Ordering::Acquire) != 0
        && TASK_B_TICKS.load(Ordering::Acquire) != 0
}
