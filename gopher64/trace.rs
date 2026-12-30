// Hellpak 64 test bench. Passive observer, enabled only by G64_TRACE.
// Samples big-endian words from the emulated data cache or RDRAM once per
// active video field, in the column order used by the project's ares runner.
use crate::{device, ui};
use std::io::Write;

pub struct Trace {
    out: std::io::BufWriter<std::fs::File>,
    dir: std::path::PathBuf,
    watch: Vec<u32>,
    field: u64,
    last: u64,
    step: u64,
    done: bool,
}

pub fn open() -> Option<Trace> {
    let dir = std::path::PathBuf::from(std::env::var_os("G64_TRACE")?);
    let number = |k: &str, d: u64| std::env::var(k).ok().and_then(|v| v.parse().ok()).unwrap_or(d);
    std::fs::create_dir_all(&dir).unwrap();
    let mut out = std::io::BufWriter::new(std::fs::File::create(dir.join("state.csv")).unwrap());
    write!(out, "field,output,crc32,audio_samples").unwrap();
    let mut watch = vec![];
    let list = std::fs::read_to_string(std::env::var("G64_WATCH").unwrap()).unwrap();
    for line in list.lines() {
        let (name, address) = line.split_once(' ').unwrap();
        write!(out, ",{name}").unwrap();
        watch.push(u32::from_str_radix(address.trim(), 16).unwrap() & 0x1fff_ffff);
    }
    writeln!(out).unwrap();
    Some(Trace {
        out,
        dir,
        watch,
        field: 0,
        last: number("G64_FIELDS", 600),
        step: number("G64_SNAP", 0),
        done: false,
    })
}

fn word(device: &device::Device, address: u32) -> u32 {
    let line = &device.memory.dcache[((address >> 4) & 511) as usize];
    if line.valid && (line.tag & 0x1fff_fffc) == (address & !0xfff) {
        return line.words[((address >> 2) & 3) as usize];
    }
    let p = address as usize;
    u32::from_ne_bytes(device.rdram.mem[p..p + 4].try_into().unwrap())
}

// CRC-32 of the presented 320x240 image, so that a frozen picture is noticed.
fn picture(device: &device::Device) -> u32 {
    ui::video::idle();
    let base = (device.vi.regs[1] & 0xff_fffc) as usize;
    if base + 153_600 > device.rdram.mem.len() {
        return 0;
    }
    let mut crc = !0u32;
    for w in device.rdram.mem[base..base + 153_600].chunks_exact(4) {
        crc ^= u32::from_ne_bytes(w.try_into().unwrap());
        for _ in 0..4 {
            crc = (crc >> 8) ^ TABLE[(crc & 255) as usize];
        }
    }
    !crc
}
const TABLE: [u32; 256] = {
    let mut t = [0u32; 256];
    let mut i = 0;
    while i < 256 {
        let mut v = i as u32;
        let mut j = 0;
        while j < 8 {
            v = (v >> 1) ^ (0xedb8_8320 & (0u32.wrapping_sub(v & 1)));
            j += 1;
        }
        t[i] = v;
        i += 1;
    }
    t
};

fn snap(device: &device::Device, dir: &std::path::Path, field: u64) {
    ui::video::idle();
    let origin = (device.vi.regs[1] & 0xff_ffff) as usize;
    let width = (device.vi.regs[2] & 0xfff) as usize;
    if width != 320 || origin < 1024 {
        return;
    }
    // The VI fetch pointer sits one line in when the output is resampled.
    let base = origin - origin % 4;
    let mut pic = Vec::with_capacity(320 * 240 * 3 + 32);
    write!(pic, "P6\n320 240\n255\n").unwrap();
    for i in 0..320 * 240 {
        let p = base + i * 2;
        let w = u32::from_ne_bytes(device.rdram.mem[p & !3..(p & !3) + 4].try_into().unwrap());
        let v = if p & 2 == 0 { w >> 16 } else { w & 0xffff };
        for s in [11, 6, 1] {
            pic.push((((v >> s) & 31) * 255 / 31) as u8);
        }
    }
    std::fs::write(dir.join(format!("fb-{field:04}.ppm")), pic).unwrap();
}

pub fn field(device: &mut device::Device) {
    if device.trace.is_none() || device.vi.regs[6] & 0x3ff == 0 || device.vi.regs[1] == 0 {
        return;
    }
    let mut t = device.trace.take().unwrap();
    if !t.done {
        t.field += 1;
        let count = device.cpu.cop0.regs[device::cop0::COP0_COUNT_REG];
        let values: Vec<i32> = t.watch.iter().map(|&a| word(device, a) as i32).collect();
        let crc = picture(device);
        write!(t.out, "{0},{0},{crc:08x},{1}", t.field, count * 64 / 125_000).unwrap();
        for v in values {
            write!(t.out, ",{v}").unwrap();
        }
        writeln!(t.out).unwrap();
        if t.step != 0 && t.field % t.step == 0 {
            snap(device, &t.dir, t.field);
        }
        if t.field >= t.last {
            t.out.flush().unwrap();
            t.done = true;
        }
    }
    if t.done {
        device.cpu.running = false;
    }
    device.trace = Some(t);
}
