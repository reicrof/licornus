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

fn rebuild(release: bool, external: Str, reject: bool) !Str {
    var argv: fs.List = .empty;
    try argv.appendSlice(fs.arena, &.{ t.zig, "build", "-j4", fmt("-Dsdk={s}", .{t.sdk}), "-Dout=product" });
    if (release) try argv.append(fs.arena, "-Doptimize=ReleaseFast");
    if (external.len > 0) try argv.append(fs.arena, fmt("-Dexternal={s}", .{external}));
    return t.command(argv.items, .{}, reject, t.root);
}
fn unpackAssets() !Str {
    const data = join(t.root, "data");
    if (fs.exists(data)) try fs.removeTree(data);
    try fs.mkdir(data);
    try @import("archives.zig").extract(join(t.app, "assets.zip"), data);
    return data;
}
fn strictAndDev(message: Str) !void {
    try t.assertText(try rebuild(true, "", true), message);
    try t.assertText(try rebuild(false, "", false), "warning:");
    try t.probe("--test", .{}, "Finished quick_tap");
}

fn checkGameCopy(output: Str) !void {
    try t.assertText(output, "games/quick_tap/assets/stage.glb");
    try t.assertText(output, "games/playground/assets/imports/renamed.bin");
    try expect(std.mem.count(u8, output, "renamed.bin") == 1);
    try t.assertText(output, "Consider moving it to the base assets/ folder");
}

pub fn run() !void {
    for ([_]Str{ "src", "assets", "include", "tools", "shaders" }) |name| try fs.tree(name, join(t.root, name), &.{});
    try fs.copy("build.zig", join(t.root, "build.zig"));
    const games = join(t.root, "games");
    const tap = join(games, "quick_tap");
    const studio = join(games, "playground");
    try fs.tree("games/quick_tap", tap, &.{});
    try fs.tree("games/playground", studio, &.{});
    t.out = join(t.root, "product");
    t.app = join(t.out, "app");
    t.installed = join(t.app, "installed");
    t.kit = join(t.out, "sdk");
    t.exe = join(t.app, t.exe_name);
    t.check = join(t.out, t.check_name);
    try t.env.put("LICORNUS_DECALS", join(t.app, "assets/characters/decals.cfg"));
    const source = join(t.root, "assets/characters/humanoid.glb");
    const original = try fs.read(source);
    const extra = join(t.root, "assets/animations/bake_probe.clip");
    try fs.copy("assets/animations/idle.clip", extra);
    // Exercise the same two source trees across packaging boundaries.
    const imported = join(studio, "assets/imports/renamed.bin");
    try fs.copy(join(tap, "assets/stage.glb"), imported);
    try checkGameCopy(try rebuild(true, "", false));
    const rig = join(try unpackAssets(), "assets/characters/humanoid.glb");
    try t.assertText(try t.run(&.{ t.check, rig, "--animations" }), "bake_probe");
    try expect(!fs.exists(join(t.root, "data/assets/animations")));
    try fs.remove(extra);
    try t.probe("--catalog", .{}, "Catalog: 1 games");
    const tool = join(t.app, "bundled/playground");
    try expect(fs.exists(join(tool, "game.json")) and !fs.exists(join(tool, "assets")));
    const standalone = join(t.root, "standalone");
    const pack = join(t.kit, t.package_name);
    const sdk_report = try t.run(&.{ pack, studio, "--zig", t.zig, "--out", standalone });
    try expect(!fs.has(sdk_report, "duplicate asset content"));
    const sdk_arg = fmt("-Dsdk={s}", .{t.sdk});
    try checkGameCopy(try t.command(&.{ t.zig, "build", "game", "-j4", sdk_arg, "-Dgame=quick_tap" }, .{}, false, t.root));
    try checkGameCopy(try t.command(&.{ t.zig, "build", "-j4", sdk_arg, "-Doptimize=ReleaseFast", "-Dout=separate", "-Dexternal=playground", "-Dexternal=quick_tap" }, .{}, false, t.root));
    {
        const open = try fs.cwd.openDir(fs.io, t.app, .{});
        defer open.close(fs.io);
        try checkGameCopy(try rebuild(true, "playground", false));
        // Equal size and prefix are insufficient. Only the last byte differs.
        const edited = try fs.read(imported);
        edited[edited.len - 1] ^= 1;
        try fs.write(imported, edited);
        try expect(!fs.has(try rebuild(true, "playground", false), "renamed.bin"));
        try fs.remove(imported);
        t.log("PASS  Source builds warn across games, standalone SDK skips peer games\n", .{});
        const data = try unpackAssets();
        try expect(fs.exists(join(data, "bundled/quick_tap/assets/animations/button_press.clip")));
        for ([_]Str{ "assets.zip", "bundled/quick_tap/game.json" }) |file| {
            const previous = try open.readFileAlloc(fs.io, file, fs.arena, .unlimited);
            try expect(eq(previous, try fs.read(join(t.app, file))));
        }
        try expect(!fs.exists(tool) and !fs.has(try t.run(&.{ t.check, rig, "--animations" }), "bake_probe"));
        try expect(eq(original, try fs.read(source)));
    }
    const external = join(t.out, "packages/playground");
    for ([_]Str{ external, join(standalone, "playground") }) |folder| {
        try expect(eq(get(try fs.json(join(folder, "game.json")), "role").string, "studio"));
        try t.probe("--refresh", .{ .LC_TEST_ID = "playground", .LC_TEST_PACKAGE = folder, .LC_TEST_STUDIO = "1" }, "Installed and removed playground");
        try t.probe("--catalog", .{}, "Catalog: 1 games");
    }
    const place = join(t.installed, "playground");
    try fs.move(external, place);
    try t.probe("--conformance", .{}, "Loaded studio playground");
    const manifest = join(place, "game.json");
    const saved = try fs.read(manifest);
    if (t.render) {
        try t.probe("--smoke", .{ .LC_PLAYGROUND = "1" }, "Playground smoke passed");
        var fixed = try fs.parse(saved);
        try t.put(&fixed, "studioTools", [_]Str{});
        try t.put(&fixed, "input", .{ .look = "off", .primary = "none" });
        try fs.save(manifest, fixed);
        try t.probe("--smoke", .{ .LC_PLAYGROUND = "1", .LC_FIXED_TOOL = "1" }, "Fixed Studio tool passed");
        try fs.write(manifest, saved);
    }
    const duplicate = join(t.installed, "extra_tool");
    try fs.tree(place, duplicate, &.{});
    var dupe = try fs.parse(saved);
    try t.put(&dupe, "id", "extra_tool");
    try fs.save(join(duplicate, "game.json"), dupe);
    try t.probe("--catalog", .{}, "Studio slot occupied");
    try fs.removeTree(duplicate);
    try fs.move(place, external);
    try fs.removeTree(studio);
    try t.probe("--profile", .{ .LC_WRITE_PROFILE = "1" }, "");
    const baseline = try t.play("--test", .{});
    const model = join(t.app, "exports/humanoid.glb");
    try fs.write(model, "unpublished model");
    // A renamed source can be a copy even when the manifest omits it.
    const copy = join(tap, "assets/imports/renamed.bin");
    const bytes = try fs.read(join(t.root, "assets/characters/logos.png"));
    try fs.write(copy, bytes);
    const warning = "'assets/characters/logos.png' and 'games/quick_tap/assets/imports/renamed.bin'";
    const report = try rebuild(true, "quick_tap", false);
    try t.assertText(report, warning);
    try expect(std.mem.count(u8, report, warning) == 1);
    bytes[bytes.len - 1] ^= 1;
    try fs.write(copy, bytes);
    try expect(!fs.has(try rebuild(true, "quick_tap", false), "renamed.bin"));
    try fs.remove(copy);
    t.log("PASS  Separate game detects renamed base copy and clears warning after same-size edit\n", .{});
    try expect(eq(try fs.read(model), "unpublished model") and !fs.exists(tool));
    try t.probe("--catalog", .{}, "Catalog: 0 games");
    const package = join(t.out, "packages/quick_tap");
    _ = try t.play("--refresh", .{ .LC_TEST_PACKAGE = package, .LC_TEST_ID = "quick_tap" });
    const installed = join(t.installed, "quick_tap");
    try fs.move(package, installed);
    try expect(eq(try t.play("--test", .{}), baseline));
    try fs.move(installed, package);
    t.log("PASS  Live rebuild, Studio role and identical bundled/installed Quick Tap\n", .{});

    const walker = join(games, "walker");
    try fs.copy("tests/walker.c", join(walker, "game.c"));
    try fs.save(join(walker, "game.json"), try t.walker());
    _ = try rebuild(true, "", false);
    if (t.render) try t.probe("--smoke", .{ .LC_SKIN_TEST = "walker" }, "Practice skin hit passed");
    const before = try t.play("--test", .{ .LC_ONLY = "walker" });
    _ = try rebuild(true, "walker", false);
    const target = join(t.installed, "walker");
    try fs.move(join(t.out, "packages/walker"), target);
    try expect(eq(before, try t.play("--test", .{ .LC_ONLY = "walker" })));
    if (t.render) try t.probe("--smoke", .{ .LC_SKIN_TEST = "walker" }, "Practice skin hit passed");
    try fs.removeTree(walker);
    try fs.removeTree(target);

    for ([_]Str{ "logos.png", "decals.cfg" }) |name| {
        const path = join(join(t.root, "assets/characters"), name);
        const data = try fs.read(path);
        try fs.write(path, "invalid");
        try strictAndDev(name);
        try fs.write(path, data);
    }
    const spec = join(tap, "game.json");
    const spec_bytes = try fs.read(spec);
    var bad = try fs.parse(spec_bytes);
    try t.append(field(field(&bad, "requires"), "parts"), "missing_cap");
    try fs.save(spec, bad);
    try strictAndDev("missing required prop part missing_cap");
    try fs.write(spec, spec_bytes);
    const clip = join(tap, "assets/animations/button_press.clip");
    try fs.write(clip, try t.replace(try fs.read(clip), "RightIndexProximal RightHand", "RightIndexProximal LeftHand"));
    try strictAndDev("requires parent LeftHand");
    try expect(!fs.exists(join(try unpackAssets(), "bundled/quick_tap/assets/animations/button_press.clip")));
    try fs.remove(clip);
    try t.assertText(try rebuild(true, "", true), "missing or incompatible");
    try fs.removeTree(tap);
    const dawn = join(games, "dawnstone_keep");
    try fs.tree("games/dawnstone_keep", dawn, &.{});
    _ = try rebuild(true, "", false);
    try expect(!fs.has(try t.play("--catalog", .{}), "quick_tap") and !fs.exists(join(t.app, "bundled/quick_tap")));
    _ = try t.play("--profile", .{});
    try t.probe("--test", .{}, "Finished dawnstone_keep");
    t.log("PASS  Strict release and tolerant development, removal, profile persistence\n", .{});
    const other = join(games, "sample_game");
    try fs.tree(dawn, other, &.{});
    const path = join(other, "game.json");
    var data = try fs.json(path);
    try t.put(&data, "id", "sample_game");
    try t.put(&data, "title", "Example");
    try fs.save(path, data);
    const entry = join(other, "game.c");
    try fs.write(entry, try t.replace(try fs.read(entry), "dawnstone_keep", "sample_game"));
    _ = try rebuild(true, "", false);
    try t.probe("--catalog", .{}, "sample_game available");
    _ = try t.run(&.{ pack, other, "--zig", t.zig, "--out", standalone });
    try fs.removeTree(other);
    _ = try t.command(&.{ t.zig, "build", "package", "-j4", fmt("-Dsdk={s}", .{t.sdk}), "-Dout=product" }, .{}, false, t.root);
    try expect(!fs.has(try t.play("--catalog", .{}), "sample_game"));
    try fs.move(join(standalone, "sample_game"), join(t.installed, "sample_game"));
    try t.probe("--test", .{ .LC_ONLY = "sample_game" }, "Finished sample_game");
    try expect(eq(try fs.read(model), "unpublished model"));
    _ = try t.command(&.{ t.zig, "build", "package", "-j4", fmt("-Dsdk={s}", .{t.sdk}), "-Dout=product" }, .{}, false, t.root);
    try t.probe("--test", .{ .LC_ONLY = "sample_game" }, "Finished sample_game");
    const unpack = join(t.root, "unpack");
    try fs.mkdir(unpack);
    try @import("archives.zig").extract(join(t.out, fmt("archives/licornus-{s}.zip", .{t.platform})), unpack);
    try expect(fs.exists(join(unpack, "app/" ++ t.exe_name)));
    t.log("PASS  Folder add, removal, SDK install, export and installation isolation\n", .{});
}
