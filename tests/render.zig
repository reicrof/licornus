const std = @import("std");
const t = @import("support.zig");
const fs = t.fs;
const eq = fs.eq;
const Str = fs.Str;
const join = t.join;
const fmt = t.fmt;
const expect = t.expect;
const get = t.get;

fn smoke(vars: anytype) !Str {
    return t.play("--smoke", vars);
}
fn verify(vars: anytype, needle: Str) !void {
    try t.assertText(try smoke(vars), needle);
}
fn profile(name: Str) Str {
    return join(t.root, fmt("{s}.sav", .{name}));
}
fn studio(rig: Str, base: Str) !void {
    try fs.mkdir(join(t.root, "reload"));
    try verify(.{
        .LC_STUDIO = "1",
        .LC_STUDIO_RELOAD = "1",
        .LICORNUS_EXPORT_DIR = join(t.root, "reload"),
    }, "Model Studio animation reload passed");
    try verify(.{ .LC_STUDIO = "1" }, "Model Studio smoke passed");
    const doc = try t.glb(try fs.read(join(t.root, "export/humanoid.glb")));
    const animations = get(doc, "animations").array.items;
    const shared = try fs.list("assets/animations", ".clip");
    try expect(animations.len == shared.len + 2);
    for (shared, 0..) |file, i| try expect(eq(get(animations[i], "name").string, std.fs.path.stem(file)));
    try expect(eq(get(animations[shared.len], "name").string, "button_press"));
    try expect(eq(get(animations[shared.len + 1], "name").string, "ride"));
    try expect(eq(base, try fs.read(rig)));
    _ = try smoke(.{});
    try verify(.{ .LC_PLAYGROUND = "1", .LICORNUS_EXPORT_DIR = join(t.root, "floor") }, "Playground smoke passed");
    try verify(.{ .LC_LASER = "1", .LICORNUS_EXPORT_DIR = join(t.root, "laser") }, "Laser smoke passed");
    _ = try smoke(.{ .LC_CAP = "1" });
    _ = try smoke(.{ .LC_THEMES = "1" });
    _ = try smoke(.{ .LC_LOOKS = "1" });
    t.log("PASS  Studio reload and saves, Playground, laser, themes and wardrobe\n", .{});
}
fn flow() !void {
    const success = "Practice, openings and fall playback passed";
    const result = try smoke(.{ .LC_FLOW = "1", .LICORNUS_PROFILE = profile("practice") });
    try t.assertText(result, success);
    try verify(.{ .LC_WIND = "1", .LICORNUS_PROFILE = profile("wind") }, "Tackle wind and moving release passed");
    const blood = join(t.app, "assets/effects/blood.png");
    const sheet = try fs.read(blood);
    try fs.remove(blood);
    try verify(.{ .LC_FLOW = "1", .LC_NO_BLOOD = "1", .LICORNUS_PROFILE = profile("bare") }, success);
    _ = try smoke(.{ .LC_LASER = "1", .LICORNUS_EXPORT_DIR = join(t.root, "bare-laser") });
    try fs.write(blood, sheet);
    for ([_]Str{ "dawnstone_keep", "quick_tap" }) |id| {
        const manifest = fmt("games/{s}/game.json", .{id});
        const names = try t.run(&.{ t.check, manifest, "--resolve", id });
        try t.assertText(result, fmt("Loaded {d} cues for {s}", .{ t.count(names, "sound."), get(try fs.json(manifest), "title").string }));
    }
    for ([_]Str{ "1", "2" }) |fit| _ = try smoke(.{ .LC_FITTING = fit });
    _ = try smoke(.{ .LC_MENU_TEST = "1", .LICORNUS_PROFILE = profile("refresh") });
    _ = try smoke(.{ .LC_MENU_TEST = "1", .LC_ACTION_GAME = "neon_rash", .LICORNUS_PROFILE = profile("menu") });
    t.log("PASS  Openings, recorded falls, tackle wind, audio cues, optional ground marks and menus\n", .{});
}
fn decals() !void {
    const output = try smoke(.{ .LC_FACES = "1", .LICORNUS_EXPORT_DIR = join(t.root, "face-preview") });
    try t.assertText(output, "Previewed 18 expressions on both heads");
    try expect(!fs.has(output, "unavailable"));
    const file = join(t.root, "decals.cfg");
    const source = join(t.app, "assets/characters/decals.cfg");
    const original = try fs.read(source);
    try fs.write(file, original);
    try verify(.{
        .LC_DECALS = "1",
        .LICORNUS_DECALS = file,
        .LICORNUS_EXPORT_DIR = join(t.root, "decal-preview"),
    }, "Decal editor smoke passed");
    const saved = try fs.read(file);
    try expect(!eq(saved, original) and eq(try fs.read(source), original));
    try t.assertText(saved, "face 0 1.499 0.123 0.335056 0.35088 0.21 0 1");
    try expect(!fs.has(try t.play("--catalog", .{ .LICORNUS_DECALS = file }), "invalid"));
    try fs.write(file, "licornus-decals 1\nface nan");
    try t.probe("--catalog", .{ .LICORNUS_DECALS = file }, "Using default decals");
    t.log("PASS  Expression previews and decal save, reload and corrupt-file fallback\n", .{});
}
pub fn run() !void {
    try verify(.{ .LC_STANDUP = "1", .LICORNUS_EXPORT_DIR = join(t.root, "standup") }, "Stand up toolbar smoke passed");
    for ([_]Str{ "quick_tap", "dawnstone_keep" }) |id| try verify(.{
        .LC_TUTORIAL_VIEW = id,
        .LC_TUTORIAL_SCROLL = "1",
    }, "Illustrated tutorial viewport");
    for ([_]Str{ "playground", "playground-recovery", "quick_tap", "dawnstone_keep", "neon_rash" }) |id| try verify(.{
        .LC_REWIND_TEST = id,
        .LICORNUS_PROFILE = profile("rewind"),
    }, fmt("Live rewind passed for {s}", .{id}));
    t.log("PASS  Tutorial scroll and live rewind\n", .{});
    const rig = join(t.app, "assets/characters/humanoid.glb");
    const base = try fs.read(rig);
    try studio(rig, base);
    try flow();
    try decals();
    try expect(eq(base, try fs.read(rig)));
}
