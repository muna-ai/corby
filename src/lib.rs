/*
*   Corby
*   Copyright © 2026 NatML Inc. All rights reserved.
*/

//! Host bindings for Corby.
//!
//! Linking this crate loads the Corby server into the host process. The host
//! creates one [`Scheduler`] and one [`Allocator`] at startup and makes them
//! the defaults. Models reach them through the Corby client by passing NULL,
//! so they never hold these handles.
//!
//! Unset a default before releasing it. Dropping a handle that the server
//! still considers busy leaves the native object alive.

use std::ffi::{c_char, c_void, CStr, CString};
use std::fmt;
use std::mem::ManuallyDrop;
use std::ptr::{null, null_mut, NonNull};

/// The binary interface version these bindings were written against.
pub const ABI_VERSION: u32 = 2;

mod sys {
    use std::ffi::{c_char, c_void};

    use super::MemoryStats;

    pub const OBJECTIVE_RATE: u32 = 1;
    pub const OBJECTIVE_FIRST_UNIT: u32 = 2;
    pub const OBJECTIVE_COMPLETION: u32 = 3;
    pub const VALUE_FLOAT32: u32 = 1;
    pub const VALUE_FLOAT64: u32 = 2;
    pub const VALUE_INT64: u32 = 3;

    /// cor_stream_value_t.
    #[repr(C)]
    #[derive(Clone, Copy)]
    pub struct Value {
        pub type_: u32,
        pub data: Data,
    }

    #[repr(C)]
    #[derive(Clone, Copy)]
    pub union Data {
        pub i64_: i64,
        pub f32_: f32,
        pub f64_: f64,
        pub boolean: bool,
        pub string: *const c_char,
    }

    /// cor_stream_objective_t.
    #[repr(C)]
    pub struct Objective {
        pub type_: u32,
        pub target: Value,
    }

    extern "C" {
        pub fn cor_abi_version() -> u32;
        pub fn cor_discardable_allocator_create(limit_bytes: u64, result: *mut *mut c_void) -> i32;
        pub fn cor_discardable_allocator_release(allocator: *mut c_void) -> i32;
        pub fn cor_discardable_allocator_set_default(allocator: *mut c_void) -> i32;
        pub fn cor_discardable_allocator_stats(allocator: *const c_void, result: *mut MemoryStats) -> i32;
        pub fn cor_stream_scheduler_create(device_ids: *const i32, device_count: u32, result: *mut *mut c_void) -> i32;
        pub fn cor_stream_scheduler_release(scheduler: *mut c_void) -> i32;
        pub fn cor_stream_scheduler_set_default(scheduler: *mut c_void) -> i32;
        pub fn cor_stream_scheduler_set_objectives(
            scheduler: *mut c_void,
            label: *const c_char,
            objectives: *const Objective,
            objective_count: u32,
        ) -> i32;
        pub fn cor_stream_scheduler_generation(scheduler: *mut c_void, result: *mut u64) -> i32;
        pub fn cor_stream_scheduler_clients(scheduler: *mut c_void, clients: *mut *mut c_void, count: *mut u32) -> i32;
        pub fn cor_stream_client_release(client: *mut c_void) -> i32;
        pub fn cor_stream_client_id(client: *const c_void, result: *mut u64) -> i32;
        pub fn cor_stream_client_label(client: *const c_void, result: *mut *const c_char) -> i32;
        pub fn cor_stream_client_devices(client: *const c_void, device_ids: *mut i32, count: *mut u32) -> i32;
        pub fn cor_stream_client_objective(client: *const c_void, type_: u32, result: *mut Value) -> i32;
    }
}

/// A failed Corby call. Mirrors cor_status_t without COR_OK.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum Status {
    InvalidArgument,
    Unsupported,
    Busy,
    Conflict,
    Internal,
    NotFound,
    LimitExceeded,
    OutOfMemory,
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub struct Error(pub Status);

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "Corby call failed: {:?}", self.0)
    }
}

impl std::error::Error for Error {}

pub type Result<T> = std::result::Result<T, Error>;

fn check(code: i32) -> Result<()> {
    let status = match code {
        0 => return Ok(()),
        1 => Status::InvalidArgument,
        2 => Status::Unsupported,
        3 => Status::Busy,
        4 => Status::Conflict,
        6 => Status::NotFound,
        7 => Status::LimitExceeded,
        8 => Status::OutOfMemory,
        _ => Status::Internal,
    };
    Err(Error(status))
}

/// The ABI version of the loaded server.
pub fn abi_version() -> u32 {
    unsafe { sys::cor_abi_version() }
}

/// A snapshot of an allocator's memory accounting. See cor_discardable_memory_stats_t.
#[repr(C)]
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub struct MemoryStats {
    pub limit_bytes: u64,
    pub committed_bytes: u64,
    pub resident_bytes: u64,
    pub protected_bytes: u64,
    pub free_bytes: u64,
    pub overhead_bytes: u64,
}

/// Discardable host memory shared by the process's models.
#[derive(Debug)]
pub struct Allocator {
    raw: NonNull<c_void>,
}

// The server synchronizes every call on an allocator.
unsafe impl Send for Allocator {}
unsafe impl Sync for Allocator {}

impl Allocator {
    pub fn new(limit_bytes: u64) -> Result<Self> {
        let mut raw = null_mut();
        check(unsafe { sys::cor_discardable_allocator_create(limit_bytes, &mut raw) })?;
        let raw = NonNull::new(raw).ok_or(Error(Status::Internal))?;
        Ok(Self { raw })
    }

    /// Make this the allocator that models reach by passing NULL.
    pub fn set_default(&self) -> Result<()> {
        check(unsafe { sys::cor_discardable_allocator_set_default(self.raw.as_ptr()) })
    }

    /// Leave the process with no default allocator.
    pub fn unset_default() -> Result<()> {
        check(unsafe { sys::cor_discardable_allocator_set_default(null_mut()) })
    }

    /// Statistics of the default allocator, whoever created it.
    pub fn default_stats() -> Result<MemoryStats> {
        let mut stats = MemoryStats::default();
        check(unsafe { sys::cor_discardable_allocator_stats(null(), &mut stats) })?;
        Ok(stats)
    }

    pub fn stats(&self) -> Result<MemoryStats> {
        let mut stats = MemoryStats::default();
        check(unsafe { sys::cor_discardable_allocator_stats(self.raw.as_ptr(), &mut stats) })?;
        Ok(stats)
    }

    /// Release the allocator. On failure, such as while it is the default
    /// or models hold allocations, the handle is returned with the error.
    pub fn release(self) -> std::result::Result<(), (Self, Error)> {
        let this = ManuallyDrop::new(self);
        match check(unsafe { sys::cor_discardable_allocator_release(this.raw.as_ptr()) }) {
            Ok(()) => Ok(()),
            Err(error) => Err((ManuallyDrop::into_inner(this), error)),
        }
    }
}

impl Drop for Allocator {
    fn drop(&mut self) {
        let _ = unsafe { sys::cor_discardable_allocator_release(self.raw.as_ptr()) };
    }
}

/// A service level the clients of a label need. See cor_stream_objective_t.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum Objective {
    /// Units per second for each session, at least.
    Rate(f64),
    /// Seconds from a session's start to its first unit, at most.
    FirstUnit(f64),
    /// Seconds from a session's start to its end, at most.
    Completion(f64),
}

impl Objective {
    fn raw(self) -> sys::Objective {
        let (type_, target) = match self {
            Self::Rate(target)       => (sys::OBJECTIVE_RATE, target),
            Self::FirstUnit(target)  => (sys::OBJECTIVE_FIRST_UNIT, target),
            Self::Completion(target) => (sys::OBJECTIVE_COMPLETION, target),
        };
        sys::Objective {
            type_,
            target: sys::Value { type_: sys::VALUE_FLOAT64, data: sys::Data { f64_: target } },
        }
    }
}

/// One model attached to a scheduler.
#[derive(Clone, Debug, PartialEq)]
pub struct ClientInfo {
    /// Unique within the scheduler, and never reused.
    pub id: u64,
    /// The label the model registered under, such as its predictor tag.
    pub label: Option<String>,
    /// Devices the model has queues on, ascending.
    pub devices: Vec<i32>,
    /// What the model is being held to, from its label.
    pub objectives: Vec<Objective>,
}

/// Read a client through a native handle.
unsafe fn client_info(client: *const c_void) -> Result<ClientInfo> {
    let mut id = 0;
    check(sys::cor_stream_client_id(client, &mut id))?;
    let mut label: *const c_char = null();
    check(sys::cor_stream_client_label(client, &mut label))?;
    let mut devices = Vec::new();
    let mut count = 0;
    loop {
        devices.resize(count as usize, 0);
        let capacity = count;
        check(sys::cor_stream_client_devices(client, devices.as_mut_ptr(), &mut count))?;
        if count <= capacity {
            devices.truncate(count as usize);
            break;
        }
    }
    let mut objectives = Vec::new();
    for type_ in [sys::OBJECTIVE_RATE, sys::OBJECTIVE_FIRST_UNIT, sys::OBJECTIVE_COMPLETION] {
        let mut target = sys::Value { type_: 0, data: sys::Data { i64_: 0 } };
        match check(sys::cor_stream_client_objective(client, type_, &mut target)) {
            Ok(()) => {}
            Err(Error(Status::NotFound)) => continue,
            Err(error) => return Err(error),
        }
        let target = match target.type_ {
            sys::VALUE_FLOAT32 => f64::from(target.data.f32_),
            sys::VALUE_FLOAT64 => target.data.f64_,
            sys::VALUE_INT64 => target.data.i64_ as f64,
            _ => return Err(Error(Status::Internal)),
        };
        objectives.push(match type_ {
            sys::OBJECTIVE_RATE => Objective::Rate(target),
            sys::OBJECTIVE_FIRST_UNIT => Objective::FirstUnit(target),
            _ => Objective::Completion(target),
        });
    }
    Ok(ClientInfo {
        id,
        label: (!label.is_null()).then(|| CStr::from_ptr(label).to_string_lossy().into_owned()),
        devices,
        objectives,
    })
}

/// Schedules the stream work of every model on a set of CUDA devices.
#[derive(Debug)]
pub struct Scheduler {
    raw: NonNull<c_void>,
}

// The server synchronizes every call on a scheduler.
unsafe impl Send for Scheduler {}
unsafe impl Sync for Scheduler {}

impl Scheduler {
    /// An empty slice binds every CUDA device visible to the process.
    pub fn new(device_ids: &[i32]) -> Result<Self> {
        let count = u32::try_from(device_ids.len()).map_err(|_| Error(Status::InvalidArgument))?;
        let ids = if device_ids.is_empty() { null() } else { device_ids.as_ptr() };
        let mut raw = null_mut();
        check(unsafe { sys::cor_stream_scheduler_create(ids, count, &mut raw) })?;
        let raw = NonNull::new(raw).ok_or(Error(Status::Internal))?;
        Ok(Self { raw })
    }

    /// Make this the scheduler that models reach by passing NULL.
    pub fn set_default(&self) -> Result<()> {
        check(unsafe { sys::cor_stream_scheduler_set_default(self.raw.as_ptr()) })
    }

    /// Leave the process with no default scheduler.
    pub fn unset_default() -> Result<()> {
        check(unsafe { sys::cor_stream_scheduler_set_default(null_mut()) })
    }

    /// Replace the objectives of every model with a label, including models
    /// that load later. An empty slice clears them.
    pub fn set_objectives(
        &self,
        label: &str,
        objectives: &[Objective]
    ) -> Result<()> {
        let label = CString::new(label).map_err(|_| Error(Status::InvalidArgument))?;
        let count = u32::try_from(objectives.len()).map_err(|_| Error(Status::InvalidArgument))?;
        let raw: Vec<sys::Objective> = objectives.iter().map(|objective| objective.raw()).collect();
        let pointer = if raw.is_empty() { null() } else { raw.as_ptr() };
        check(unsafe { sys::cor_stream_scheduler_set_objectives(self.raw.as_ptr(), label.as_ptr(), pointer, count) })
    }

    /// Changes whenever a model attaches, detaches, or starts or stops using
    /// a device.
    pub fn generation(&self) -> Result<u64> {
        let mut generation = 0;
        check(unsafe { sys::cor_stream_scheduler_generation(self.raw.as_ptr(), &mut generation) })?;
        Ok(generation)
    }

    /// The models attached to the scheduler, in the order they attached.
    pub fn clients(&self) -> Result<Vec<ClientInfo>> {
        let mut handles: Vec<*mut c_void> = Vec::new();
        let mut count = 0;
        loop {
            // Leave room for models that attach between the two calls.
            handles.resize(count as usize + 4, null_mut());
            let capacity = handles.len() as u32;
            count = capacity;
            let status = unsafe { sys::cor_stream_scheduler_clients(self.raw.as_ptr(), handles.as_mut_ptr(), &mut count) };
            check(status)?;
            if count <= capacity {
                handles.truncate(count as usize);
                break;
            }
            for handle in handles.drain(..) {
                unsafe { sys::cor_stream_client_release(handle) };
            }
        }
        let clients = handles.iter().map(|&handle| unsafe { client_info(handle) }).collect();
        for handle in handles {
            unsafe { sys::cor_stream_client_release(handle) };
        }
        clients
    }

    /// Release the scheduler. On failure, such as while it is the default
    /// or models hold clients, the handle is returned with the error.
    pub fn release(self) -> std::result::Result<(), (Self, Error)> {
        let this = ManuallyDrop::new(self);
        match check(unsafe { sys::cor_stream_scheduler_release(this.raw.as_ptr()) }) {
            Ok(()) => Ok(()),
            Err(error) => Err((ManuallyDrop::into_inner(this), error)),
        }
    }
}

impl Drop for Scheduler {
    fn drop(&mut self) {
        let _ = unsafe { sys::cor_stream_scheduler_release(self.raw.as_ptr()) };
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    // Defaults are process-wide, so everything that touches them runs in
    // one test.
    #[test]
    fn host_lifecycle() {
        assert_eq!(abi_version(), ABI_VERSION);
        assert_eq!(Allocator::new(0).unwrap_err(), Error(Status::InvalidArgument));
        assert_eq!(Allocator::default_stats().unwrap_err(), Error(Status::NotFound));

        let allocator = Allocator::new(1 << 20).unwrap();
        allocator.set_default().unwrap();
        let stats = Allocator::default_stats().unwrap();
        assert_eq!(stats, allocator.stats().unwrap());
        assert_eq!(stats.limit_bytes, 1 << 20);
        assert_eq!(stats.resident_bytes, 0);
        let (allocator, error) = allocator.release().unwrap_err();
        assert_eq!(error, Error(Status::Busy));
        Allocator::unset_default().unwrap();
        allocator.release().unwrap();

        // Device 0 alone, so the test fits a machine with one GPU or none.
        let scheduler = Scheduler::new(&[0]).unwrap();
        assert_eq!(Scheduler::new(&[]).unwrap_err(), Error(Status::Conflict));
        assert_eq!(Scheduler::new(&[0]).unwrap_err(), Error(Status::Conflict));
        assert_eq!(Scheduler::new(&[0, 0]).unwrap_err(), Error(Status::InvalidArgument));
        scheduler.set_objectives("model", &[Objective::Rate(30.0)]).unwrap();
        assert_eq!(
            scheduler.set_objectives("model", &[Objective::Completion(1.0)]).unwrap_err(),
            Error(Status::Unsupported)
        );
        assert_eq!(scheduler.set_objectives("", &[]).unwrap_err(), Error(Status::InvalidArgument));
        assert!(scheduler.clients().unwrap().is_empty());
        assert_eq!(scheduler.generation().unwrap(), 0);
        scheduler.set_default().unwrap();
        let (scheduler, error) = scheduler.release().unwrap_err();
        assert_eq!(error, Error(Status::Busy));
        Scheduler::unset_default().unwrap();
        scheduler.release().unwrap();
        Scheduler::new(&[]).unwrap().release().unwrap();
    }
}
