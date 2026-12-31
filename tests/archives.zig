const std = @import("std");
const t = @import("support.zig");
const fs = t.fs;
const Str = fs.Str;
const join = t.join;
const fmt = t.fmt;
const expect = t.expect;
const eq = fs.eq;
const get = t.get;

pub fn extract(file: Str, root: Str) !void {
    var dir = try fs.cwd.openDir(fs.io, root, .{});
    defer dir.close(fs.io);
    const zip = try fs.cwd.openFile(fs.io, file, .{});
    defer zip.close(fs.io);
    var buffer: [65536]u8 = undefined;
    var reader = zip.reader(fs.io, &buffer);
    var iterator = try std.zip.Iterator.init(&reader);
    var name: [std.fs.max_path_bytes]u8 = undefined;
    while (try iterator.next()) |entry| {
        try entry.extract(&reader, .{}, &name, dir);
        const path = name[0..entry.filename_len];
        try expect(!fs.ends(path, ".py") and !fs.starts(path, "app/exports/"));
        if (fs.starts(path, "app/installed/")) try expect(eq(path, "app/installed/"));
        if (fs.starts(path, "app/")) try expect(!fs.has(path, "neon_rash") and !fs.ends(path, "/ion.glb"));
        if (fs.ends(path, "/")) continue;
        const data = try dir.readFileAlloc(fs.io, path, std.heap.page_allocator, .unlimited);
        defer std.heap.page_allocator.free(data);
        try expect(std.hash.Crc32.hash(data) == entry.crc32);
        if (!fs.win and fs.contains(&.{ "app/licornus", "sdk/check", "sdk/package" }, path)) {
            const f = try dir.openFile(fs.io, path, .{});
            defer f.close(fs.io);
            try f.setPermissions(fs.io, .fromMode(0o755));
        }
    }
}

fn example(guide: Str, title: Str, name: Str) !void {
    const section = guide[(std.mem.find(u8, guide, title) orelse return error.MissingExample) + title.len ..];
    const body = section[0 .. std.mem.find(u8, section, "\n##") orelse section.len];
    const folder = join(t.root, name);
    for ([_]Str{ "json", "c" }) |lang| {
        const marker = fmt("\x60\x60\x60{s}\n", .{lang});
        const code = body[(std.mem.find(u8, body, marker) orelse return error.MissingExample) + marker.len ..];
        try fs.write(join(folder, fmt("game.{s}", .{lang})), code[0..std.mem.find(u8, code, "\x60\x60\x60").?]);
    }
    const pack = join(t.root, "sdk/" ++ t.package_name);
    const report = try t.run(&.{ pack, folder, "--zig", t.zig, "--out", t.installed });
    try expect(!fs.has(report, "duplicate asset content"));
    if (eq(name, "first_press")) {
        // sound.tap normally resolves to the host. A local override with
        // identical bytes must warn and still be present in the package.
        const sound = "assets/audio/tap.wav";
        const local = join(folder, sound);
        try fs.copy(join(t.root, "unpacked/" ++ sound), local);
        const out = join(t.root, "override");
        const warning = try t.run(&.{ pack, folder, "--zig", t.zig, "--out", out });
        try t.assertText(warning, "warning: duplicate asset content");
        try t.assertText(warning, "'assets/audio/tap.wav' and '");
        try t.assertText(warning, "first_press/assets/audio/tap.wav'");
        try expect(eq(try fs.read(local), try fs.read(join(join(out, name), sound))));
        t.log("PASS  SDK distinguishes a shared reference from a copied local override\n", .{});
    }
}

pub fn run() !void {
    const target = std.meta.stringToEnum(fs.Platform, t.platform) orelse return error.UnsupportedPlatform;
    for (try fs.list(join(t.out, "archives"), fmt("-{s}.zip", .{t.platform}))) |name|
        try extract(join(join(t.out, "archives"), name), t.root);
    try expect((try fs.list(t.installed, "")).len == 0);
    var count: usize = 0;
    var bundled: usize = 0;
    for (try fs.list("games", "")) |name| {
        const path = fmt("games/{s}/game.json", .{name});
        if (!fs.exists(path)) continue;
        const m = try fs.json(path);
        const distribution = get(m, "distribution").string;
        if (eq(distribution, "package")) {
            const pkg = join(t.root, name);
            const meta = try fs.json(join(pkg, "game.json"));
            try expect(eq(get(meta, "platform").string, t.platform) and eq(get(meta, "id").string, name));
            try expect(fs.exists(join(pkg, target.library())));
            continue;
        }
        bundled += 1;
        try expect(fs.exists(join(join(t.app, "bundled"), name)));
        if (!eq(distribution, "studio") and !eq((m.object.get("role") orelse fs.Json{ .string = "game" }).string, "studio")) count += 1;
    }
    try expect(bundled == (try fs.list(join(t.app, "bundled"), "")).len);
    try expect(try fs.size(join(t.app, "assets/ui/names/names.fwn")) > 0);
    const data = join(t.root, "unpacked");
    try fs.mkdir(data);
    try extract(join(t.app, "assets.zip"), data);
    try expect(!fs.exists(join(data, "bundled/neon_rash")) and !fs.exists(join(data, "assets/ui")));
    for ([_]Str{
        "assets/characters/logos.png",
        "bundled/quick_tap/assets/animations/button_press.clip",
    }) |name| {
        try expect(!fs.exists(join(t.app, name)));
        try expect(try fs.size(join(data, name)) > 0);
    }
    for ([_]Str{ "part", "pbr_part", "probe_part", "practice", "halo" }) |name| {
        const path = fmt("shaders/{s}.frag{s}", .{ name, target.shaderExt() });
        try expect(target.validShader(try fs.read(join(t.app, path))));
    }
    try expect(!fs.exists(join(data, "assets/characters/logos.rgba")));
    try expect(fs.starts(try fs.read(join(data, "assets/characters/decals.cfg")), "licornus-decals 1"));
    try expect(fs.exists(join(t.root, "neon_rash/assets/animations/ride.clip")));
    try expect(!fs.exists(join(data, "assets/animations")));
    const model = try t.glb(try fs.read(join(data, "assets/characters/humanoid.glb")));
    const animations = get(model, "animations").array.items;
    const expected = try fs.list("assets/animations", ".clip");
    try expect(animations.len == expected.len);
    for (animations, expected) |anim, file| try expect(eq(get(anim, "name").string, std.fs.path.stem(file)));
    t.log("PASS  {s} archive checksums, layout and baked clips\n", .{t.platform});
    if (target != fs.native) return;
    const cold = try t.play("--catalog", .{ .FW_ASSET_TRACE = "1" });
    try t.assertText(cold, "assets: extracted");
    try t.assertText(cold, fmt("Catalog: {d} games", .{count}));
    try expect(t.count(cold, " available") == count);
    try t.probe("--catalog", .{ .FW_ASSET_TRACE = "1" }, "assets: cached");
    try t.probe("--test", .{ .LC_ONLY = "quick_tap" }, "Finished quick_tap");
    try fs.move(join(t.root, "neon_rash"), join(t.installed, "neon_rash"));
    try t.probe("--test", .{ .LC_ONLY = "neon_rash" }, "Finished neon_rash");
    const guide = try fs.read(join(t.root, "sdk/authoring.md"));
    try example(guide, "## Start with one directory", "first_press");
    try example(guide, "### Shared character controller", "fps_sample");
    try t.probe("--test", .{ .LC_ONLY = "first_press" }, "Finished first_press");
    try t.probe("--conformance", .{}, "Loaded game fps_sample");
    try t.probe("--snapshot-check", .{}, "PASS snapshot host first_press:");
    t.log("PASS  Compiled and ran both guide examples with the extracted SDK\n", .{});
}
