//! Publish only complete, validated builds. Keep the live app directory open
//! for Model Studio, replacing its files atomically on the same filesystem.
const std = @import("std");
const fs = @import("common.zig");
const Validator = @import("package.zig").Validator;
const Str = fs.Str;
const join = fs.join;
const eq = fs.eq;

fn shared(v: Validator, app: Str, tmp: Str) !void {
    try fs.tree("assets", join(app, "assets"), &.{});
    for ([_]Str{ "body0_0.part", "body0_1.part", "head0.part", "head1.part", "humanoid.glb", "logos.png", "decals.cfg" }) |name|
        _ = try v.validate("licornus", join("assets/characters", name), true);
    const faces = "assets/characters/faces";
    const found = if (fs.exists(faces)) try fs.list(faces, ".png") else &[_]Str{};
    for ([_]Str{ "normal.png", "_stubble.png" }) |name| {
        if (!fs.contains(found, name)) _ = try v.validate("licornus", join(faces, name), true);
    }
    for (found) |name| {
        const file = join(faces, name);
        if (try v.validate("licornus", file, true) == null) try fs.remove(join(app, file));
    }
    const clips = "assets/animations";
    const names = if (fs.exists(clips)) try fs.list(clips, ".clip") else &[_]Str{};
    if (!fs.contains(names, "idle.clip")) _ = try v.validate("licornus", clips ++ "/idle.clip", true);
    const bake = join(tmp, "bake");
    try fs.mkdir(bake);
    var argv: fs.List = .empty;
    try argv.appendSlice(fs.arena, &.{ v.check, v.rig(), "--bake", bake });
    for (names) |name| {
        const file = join(clips, name);
        const valid = try v.validate("licornus", file, eq(name, "idle.clip")) != null;
        if (valid) try argv.append(fs.arena, file);
        if (!valid or v.strict) try fs.remove(join(app, file));
    }
    if (argv.items.len > 4) {
        _ = try fs.run(argv.items);
        try fs.move(join(bake, "humanoid.glb"), join(app, v.rig()));
    }
}

// Preserve the installed ZIP on an unchanged build. updateFile copies the
// cached artifact's timestamp, so future builds need only two stat calls.
fn stagePack(source: Str, live: Str, staged: Str) !bool {
    const src = try fs.cwd.statFile(fs.io, source, .{});
    if (try fs.kind(live) == .directory) {
        const path = join(live, "assets.zip");
        if (try fs.kind(path) == .file) {
            const dest = try fs.cwd.statFile(fs.io, path, .{});
            if (src.size == dest.size and src.mtime.nanoseconds == dest.mtime.nanoseconds) return true;
        }
    }
    _ = try fs.cwd.updateFile(fs.io, source, fs.cwd, join(staged, "assets.zip"), .{});
    return false;
}

fn publish(staged: Str, dest: Str, root: bool, keep_zip: bool) !void {
    const kind = try fs.kind(dest);
    if (kind == null) return fs.move(staged, dest);
    if (kind != .directory) return error.UnsafeProductDirectory;
    const keep: []const Str = if (root) &.{ "installed", "exports" } else &.{};
    for (try fs.list(dest, "")) |name| {
        if (fs.contains(keep, name) or (keep_zip and eq(name, "assets.zip"))) continue;
        const old = join(dest, name);
        const old_kind = try fs.kind(old);
        if (old_kind == .sym_link or old_kind != try fs.kind(join(staged, name))) {
            if (old_kind == .directory) try fs.removeTree(old) else try fs.remove(old);
        }
    }
    for (try fs.list(staged, "")) |name| {
        const file = join(staged, name);
        const target = join(dest, name);
        if (fs.contains(keep, name) and try fs.kind(target) != null) continue;
        if (try fs.kind(file) == .directory) try publish(file, target, false, false) else try fs.move(file, target);
    }
}

fn prepare(out: Str, platform: Str) !void {
    try fs.mkdir(out);
    const marker = join(out, ".licornus-build");
    if (try fs.kind(marker) == null) {
        for ([_]Str{ "app", "sdk", "packages", "check", "check.exe" }) |name| {
            if (try fs.kind(join(out, name)) != null) {
                std.log.err("{s} is not a Licornus output. Choose an empty -Dout folder.", .{out});
                return error.UnmarkedDirectory;
            }
        }
        try fs.write(marker, platform);
    } else if (!eq(try fs.read(marker), platform)) {
        std.log.err("Choose a different output directory for each platform", .{});
        return error.WrongPlatform;
    }
}

pub fn main(process: std.process.Init) !void {
    const args = try fs.init(process);
    if (eq(args[1], "prepare-assets")) {
        const dest = args[4];
        const scratch = try fs.temp(dest);
        defer fs.removeTree(scratch) catch {};
        const v: Validator = .{ .check = args[3], .shared = "assets", .strict = eq(args[2], "release") };
        try shared(v, dest, scratch);
        const cook = !eq(args[5], "off");
        for (args[if (cook) @as(usize, 10) else 6..]) |id| {
            const folder = join(join(dest, "bundled"), id);
            try v.game(join("games", id), folder, null);
            try fs.mkdir(join(folder, "assets"));
        }
        if (cook) {
            const sdk_tools = std.fs.path.dirname(args[8]) orelse return error.MissingTextureTools;
            _ = try fs.run(&.{ args[6], "-B", args[7], args[5], sdk_tools, dest, args[9] });
        }
        return;
    }
    const out = args[2];
    const platform = args[3];
    if (eq(args[1], "archive")) return @import("archives.zig").package(out, platform);
    const target = std.meta.stringToEnum(fs.Platform, platform) orelse return error.UnsupportedPlatform;
    const win = target == .@"windows-x64";
    const sdk = args[5];
    const native = args[6];
    try prepare(out, platform);
    const tmp = try fs.temp(out);
    defer fs.removeTree(tmp) catch {};
    const app = join(tmp, "app");
    const kit = join(tmp, "sdk");
    const packages = join(tmp, "packages");
    try fs.mkdir(packages);
    try fs.tree(join(sdk, "bin"), app, &.{});
    const validate: Validator = .{ .check = args[7], .shared = "assets", .strict = eq(args[4], "release") };
    const use_pack = !eq(args[12], "-");
    const prepared = args[13];
    const keep_zip = use_pack and try stagePack(args[12], join(out, "app"), app);
    if (!use_pack) {
        try fs.tree(join(prepared, "assets"), join(app, "assets"), &.{});
    }
    const shader = args[11];
    if (!fs.exists(shader)) {
        std.log.err("Missing {s}. Supply -Dshader-compiler with the host tool for {s} (see README).", .{ shader, platform });
        return error.MissingShaderCompiler;
    }
    for ([_]Str{ "shaders/practice.frag", "shaders/halo.frag" }) |source| {
        const output = join(app, fs.fmt("{s}{s}", .{ source, target.shaderExt() }));
        _ = try fs.run(&.{ shader, source, output, join(sdk, "include") });
        if (!target.validShader(try fs.read(output))) {
            std.log.err("{s} did not produce a {s} shader for {s}. Check -Dshader-compiler.", .{ shader, target.shaderExt(), platform });
            return error.WrongShaderFormat;
        }
    }
    if (fs.exists(join(sdk, "licenses"))) try fs.tree(join(sdk, "licenses"), join(app, "licenses"), &.{});
    try fs.mkdir(join(app, "installed"));
    try fs.tree("include", join(kit, "include"), &.{});
    for ([_]Str{ "reflect_common.zig", "world_generate.zig" }) |name|
        try fs.copy(join(join(native, "tools/zig"), name), join(join(kit, "snapshot_tools"), name));
    try fs.copy(args[8], join(kit, if (win) "check.exe" else "check"));
    try fs.copy(args[9], join(kit, if (win) "package.exe" else "package"));
    const exe = if (win) @as(Str, "licornus.exe") else "licornus";
    try fs.copy(args[10], join(app, exe));
    if (fs.exists("docs/authoring.md")) try fs.copy("docs/authoring.md", join(kit, "authoring.md"));
    if (fs.exists("docs/assets.md")) try fs.copy("docs/assets.md", join(app, "ASSETS.md"));
    var assets = try @import("package.zig").AssetCheck.init(validate.shared, .warn);
    var i: usize = 14;
    while (i < args.len) : (i += 2) {
        const id = args[i];
        const module = args[i + 1];
        const dynamic = !eq(module, "-");
        const dest = join(if (dynamic) packages else join(app, "bundled"), id);
        const folder = join("games", id);
        try assets.game(folder, .warn);
        if (dynamic) {
            try validate.game(folder, dest, platform);
            try fs.copy(module, join(dest, target.library()));
        } else {
            // Check source includes even when the data preparation is cached.
            try @import("package.zig").checkIncludes(folder);
            const ready = join(join(prepared, "bundled"), id);
            try fs.copy(join(ready, "game.json"), join(dest, "game.json"));
            const data = join(ready, "assets");
            if (!use_pack and (try fs.list(data, "")).len != 0) try fs.tree(data, join(dest, "assets"), &.{});
        }
    }
    try fs.copy(validate.check, join(out, "check" ++ fs.ext));
    try publish(app, join(out, "app"), true, keep_zip);
    try publish(kit, join(out, "sdk"), false, false);
    try publish(packages, join(out, "packages"), false, false);
    std.debug.print("{s}/app/{s}\n", .{ out, exe });
}
