//! VYNE (GPL-3.0, Anh), a trainer for the title, as a PengVIn mod on the native Linux Mod ABI v1
//! (`pengvin_mod_entry`).
//!
//! VYNE's menu is a ScriptHook VI plug-in written in C++ (the rest of this repository). `port/` is the ScriptHook
//! VI host it runs on; `compat/` stands in for the Win32 calls and the `__try` fault guard. This
//! crate is the Rust half, over `pengvin_mod::Host`. It and `compat/` started as the shim of the
//! community's Kerosene port. `build.rs` compiles the C++ and links it into this library only.
//! The library exports `pengvin_mod_entry` and nothing else; it hands the shim its [`host::Port`]
//! through `vyne_start` (`port/vyne.cpp`).
//!
//! - [`fibers`]: cooperative script fibers over glibc `ucontext` with guarded 8 MiB stacks.
//! - [`keyboard`], [`pad`], [`mouse`]: input state.
//! - [`native`]: the `nativeInit` / `nativePush64` / `nativeCall` builder.
//! - [`shipped`]: puts VYNE's data files where it reads them.
//! - [`image`]: PNG and JPEG pictures.
//! - [`text`]: text for PengVIn's HUD font.
//! - [`wide`]: Win32's UTF-8 / UTF-16 (here UTF-32) conversions.
//! - [`worldfx`]: draws the effects on a Vulkan device of its own.
//! - [`near`]: memory within `rel32` reach of the title image.
pub mod api;
pub mod fibers;
pub mod host;
pub mod image;
pub mod keyboard;
pub mod mouse;
pub mod native;
pub mod near;
pub mod pad;
pub mod shipped;
pub mod text;
pub mod wide;
pub mod worldfx;
pub mod worldfx_frame;

// The C++ half calls these by name, so they carry `no_mangle`, and a cdylib would export
// them all. Hidden, they still bind inside the library and leave `pengvin_mod_entry` the only
// export (tests/load.rs checks it).
std::arch::global_asm!(
    ".hidden blockGameInput, gameInView",
    ".hidden getGameBase, getGameVersion, getHookKey, getHookVersion, getPadState",
    ".hidden keyboardHandlerRegister, keyboardHandlerUnregister, logLine",
    ".hidden nativeCall, nativeExists, nativeInit, nativePush64",
    ".hidden pv_capture_key, pv_capture_mode, pv_capture_mouse, pv_capture_status",
    ".hidden pv_check_update, pv_enumerate, pv_guard_pad, pv_has_patch_paused, pv_mouse_down, pv_near_alloc",
    ".hidden pv_near_code, pv_near_free, pv_near_seal_rx, pv_pad_family, pv_patch_paused",
    ".hidden pv_listen_wheel, pv_persistent, pv_script_program, pv_startup, pv_take_wheel, pv_tls_block",
    ".hidden pv_uppercase, scriptRegister, scriptUnregister, setHookKey, showNotification",
    ".hidden vyin_draw, vyin_memory, vyin_shapes, vyin_stop",
    ".hidden vyfx_close, vyfx_draw, vyfx_memory, vyfx_open, vyfx_probe, vyfx_rest, vyfx_wait",
    ".hidden vhshim_attach, vhshim_data_dir, vhshim_image, vhshim_in_script, vhshim_in_view",
    ".hidden vhshim_stopping, vhshim_title_dir, vhshim_utf8_to_wide, vhshim_wait, vhshim_wide_to_utf8",
    ".hidden vhshim_window_size, vhshim_fold_text, vyne_decode_image, vyne_free_image",
);

// The C++ is linked into the cdylib only, not into this crate's unit tests.
#[cfg(not(test))]
mod entry {
    use pengvin_mod::{EntryFn, HostApi, ModCallbacks};

    unsafe extern "C" {
        /// `port/vyne.cpp`: installs the fault guard and attaches the shim. False: refused.
        fn vyne_start(host: *const HostApi, callbacks: *mut ModCallbacks) -> bool;
    }

    const _: EntryFn = pengvin_mod_entry;

    /// # Safety
    /// PengVIn's call: host and callbacks tables valid for the ABI v1 entry call.
    #[unsafe(no_mangle)]
    pub unsafe extern "C" fn pengvin_mod_entry(
        host: *const HostApi,
        callbacks: *mut ModCallbacks,
    ) -> bool {
        // SAFETY: forwarded directly from the host's ABI v1 entry call.
        unsafe { vyne_start(host, callbacks) }
    }
}
