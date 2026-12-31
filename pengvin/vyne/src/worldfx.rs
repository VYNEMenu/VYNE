//! Draws VYNE's effects (glow, cracks, portals, beam, funnel) on a small Vulkan device of the port's own and hands
//! the picture back in memory. `port/worldfx.cpp` decides what to draw and when, and gives the pictures to PengVIn.
//!
//! The title's own device is never touched. Everything here returns an error instead of stopping the title: without a
//! Vulkan 1.3 card the effects stay off. One thread may prepare and submit while another waits for finished pictures.
use std::ffi::{CStr, c_void};
use std::io::Cursor;

use ash::vk::{self, Handle};

/// Pictures being drawn at once.
const SLOTS: usize = 3;
/// The small picture of the title, and what is seen out of a portal.
const SCENE: (u32, u32) = (320, 180);
const VIEW: (u32, u32) = (1024, 576);
/// `core/worldfx.h`: kSide, kMips, kSlices, kCube.
const SIDE: u32 = 1024;
const MIPS: u32 = 8;
const SLICES: u32 = 4;
const CUBE: u32 = 64;
/// Where a slot's memory has the frame's words, the marks, the small pictures and then the corners.
const MARKS_AT: u64 = 4096;
const SCENE_AT: u64 = MARKS_AT + 64 * 64;
const VIEW_AT: u64 = SCENE_AT + (SCENE.0 * SCENE.1 * 4) as u64;
pub const VERTS_AT: u64 = VIEW_AT + (VIEW.0 * VIEW.1 * 4 * 2) as u64;
const CONSTS: u64 = 592;

const LIGHT: vk::Format = vk::Format::R16G16B16A16_SFLOAT;
const RGBA: vk::Format = vk::Format::R8G8B8A8_UNORM;
const FAR: vk::Format = vk::Format::R32_SFLOAT;
const DEPTH: vk::Format = vk::Format::D32_SFLOAT;
const FOUR: vk::SampleCountFlags = vk::SampleCountFlags::TYPE_4;
const ONE: vk::SampleCountFlags = vk::SampleCountFlags::TYPE_1;
const READ: vk::ImageLayout = vk::ImageLayout::SHADER_READ_ONLY_OPTIMAL;

/// What to draw: as `FxJob` in `port/worldfx.cpp`.
#[repr(C)]
#[derive(Clone, Copy)]
pub struct Job {
    /// The part of the picture wanted: x, y, width, height.
    pub rect: [u32; 4],
    pub corners: u32,
    pub covers: u32,
    pub storm: u32,
    /// Which small pictures the slot's memory has anew: 1 the title's, 2 and 4 what is seen out of a portal.
    pub fresh: u32,
}

struct Image {
    image: vk::Image,
    memory: vk::DeviceMemory,
    view: vk::ImageView,
    size: (u32, u32),
}

struct Buffer {
    buffer: vk::Buffer,
    memory: vk::DeviceMemory,
    at: *mut u8,
    size: u64,
}

impl Buffer {
    const NONE: Self = Self { buffer: vk::Buffer::null(), memory: vk::DeviceMemory::null(), at: std::ptr::null_mut(), size: 0 };
}

struct Slot {
    cmd: vk::CommandBuffer,
    fence: vk::Fence,
    up: Buffer,
    back: Buffer,
    sets: [vk::DescriptorSet; 5],
}

/// What depends on the picture's size.
struct Sized {
    size: (u32, u32),
    cover: Image,
    depth: Image,
    mask: Image,
    half: [Image; 2],
    quarter: [Image; 2],
    stormy: Image,
    out: Image,
}

#[derive(Clone, Copy)]
enum Program {
    Cover,
    People,
    Shrink,
    Blur,
    Storm,
    Main,
}

pub struct Renderer {
    device: ash::Device,
    instance: ash::Instance,
    _entry: ash::Entry,
    memory: vk::PhysicalDeviceMemoryProperties,
    queue: vk::Queue,
    pool: vk::CommandPool,
    set_layout: vk::DescriptorSetLayout,
    layout: vk::PipelineLayout,
    descriptors: vk::DescriptorPool,
    samplers: [vk::Sampler; 2],
    pipelines: [vk::Pipeline; 6],
    slots: [Slot; SLOTS],
    cracks: Image,
    noise: Image,
    scene: Image,
    views: [Image; 2],
    sized: Option<Sized>,
}
// SAFETY: `up` pointers are mapped memory owned by the renderer; callers keep a slot to one thread at a time.
unsafe impl Send for Renderer {}
unsafe impl Sync for Renderer {}

type Res<T> = Result<T, String>;
fn why(what: &'static str) -> impl Fn(vk::Result) -> String {
    move |e| format!("{what}: {e}")
}

fn range(mips: u32, layers: u32, depth: bool) -> vk::ImageSubresourceRange {
    let aspect = if depth { vk::ImageAspectFlags::DEPTH } else { vk::ImageAspectFlags::COLOR };
    vk::ImageSubresourceRange::default().aspect_mask(aspect).level_count(mips).layer_count(layers)
}

/// The most capable real card, as PengVIn picks it, with a queue that draws.
fn card(instance: &ash::Instance) -> Res<(vk::PhysicalDevice, u32, String)> {
    let all = unsafe { instance.enumerate_physical_devices() }.map_err(why("no cards"))?;
    let mut best: Option<(u64, vk::PhysicalDevice, u32, String)> = None;
    for card in all {
        let about = unsafe { instance.get_physical_device_properties(card) };
        if about.api_version < vk::API_VERSION_1_3 {
            continue;
        }
        let queues = unsafe { instance.get_physical_device_queue_family_properties(card) };
        let Some(family) = queues.iter().position(|q| q.queue_flags.contains(vk::QueueFlags::GRAPHICS)) else { continue };
        let kind = match about.device_type {
            vk::PhysicalDeviceType::DISCRETE_GPU => 3u64,
            vk::PhysicalDeviceType::INTEGRATED_GPU => 2,
            vk::PhysicalDeviceType::VIRTUAL_GPU => 1,
            _ => 0,
        };
        // A picture painted by the processor would take the title's time.
        if kind == 0 && std::env::var_os("VYNE_FX_ANY_CARD").is_none() {
            continue;
        }
        let memory = unsafe { instance.get_physical_device_memory_properties(card) };
        let local = memory.memory_heaps_as_slice().iter().filter(|h| h.flags.contains(vk::MemoryHeapFlags::DEVICE_LOCAL));
        let score = kind << 48 | (local.map(|h| h.size).max().unwrap_or(0) >> 20);
        if best.as_ref().is_none_or(|b| score > b.0) {
            let name = about.device_name_as_c_str().map(CStr::to_string_lossy).unwrap_or_default().into_owned();
            best = Some((score, card, family as u32, name));
        }
    }
    best.map(|(_, card, family, name)| (card, family, name)).ok_or_else(|| "no card with Vulkan 1.3".into())
}

struct Maker<'a> {
    device: &'a ash::Device,
    memory: &'a vk::PhysicalDeviceMemoryProperties,
}

impl Maker<'_> {
    fn allocate(&self, need: vk::MemoryRequirements, wants: &[vk::MemoryPropertyFlags]) -> Res<vk::DeviceMemory> {
        for want in wants {
            for (i, kind) in self.memory.memory_types_as_slice().iter().enumerate() {
                if need.memory_type_bits & (1 << i) != 0 && kind.property_flags.contains(*want) {
                    let info = vk::MemoryAllocateInfo::default().allocation_size(need.size).memory_type_index(i as u32);
                    if let Ok(memory) = unsafe { self.device.allocate_memory(&info, None) } {
                        return Ok(memory);
                    }
                }
            }
        }
        Err("not enough memory".into())
    }

    fn buffer(&self, size: u64, usage: vk::BufferUsageFlags, wants: &[vk::MemoryPropertyFlags]) -> Res<Buffer> {
        let d = self.device;
        let buffer = unsafe { d.create_buffer(&vk::BufferCreateInfo::default().size(size).usage(usage), None) }
            .map_err(why("a buffer"))?;
        let made = (|| {
            let memory = self.allocate(unsafe { d.get_buffer_memory_requirements(buffer) }, wants)?;
            let at = unsafe { d.bind_buffer_memory(buffer, memory, 0) }
                .and_then(|()| unsafe { d.map_memory(memory, 0, vk::WHOLE_SIZE, vk::MemoryMapFlags::empty()) });
            at.map(|at| (memory, at)).map_err(|e| {
                unsafe { d.free_memory(memory, None) };
                format!("a buffer's memory: {e}")
            })
        })();
        match made {
            Ok((memory, at)) => Ok(Buffer { buffer, memory, at: at.cast(), size }),
            Err(e) => {
                unsafe { d.destroy_buffer(buffer, None) };
                Err(e)
            }
        }
    }

    fn image(&self, info: vk::ImageCreateInfo<'_>, kind: vk::ImageViewType) -> Res<Image> {
        let d = self.device;
        let info = info.tiling(vk::ImageTiling::OPTIMAL).initial_layout(vk::ImageLayout::UNDEFINED);
        let image = unsafe { d.create_image(&info, None) }.map_err(why("a picture"))?;
        let mut made = Image {
            image,
            memory: vk::DeviceMemory::null(),
            view: vk::ImageView::null(),
            size: (info.extent.width, info.extent.height),
        };
        let mut fill = || {
            made.memory = self.allocate(
                unsafe { d.get_image_memory_requirements(image) },
                &[vk::MemoryPropertyFlags::DEVICE_LOCAL, vk::MemoryPropertyFlags::empty()],
            )?;
            unsafe { d.bind_image_memory(image, made.memory, 0) }.map_err(why("a picture's memory"))?;
            let view = vk::ImageViewCreateInfo::default().image(image).view_type(kind).format(info.format);
            let view = view.subresource_range(range(info.mip_levels, info.array_layers, info.format == DEPTH));
            made.view = unsafe { d.create_image_view(&view, None) }.map_err(why("a picture's view"))?;
            Ok(())
        };
        if let Err(e) = fill() {
            destroy_image(d, &made);
            return Err(e);
        }
        Ok(made)
    }

    fn flat(&self, size: (u32, u32), format: vk::Format, samples: vk::SampleCountFlags, usage: vk::ImageUsageFlags) -> Res<Image> {
        let info = vk::ImageCreateInfo::default().image_type(vk::ImageType::TYPE_2D).format(format);
        let info = info.extent(vk::Extent3D { width: size.0, height: size.1, depth: 1 }).mip_levels(1).array_layers(1);
        self.image(info.samples(samples).usage(usage), vk::ImageViewType::TYPE_2D)
    }
}

fn destroy_image(d: &ash::Device, i: &Image) {
    unsafe {
        d.destroy_image_view(i.view, None);
        d.destroy_image(i.image, None);
        d.free_memory(i.memory, None);
    }
}
fn destroy_buffer(d: &ash::Device, b: &Buffer) {
    unsafe {
        d.destroy_buffer(b.buffer, None);
        d.free_memory(b.memory, None);
    }
}

const HOST: vk::MemoryPropertyFlags =
    vk::MemoryPropertyFlags::from_raw(vk::MemoryPropertyFlags::HOST_VISIBLE.as_raw() | vk::MemoryPropertyFlags::HOST_COHERENT.as_raw());
const CACHED: vk::MemoryPropertyFlags =
    vk::MemoryPropertyFlags::from_raw(HOST.as_raw() | vk::MemoryPropertyFlags::HOST_CACHED.as_raw());

impl Renderer {
    /// `shapes`: what `MakeShapes` (`src/core/worldfx_shapes.cpp`) made.
    pub fn new(shapes: &[u16]) -> Res<(Self, String)> {
        // SAFETY: the system's own Vulkan loader, which PengVIn has loaded as well.
        let entry = unsafe { ash::Entry::load() }.map_err(|e| format!("no Vulkan: {e}"))?;
        let app = vk::ApplicationInfo::default().application_name(c"VYNE effects").api_version(vk::API_VERSION_1_3);
        let instance = unsafe { entry.create_instance(&vk::InstanceCreateInfo::default().application_info(&app), None) }
            .map_err(why("no Vulkan instance"))?;
        let opened = card(&instance).and_then(|(card, family, name)| {
            let queues = [vk::DeviceQueueCreateInfo::default().queue_family_index(family).queue_priorities(&[1.0])];
            let mut has = vk::PhysicalDeviceVulkan13Features::default();
            unsafe { instance.get_physical_device_features2(card, &mut vk::PhysicalDeviceFeatures2::default().push_next(&mut has)) };
            if has.dynamic_rendering == 0 {
                return Err("the card's driver cannot draw this way".to_owned());
            }
            let mut use_ = vk::PhysicalDeviceVulkan13Features::default().dynamic_rendering(true);
            let info = vk::DeviceCreateInfo::default().queue_create_infos(&queues).push_next(&mut use_);
            let device = unsafe { instance.create_device(card, &info, None) }.map_err(why("no Vulkan device"))?;
            Ok((card, family, name, device))
        });
        let (card, family, name, device) = match opened {
            Ok(o) => o,
            Err(e) => {
                unsafe { instance.destroy_instance(None) };
                return Err(e);
            }
        };
        let none = || Image { image: vk::Image::null(), memory: vk::DeviceMemory::null(), view: vk::ImageView::null(), size: (0, 0) };
        let mut r = Self {
            memory: unsafe { instance.get_physical_device_memory_properties(card) },
            queue: unsafe { device.get_device_queue(family, 0) },
            device,
            instance,
            _entry: entry,
            pool: vk::CommandPool::null(),
            set_layout: vk::DescriptorSetLayout::null(),
            layout: vk::PipelineLayout::null(),
            descriptors: vk::DescriptorPool::null(),
            samplers: [vk::Sampler::null(); 2],
            pipelines: [vk::Pipeline::null(); 6],
            slots: std::array::from_fn(|_| Slot {
                cmd: vk::CommandBuffer::null(),
                fence: vk::Fence::null(),
                up: Buffer::NONE,
                back: Buffer::NONE,
                sets: [vk::DescriptorSet::null(); 5],
            }),
            cracks: none(),
            noise: none(),
            scene: none(),
            views: [none(), none()],
            sized: None,
        };
        // On an error `r` is dropped here, which frees what was made.
        r.make(family, shapes)?;
        Ok((r, name))
    }

    fn maker(&self) -> Maker<'_> {
        Maker { device: &self.device, memory: &self.memory }
    }

    fn make(&mut self, family: u32, shapes: &[u16]) -> Res<()> {
        let d = &self.device;
        let info = vk::CommandPoolCreateInfo::default().queue_family_index(family);
        self.pool = unsafe { d.create_command_pool(&info.flags(vk::CommandPoolCreateFlags::RESET_COMMAND_BUFFER), None) }
            .map_err(why("commands"))?;
        for (i, sampler) in self.samplers.iter_mut().enumerate() {
            let mode = if i == 0 { vk::SamplerAddressMode::CLAMP_TO_EDGE } else { vk::SamplerAddressMode::REPEAT };
            let info = vk::SamplerCreateInfo::default().mag_filter(vk::Filter::LINEAR).min_filter(vk::Filter::LINEAR);
            let info = info.mipmap_mode(vk::SamplerMipmapMode::LINEAR).max_lod(vk::LOD_CLAMP_NONE);
            *sampler = unsafe { d.create_sampler(&info.address_mode_u(mode).address_mode_v(mode).address_mode_w(mode), None) }
                .map_err(why("a sampler"))?;
        }
        // The numbers are the shaders' registers, as port/worldfx/shaders.py moves them.
        let both = vk::ShaderStageFlags::VERTEX | vk::ShaderStageFlags::FRAGMENT;
        let one = |n: u32, kind| vk::DescriptorSetLayoutBinding::default().binding(n).descriptor_type(kind).descriptor_count(1).stage_flags(both);
        let mut bindings = vec![
            one(0, vk::DescriptorType::UNIFORM_BUFFER),
            one(10, vk::DescriptorType::STORAGE_BUFFER),
            one(11, vk::DescriptorType::STORAGE_BUFFER),
            one(40, vk::DescriptorType::SAMPLER),
            one(41, vk::DescriptorType::SAMPLER),
        ];
        bindings.extend((12..=22).map(|n| one(n, vk::DescriptorType::SAMPLED_IMAGE)));
        self.set_layout = unsafe { d.create_descriptor_set_layout(&vk::DescriptorSetLayoutCreateInfo::default().bindings(&bindings), None) }
            .map_err(why("the layout"))?;
        let layouts = [self.set_layout];
        let push = [vk::PushConstantRange::default().stage_flags(both).size(16)];
        let info = vk::PipelineLayoutCreateInfo::default().set_layouts(&layouts).push_constant_ranges(&push);
        self.layout = unsafe { d.create_pipeline_layout(&info, None) }.map_err(why("the layout"))?;
        let sets = (SLOTS * 5) as u32;
        let many = |ty, n: u32| vk::DescriptorPoolSize { ty, descriptor_count: n * sets };
        let sizes = [
            many(vk::DescriptorType::UNIFORM_BUFFER, 1),
            many(vk::DescriptorType::STORAGE_BUFFER, 2),
            many(vk::DescriptorType::SAMPLER, 2),
            many(vk::DescriptorType::SAMPLED_IMAGE, 11),
        ];
        self.descriptors = unsafe { d.create_descriptor_pool(&vk::DescriptorPoolCreateInfo::default().max_sets(sets).pool_sizes(&sizes), None) }
            .map_err(why("the descriptors"))?;
        let all = [self.set_layout; 5];
        for slot in &mut self.slots {
            let info = vk::CommandBufferAllocateInfo::default().command_pool(self.pool).command_buffer_count(1);
            slot.cmd = unsafe { d.allocate_command_buffers(&info) }.map_err(why("commands"))?[0];
            slot.fence = unsafe { d.create_fence(&vk::FenceCreateInfo::default(), None) }.map_err(why("a fence"))?;
            let info = vk::DescriptorSetAllocateInfo::default().descriptor_pool(self.descriptors).set_layouts(&all);
            slot.sets = unsafe { d.allocate_descriptor_sets(&info) }.map_err(why("the descriptors"))?.try_into().map_err(|_| "the descriptors")?;
        }
        self.make_pipelines()?;
        self.make_shapes(shapes)
    }

    fn make_pipelines(&mut self) -> Res<()> {
        let d = &self.device;
        let module = |bytes: &[u8]| -> Res<vk::ShaderModule> {
            let code = ash::util::read_spv(&mut Cursor::new(bytes)).map_err(|e| format!("a program: {e}"))?;
            unsafe { d.create_shader_module(&vk::ShaderModuleCreateInfo::default().code(&code), None) }.map_err(why("a program"))
        };
        macro_rules! spv {
            ($name:literal) => {
                include_bytes!(concat!(env!("CARGO_MANIFEST_DIR"), "/port/worldfx/", $name, ".spv"))
            };
        }
        let mut modules = Vec::new();
        let mut each = || -> Res<[vk::Pipeline; 6]> {
            for bytes in [
                &spv!("corner")[..], spv!("whole"), spv!("distance"), spv!("paint"), spv!("shrink"), spv!("blur"), spv!("storm"), spv!("main"),
            ] {
                modules.push(module(bytes)?);
            }
            let mut made = [vk::Pipeline::null(); 6];
            for (i, format) in [FAR, RGBA, LIGHT, LIGHT, LIGHT, RGBA].into_iter().enumerate() {
                let shapes = i < 2;
                let stage = |s, m| vk::PipelineShaderStageCreateInfo::default().stage(s).module(m).name(c"main");
                let stages = [
                    stage(vk::ShaderStageFlags::VERTEX, modules[usize::from(!shapes)]),
                    stage(vk::ShaderStageFlags::FRAGMENT, modules[2 + i]),
                ];
                let input = vk::PipelineVertexInputStateCreateInfo::default();
                let assembly = vk::PipelineInputAssemblyStateCreateInfo::default().topology(vk::PrimitiveTopology::TRIANGLE_LIST);
                let view = vk::PipelineViewportStateCreateInfo::default().viewport_count(1).scissor_count(1);
                let raster = vk::PipelineRasterizationStateCreateInfo::default().line_width(1.0);
                let samples = vk::PipelineMultisampleStateCreateInfo::default().rasterization_samples(if shapes { FOUR } else { ONE });
                let test = i == Program::Cover as usize;
                let depth = vk::PipelineDepthStencilStateCreateInfo::default().depth_test_enable(test).depth_write_enable(test);
                let depth = depth.depth_compare_op(vk::CompareOp::GREATER);
                let plain = [vk::PipelineColorBlendAttachmentState::default().color_write_mask(vk::ColorComponentFlags::RGBA)];
                let blend = vk::PipelineColorBlendStateCreateInfo::default().attachments(&plain);
                let dynamic = [vk::DynamicState::VIEWPORT, vk::DynamicState::SCISSOR];
                let dynamic = vk::PipelineDynamicStateCreateInfo::default().dynamic_states(&dynamic);
                let formats = [format];
                let mut target = vk::PipelineRenderingCreateInfo::default().color_attachment_formats(&formats);
                if test {
                    target = target.depth_attachment_format(DEPTH);
                }
                let info = vk::GraphicsPipelineCreateInfo::default().stages(&stages).vertex_input_state(&input);
                let info = info.input_assembly_state(&assembly).viewport_state(&view).rasterization_state(&raster);
                let info = info.multisample_state(&samples).depth_stencil_state(&depth).color_blend_state(&blend);
                let info = info.dynamic_state(&dynamic).layout(self.layout).push_next(&mut target);
                match unsafe { d.create_graphics_pipelines(vk::PipelineCache::null(), &[info], None) } {
                    Ok(p) => made[i] = p[0],
                    Err((_, e)) => {
                        for p in made {
                            unsafe { d.destroy_pipeline(p, None) };
                        }
                        return Err(format!("program {i}: {e}"));
                    }
                }
            }
            Ok(made)
        };
        let made = each();
        for m in modules {
            unsafe { d.destroy_shader_module(m, None) };
        }
        self.pipelines = made?;
        Ok(())
    }

    /// The cracks' shapes, the noise, and the small pictures (grey until there are real ones).
    fn make_shapes(&mut self, shapes: &[u16]) -> Res<()> {
        let sides: Vec<u32> = (0..MIPS).map(|m| SIDE >> m).collect();
        let words = sides.iter().map(|&s| (s * s * SLICES * 4) as usize).sum::<usize>() + (CUBE * CUBE * CUBE * 4) as usize;
        if shapes.len() < words {
            return Err("the shapes are too short".into());
        }
        let usage = vk::ImageUsageFlags::SAMPLED | vk::ImageUsageFlags::TRANSFER_DST;
        let info = vk::ImageCreateInfo::default().format(LIGHT).samples(ONE).usage(usage);
        let flat = info.image_type(vk::ImageType::TYPE_2D).extent(vk::Extent3D { width: SIDE, height: SIDE, depth: 1 });
        self.cracks = self.maker().image(flat.mip_levels(MIPS).array_layers(SLICES), vk::ImageViewType::TYPE_2D_ARRAY)?;
        let cube = info.image_type(vk::ImageType::TYPE_3D).extent(vk::Extent3D { width: CUBE, height: CUBE, depth: CUBE });
        self.noise = self.maker().image(cube.mip_levels(1).array_layers(1), vk::ImageViewType::TYPE_3D)?;
        self.scene = self.maker().flat(SCENE, RGBA, ONE, usage)?;
        for i in 0..2 {
            self.views[i] = self.maker().flat(VIEW, RGBA, ONE, usage)?;
        }
        let bytes = words as u64 * 2;
        let up = self.maker().buffer(bytes, vk::BufferUsageFlags::TRANSFER_SRC, &[HOST])?;
        // SAFETY: `up` has room for `words`, and `shapes` has as many.
        unsafe { up.at.copy_from_nonoverlapping(shapes.as_ptr().cast(), bytes as usize) };
        let d = &self.device;
        let cmd = self.slots[0].cmd;
        let run = || -> Result<(), vk::Result> {
            unsafe {
                d.begin_command_buffer(cmd, &vk::CommandBufferBeginInfo::default().flags(vk::CommandBufferUsageFlags::ONE_TIME_SUBMIT))?;
                let to = vk::ImageLayout::TRANSFER_DST_OPTIMAL;
                self.turn(cmd, &self.cracks, vk::ImageLayout::UNDEFINED, to, range(MIPS, SLICES, false));
                for i in [&self.noise, &self.scene, &self.views[0], &self.views[1]] {
                    self.turn(cmd, i, vk::ImageLayout::UNDEFINED, to, range(1, 1, false));
                }
                let mut at = 0u64;
                let copy = |at: u64, mip: u32, slice: u32, (side, deep): (u32, u32)| {
                    let to = vk::ImageSubresourceLayers { aspect_mask: vk::ImageAspectFlags::COLOR, mip_level: mip, base_array_layer: slice, layer_count: 1 };
                    vk::BufferImageCopy { buffer_offset: at, image_subresource: to, image_extent: vk::Extent3D { width: side, height: side, depth: deep }, ..Default::default() }
                };
                let mut regions = Vec::new();
                for (mip, &side) in sides.iter().enumerate() {
                    for slice in 0..SLICES {
                        regions.push(copy(at, mip as u32, slice, (side, 1)));
                        at += u64::from(side) * u64::from(side) * 8;
                    }
                }
                d.cmd_copy_buffer_to_image(cmd, up.buffer, self.cracks.image, to, &regions);
                d.cmd_copy_buffer_to_image(cmd, up.buffer, self.noise.image, to, &[copy(at, 0, 0, (CUBE, CUBE))]);
                let grey = vk::ClearColorValue { float32: [0.35, 0.35, 0.35, 1.0] };
                for i in [&self.scene, &self.views[0], &self.views[1]] {
                    d.cmd_clear_color_image(cmd, i.image, to, &grey, &[range(1, 1, false)]);
                    self.turn(cmd, i, to, READ, range(1, 1, false));
                }
                self.turn(cmd, &self.noise, to, READ, range(1, 1, false));
                self.turn(cmd, &self.cracks, to, READ, range(MIPS, SLICES, false));
                d.end_command_buffer(cmd)?;
                let cmds = [cmd];
                d.queue_submit(self.queue, &[vk::SubmitInfo::default().command_buffers(&cmds)], vk::Fence::null())?;
                d.queue_wait_idle(self.queue)
            }
        };
        let ran = run();
        destroy_buffer(d, &up);
        ran.map_err(why("the shapes"))
    }

    /// Waits for everything written before, whatever wrote it: a few passes a picture, so nothing finer is needed.
    fn turn(&self, cmd: vk::CommandBuffer, i: &Image, from: vk::ImageLayout, to: vk::ImageLayout, range: vk::ImageSubresourceRange) {
        let all = vk::AccessFlags::MEMORY_READ | vk::AccessFlags::MEMORY_WRITE;
        let b = vk::ImageMemoryBarrier::default().image(i.image).old_layout(from).new_layout(to).subresource_range(range);
        let b = b.src_access_mask(vk::AccessFlags::MEMORY_WRITE).dst_access_mask(all);
        let b = b.src_queue_family_index(vk::QUEUE_FAMILY_IGNORED).dst_queue_family_index(vk::QUEUE_FAMILY_IGNORED);
        let every = vk::PipelineStageFlags::ALL_COMMANDS;
        unsafe { self.device.cmd_pipeline_barrier(cmd, every, every, vk::DependencyFlags::empty(), &[], &[], &[b]) };
    }

    fn free_sized(&mut self) {
        if let Some(s) = self.sized.take() {
            unsafe {
                let _ = self.device.device_wait_idle();
            }
            for i in [&s.cover, &s.depth, &s.mask, &s.half[0], &s.half[1], &s.quarter[0], &s.quarter[1], &s.stormy, &s.out] {
                destroy_image(&self.device, i);
            }
        }
    }

    /// Gives back the memory that depends on the picture's size. No slot may be in use.
    pub fn rest(&mut self) {
        self.free_sized();
        for slot in &mut self.slots {
            for b in [&mut slot.up, &mut slot.back] {
                destroy_buffer(&self.device, b);
                *b = Buffer::NONE;
            }
        }
    }

    /// Makes room for pictures of `size`. No slot may be in use when it changes.
    pub fn size(&mut self, size: (u32, u32)) -> Res<()> {
        if self.sized.as_ref().is_some_and(|s| s.size == size) {
            return Ok(());
        }
        self.free_sized();
        let m = self.maker();
        let drawn = vk::ImageUsageFlags::SAMPLED | vk::ImageUsageFlags::COLOR_ATTACHMENT;
        let half = (size.0.div_ceil(2), size.1.div_ceil(2));
        let quarter = (size.0.div_ceil(4), size.1.div_ceil(4));
        let mut made = Vec::with_capacity(9);
        for (size, format, samples, usage) in [
            (size, FAR, FOUR, drawn),
            (size, DEPTH, FOUR, vk::ImageUsageFlags::DEPTH_STENCIL_ATTACHMENT),
            (size, RGBA, FOUR, drawn),
            (half, LIGHT, ONE, drawn),
            (half, LIGHT, ONE, drawn),
            (quarter, LIGHT, ONE, drawn),
            (quarter, LIGHT, ONE, drawn),
            (half, LIGHT, ONE, drawn),
            (size, RGBA, ONE, vk::ImageUsageFlags::COLOR_ATTACHMENT | vk::ImageUsageFlags::TRANSFER_SRC),
        ] {
            match m.flat(size, format, samples, usage) {
                Ok(i) => made.push(i),
                Err(e) => {
                    for i in &made {
                        destroy_image(&self.device, i);
                    }
                    return Err(e);
                }
            }
        }
        let mut made = made.into_iter();
        let mut next = || made.next().expect("nine pictures");
        self.sized = Some(Sized {
            size,
            cover: next(),
            depth: next(),
            mask: next(),
            half: [next(), next()],
            quarter: [next(), next()],
            stormy: next(),
            out: next(),
        });
        Ok(())
    }

    /// The memory of a slot not in use, with room for `corners`: see `*_AT`.
    pub fn memory(&mut self, slot: usize, corners: u64) -> Res<*mut u8> {
        let need = VERTS_AT + corners.max(3) * 16;
        if self.slots[slot].up.size < need {
            destroy_buffer(&self.device, &self.slots[slot].up);
            self.slots[slot].up = Buffer::NONE;
            let usage = vk::BufferUsageFlags::UNIFORM_BUFFER | vk::BufferUsageFlags::STORAGE_BUFFER | vk::BufferUsageFlags::TRANSFER_SRC;
            self.slots[slot].up = self.maker().buffer(need + need / 2, usage, &[HOST])?;
        }
        Ok(self.slots[slot].up.at)
    }

    /// Draws what the slot's memory has. `wait` gives the picture.
    pub fn draw(&mut self, slot: usize, job: &Job) -> Res<()> {
        let bytes = u64::from(job.rect[2]) * u64::from(job.rect[3]) * 4;
        if self.slots[slot].back.size < bytes {
            destroy_buffer(&self.device, &self.slots[slot].back);
            self.slots[slot].back = Buffer::NONE;
            self.slots[slot].back = self.maker().buffer(bytes, vk::BufferUsageFlags::TRANSFER_DST, &[CACHED, HOST])?;
        }
        let Some(s) = &self.sized else { return Err("no size".into()) };
        if bytes == 0 || job.rect[0] + job.rect[2] > s.size.0 || job.rect[1] + job.rect[3] > s.size.1 {
            return Err("a part outside the picture".into());
        }
        self.write_sets(slot, s);
        self.record(slot, s, job).map_err(why("drawing"))
    }

    /// The five sets differ only in `source`, the picture a blur reads.
    fn write_sets(&self, slot: usize, s: &Sized) {
        let k = &self.slots[slot];
        let buffer = |offset, range| [vk::DescriptorBufferInfo { buffer: k.up.buffer, offset, range }];
        let (words, marks, verts) = (buffer(0, CONSTS), buffer(MARKS_AT, SCENE_AT - MARKS_AT), buffer(VERTS_AT, vk::WHOLE_SIZE));
        let picture = |i: &Image| [vk::DescriptorImageInfo::default().image_view(i.view).image_layout(READ)];
        let sampler = self.samplers.map(|s| [vk::DescriptorImageInfo::default().sampler(s)]);
        for (set, source) in k.sets.iter().zip([&s.half[0], &s.half[1], &s.quarter[0], &s.quarter[1], &s.half[0]]) {
            let images = [
                &s.cover, &self.scene, &s.mask, &s.half[0], &s.quarter[0], &self.cracks, &self.noise, &self.views[0], &self.views[1], &s.stormy, source,
            ]
            .map(picture);
            let one = |n: u32, kind| vk::WriteDescriptorSet::default().dst_set(*set).dst_binding(n).descriptor_type(kind);
            let mut writes = vec![
                one(0, vk::DescriptorType::UNIFORM_BUFFER).buffer_info(&words),
                one(10, vk::DescriptorType::STORAGE_BUFFER).buffer_info(&verts),
                one(11, vk::DescriptorType::STORAGE_BUFFER).buffer_info(&marks),
                one(40, vk::DescriptorType::SAMPLER).image_info(&sampler[0]),
                one(41, vk::DescriptorType::SAMPLER).image_info(&sampler[1]),
            ];
            writes.extend(images.iter().zip(12..).map(|(i, n)| one(n, vk::DescriptorType::SAMPLED_IMAGE).image_info(i)));
            unsafe { self.device.update_descriptor_sets(&writes, &[]) };
        }
    }

    fn record(&self, slot: usize, s: &Sized, job: &Job) -> Result<(), vk::Result> {
        let d = &self.device;
        let k = &self.slots[slot];
        let cmd = k.cmd;
        let (undefined, colour) = (vk::ImageLayout::UNDEFINED, vk::ImageLayout::COLOR_ATTACHMENT_OPTIMAL);
        let whole = range(1, 1, false);
        // Draws into one picture, cleared first; `part` is the wanted part in its own pixels.
        let pass = |to: &Image, clear: f32, depth: Option<&Image>, draw: Option<(Program, usize, u32, u32, u32)>, shrink: u32| {
            self.turn(cmd, to, undefined, colour, whole);
            let value = |v: f32| vk::ClearValue { color: vk::ClearColorValue { float32: [v; 4] } };
            let target = [vk::RenderingAttachmentInfo::default()
                .image_view(to.view)
                .image_layout(colour)
                .load_op(vk::AttachmentLoadOp::CLEAR)
                .store_op(vk::AttachmentStoreOp::STORE)
                .clear_value(value(clear))];
            let extent = vk::Extent2D { width: to.size.0, height: to.size.1 };
            let mut info = vk::RenderingInfo::default().render_area(extent.into()).layer_count(1).color_attachments(&target);
            let depth_layout = vk::ImageLayout::DEPTH_ATTACHMENT_OPTIMAL;
            let far = depth.map(|depth| {
                self.turn(cmd, depth, undefined, depth_layout, range(1, 1, true));
                vk::RenderingAttachmentInfo::default()
                    .image_view(depth.view)
                    .image_layout(depth_layout)
                    .load_op(vk::AttachmentLoadOp::CLEAR)
                    .store_op(vk::AttachmentStoreOp::DONT_CARE)
                    .clear_value(vk::ClearValue { depth_stencil: vk::ClearDepthStencilValue { depth: 0.0, stencil: 0 } })
            });
            if let Some(far) = &far {
                info = info.depth_attachment(far);
            }
            unsafe {
                d.cmd_begin_rendering(cmd, &info);
                if let Some((program, set, way, first, many)) = draw {
                    let (w, h) = (extent.width as f32, extent.height as f32);
                    // Upside down: Direct3D's up.
                    d.cmd_set_viewport(cmd, 0, &[vk::Viewport { x: 0.0, y: h, width: w, height: -h, min_depth: 0.0, max_depth: 1.0 }]);
                    let [x, y, pw, ph] = job.rect;
                    let (x0, y0) = (x / shrink, y / shrink);
                    let (x1, y1) = ((x + pw).div_ceil(shrink).min(extent.width), (y + ph).div_ceil(shrink).min(extent.height));
                    d.cmd_set_scissor(cmd, 0, &[vk::Rect2D {
                        offset: vk::Offset2D { x: x0 as i32, y: y0 as i32 },
                        extent: vk::Extent2D { width: x1 - x0, height: y1 - y0 },
                    }]);
                    d.cmd_bind_pipeline(cmd, vk::PipelineBindPoint::GRAPHICS, self.pipelines[program as usize]);
                    d.cmd_bind_descriptor_sets(cmd, vk::PipelineBindPoint::GRAPHICS, self.layout, 0, &[k.sets[set]], &[]);
                    let mut words = [0u8; 16];
                    words[..4].copy_from_slice(&w.to_ne_bytes());
                    words[4..8].copy_from_slice(&h.to_ne_bytes());
                    words[8..12].copy_from_slice(&way.to_ne_bytes());
                    let both = vk::ShaderStageFlags::VERTEX | vk::ShaderStageFlags::FRAGMENT;
                    d.cmd_push_constants(cmd, self.layout, both, 0, &words);
                    d.cmd_draw(cmd, many, 1, first, 0);
                }
                d.cmd_end_rendering(cmd);
            }
        };
        let read = |i: &Image| self.turn(cmd, i, colour, READ, whole);
        unsafe {
            d.begin_command_buffer(cmd, &vk::CommandBufferBeginInfo::default().flags(vk::CommandBufferUsageFlags::ONE_TIME_SUBMIT))?;
            let small = [(1, &self.scene, SCENE_AT), (2, &self.views[0], VIEW_AT), (4, &self.views[1], VIEW_AT + (VIEW_AT_STEP))];
            for (bit, i, at) in small {
                if job.fresh & bit == 0 {
                    continue;
                }
                let to = vk::ImageLayout::TRANSFER_DST_OPTIMAL;
                self.turn(cmd, i, undefined, to, whole);
                d.cmd_copy_buffer_to_image(cmd, k.up.buffer, i.image, to, &[flat_copy(at, [0, 0, i.size.0, i.size.1])]);
                self.turn(cmd, i, to, READ, whole);
            }
        }
        let covers = (job.covers > 0).then_some((Program::Cover, 0, 0, job.corners, job.covers));
        pass(&s.cover, 60000.0, Some(&s.depth), covers, 1);
        read(&s.cover);
        pass(&s.mask, 0.0, None, (job.corners > 0).then_some((Program::People, 0, 0, 0, job.corners)), 1);
        read(&s.mask);
        if job.corners > 0 {
            // The sets by the picture they read: 0 half[0], 1 half[1], 3 quarter[1].
            let steps = [
                (&s.half[0], Program::Shrink, 0, 0, 2),
                (&s.half[1], Program::Blur, 0, 0, 2),
                (&s.half[0], Program::Blur, 1, 1, 2),
                (&s.quarter[1], Program::Blur, 0, 0, 4),
                (&s.quarter[0], Program::Blur, 3, 1, 4),
            ];
            for (to, program, set, way, shrink) in steps {
                pass(to, 0.0, None, Some((program, set, way, 0, 3)), shrink);
                read(to);
            }
        } else {
            for i in [&s.half[0], &s.quarter[0]] {
                pass(i, 0.0, None, None, 1);
                read(i);
            }
        }
        pass(&s.stormy, 0.0, None, (job.storm != 0).then_some((Program::Storm, 0, 7, 0, 3)), 2);
        read(&s.stormy);
        pass(&s.out, 0.0, None, Some((Program::Main, 0, 7, 0, 3)), 1);
        unsafe {
            let from = vk::ImageLayout::TRANSFER_SRC_OPTIMAL;
            self.turn(cmd, &s.out, colour, from, whole);
            d.cmd_copy_image_to_buffer(cmd, s.out.image, from, k.back.buffer, &[flat_copy(0, job.rect)]);
            let done = vk::MemoryBarrier::default().src_access_mask(vk::AccessFlags::TRANSFER_WRITE).dst_access_mask(vk::AccessFlags::HOST_READ);
            d.cmd_pipeline_barrier(cmd, vk::PipelineStageFlags::TRANSFER, vk::PipelineStageFlags::HOST, vk::DependencyFlags::empty(), &[done], &[], &[]);
            d.end_command_buffer(cmd)?;
            d.reset_fences(&[k.fence])?;
            let cmds = [cmd];
            d.queue_submit(self.queue, &[vk::SubmitInfo::default().command_buffers(&cmds)], k.fence)
        }
    }

    /// What a waiting thread needs, so that it waits without holding the renderer.
    pub fn waiter(&self, slot: usize) -> Waiter {
        let k = &self.slots[slot];
        Waiter { device: self.device.clone(), fence: k.fence, at: k.back.at }
    }
}

const VIEW_AT_STEP: u64 = (VIEW.0 * VIEW.1 * 4) as u64;

fn flat_copy(at: u64, [x, y, w, h]: [u32; 4]) -> vk::BufferImageCopy {
    let layer = vk::ImageSubresourceLayers { aspect_mask: vk::ImageAspectFlags::COLOR, mip_level: 0, base_array_layer: 0, layer_count: 1 };
    vk::BufferImageCopy {
        buffer_offset: at,
        image_subresource: layer,
        image_offset: vk::Offset3D { x: x as i32, y: y as i32, z: 0 },
        image_extent: vk::Extent3D { width: w, height: h, depth: 1 },
        ..Default::default()
    }
}

pub struct Waiter {
    device: ash::Device,
    fence: vk::Fence,
    at: *const u8,
}

impl Waiter {
    /// The finished picture's bytes, valid until the slot draws again.
    pub fn wait(&self) -> Res<*const u8> {
        unsafe { self.device.wait_for_fences(&[self.fence], true, 10_000_000_000) }.map_err(why("the card did not finish"))?;
        Ok(self.at)
    }
}

impl Drop for Renderer {
    fn drop(&mut self) {
        let _ = unsafe { self.device.device_wait_idle() };
        self.rest();
        let d = &self.device;
        for i in [&self.cracks, &self.noise, &self.scene, &self.views[0], &self.views[1]] {
            if !i.image.is_null() {
                destroy_image(d, i);
            }
        }
        unsafe {
            for slot in &self.slots {
                d.destroy_fence(slot.fence, None);
            }
            for p in self.pipelines {
                d.destroy_pipeline(p, None);
            }
            for s in self.samplers {
                d.destroy_sampler(s, None);
            }
            d.destroy_descriptor_pool(self.descriptors, None);
            d.destroy_pipeline_layout(self.layout, None);
            d.destroy_descriptor_set_layout(self.set_layout, None);
            d.destroy_command_pool(self.pool, None);
            d.destroy_device(None);
            self.instance.destroy_instance(None);
        }
    }
}

// --- what port/worldfx.cpp calls ---

/// Writes `text` to a caller's buffer, with a NUL.
unsafe fn say(text: &str, out: *mut u8, cap: usize) {
    if out.is_null() || cap == 0 {
        return;
    }
    let n = text.len().min(cap - 1);
    // SAFETY: the caller's `cap` bytes.
    unsafe {
        out.copy_from_nonoverlapping(text.as_ptr(), n);
        *out.add(n) = 0;
    }
}

/// Whether there is a card that can draw the effects; `out` says which, or why not.
///
/// # Safety
/// `out` has `cap` bytes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn vyfx_probe(out: *mut u8, cap: usize) -> bool {
    let found = std::panic::catch_unwind(|| {
        // SAFETY: as in `Renderer::new`.
        let entry = unsafe { ash::Entry::load() }.map_err(|e| format!("no Vulkan: {e}"))?;
        let app = vk::ApplicationInfo::default().application_name(c"VYNE effects").api_version(vk::API_VERSION_1_3);
        let instance = unsafe { entry.create_instance(&vk::InstanceCreateInfo::default().application_info(&app), None) }
            .map_err(why("no Vulkan instance"))?;
        let found = card(&instance).map(|(_, _, name)| name);
        unsafe { instance.destroy_instance(None) };
        found
    });
    let found = found.unwrap_or_else(|_| Err("looking for a card stopped".into()));
    let (yes, text) = match &found {
        Ok(name) => (true, name),
        Err(e) => (false, e),
    };
    unsafe { say(text, out, cap) };
    yes
}

/// A renderer, or null with the reason in `out`. On success `out` has the card's name.
///
/// # Safety
/// `shapes` has `n` words, `out` has `cap` bytes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn vyfx_open(shapes: *const u16, n: usize, out: *mut u8, cap: usize) -> *mut c_void {
    let made = std::panic::catch_unwind(|| Renderer::new(unsafe { std::slice::from_raw_parts(shapes, n) }));
    match made.unwrap_or_else(|_| Err("it stopped while starting".into())) {
        Ok((r, name)) => {
            unsafe { say(&name, out, cap) };
            Box::into_raw(Box::new(r)).cast()
        }
        Err(e) => {
            unsafe { say(&e, out, cap) };
            std::ptr::null_mut()
        }
    }
}

/// # Safety
/// `r` is from `vyfx_open`, used by no other thread, and not used again.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn vyfx_close(r: *mut c_void) {
    if !r.is_null() {
        drop(unsafe { Box::from_raw(r.cast::<Renderer>()) });
    }
}

/// Gives back the larger part of the memory until the next picture.
///
/// # Safety
/// `r` is from `vyfx_open`; no slot is in use.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn vyfx_rest(r: *mut c_void) {
    unsafe { &mut *r.cast::<Renderer>() }.rest();
}

/// The memory of `slot` for a picture of `w` x `h` with `corners`, or null. A new size needs every slot free.
///
/// # Safety
/// `r` is from `vyfx_open`; `slot` is below 3 and not in use; `out` has `cap` bytes.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn vyfx_memory(r: *mut c_void, slot: u32, w: u32, h: u32, corners: u32, out: *mut u8, cap: usize) -> *mut u8 {
    let r = unsafe { &mut *r.cast::<Renderer>() };
    match r.size((w, h)).and_then(|()| r.memory(slot as usize, u64::from(corners))) {
        Ok(at) => at,
        Err(e) => {
            unsafe { say(&e, out, cap) };
            std::ptr::null_mut()
        }
    }
}

/// Starts drawing what the slot's memory has.
///
/// # Safety
/// As `vyfx_memory`, called before it for this slot; `job` is valid.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn vyfx_draw(r: *mut c_void, slot: u32, job: *const Job, waiter: *mut *mut c_void, out: *mut u8, cap: usize) -> bool {
    let r = unsafe { &mut *r.cast::<Renderer>() };
    match r.draw(slot as usize, unsafe { &*job }) {
        Ok(()) => {
            unsafe { *waiter = Box::into_raw(Box::new(r.waiter(slot as usize))).cast() };
            true
        }
        Err(e) => {
            unsafe { say(&e, out, cap) };
            false
        }
    }
}

/// Waits for a picture: its bytes, valid until its slot is used again, or null.
///
/// # Safety
/// `waiter` is from `vyfx_draw` and not used again; the renderer stays open meanwhile.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn vyfx_wait(waiter: *mut c_void) -> *const u8 {
    unsafe { Box::from_raw(waiter.cast::<Waiter>()) }.wait().unwrap_or(std::ptr::null())
}
