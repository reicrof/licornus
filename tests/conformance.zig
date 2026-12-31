const std = @import("std");
const t = @import("support.zig");
const fs = t.fs;
const Str = fs.Str;
const join = t.join;
const fmt = t.fmt;
const expect = t.expect;
const eq = fs.eq;
const get = t.get;
const field = t.field;

fn activation() !void {
    const output_mode = "--conformance";
    var names: fs.List = .empty;
    for ([_]Str{ join(t.app, "bundled"), join(t.out, "packages") }, 0..) |dir, i| {
        if (!fs.exists(dir)) continue;
        for (try fs.list(dir, "")) |name| {
            const folder = join(dir, name);
            const manifest = join(folder, "game.json");
            const m = try fs.json(manifest);
            if (i == 1) {
                _ = try t.run(&.{ t.check, manifest, "--manifest", name, t.platform });
                try fs.tree(folder, join(t.installed, name), &.{});
            } else _ = try t.run(&.{ t.check, manifest, "--manifest", name });
            const role = m.object.get("role") orelse fs.Json{ .string = "game" };
            try names.append(fs.arena, fmt("Loaded {s} {s}", .{ role.string, name }));
        }
    }
    const output = try t.play(output_mode, .{});
    var lines = std.mem.tokenizeAny(u8, output, "\r\n");
    while (lines.next()) |line| {
        if (!fs.starts(line, "Loaded ")) continue;
        for (names.items, 0..) |name, i| {
            if (eq(line, name)) {
                _ = names.swapRemove(i);
                break;
            }
        } else return error.UnexpectedGame;
    }
    try expect(names.items.len == 0);
    t.log("PASS  All discovered games and Studio tools activated\n", .{});
}

fn resolve(folder: Str, m: fs.Json, option: Str, fail: bool) !Str {
    const file = join(folder, "game.json");
    try fs.save(file, m);
    if (eq(option, "--files")) return t.run(&.{ t.check, file, option, "walker", folder });
    return t.command(&.{ t.check, file, option, "walker" }, .{}, fail, null);
}

fn dependencies(folder: Str) !void {
    var m = try t.walker();
    const opt = "--resolve";
    const output = try resolve(folder, m, opt, false);
    var unique: std.StringHashMapUnmanaged(void) = .empty;
    var lines = std.mem.tokenizeAny(u8, output, "\r\n");
    while (lines.next()) |line| try unique.putNoClobber(fs.arena, line, {});
    try expect(unique.count() == 22);
    for ([_]Str{ "+animations.run", "+animations.crawl", "?sound.wind" }) |key| try expect(unique.contains(key));
    for ([_]Str{ "stomach", "back", "side_l", "side_r" }) |kind|
        try expect(unique.contains(fmt("?animations.recover_{s}", .{kind})));
    try t.put(&m, "mediaCollection", "fleet");
    try t.put(&m, "optionalAssets", [_]Str{ "bankImage.p01", "bankSound.hit" });
    const files = try resolve(folder, m, "--files", false);
    try t.assertText(files, "?bankImage.p01\tS\tcollections/fleet/images/p01.png");
    try t.assertText(files, "?bankSound.hit\tS\tcollections/fleet/audio/hit.wav");
    try t.assertText(files, "?sound.step1\tS\taudio/step1.wav");
    try expect(!fs.has(files, "?sound.hit"));
    const optional = field(&m, "optionalAssets");
    try t.append(optional, "images.p01");
    try t.assertText(try resolve(folder, m, opt, true), "Duplicate asset");
    _ = optional.array.pop();
    try t.put(&m, "mediaCollection", "../fleet");
    try t.assertText(try resolve(folder, m, opt, true), "Invalid media collection");
    _ = m.object.swapRemove("mediaCollection");
    try t.assertText(try resolve(folder, m, opt, true), "Invalid asset ID");
    const assets = field(&m, "optionalAssets");
    assets.array.clearRetainingCapacity();
    for (0..96) |i| try t.append(assets, fmt("sound.user_{d}", .{i}));
    try t.assertText(try resolve(folder, m, opt, false), "?sound.laser");
    try t.append(assets, "sound.extra");
    try t.assertText(try resolve(folder, m, opt, true), "Too many assets");
    _ = m.object.swapRemove("optionalAssets");
    try t.put(&m, "role", "studio");
    try t.put(&m, "studioTools", [_]Str{});
    _ = try resolve(folder, m, opt, false);
    try t.append(field(&m, "studioTools"), "missing");
    try t.assertText(try resolve(folder, m, opt, true), "Unsupported Studio tool");
    _ = m.object.swapRemove("studioTools");
    _ = m.object.swapRemove("role");
    try t.put(field(&m, "requires"), "features", [_]Str{"character.move"});
    try t.put(field(&m, "requires"), "assets", [_]Str{ "animations.idle", "sound.step1" });
    try t.put(&m, "optionalAssets", [_]Str{"animations.run"});
    const deps = try resolve(folder, m, opt, false);
    try expect(fs.has(deps, "+animations.run") and fs.has(deps, "+sound.step1") and !fs.has(deps, "?sound.step1"));
    try expect(!fs.has(deps, "shove") and !fs.has(deps, "tackle"));
    _ = m.object.swapRemove("optionalAssets");
    _ = field(&m, "requires").object.swapRemove("assets");
    try t.put(field(&m, "requires"), "features", [_]Str{ "character.jump", "character.move" });
    const jump = try resolve(folder, m, opt, false);
    try expect(fs.has(jump, "+animations.run") and !fs.has(jump, "+animations.tackle"));
}

fn library(include: Str, unit: Str, dest: Str, custom: bool) !void {
    var cmd: fs.List = .empty;
    try cmd.appendSlice(fs.arena, &.{ t.zig, "cc", "-std=c11", "-DLC_PACKAGE", "-shared", "-I", include, unit, "-o", dest });
    if (!fs.win) try cmd.appendSlice(fs.arena, &.{ "-fPIC", "-lm" });
    if (custom) try cmd.append(fs.arena, "-DLC_CUSTOM_BINDINGS");
    _ = try t.run(cmd.items);
}

fn cut(input: Str, start: Str, end: ?Str) !Str {
    const i = std.mem.find(u8, input, start) orelse return error.BadFixture;
    if (end) |marker| {
        const j = std.mem.findPos(u8, input, i, marker) orelse return error.BadFixture;
        return fmt("{s}{s}", .{ input[0..i], input[j..] });
    }
    return input[0..i];
}

fn compatibility(module: Str, binary: Str) !void {
    const installed = join(module, "game.json");
    const original = try fs.read(installed);
    const bytes = try fs.read(binary);
    var m = try fs.parse(original);
    const req = field(&m, "requires");
    try expect(get(req.*, "runtime").integer == 1);
    const contract = try fs.parse(try t.run(&.{ t.check, "--contract" }));
    for ([_]Str{ "runtimeBytes", "roundBytes", "sceneBytes" }) |key| {
        const n = t.index(contract, key);
        try expect(t.index(req.*, key) == n);
        try t.put(req, key, n + 1);
        try fs.save(installed, m);
        try t.probe("--catalog", .{}, fmt("needs {s} {d}, installed {d}", .{ key, n + 1, n }));
        try t.put(req, key, n);
    }
    try t.put(req, "runtime", 42);
    try fs.save(installed, m);
    try t.probe("--catalog", .{}, "Incompatible Licornus runtime");
    try t.put(req, "runtime", 1);
    try fs.write(installed, original);
    const flags: []const Str = if (fs.win) &.{ "tests/runtime.c", "src/runtime.c" } else &.{ "tests/runtime.c", "src/runtime.c", "-ldl" };
    _ = try t.run(&.{ try t.compile("runtime", flags), binary });
    _ = try t.run(&.{try t.compile("controller", &.{ "tests/controller.c", "src/runtime.c" })});
    const legacy = join(t.root, "legacy");
    try fs.tree(join(t.kit, "include"), legacy, &.{});
    const header = join(legacy, "licornus/game.h");
    const current = try fs.read(header);
    for (1..7) |version| {
        try fs.write(header, try t.replace(current, "#define LC_API 7", fmt("#define LC_API {d}", .{version})));
        try library(legacy, "tests/walker.c", binary, false);
        try t.assertText(try t.command(&.{ t.exe, "--conformance" }, .{}, true, null), "Incompatible game interface");
        try t.put(req, "licornusApi", version);
        try fs.save(installed, m);
        try t.probe("--catalog", .{}, fmt("needs SDK {d}", .{version}));
        try fs.write(installed, original);
    }
    try t.put(req, "licornusApi", 7);
    var prior: Str = current;
    for ([_][2]Str{
        .{ "    // Recovery is presentation,", "} LcScene;" },
        .{ "// Repeat the most recently", "typedef struct {\n#include \"round_fields.inc\"" },
        .{ "// Offsets, scale and prop rotations", "// A rigid track stores" },
        .{ "// Multiply the latest prop", "static inline void lc_burst(" },
        .{ "// Use the same world transform and blend", "static inline void lc_face(" },
        .{ "    // Optional SDK 6 tail.", "} LcGame;" },
    }) |pair| prior = try cut(prior, pair[0], pair[1]);
    for ([_]Str{ "sand.h", "atmosphere.h" }) |name| prior = try t.replace(prior, fmt("#include \"{s}\"", .{name}), "");
    try fs.write(header, prior);
    const ion = join(legacy, "licornus/ion.h");
    try fs.write(ion, try cut(try fs.read(ion), "// Both Ion arenas", "static inline unsigned lc_ion_glow"));
    const bindings = join(legacy, "licornus/input.h");
    const input = try fs.read(bindings);
    var rows = std.mem.splitScalar(u8, input, '\n');
    var kept: fs.List = .empty;
    while (rows.next()) |row| if (!fs.has(row, "startHeld")) {
        try kept.append(fs.arena, row);
    };
    try fs.write(bindings, try std.mem.join(fs.arena, "\n", kept.items));
    for ([_][2]Str{ .{ "character.h", "// Submit the desired standing/crawling actor" }, .{ "runtime.def", "LC_SERVICE(bool, lc_character_recover" } }) |pair| {
        const file = join(join(legacy, "licornus"), pair[0]);
        try fs.write(file, try cut(try fs.read(file), pair[1], null));
    }
    const unit = join(t.root, "previous.c");
    try fs.write(unit, fmt("{s}\n_Static_assert(sizeof(LcRuntime)==272,\"pre-recovery Runtime 1 prefix\");\n", .{try fs.read("tests/walker.c")}));
    try library(legacy, unit, binary, false);
    try t.put(req, "runtimeBytes", 272);
    try fs.save(installed, m);
    try t.probe("--test", .{ .LC_ONLY = "walker" }, "Finished walker");
    try fs.write(binary, bytes);
    try fs.write(installed, original);
    t.log("PASS  Runtime sizes, ABI 1–6 rejection and shorter Runtime 1 prefix\n", .{});
}

pub fn run() !void {
    try activation();
    const folder = join(t.root, "walker");
    try fs.write(join(folder, "game.c"), fmt("#define LC_QUERY_MISSING\n{s}", .{try fs.read("tests/walker.c")}));
    try dependencies(folder);
    var m = try t.walker();
    try t.put(field(&m, "requires"), "assets", [_]Str{ "sound.step1", "sound.tap" });
    const wave = join(folder, "assets/audio/step1.wav");
    try fs.write(wave, "not a wave");
    const files = try resolve(folder, m, "--files", false);
    try t.assertText(files, "+sound.step1\tL\taudio/step1.wav");
    try t.assertText(files, "+sound.tap\tS\taudio/tap.wav");
    const pack = join(t.kit, t.package_name);
    try t.assertText(try t.command(&.{ pack, folder, "--out", t.installed, "--app", t.app }, .{}, true, null), "incompatible asset");
    try fs.copy(join(t.app, "assets/audio/step1.wav"), wave);
    try t.pack(folder);
    const module = join(t.installed, "walker");
    const binary = join(module, fs.dll);
    try compatibility(module, binary);
    const audio = join(module, "assets/audio/step1.wav");
    try fs.write(audio, "broken");
    try t.probe("--catalog", .{}, "Incompatible sound.step1");
    try fs.copy(wave, audio);
    _ = try t.play("--test", .{ .LC_ONLY = "walker" });
    const rig = join(t.app, "assets/characters/humanoid.glb");
    const original = try fs.read(rig);
    try fs.write(rig, try t.replace(original, "\"name\":\"run\"", "\"name\":\"xyz\""));
    try t.probe("--catalog", .{}, "Missing animations.run");
    try t.assertText(try t.command(&.{ pack, folder, "--out", join(t.root, "missing"), "--app", t.app }, .{}, true, null), "missing required animation run");
    try fs.write(rig, original);
    if (t.render) {
        const output = try t.play("--smoke", .{ .LC_SKIN_TEST = "walker", .LC_TAP_TEST = "1" });
        try t.assertText(output, "Practice skin hit passed");
        try library(join(t.kit, "include"), "tests/walker.c", binary, true);
        try t.probe("--smoke", .{ .LC_SKIN_TEST = "walker" }, "Practice skin hit passed");
        for ([_]Str{ "absent_part", "absent_pose" }) |key| try expect(t.count(output, key) == 1);
    }
    t.log("PASS  Implied assets, overrides, sound decoding and unavailable animations\n", .{});
}
