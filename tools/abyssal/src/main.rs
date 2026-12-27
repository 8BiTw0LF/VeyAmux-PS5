// Abyssal Garden's WGSL shaders -> SPIR-V for VeyAmux on the PS5, with naga (what wgpu itself uses): the console has no shader compiler
// for WGSL. abyssal-spirv <wgsl folder> <what the files begin with>. Also writes shaders.inc: which constants each one was made with, and its bindings.
// SPDX-License-Identifier: GPL-3.0-or-later
use naga::{back::spv, valid, AddressSpace, ImageClass, TypeInner};
use std::fmt::Write;
fn main() {
    let a: Vec<String> = std::env::args().collect(); let mut inc = String::from("// made by tools/abyssal.sh\n");
    // the constants of the leaves: rows of a blade, and where the far ones begin
    let all: &[(&str, &[&[(&str, f64)]])] = &[("anim", &[&[]]), ("blit", &[&[]]), ("dens", &[&[]]), ("detail", &[&[]]), ("leaf", &[&[("ROWS", 9.)], &[("ROWS", 5.)], &[("ROWS", 3.), ("FAR", 70.)], &[("ROWS", 3.)], &[("ROWS", 7.)]]), ("post", &[&[]]),
        ("rays", &[&[]]), ("rblur", &[&[]]), ("solid", &[&[]]), ("spr", &[&[]]), ("surf", &[&[]]), ("water", &[&[]])];
    for (name, variants) in all { for (i, constants) in variants.iter().enumerate() {
        let text = std::fs::read_to_string(format!("{}/{name}.wgsl", a[1])).unwrap(); let module = naga::front::wgsl::parse_str(&text).unwrap_or_else(|e| panic!("{name}: {}", e.emit_to_string(&text)));
        let info = valid::Validator::new(valid::ValidationFlags::all(), valid::Capabilities::all()).validate(&module).unwrap();
        let known: Vec<String> = module.overrides.iter().filter_map(|(_, o)| o.name.clone()).collect(); let values: naga::back::PipelineConstants = constants.iter().filter(|c| known.contains(&c.0.to_string())).map(|c| (c.0.to_string(), c.1)).collect();
        let (module, info) = naga::back::pipeline_constants::process_overrides(&module, &info, None, &values).unwrap();
        let mut o = spv::Options::default(); o.lang_version = (1, 3); o.flags = spv::WriterFlags::CLAMP_FRAG_DEPTH;
        let words = spv::write_vec(&module, &info, &o, None).unwrap(); std::fs::write(format!("{}{name}{i}.spv", a[2]), words.iter().flat_map(|w| w.to_le_bytes()).collect::<Vec<u8>>()).unwrap();
        write!(inc, "{{ \"{name}\", {i}, {{").unwrap(); for c in *constants { write!(inc, " {{ \"{}\", {} }},", c.0, c.1).unwrap(); } write!(inc, " }}, {{").unwrap();
        for (_, v) in module.global_variables.iter() { if let Some(b) = &v.binding {
            let kind = match (&v.space, &module.types[v.ty].inner) { (AddressSpace::Uniform, _) => "UNIFORM_BUFFER", (AddressSpace::Storage { .. }, _) => "STORAGE_BUFFER", (_, TypeInner::Sampler { .. }) => "SAMPLER", (_, TypeInner::Image { class: ImageClass::Storage { .. }, .. }) => "STORAGE_IMAGE", _ => "SAMPLED_IMAGE" };
            assert!(b.group == 0); write!(inc, " {{ {}, VK_DESCRIPTOR_TYPE_{kind} }},", b.binding).unwrap(); } }
        writeln!(inc, " }} }},").unwrap();
    } }
    std::fs::write(format!("{}shaders.inc", a[2]), inc).unwrap();
}
