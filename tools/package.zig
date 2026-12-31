//! One asset resolver for the build graph and the exported standalone packager.
const std = @import("std");
const fs = @import("common.zig");
const Str = fs.Str;
const eq = fs.eq;
const join = fs.join;
const fmt = fs.fmt;
const path = std.fs.path;

fn checkIncludes(folder: Str) !void {
    for (try fs.list(folder, "")) |name| {
        const file = join(folder, name);
        if (try fs.kind(file) == .directory) {
            try checkIncludes(file);
            continue;
        }
        if (!fs.ends(name, ".c") and !fs.ends(name, ".h") and !fs.ends(name, ".inc")) continue;
        var lines = std.mem.tokenizeScalar(u8, try fs.read(file), '\n');
        while (lines.next()) |line| {
            const trimmed = std.mem.trimStart(u8, line, " \t");
            if (!fs.starts(trimmed, "#")) continue;
            const directive = std.mem.trimStart(u8, trimmed[1..], " \t");
            if (!fs.starts(directive, "include")) continue;
            const source = std.mem.trimStart(u8, directive[7..], " \t");
            if (source.len < 2 or (source[0] != '<' and source[0] != '"')) continue;
            const ref = source[1 .. std.mem.findAnyPos(u8, source, 1, "\">") orelse source.len];
            for ([_]Str{ "/", "fieldwork/", "SDL3/", "games/", "src/" }) |prefix| {
                if (fs.has(ref, "..") or fs.has(ref, "\\") or fs.starts(ref, prefix)) {
                    std.log.err("{s}: forbidden include {s}", .{ file, ref });
                    return error.ForbiddenInclude;
                }
            }
        }
    }
}

pub const Validator = struct {
    check: Str,
    shared: Str,
    strict: bool,
    baked: bool = false,

    pub fn rig(v: Validator) Str {
        return join(v.shared, "characters/humanoid.glb");
    }

    fn inspect(v: Validator, owner: Str, file: Str) !?Str {
        if (try fs.kind(file) != .file or try fs.size(file) == 0) return null;
        const ext = path.extension(file);
        const parent = path.basename(path.dirname(file) orelse "");
        const name = path.basename(file);
        if (eq(ext, ".clip")) return fs.invoke(&.{ v.check, v.rig(), owner, file });
        const option: Str = opt: {
            if (eq(ext, ".part")) break :opt "--garment";
            if (eq(ext, ".wav")) break :opt "--audio";
            if (eq(name, "decals.cfg")) break :opt "--decals";
            if (eq(ext, ".glb") and !eq(file, v.rig())) break :opt "--parts";
            if (!eq(ext, ".png")) return "";
            if (eq(parent, "characters") and eq(name, "logos.png")) break :opt "--logos";
            if (eq(parent, "images")) break :opt "--image";
            if (eq(parent, "effects") and fs.contains(&.{ "blood", "warning", "impacts" }, path.stem(file))) break :opt fmt("--{s}", .{path.stem(file)});
            break :opt "--face";
        };
        return fs.invoke(&.{ v.check, file, option, owner });
    }

    // A null result skips a tolerated failure. A non-empty result is a GLB part index.
    pub fn validate(v: Validator, owner: Str, file: Str, required: bool) !?Str {
        if (try v.inspect(owner, file)) |data| return data;
        const message = fmt("{s}: missing or incompatible asset {s}", .{ owner, file });
        if (required and v.strict) {
            std.log.err("{s}", .{message});
            return error.InvalidAsset;
        }
        std.log.warn("{s}", .{message});
        return null;
    }

    pub fn game(v: Validator, folder: Str, dest: Str, platform: ?Str) !void {
        const id = path.basename(folder);
        const source = join(folder, "game.json");
        try checkIncludes(folder);
        const resolved = try fs.run(&.{ v.check, source, "--files", id, folder });
        var meta = try fs.json(source);
        const requires = meta.object.getPtr("requires") orelse return error.InvalidManifest;
        const contract = try fs.parse(try fs.run(&.{ v.check, "--contract" }));
        var fields = contract.object.iterator();
        while (fields.next()) |field| try requires.object.put(fs.arena, field.key_ptr.*, field.value_ptr.*);
        if (eq(meta.object.get("distribution").?.string, "studio")) {
            try meta.object.put(fs.arena, "role", .{ .string = "studio" });
            try meta.object.put(fs.arena, "distribution", .{ .string = "bundled" });
        }
        try fs.mkdir(dest);
        try v.assets(id, folder, dest, resolved, meta.object.get("requires").?);
        if (platform) |p| {
            try meta.object.put(fs.arena, "platform", .{ .string = p });
            try meta.object.put(fs.arena, "distribution", .{ .string = "package" });
        }
        try fs.save(join(dest, "game.json"), meta);
    }

    fn assets(v: Validator, id: Str, folder: Str, dest: Str, resolved: Str, requires: fs.Json) !void {
        const local = join(folder, "assets");
        const target = join(dest, "assets");
        var images: fs.List = .empty;
        var parts: std.StringHashMapUnmanaged(void) = .empty;
        var baked_names: ?Str = null;
        var lines = std.mem.tokenizeAny(u8, resolved, "\r\n");
        while (lines.next()) |line| {
            var row = std.mem.splitScalar(u8, line, '\t');
            const request = row.next() orelse return error.BadResolution;
            const own = eq(row.next() orelse return error.BadResolution, "L");
            const name = row.next() orelse return error.BadResolution;
            const file = join(if (own) local else v.shared, name);
            const required = request[0] == '+';
            if (v.baked and !own and fs.ends(name, ".clip")) {
                if (baked_names == null) baked_names = try fs.run(&.{ v.check, v.rig(), "--animations" });
                var clips = std.mem.tokenizeAny(u8, baked_names.?, "\r\n");
                while (clips.next()) |clip| {
                    if (eq(clip, path.stem(name))) break;
                } else {
                    if (required) {
                        std.log.err("{s}: missing required animation {s} in humanoid.glb", .{ id, path.stem(name) });
                        return error.MissingAnimation;
                    }
                    std.log.warn("{s}: missing optional animation {s}", .{ id, path.stem(name) });
                }
                continue;
            }
            const data = try v.validate(fmt("{s} / {s}", .{ id, request[1..] }), file, required);
            if (fs.starts(request[1..], "images.") or fs.starts(request[1..], "bankImage.")) {
                // Preserve atlas slots even when optional artwork is missing.
                try images.append(fs.arena, if (data != null) file else "-");
            }
            const index = data orelse continue;
            const output = join(target, name);
            if (own) try fs.copy(file, output);
            if (!fs.ends(name, ".glb") or index.len == 0) continue;
            var records = std.mem.tokenizeAny(u8, index, "\r\n");
            var count: usize = 0;
            while (records.next()) |part| {
                try parts.put(fs.arena, part[0 .. std.mem.findScalar(u8, part, '\t') orelse part.len], {});
                count += 1;
            }
            if (own) {
                const text = try std.mem.replaceOwned(u8, fs.arena, index, "\r\n", "\n");
                try fs.write(fmt("{s}.parts", .{output}), fmt("lc-parts-1 {d} {d}\n{s}", .{ try fs.size(file), count, text }));
            }
        }
        if (requires.object.get("parts")) |needed| for (needed.array.items) |part| {
            if (!parts.contains(part.string)) {
                const msg = fmt("{s}: missing required prop part {s}", .{ id, part.string });
                if (v.strict) {
                    std.log.err("{s}", .{msg});
                    return error.MissingPart;
                }
                std.log.warn("{s}", .{msg});
            }
        };
        for ([_]Str{ "cover.r8", "audio/music.ogg", "audio/action.wav", "audio/CREDITS.md" }) |name|
            if (fs.exists(join(local, name))) try fs.copy(join(local, name), join(target, name));
        for (1..9) |slot| {
            const name = fmt("audio/music{d}.ogg", .{slot});
            if (fs.exists(join(local, name))) try fs.copy(join(local, name), join(target, name));
        }
        if (images.items.len > 0) {
            try fs.mkdir(target);
            try images.insertSlice(fs.arena, 0, &.{ v.check, join(target, "tutorial.png"), "--images" });
            _ = try fs.run(images.items);
        }
    }
};

pub fn main(process: std.process.Init) !void {
    const args = try fs.init(process);
    if (args.len < 2 or eq(args[1], "--help")) {
        std.debug.print("Usage: sdk/package GAME_FOLDER [--out packages] [--app app] [--windows]\n", .{});
        return;
    }
    const sdk = try std.process.executableDirPathAlloc(fs.io, fs.arena);
    const folder = try fs.absolute(args[1]);
    const id = path.basename(folder);
    var check = join(sdk, "check" ++ fs.ext);
    var app = join(path.dirname(sdk) orelse ".", "app");
    var out: Str = "packages";
    var zig: Str = "zig";
    var windows = fs.win;
    var source = false;
    var scanner = join(sdk, "snapshot_tools");
    var i: usize = 2;
    while (i < args.len) : (i += 1) {
        const flag = args[i];
        if (eq(flag, "--windows")) {
            windows = true;
            continue;
        }
        if (eq(flag, "--source")) {
            source = true;
            continue;
        }
        i += 1;
        if (i == args.len) return error.MissingArgument;
        if (eq(flag, "--out")) {
            out = args[i];
        } else if (eq(flag, "--app")) {
            app = args[i];
        } else if (eq(flag, "--check")) {
            check = args[i];
        } else if (eq(flag, "--scanner")) {
            scanner = args[i];
        } else if (eq(flag, "--zig")) {
            zig = args[i];
        } else return error.UnknownArgument;
    }
    const dest = join(out, id);
    const marker = join(out, fmt(".licornus-{s}", .{id}));
    const platform: Str = if (windows) "windows-x64" else "linux-x64";
    const replace = try fs.kind(dest) != null;
    if (replace and (!source or try fs.kind(dest) != .directory or try fs.kind(marker) != .file or !eq(try fs.read(marker), platform))) {
        std.log.err("{s} already exists. Choose a fresh --out directory.", .{dest});
        return error.PathAlreadyExists;
    }
    const v: Validator = .{ .check = check, .strict = true, .shared = if (source) "assets" else join(app, "assets"), .baked = !source };
    if (!fs.exists(check) or !fs.exists(v.rig())) {
        std.log.err("Use the matching SDK and app or supply --app.", .{});
        return error.MissingApp;
    }
    const tmp = try fs.temp(out);
    defer fs.removeTree(tmp) catch {};
    const stage = join(tmp, id);
    try v.game(folder, stage, platform);
    const includes = if (source) "include" else join(sdk, "include");
    const unit = join(folder, "game.c");
    var translate: fs.List = .empty;
    try translate.appendSlice(fs.arena, &.{ zig, "translate-c", "-lc", "-I", includes, "-DLC_PACKAGE=1" });
    if (windows) try translate.appendSlice(fs.arena, &.{ "-target", "x86_64-windows-gnu" });
    try translate.appendSlice(fs.arena, &.{ "-cflags", "-std=c11", "--", unit });
    const translated = try fs.run(translate.items);
    try @import("snapshots.zig").generate(zig, scanner, unit, translated, "licornus_network_snapshot", tmp);
    var cmd: fs.List = .empty;
    try cmd.appendSlice(fs.arena, &.{ zig, "cc", "-std=c11", "-O2", "-DLC_PACKAGE", "-shared", "-I", includes, join(tmp, "game_snapshot.c") });
    if (windows) {
        try cmd.appendSlice(fs.arena, &.{ "-target", "x86_64-windows-gnu" });
    } else try cmd.appendSlice(fs.arena, &.{ "-fPIC", "-Wl,--no-undefined", "-lm" });
    try cmd.appendSlice(fs.arena, &.{ "-o", join(stage, if (windows) "game.dll" else "game.so") });
    _ = try fs.run(cmd.items);
    for ([_]Str{ "game.pdb", "game.lib" }) |name| try fs.remove(join(stage, name));
    if (source and !replace) {
        if (try fs.kind(marker) == .sym_link) return error.UnsafeProductDirectory;
        try fs.write(marker, platform);
    }
    if (replace) {
        const previous = join(tmp, ".previous");
        try fs.move(dest, previous);
        fs.move(stage, dest) catch |err| {
            try fs.move(previous, dest);
            return err;
        };
    } else try fs.move(stage, dest);
    std.debug.print("{s}\n", .{dest});
}
