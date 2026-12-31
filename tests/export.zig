const std = @import("std");
const t = @import("support.zig");
const fs = t.fs;
const Str = fs.Str;
const join = t.join;
const fmt = t.fmt;
const expect = t.expect;
const eq = fs.eq;
const get = t.get;

const idx = t.index;
const dir = "assets/characters";
const model = dir ++ "/humanoid.glb";
fn parts(name: Str) !Str {
    const data = try fs.read(join(dir, name));
    const n = t.u32le(data, 0);
    const indices = t.u32le(data, 4);
    try expect(data.len == 8 + 52 * n + 4 * indices and indices % 3 == 0);
    return data[8 .. 8 + 52 * n];
}
fn normal(v: Str) !void {
    var sum: f32 = 0;
    for (3..6) |i| sum += t.float(v, i * 4) * t.float(v, i * 4);
    try expect(@abs(@sqrt(sum) - 1) < 0.001);
}
fn wardrobe(rig: fs.Json) !void {
    const names = try fs.list(dir, ".part");
    for (0..2) |fit| {
        var found = false;
        for (names) |name| {
            if (!fs.starts(name, fmt("face{d}_", .{fit}))) continue;
            found = true;
            const data = try parts(name);
            for (0..data.len / 52) |i| {
                const v = data[i * 52 ..];
                const y = t.float(v, 4);
                const z = t.float(v, 8);
                try expect(@abs(t.float(v, 0)) < 0.3 and y > 1 and y < 1.65 and z > 0 and z < 0.32);
                try normal(v);
            }
        }
        try expect(found);
        for (3..5) |outfit| {
            const data = try parts(fmt("body{d}_{d}.part", .{ outfit, fit }));
            var min: f32 = 1;
            var max: f32 = -1;
            for (0..data.len / 52) |i| {
                const v = data[i * 52 ..];
                if (t.float(v, 4) >= 0.15) continue;
                min = @min(min, t.float(v, 8));
                max = @max(max, t.float(v, 8));
            }
            try expect(max > -min);
        }
    }
    const helmet = try parts("helmet.part");
    for (0..helmet.len / 52) |i| {
        const v = helmet[i * 52 ..];
        try expect(!(@abs(t.float(v, 0)) < 0.115 and t.float(v, 4) > 1.435 and t.float(v, 4) < 1.58 and t.float(v, 8) > 0.14));
    }
    const nodes = get(rig, "nodes").array.items;
    const head = for (get(get(rig, "skins").array.items[0], "joints").array.items, 0..) |joint, i| {
        if (eq(get(nodes[@intCast(joint.integer)], "name").string, "Head")) break i;
    } else return error.NoHead;
    const cap = try parts("cap.part");
    var top = false;
    var bottom = false;
    var crown = false;
    for (0..cap.len / 52) |i| {
        const v = cap[i * 52 ..];
        try normal(v);
        try expect(v[32] == head and t.float(v, 36) == 1);
        const x = t.float(v, 0);
        const y = t.float(v, 4);
        const z = t.float(v, 8);
        if (z > 0.24) {
            try expect(y > 1.56);
            top = top or t.float(v, 16) > 0.8;
            bottom = bottom or t.float(v, 16) < -0.8;
        }
        crown = crown or (std.math.hypot(x, z - 0.018) < 0.005 and y > 1.74);
    }
    try expect(top and bottom and crown);
}

fn binary(raw: Str) !Str {
    const end = 20 + t.u32le(raw, 12);
    try expect(eq(raw[0..4], "glTF") and t.u32le(raw, 4) == 2 and t.u32le(raw, 8) == raw.len and eq(raw[16..20], "JSON"));
    try expect(eq(raw[end + 4 .. end + 8], "BIN\x00") and t.u32le(raw, end) == raw.len - end - 8);
    return raw[end + 8 ..];
}
fn values(doc: fs.Json, data: Str, accessor: usize, width: usize) !Str {
    const a = get(doc, "accessors").array.items[accessor];
    const v = get(doc, "bufferViews").array.items[idx(a, "bufferView")];
    const len = idx(v, "byteLength");
    try expect(idx(a, "componentType") == 5126 and len == idx(a, "count") * 4 * width);
    return data[idx(v, "byteOffset")..][0..len];
}
fn verify(doc: fs.Json, data: Str, anim: fs.Json, source: Str) !void {
    try expect(eq(get(anim, "name").string, std.fs.path.stem(source)));
    var lines = std.mem.tokenizeAny(u8, try fs.read(source), "\r\n");
    var header = std.mem.tokenizeScalar(u8, lines.next().?, ' ');
    const duration = try std.fmt.parseFloat(f64, header.next().?);
    const frames = try std.fmt.parseInt(usize, header.next().?, 10);
    for (get(anim, "channels").array.items) |channel| {
        const target = get(channel, "target");
        var row = std.mem.tokenizeScalar(u8, lines.next() orelse return error.ExtraChannel, ' ');
        const key = row.next().?;
        const translation = eq(key, "@translation");
        const bone = if (translation) row.next().? else key;
        _ = row.next();
        const width: usize = if (translation) 3 else 4;
        try expect(eq(get(target, "path").string, if (translation) "translation" else "rotation"));
        try expect(eq(get(get(doc, "nodes").array.items[idx(target, "node")], "name").string, bone));
        const sampler = get(anim, "samplers").array.items[idx(channel, "sampler")];
        const times = try values(doc, data, idx(sampler, "input"), 1);
        try expect(times.len == 4 * @max(2, frames) and t.float(times, 0) == 0 and @abs(t.float(times, times.len - 4) - duration) < 1e-6);
        for (1..times.len / 4) |i| try expect(t.float(times, i * 4) > t.float(times, i * 4 - 4));
        const keys = try values(doc, data, idx(sampler, "output"), width);
        try expect(keys.len == times.len * width);
        for (0..frames * width) |i| {
            const expected = try std.fmt.parseFloat(f64, row.next().?);
            try expect(@abs(t.float(keys, i * 4) - expected) < 1e-5);
            if (frames == 1) try expect(@abs(t.float(keys, (i + width) * 4) - expected) < 1e-5);
        }
        try expect(row.next() == null);
    }
    try expect(lines.next() == null);
}
fn addClips(argv: *fs.List, folder: Str) !void {
    if (fs.exists(folder)) for (try fs.list(folder, ".clip")) |name| try argv.append(fs.arena, join(folder, name));
}

pub fn run(exporter: Str, face_test: Str) !void {
    const original = try fs.read(model);
    const before = try t.glb(original);
    const body = try binary(original);
    try wardrobe(before);
    const pbr = get(get(before, "materials").array.items[0], "pbrMetallicRoughness");
    for ([_]Str{ "metallicFactor", "roughnessFactor" }) |key| if (pbr.object.get(key)) |v| try expect(t.number(v) == 1);
    const tex = get(before, "textures").array.items[idx(get(pbr, "metallicRoughnessTexture"), "index")];
    const image = get(before, "images").array.items[idx(tex, "source")];
    const view = get(before, "bufferViews").array.items[idx(image, "bufferView")];
    const finish = join(t.root, "finishes.png");
    try fs.write(finish, body[idx(view, "byteOffset")..][0..idx(view, "byteLength")]);
    _ = try t.run(&.{ face_test, finish });
    const dest = join(t.root, "exports");
    var args: fs.List = .empty;
    try args.appendSlice(fs.arena, &.{ exporter, model, dest });
    try addClips(&args, "assets/animations");
    for (try fs.list("games", "")) |id| try addClips(&args, fmt("games/{s}/assets/animations", .{id}));
    _ = try t.run(args.items);
    const output = try fs.read(join(dest, "humanoid.glb"));
    const doc = try t.glb(output);
    const data = try binary(output);
    try expect(fs.starts(data, body));
    for ([_]Str{ "meshes", "materials", "nodes", "skins", "textures", "images" }) |key|
        try expect(eq(try fs.encode(get(before, key)), try fs.encode(get(doc, key))));
    const animations = get(doc, "animations").array.items;
    try expect(animations.len == args.items.len - 3);
    for (animations, args.items[3..]) |anim, file| try verify(doc, data, anim, file);
    try expect(eq(original, try fs.read(model)) and (try fs.list(dest, ".tmp")).len == 0);
    t.log("PASS  Wardrobe, face dyes, material maps, GLB geometry and every exported key\n", .{});
}
