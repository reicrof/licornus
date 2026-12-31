const std = @import("std");
const t = @import("support.zig");
const fs = t.fs;
const Str = fs.Str;
const join = t.join;
const fmt = t.fmt;
const expect = t.expect;
const eq = fs.eq;
const field = t.field;

const guide =
    \\{"manifestVersion":1,"id":"guide","title":"Guide","version":"1","instructions":"Try it",
    \\"controls":"{action}","min":2,"max":12,"distribution":"package",
    \\"cinematic":{"policy":"first_per_session"},
    \\"tutorial":{"objective":"Learn","blocks":[{"type":"control","binding":"{action}","gesture":"hold"},
    \\{"type":"image","image":"diagram","text":"An accessible caption"}]},
    \\"requires":{"licornusApi":7,"features":[],"assets":["images.diagram"]}}
;
fn validate(data: Str, valid: bool) !void {
    const path = join(t.root, "guide/game.json");
    try fs.write(path, data);
    _ = try t.command(&.{ t.check, path, "--manifest", "guide" }, .{}, !valid, null);
}
fn metadata() !void {
    try validate(guide, true);
    try validate(try t.replace(guide, "\"max\":12", "\"max\":20"), true);
    try validate(try t.replace(guide, "\"max\":12", "\"max\":21"), false);
    for ([_][2]Str{
        .{ "first_per_session", "always" },   .{ "licornusApi\":7", "licornusApi\":1" },
        .{ "control\"", "unknown\"" },        .{ "hold\"", "double\"" },
        .{ "{action}\"", "x" ** 96 ++ "\"" }, .{ "\"diagram\"", "\"missing\"" },
        .{ "\"image\":\"diagram\",", "" },
    }) |pair| try validate(try t.replace(guide, pair[0], pair[1]), false);
    var m = try fs.parse(guide);
    for (0..24) |i| {
        try t.append(field(field(&m, "requires"), "assets"), fmt("images.i{d}", .{i}));
        if (i >= 22) try validate(try fs.encode(m), i == 22);
    }
    m = try fs.parse(guide);
    const blocks = field(field(&m, "tutorial"), "blocks");
    blocks.array.clearRetainingCapacity();
    for (0..65) |i| {
        try t.append(blocks, .{ .type = "text", .text = "Valid" });
        if (i >= 63) try validate(try fs.encode(m), i == 63);
    }
}

fn chunk(w: *std.Io.Writer, kind: Str, data: Str) !void {
    try w.writeInt(u32, @intCast(data.len), .big);
    try w.writeAll(kind);
    try w.writeAll(data);
    var crc = std.hash.Crc32.init();
    crc.update(kind);
    crc.update(data);
    try w.writeInt(u32, crc.final(), .big);
}

fn gradient(path: Str) !void {
    var png: std.Io.Writer.Allocating = .init(fs.arena);
    try png.writer.writeAll("\x89PNG\r\n\x1a\n");
    try chunk(&png.writer, "IHDR", &.{ 0, 0, 0, 64, 0, 0, 0, 64, 8, 6, 0, 0, 0 });
    var compressed = try std.Io.Writer.Allocating.initCapacity(fs.arena, 4096);
    var window: [std.compress.flate.max_window_len]u8 = undefined;
    var z = try std.compress.flate.Compress.init(&compressed.writer, &window, .zlib, .default);
    for (0..64) |y| {
        try z.writer.writeByte(0);
        for (0..64) |_| try z.writer.writeAll(&.{ 255, @intCast(y * 4), 64, 255 });
    }
    try z.finish();
    try chunk(&png.writer, "IDAT", compressed.written());
    try chunk(&png.writer, "IEND", "");
    try fs.write(path, png.written());
}
fn silentWave(path: Str) !void {
    const size = 96000 * 4;
    var wav: std.Io.Writer.Allocating = .init(fs.arena);
    const w = &wav.writer;
    try w.writeAll("RIFF");
    try w.writeInt(u32, 36 + size, .little);
    try w.writeAll("WAVEfmt ");
    for ([_]u32{ 16, 0x20001, 48000, 192000, 0x100004 }) |v| try w.writeInt(u32, v, .little);
    try w.writeAll("data");
    try w.writeInt(u32, size, .little);
    try w.splatByteAll(0, size);
    try fs.write(path, wav.written());
}

const synced = [_]Str{ "synchronized_preparation", "synchronized_custom", "synchronized_ordinary" };
const surfaces = [_]Str{ "practice_physics", "presentation_surface", "surface_invalid", "surface_off", "surface_free" };
const fixtures = [_]Str{ "preparation_fixture", "practice_cycle", "ready_only", "presentation_ownership" };
const sync_ok = "PASS synchronized audio and independent preparation";
const practice_end = "PASS practice end with preparation still alive";
const preflight = "PASS preflight end before release";

fn fixture(base: Str, id: Str) !Str {
    const folder = join(t.root, id);
    try fs.tree(join("tests/fixtures", base), folder, &.{});
    const path = join(folder, "game.json");
    var spec = try fs.json(path);
    try t.put(&spec, "id", id);
    try fs.save(path, spec);
    return folder;
}

fn install() !void {
    for (fixtures) |name| try t.pack(join("tests/fixtures", name));
    for (synced, [_]Str{ "LC_NO_PRACTICE", "LC_CUSTOM_PRACTICE", "LC_GAME_PRACTICE" }) |name, mode| {
        const folder = try fixture(synced[0], name);
        const unit = join(folder, "game.c");
        try fs.write(unit, fmt("#define FIXTURE_ID \"{s}\"\n#define PRACTICE_MODE {s}\n{s}", .{ name, mode, try fs.read(unit) }));
        try silentWave(join(folder, "assets/audio/pulse.wav"));
        try t.pack(folder);
    }
    for (surfaces, 0..) |name, i| {
        const folder = try fixture(if (i == 1) name else surfaces[0], name);
        if (i > 1) {
            const path = join(folder, "game.json");
            var m = try fs.json(path);
            const looks = [_]Str{ "drag", "off", "free" };
            try t.put(field(&m, "input"), "look", looks[i - 2]);
            try fs.save(path, m);
            const unit = join(folder, "game.c");
            try fs.write(unit, fmt("#define TEST_MOUSE 1\n{s}", .{try t.replace(try fs.read(unit), "\"practice_physics\"", try fs.encode(name))}));
        }
        if (i == 1) try gradient(join(folder, "assets/images/test.png"));
        try t.pack(folder);
    }
}
fn faultInjection() !void {
    if (fs.win or !@import("builtin").abi.isGnu()) return;
    const shim = join(t.root, "fail-allocation.so");
    _ = try t.run(&.{ t.zig, "cc", "-shared", "-fPIC", "tests/fail_allocation.c", "-o", shim });
    try t.probe("--test", .{
        .LC_SYNC_CASES = "1",
        .LC_TEST_ALLOC_SIZE = "65543",
        .LC_TEST_ALLOC_AT = "1",
        .LD_PRELOAD = shim,
        .LICORNUS_PROFILE = join(t.root, "preflight.sav"),
    }, sync_ok);
    const retry = try t.play("--test", .{
        .LC_SYNC_CASES = "1",
        .LC_SYNC_VARIANT = synced[1],
        .LC_TEST_ALLOC_SIZE = "65549",
        .LC_TEST_ALLOC_AT = "2",
        .LD_PRELOAD = shim,
        .LICORNUS_PROFILE = join(t.root, "restart.sav"),
    });
    try t.assertText(retry, "PASS one creation attempt on restart allocation failure");
    try t.assertText(retry, sync_ok);
    try expect(t.count(retry, preflight) == 8 and t.count(retry, practice_end) == 9);
    for ([_][3]Str{ .{ "practice", "65537", "1,2,4,6" }, .{ "presentation", "65539", "1" } }) |case| {
        try t.probe("--test", .{
            .LC_OWNERSHIP_CASES = "1",
            .LC_ALLOCATION_CASES = case[0],
            .LC_TEST_ALLOC_SIZE = case[1],
            .LC_TEST_ALLOC_AT = case[2],
            .LD_PRELOAD = shim,
            .LICORNUS_PROFILE = join(t.root, fmt("{s}.sav", .{case[0]})),
        }, "PASS allocation failure, retry and ownership");
    }
}

fn rendering(capture: Str) !void {
    try t.probe("--smoke", .{
        .LC_SYNC_CASES = "1",
        .LC_SYNC_VARIANT = synced[1],
        .LICORNUS_PROFILE = join(t.root, "sync-render.sav"),
    }, sync_ok);
    defer _ = t.env.swapRemove("LC_CAPTURE_DIR");
    defer _ = t.env.swapRemove("LC_TEST_MIDAS");
    if (capture.len != 0) {
        try fs.mkdir(capture);
        try t.env.put("LC_CAPTURE_DIR", try fs.absolute(capture));
    }
    try t.probe("--smoke", .{ .LC_PREGAME_CASES = "1", .LICORNUS_PROFILE = join(t.root, "pregame-render.sav") }, "PASS One Plane");
    for ([_]Str{ "base", "midas" }) |theme| {
        if (eq(theme, "midas")) try t.env.put("LC_TEST_MIDAS", "1");
        if (capture.len != 0) {
            const dir = join(capture, theme);
            try fs.mkdir(dir);
            try t.env.put("LC_CAPTURE_DIR", try fs.absolute(dir));
        }
        inline for (.{
            .{ "LC_INPUT_CASES", "PASS shared input", "PASS rendered", 4 },
            .{ "LC_SURFACE_CASES", "PASS surface contracts", "PASS rendered surface", 10 },
            .{ "LC_OWNERSHIP_CASES", "PASS presentation physics", "PASS rendered ownership", 3 },
        }) |case| {
            try t.env.put(case[0], "1");
            defer _ = t.env.swapRemove(case[0]);
            const out = try t.play("--smoke", .{ .LICORNUS_PROFILE = join(t.root, fmt("{s}-{s}.sav", .{ theme, case[0] })) });
            try t.assertText(out, case[1]);
            try expect(t.count(out, case[2]) == case[3]);
        }
    }
}

pub fn run(capture: Str) !void {
    try metadata();
    try install();
    for (synced, 0..) |name, i| {
        const result = try t.play("--test", .{
            .LC_SYNC_CASES = "1",
            .LC_SYNC_VARIANT = name,
            .LICORNUS_PROFILE = join(t.root, fmt("{s}.sav", .{name})),
        });
        try t.assertText(result, sync_ok);
        try t.assertText(result, "PASS preparation restarts create at most one exercise per action");
        try expect(t.count(result, preflight) == 8);
        try expect(t.count(result, practice_end) == @as(usize, if (i == 1) 10 else 0));
    }
    try expect(fs.exists(join(t.installed, "preparation_fixture/assets/tutorial.png")));
    try expect(!fs.exists(join(t.installed, "preparation_fixture/assets/images/optional.png")));
    try t.probe("--test", .{ .LC_PREGAME_TEST = "1" }, "Preparation lifecycle");
    const profile = join(t.root, "pregame.sav");
    try t.probe("--test", .{ .LC_PREGAME_CASES = "1", .LICORNUS_PROFILE = profile }, "PASS One Plane");
    try t.probe("--test", .{ .LC_PREGAME_CASES = "1", .LC_PREF_CHECK = "1", .LICORNUS_PROFILE = profile }, "preferences reloaded");
    try t.probe("--test", .{ .LC_INPUT_CASES = "1", .LICORNUS_PROFILE = join(t.root, "input.sav") }, "PASS shared input");
    const output = try t.play("--test", .{ .LC_SURFACE_CASES = "1", .LICORNUS_PROFILE = join(t.root, "surface.sav") });
    try t.assertText(output, "PASS surface contracts");
    try t.assertText(output, "PASS short required briefing");
    try t.probe("--test", .{ .LC_OWNERSHIP_CASES = "1", .LICORNUS_PROFILE = join(t.root, "ownership.sav") }, "PASS presentation physics");
    try faultInjection();
    if (t.render) try rendering(capture);
    for (fixtures ++ synced ++ surfaces) |name| try fs.removeTree(join(t.installed, name));
    t.log("PASS  Tutorial metadata, preparation, practice, sync, input and presentation ownership\n", .{});
}
