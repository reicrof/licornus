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

const play = t.play;
const probe = t.probe;
const check = t.assertText;
const rig_path = "assets/characters/humanoid.glb";

fn remap(indices: *fs.Json, n: usize) void {
    for (indices.array.items) |*id| id.integer = @as(i64, @intCast(n - 1)) - id.integer;
}

// Add an unrelated bone, reverse all node indices and grow the inverse bind
// buffer. The native clip validator must still recognize the real hierarchy.
fn extendedRig(input: Str, dest: Str) !void {
    const raw = try fs.read(input);
    const binary = raw[28 + t.u32le(raw, 12) ..];
    var doc = try t.glb(raw);
    const nodes = field(&doc, "nodes");
    const joints = field(&field(&doc, "skins").array.items[0], "joints");
    const count = nodes.array.items.len;
    try t.append(field(&nodes.array.items[0], "children"), count);
    try t.append(joints, count);
    try t.append(nodes, .{ .name = "UnrelatedJoint" });
    for (field(&doc, "animations").array.items) |*anim| {
        for (field(anim, "channels").array.items) |*channel| {
            const id = field(field(channel, "target"), "node");
            id.integer = @as(i64, @intCast(count)) - id.integer;
        }
    }
    std.mem.reverse(fs.Json, nodes.array.items);
    for (nodes.array.items) |*node| if (node.object.getPtr("children")) |kids| {
        remap(kids, count + 1);
    };
    remap(joints, count + 1);
    remap(field(&field(&doc, "scenes").array.items[0], "nodes"), count + 1);
    field(&field(&doc, "accessors").array.items[0], "count").integer += 1;
    field(&field(&doc, "buffers").array.items[0], "byteLength").integer += 64;
    const views = field(&doc, "bufferViews").array.items;
    const split = t.index(views[0], "byteLength");
    field(&views[0], "byteLength").integer += 64;
    for (views[1..]) |*view| field(view, "byteOffset").integer += 64;
    const data = try std.json.Stringify.valueAlloc(fs.arena, doc, .{});
    const length = std.mem.alignForward(usize, data.len, 4);
    var bytes: std.Io.Writer.Allocating = .init(fs.arena);
    const w = &bytes.writer;
    try w.writeAll("glTF");
    try w.writeInt(u32, 2, .little);
    try w.writeInt(u32, @intCast(28 + length + binary.len + 64), .little);
    try w.writeInt(u32, @intCast(length), .little);
    try w.writeAll("JSON");
    try w.writeAll(data);
    try w.splatByteAll(' ', length - data.len);
    try w.writeInt(u32, @intCast(binary.len + 64), .little);
    try w.writeAll("BIN\x00");
    try w.writeAll(binary[0..split]);
    for (0..16) |i| try w.writeInt(u32, if (i % 5 == 0) 0x3f800000 else 0, .little);
    try w.writeAll(binary[split..]);
    try fs.write(dest, bytes.written());
}

fn walkCase(game: Str, original: Str, extra: []const Str, query: Str, expected: [2]Str) !void {
    var m = try fs.parse(original);
    for (extra) |id| try t.append(field(field(&m, "requires"), "assets"), id);
    try fs.save(join(game, "game.json"), m);
    const out = try play("--test", .{ .LC_ONLY = std.fs.path.basename(game), .LC_CHECK_CLIP = query });
    for (expected, 0..) |name, fit| for (0..2) |seat| try check(out, fmt("Fit {d} seat {d} {s} -> {s}", .{ fit, seat, query, name }));
}
fn walks(game: Str) !void {
    const spec = join(game, "game.json");
    const original = try fs.read(spec);
    const female = join(t.app, "assets/animations/walk_f.clip");
    const rig = join(t.app, rig_path);
    const baked = try fs.read(rig);
    const both = [2]Str{ "walk", "walk_f" };
    const same = [2]Str{ "walk", "walk" };
    try walkCase(game, original, &.{"animations.walk"}, "walk", both);
    try walkCase(game, original, &.{"animations.walk"}, "walk_f", .{ "unbound", "unbound" });
    try walkCase(game, original, &.{ "animations.walk_f", "animations.walk" }, "walk", both);
    try walkCase(game, original, &.{"animations.walk_f"}, "walk_f", .{ "walk_f", "walk_f" });
    const local = join(game, "assets/animations/walk.clip");
    try fs.copy("assets/animations/walk.clip", local);
    try walkCase(game, original, &.{"local.walk"}, "walk", same);
    try fs.remove(local);
    try fs.remove(female);
    try walkCase(game, original, &.{"animations.walk"}, "walk", both);
    try fs.write(rig, try t.replace(baked, "\"name\":\"walk_f\"", "\"name\":\"walk_x\""));
    try walkCase(game, original, &.{"animations.walk"}, "walk", same);
    if (t.dev) {
        try fs.write(female, "bad animation");
        try walkCase(game, original, &.{"animations.walk"}, "walk", same);
        try fs.copy("assets/animations/walk_f.clip", female);
    }
    try fs.write(rig, baked);
    try fs.write(spec, original);
}

fn audio(file: Str) !void {
    const data = try fs.cwd.readFileAlloc(fs.io, file, std.heap.page_allocator, .unlimited);
    defer std.heap.page_allocator.free(data);
    try expect(fs.starts(data, "RIFF") and eq(data[8..12], "WAVE"));
    var pos: usize = 12;
    var valid = false;
    while (pos + 8 <= data.len) {
        const size = t.u32le(data, pos + 4);
        const chunk = data[pos + 8 ..][0..size];
        if (eq(data[pos..][0..4], "fmt ")) valid = t.u32le(chunk, 0) == 0x10001 and t.u32le(chunk, 4) == 48000 and t.u32le(chunk, 12) == 0x100002;
        if (eq(data[pos..][0..4], "data")) {
            try expect(valid and std.mem.findNone(u8, chunk, &.{0}) != null);
            return;
        }
        pos += 8 + size + (size & 1);
    }
    return error.InvalidWave;
}
fn sounds(spec: Str, owner: Str) !void {
    const obj = try fs.json(spec);
    for (get(obj, "effects").object.keys()) |id| try audio(join(owner, fmt("assets/audio/{s}.wav", .{id})));
}
fn assets() !usize {
    const clips = try fs.list("assets/animations", ".clip");
    const loose_clips = join(t.app, "assets/animations");
    const shipped = if (fs.exists(loose_clips)) try fs.list(loose_clips, ".clip") else &[_]Str{};
    try expect(shipped.len == if (t.dev) clips.len else 0);
    const names = try t.run(&.{ t.check, join(t.app, rig_path), "--animations" });
    var rows = std.mem.tokenizeAny(u8, names, "\r\n");
    for (clips, 0..) |name, i| {
        try expect(eq(rows.next().?, std.fs.path.stem(name)));
        if (t.dev) try expect(eq(shipped[i], name));
    }
    try expect(rows.next() == null);
    const pool = join(t.app, "bundled");
    var n: usize = 0;
    for (try fs.list(pool, "")) |id| {
        const m = try fs.json(join(join(pool, id), "game.json"));
        if (!eq((m.object.get("role") orelse fs.Json{ .string = "game" }).string, "studio")) n += 1;
    }
    const catalog = try play("--catalog", .{});
    try check(catalog, fmt("Catalog: {d} games", .{n}));
    try expect(n >= 2 and t.count(catalog, "available") == n);
    const warning = join(t.app, "assets/effects/warning.png");
    if (fs.exists(join(pool, "dawnstone_keep"))) {
        const pixels = try fs.read(warning);
        try fs.remove(warning);
        for ([_]bool{ false, true }) |is_invalid| {
            if (is_invalid) {
                try fs.copy(join(t.app, "assets/effects/blood.png"), warning);
                _ = try t.command(&.{ t.check, warning, "--warning", "test" }, .{}, true, null);
            }
            const log = try play("--catalog", .{});
            try check(log, "Unavailable effects.warning");
            try expect(!fs.has(log, "dawnstone_keep available") and fs.has(log, "quick_tap available"));
        }
        try fs.write(warning, pixels);
        try probe("--catalog", .{}, "dawnstone_keep available");
    }
    if (fs.exists(join(pool, "tank_rumble"))) {
        const impacts = join(t.app, "assets/effects/impacts.png");
        const pixels = try fs.read(impacts);
        _ = try t.run(&.{ t.check, impacts, "--impacts", "test" });
        try fs.copy(warning, impacts);
        _ = try t.command(&.{ t.check, impacts, "--impacts", "test" }, .{}, true, null);
        try probe("--catalog", .{}, "tank_rumble available");
        try fs.remove(impacts);
        try probe("--catalog", .{}, "tank_rumble available");
        try fs.write(impacts, pixels);
    }
    try sounds("sounds.json", t.app);
    for (try fs.list("games", "")) |id| {
        const spec = fmt("games/{s}/sounds.json", .{id});
        if (!fs.exists(spec)) continue;
        const bundled = join(pool, id);
        try sounds(spec, if (fs.exists(bundled)) bundled else join(join(t.out, "packages"), id));
    }
    const collections = join(t.app, "assets/collections");
    for (try fs.list(collections, "")) |id| {
        const dir = join(join(collections, id), "audio");
        if (fs.exists(dir)) for (try fs.list(dir, ".wav")) |wav| try audio(join(dir, wav));
    }
    t.log("PASS  Shared and game clips, effect sheets, decoded PCM and game catalog\n", .{});
    return n;
}

fn profileAndParty() !void {
    const profile = join(t.root, "player.sav");
    _ = try play("--profile", .{ .LICORNUS_PROFILE = profile, .LC_WRITE_PROFILE = "1" });
    _ = try play("--profile", .{ .LICORNUS_PROFILE = profile });
    try expect(t.count(try play("--wardrobe", .{}), "Loaded") == 12);
    _ = try play("--test", .{ .LC_ONLY = "quick_tap", .LICORNUS_PROFILE = profile, .LC_BADGE = "1" });
    _ = try play("--test", .{ .LC_ONLY = "quick_tap", .LICORNUS_PROFILE = profile, .LC_BADGE = "1", .LC_RELOAD = "1" });
    const before = try fs.read(profile);
    const missing = [_]Str{ "assets/characters/body1_0.part", "assets/audio/tap.wav" };
    for (missing) |file| try fs.move(join(t.app, file), join(t.root, std.fs.path.basename(file)));
    const result = try play("--test", .{ .LC_ONLY = "quick_tap", .LICORNUS_PROFILE = profile });
    try check(result, "unavailable");
    try check(result, "Finished quick_tap");
    try expect(eq(before, try fs.read(profile)));
    for (missing) |file| try fs.move(join(t.root, std.fs.path.basename(file)), join(t.app, file));
    for ([_]Str{ "0", "1", "2" }) |mode| {
        try probe("--party", .{ .LC_MODE = mode }, "ranked highlights");
        try probe("--party", .{ .LC_MODE = mode, .LC_REMATCH = "1", .LC_ONLY = "quick_tap" }, "Champion");
    }
    try probe("--party", .{ .LC_NO_TRACK = "1" }, "Champion");
    t.log("PASS  Profile, badges, wardrobe, selection modes, rematches and missing recorder\n", .{});
}
fn studio(neon: Str) !void {
    for ([_]Str{ "first", "second" }) |suffix| {
        const id = fmt("long_owner_" ++ "a" ** 25 ++ "{s}", .{suffix});
        const folder = join(t.installed, id);
        try fs.tree(neon, folder, &.{});
        const manifest = join(folder, "game.json");
        var m = try fs.json(manifest);
        try t.put(&m, "id", id);
        try fs.save(manifest, m);
        try fs.copy(join(folder, "assets/animations/ride.clip"), join(folder, "assets/animations/ride_with_an_extra_long_name.clip"));
    }
    const result = try play("--studio-test", .{});
    for (try fs.list(t.installed, "")) |name| if (fs.starts(name, "long_owner_")) {
        try fs.removeTree(join(t.installed, name));
    };
    for ([_]Str{ "Post-impulse height", "Physical separation", "Moving and paused hand separation", "Studio stand up: exact handoff" }) |text| try check(result, text);
    try probe("--recovery-test", .{ .LICORNUS_PROFILE = join(t.root, "recovery.sav") }, "Shared recovery handoff");
    t.log("PASS  Studio, ragdolls, severed colliders, recovery handoff and seeks\n", .{});
}
fn reject(m: fs.Json, folder: Str) !void {
    const file = join(folder, "game.json");
    const id = std.fs.path.basename(folder);
    try fs.save(file, m);
    try rejectFile(file, id);
}
fn rejectFile(file: Str, id: Str) !void {
    _ = try t.command(&.{ t.check, file, "--manifest", id }, .{}, true, null);
    try expect(!fs.has(try play("--catalog", .{}), fmt("{s} available", .{id})));
}
fn manifestChecks(folder: Str) !void {
    const file = join(folder, "game.json");
    const original = try fs.read(file);
    inline for (.{
        .{ "title", "" },                            .{ "optionalAssets", [_]Str{"characters.humanoid"} },     .{ "optionalAssets", [_]Str{"animations.idle"} },
        .{ "optionalAssets", [_]Str{"local.idle"} }, .{ "distribution", "other" },                             .{ "role", "other" },
        .{ "input", .{ .look = "wrong" } },          .{ "input", .{ .look = "drag", .secondary = "action" } }, .{ "input", .{ .primary = "wrong" } },
        .{ "preview", 1 },                           .{ "min", 21 },
    }) |patch| {
        var m = try fs.parse(original);
        try t.put(&m, patch[0], patch[1]);
        try reject(m, folder);
    }
    var m = try fs.parse(original);
    try t.put(field(&m, "requires"), "features", [_]Str{"unknown"});
    try reject(m, folder);
    try fs.write(file, fmt("{{\"title\":\"ignored\",{s}", .{original[1..]}));
    try rejectFile(file, std.fs.path.basename(folder));
    try fs.write(file, original);
    _ = try t.run(&.{ t.check, file, "--manifest", std.fs.path.basename(folder) });
    try probe("--catalog", .{}, fmt("{s} available", .{std.fs.path.basename(folder)}));
}
fn installedRun() !Str {
    return t.command(&.{ t.exe, "--test" }, .{ .LC_ONLY = "neon_rash" }, !t.dev, null);
}
fn invalid(neon: Str, tap: Str) !void {
    const rig = join(t.app, rig_path);
    const extra = join(t.root, "extra.glb");
    try extendedRig(rig, extra);
    const clip = join(neon, "assets/animations/ride.clip");
    _ = try t.run(&.{ t.check, extra, "test", clip });
    const text = try fs.read(clip);
    for ([_][2]Str{ .{ "WrongBone RightHand", "missing bone WrongBone" }, .{ "RightIndexProximal LeftHand", "requires parent LeftHand" } }) |change| {
        try fs.write(clip, try t.replace(text, "RightIndexProximal RightHand", change[0]));
        try check(try t.command(&.{ t.check, rig, "test", clip }, .{}, true, null), change[1]);
        const out = try installedRun();
        try expect(t.count(out, change[1]) == 1 and fs.has(out, "neon_rash / ride / humanoid"));
        try probe("--test", .{ .LC_ONLY = "quick_tap" }, "Finished quick_tap");
    }
    try fs.remove(clip);
    try probe("--catalog", .{}, "ride");
    try fs.write(clip, text);
    const prop = join(neon, "assets/ion.glb");
    const bytes = try fs.read(prop);
    try fs.write(prop, "broken");
    try check(try t.command(&.{ t.exe, "--test" }, .{ .LC_ONLY = "neon_rash" }, true, null), "Cannot load props");
    try fs.write(prop, bytes);
    const file = join(neon, "game.json");
    const original = try fs.read(file);
    var m = try fs.parse(original);
    try t.append(field(field(&m, "requires"), "parts"), "missing_wheel");
    try fs.save(file, m);
    try check(try installedRun(), "missing_wheel");
    try probe("--test", .{ .LC_ONLY = "quick_tap" }, "Finished quick_tap");
    try fs.write(file, original);
    const face = join(t.app, "assets/characters/faces/focused.png");
    const image = try fs.read(face);
    try fs.remove(face);
    try probe("--test", .{ .LC_ONLY = "quick_tap" }, "Finished quick_tap");
    try fs.write(face, "not a png");
    _ = try t.command(&.{ t.check, face, "--face", "test" }, .{}, true, null);
    m = try fs.parse(original);
    const optional = field(&m, "optionalAssets");
    for (optional.array.items, 0..) |id, i| if (eq(id.string, "faces.focused")) {
        _ = optional.array.orderedRemove(i);
        break;
    };
    try t.append(field(field(&m, "requires"), "assets"), "faces.focused");
    try fs.save(file, m);
    try check(try installedRun(), "focused");
    try probe("--test", .{ .LC_ONLY = "quick_tap" }, "Finished quick_tap");
    try fs.write(face, image);
    inline for (.{ .{ "platform", "other", "Requires other" }, .{ "manifestVersion", 2, "Expected manifest" }, .{ "requires", .{ .licornusApi = 92 }, "needs SDK 92" } }) |patch| {
        m = try fs.parse(original);
        try t.put(&m, patch[0], patch[1]);
        try fs.save(file, m);
        try probe("--catalog", .{}, patch[2]);
    }
    try fs.write(file, original);
    try manifestChecks(neon);
    try manifestChecks(tap);
    try fs.write(file, "{\"bad\":");
    try probe("--catalog", .{}, "Invalid manifest");
    try fs.write(file, original);
    t.log("PASS  Extended rig, incompatible clips, props, faces and manifest rejection\n", .{});
}
fn scale(neon: Str, bundled: usize) !void {
    var m = try fs.json(join(neon, "game.json"));
    try fs.removeTree(neon);
    const duplicate = join(t.installed, "quick_tap");
    try fs.mkdir(duplicate);
    try probe("--catalog", .{}, "Duplicate game quick_tap");
    try fs.removeTree(duplicate);
    const req = field(&m, "requires");
    try t.put(req, "assets", [_]Str{"characters.humanoid"});
    _ = req.object.swapRemove("parts");
    for (0..400 - bundled) |i| {
        const id = fmt("example_{d}", .{i});
        try t.put(&m, "id", id);
        const folder = join(t.installed, id);
        try fs.save(join(folder, "game.json"), m);
        try fs.write(join(folder, fs.dll), "catalog only");
    }
    try probe("--scale", .{}, "Selected 400 unique");
    if (t.render) _ = try play("--smoke", .{ .LC_REVIEW_GAME = "quick_tap", .LC_REVIEW_CATALOG = "30700", .LICORNUS_PROFILE = join(t.root, "scale.sav") });
    try probe("--party", .{}, "Champion");
    try fs.removeTree(t.installed);
    try fs.mkdir(t.installed);
    try probe("--catalog", .{}, fmt("Catalog: {d} games", .{bundled}));
    t.log("PASS  400 manifests, selection, failed activation and removal\n", .{});
}

pub fn run() !void {
    const bundled = try assets();
    try profileAndParty();
    const package = join(t.root, "neon_rash");
    const neon = join(t.installed, "neon_rash");
    const tap = join(t.app, "bundled/quick_tap");
    try fs.tree(join(t.out, "packages/neon_rash"), package, &.{});
    try probe("--refresh", .{ .LC_TEST_PACKAGE = package, .LC_TEST_ID = "neon_rash" }, "Installed and removed");
    try fs.move(package, neon);
    try walks(tap);
    try walks(neon);
    _ = try play("--controls-test", .{ .LC_ONLY = "neon_rash", .LICORNUS_PROFILE = join(t.root, "bindings.sav") });
    var baseline: ?Str = null;
    for ([_]Str{ "0", "15", "240" }) |pause| {
        const record = join(t.root, fmt("replay-{s}", .{pause}));
        _ = try play("--test", .{ .LC_ONLY = "dawnstone_keep", .LC_PAUSE = pause, .LC_RECORD = record });
        const data = try fs.read(record);
        if (baseline) |first| try expect(eq(data, first));
        baseline = data;
    }
    for ([_]Str{ "1", "11" }) |bots| {
        const out = try play("--test", .{ .LC_BOTS = bots });
        try expect(t.count(out, "Finished") == bundled + 1 and !fs.has(out, "replay 0 frames"));
    }
    try probe("--test", .{ .LC_ONLY = "quick_tap", .LC_BOTS = "19" }, "Finished quick_tap");
    t.log("PASS  Walk variants, pause and replay equivalence, one and eleven bots, 20-seat Quick Tap\n", .{});
    try studio(neon);
    if (t.render) try @import("render.zig").run();
    try invalid(neon, tap);
    try scale(neon, bundled);
}
