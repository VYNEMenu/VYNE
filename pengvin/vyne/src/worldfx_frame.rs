//! VYNE's effects in the title's own frame. PengVIn calls a hook before its upscaler, with the title's picture, its
//! depth and a command buffer that is being recorded. Drawn there an effect has the frame's own camera and depth, and
//! goes through the upscaler and frame generation with it: it stands still when the camera turns.
//!
//! `port/worldfx.cpp` has the hook. Until the renderer is made, and without the hook (another upscaler), it shows the
//! pictures of `worldfx.rs` as before. Nothing here waits for the card.
use std::ffi::{CStr, c_char, c_int, c_void};
use std::sync::{Mutex, OnceLock};
use std::thread::JoinHandle;

use ash::vk::{self, Handle};
use pengvin_mod::events::PreUpscaleFrame;

use crate::worldfx::{FRAMES, Job, Renderer};

unsafe extern "C" {
    fn dlopen(name: *const c_char, flags: c_int) -> *mut c_void;
    fn dlsym(library: *mut c_void, name: *const c_char) -> *mut c_void;
}
const RTLD_NOW: c_int = 2;

/// The renderer on the title's device. Never dropped once it drew: the card may still use what it has.
struct Inside {
    renderer: Renderer,
    /// What the card writes to a slot's memory when it is done with it.
    numbers: [u32; FRAMES],
    number: u32,
    slot: usize,
}

enum State {
    None,
    Making(JoinHandle<Result<Renderer, String>>),
    Ready(Box<Inside>),
    Off,
}

static SHAPES: OnceLock<Vec<u16>> = OnceLock::new();
/// The state and the device it is for.
static STATE: Mutex<(State, usize)> = Mutex::new((State::None, 0));

fn open(frame: &PreUpscaleFrame) -> Option<(ash::Device, vk::PhysicalDeviceMemoryProperties)> {
    let get = frame.get_device_proc_addr?;
    // SAFETY: the live device PengVIn describes, and its own way to find functions.
    let device = unsafe {
        ash::Device::load_with(
            |name: &CStr| get(frame.device, name.as_ptr()).map_or(std::ptr::null(), |f| f as *const c_void),
            vk::Device::from_raw(frame.device as u64),
        )
    };
    // SAFETY: the system's Vulkan loader, which PengVIn uses; its function takes any of its cards.
    let memory = unsafe {
        let library = dlopen(c"libvulkan.so.1".as_ptr(), RTLD_NOW);
        let found = (!library.is_null()).then(|| dlsym(library, c"vkGetPhysicalDeviceMemoryProperties".as_ptr()))?;
        if found.is_null() {
            return None;
        }
        let ask = std::mem::transmute::<*mut c_void, vk::PFN_vkGetPhysicalDeviceMemoryProperties>(found);
        let mut memory = vk::PhysicalDeviceMemoryProperties::default();
        ask(vk::PhysicalDevice::from_raw(frame.physical_device as u64), &mut memory);
        memory
    };
    Some((device, memory))
}

fn fits(frame: &PreUpscaleFrame) -> bool {
    let (w, h) = (frame.color_width, frame.color_height);
    frame.size as usize >= size_of::<PreUpscaleFrame>() && frame.cmd != 0 && frame.color_image != 0 && frame.depth_image != 0
        && (64..=8192).contains(&w) && (64..=8192).contains(&h)
}

fn memory(frame: &PreUpscaleFrame, corners: u32) -> Option<*mut u8> {
    if !fits(frame) {
        return None;
    }
    let mut state = STATE.lock().ok()?;
    if state.1 != frame.device {
        // Another device: what the old one had went with it.
        std::mem::forget(std::mem::replace(&mut state.0, State::None));
        state.1 = frame.device;
    }
    match &mut state.0 {
        State::None => {
            let shapes = SHAPES.get()?;
            // Its programs take the driver a moment, which the title's frame must not wait for.
            state.0 = match open(frame) {
                Some((device, memory)) => State::Making(std::thread::spawn(move || Renderer::inside(device, memory, shapes))),
                None => State::Off,
            };
            None
        }
        State::Making(thread) if thread.is_finished() => {
            let State::Making(thread) = std::mem::replace(&mut state.0, State::Off) else { return None };
            if let Ok(Ok(renderer)) = thread.join() {
                state.0 = State::Ready(Box::new(Inside { renderer, numbers: [0; FRAMES], number: 0, slot: 0 }));
            }
            None
        }
        State::Making(_) | State::Off => None,
        State::Ready(inside) => {
            let slot = (0..FRAMES).map(|i| (inside.slot + 1 + i) % FRAMES).find(|&i| inside.renderer.done(i, inside.numbers[i]))?;
            let size = (frame.color_width, frame.color_height);
            let at = inside.renderer.size(size).and_then(|()| inside.renderer.memory(slot, u64::from(corners)));
            inside.slot = slot;
            at.ok()
        }
    }
}

/// The cracks' shapes and the noise (`MakeShapes`), once.
///
/// # Safety
/// `shapes` has `n` words.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn vyin_shapes(shapes: *const u16, n: usize) {
    // SAFETY: the caller's.
    let _ = SHAPES.set(unsafe { std::slice::from_raw_parts(shapes, n) }.to_vec());
}

/// Memory for what to draw in this frame, laid out as for `vyfx_memory`, or null when it cannot be drawn there (yet).
///
/// # Safety
/// `frame` is as PengVIn gives it to its hook, in that call.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn vyin_memory(frame: *const PreUpscaleFrame, corners: u32) -> *mut u8 {
    // SAFETY: the caller's frame, live for this call.
    let Some(frame) = (unsafe { frame.as_ref() }) else { return std::ptr::null_mut() };
    std::panic::catch_unwind(|| memory(frame, corners)).ok().flatten().unwrap_or(std::ptr::null_mut())
}

/// Records the drawing of what the memory has into the title's frame.
///
/// # Safety
/// Right after `vyin_memory` gave memory for this frame, on the same thread.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn vyin_draw(frame: *const PreUpscaleFrame, job: *const Job) -> bool {
    // SAFETY: the caller's.
    let (Some(frame), Some(job)) = (unsafe { (frame.as_ref(), job.as_ref()) }) else { return false };
    let drawn = std::panic::catch_unwind(|| {
        let mut state = STATE.lock().ok()?;
        let State::Ready(inside) = &mut state.0 else { return None };
        inside.number = inside.number.wrapping_add(1).max(1);
        let (slot, number) = (inside.slot, inside.number);
        let (colour, depth) = (vk::Image::from_raw(frame.color_image), vk::Image::from_raw(frame.depth_image));
        inside.renderer.frame(vk::CommandBuffer::from_raw(frame.cmd as u64), slot, job, colour, depth, number).ok()?;
        inside.numbers[slot] = number;
        Some(())
    });
    matches!(drawn, Ok(Some(())))
}

/// When the mod goes: waits for the thread that makes the renderer, and leaves a used one to the title's device.
#[unsafe(no_mangle)]
pub extern "C" fn vyin_stop() {
    let Ok(mut state) = STATE.lock() else { return };
    match std::mem::replace(&mut state.0, State::Off) {
        State::Making(thread) => {
            let _ = thread.join();
        }
        ready => std::mem::forget(ready),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn frame() -> PreUpscaleFrame {
        PreUpscaleFrame {
            size: size_of::<PreUpscaleFrame>() as u32,
            device: 1,
            physical_device: 1,
            get_device_proc_addr: None,
            cmd: 1,
            color_image: 1,
            color_width: 1920,
            color_height: 1072,
            depth_image: 1,
            motion_image: 1,
            output_image: 1,
        }
    }

    #[test]
    fn only_a_whole_frame_is_drawn_in() {
        assert!(fits(&frame()));
        assert!(!fits(&PreUpscaleFrame { depth_image: 0, ..frame() }));
        assert!(!fits(&PreUpscaleFrame { color_width: 0, ..frame() }));
        assert!(!fits(&PreUpscaleFrame { size: 8, ..frame() }));
    }

    #[test]
    fn nothing_is_drawn_before_the_shapes_are_there() {
        // SAFETY: a frame of numbers that nothing follows without shapes.
        assert!(unsafe { vyin_memory(&frame(), 0) }.is_null());
        assert!(!unsafe { vyin_draw(&frame(), std::ptr::null()) });
    }
}
