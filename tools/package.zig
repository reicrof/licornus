//! One asset resolver for the build graph and the exported standalone packager.
const std = @import("std");
const fs = @import("common.zig");
const Str = fs.Str;
const eq = fs.eq;
const join = fs.join;
const fmt = fs.fmt;
const path = std.fs.path;

pub fn checkIncludes(folder: Str) !void {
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

// Index the base first, then game folders. Keep the first path for each
// distinct file so each additional copy produces just one warning.
pub const AssetCheck = struct {
    const Asset = struct {
        file: Str,
        game: Str,
        sample: ?u64 = null,

        // Many game covers and character parts share a size. Read their first
        // 4 KiB once to reject mismatches before comparing the complete files.
        fn prefix(asset: *Asset) !u64 {
            if (asset.sample) |value| return value;
            var buf: [4096]u8 = undefined;
            const value = std.hash.Wyhash.hash(0, try fs.cwd.readFile(fs.io, asset.file, &buf));
            asset.sample = value;
            return value;
        }
    };
    const Mode = enum { index, warn };
    shared: Str,
    by_size: std.AutoHashMapUnmanaged(u64, std.ArrayList(Asset)) = .empty,

    pub fn init(shared: Str, mode: Mode) !AssetCheck {
        var check: AssetCheck = .{ .shared = shared };
        try check.scan(shared, "", mode);
        return check;
    }

    pub fn game(self: *AssetCheck, folder: Str, mode: Mode) !void {
        const local = join(folder, "assets");
        if (try fs.kind(local) == .directory) try self.scan(local, path.basename(folder), mode);
    }

    fn scan(self: *AssetCheck, dir: Str, owner: Str, mode: Mode) !void {
        files: for (try fs.list(dir, "")) |name| {
            if (name[0] == '.' or std.ascii.eqlIgnoreCase(name, "Thumbs.db")) continue;
            const file = join(dir, name);
            const info = try fs.cwd.statFile(fs.io, file, .{ .follow_symlinks = false });
            if (info.kind == .directory) try self.scan(file, owner, mode);
            if (info.kind != .file) continue;
            const entry = try self.by_size.getOrPut(fs.arena, info.size);
            if (!entry.found_existing) entry.value_ptr.* = .empty;
            var asset: Asset = .{ .file = file, .game = owner };
            if (mode == .warn) for (entry.value_ptr.items) |*first| {
                if (!try identical(first, &asset)) continue;
                const base = first.game.len == 0;
                const original = if (base) fmt("assets{s}", .{first.file[self.shared.len..]}) else first.file;
                const hint = if (!base and !eq(first.game, owner)) ". Consider moving it to the base assets/ folder." else "";
                std.log.warn("duplicate asset content ({d} bytes) in '{s}' and '{s}'{s}", .{ info.size, original, file, hint });
                continue :files;
            };
            try entry.value_ptr.append(fs.arena, asset);
        }
    }

    fn identical(a: *Asset, b: *Asset) !bool {
        if (try a.prefix() != try b.prefix()) return false;
        const left = try fs.cwd.openFile(fs.io, a.file, .{});
        defer left.close(fs.io);
        const right = try fs.cwd.openFile(fs.io, b.file, .{});
        defer right.close(fs.io);
        var x: [16384]u8 = undefined;
        var y: [16384]u8 = undefined;
        var offset: u64 = 0;
        while (true) : (offset += x.len) {
            const n = try left.readPositionalAll(fs.io, &x, offset);
            const m = try right.readPositionalAll(fs.io, &y, offset);
            if (!eq(x[0..n], y[0..m])) return false;
            if (n < x.len) return true;
        }
    }
};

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

// Zig 0.16 translate-c can spin when stdout is a pipe on macOS. Give it a
// regular file in the package's temporary directory and inherit diagnostics.
fn translateGame(argv: []const Str, dir: Str) !Str {
    const output = join(dir, "translated.zig");
    {
        const file = try fs.cwd.createFile(fs.io, output, .{});
        defer file.close(fs.io);
        var child = try std.process.spawn(fs.io, .{ .argv = argv, .stdout = .{ .file = file } });
        defer child.kill(fs.io);
        const term = try child.wait(fs.io);
        if (term != .exited or term.exited != 0) {
            std.log.err("translate-c failed for {s} ({any})", .{ argv[argv.len - 1], term });
            return error.CommandFailed;
        }
    }
    return fs.read(output);
}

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
    var target = fs.native;
    var source = false;
    var scanner = join(sdk, "snapshot_tools");
    var i: usize = 2;
    while (i < args.len) : (i += 1) {
        const flag = args[i];
        if (eq(flag, "--windows")) {
            target = .@"windows-x64";
            continue;
        }
        if (eq(flag, "--source")) {
            source = true;
            continue;
        }
        i += 1;
        if (i == args.len) return error.MissingArgument;
        if (eq(flag, "--target")) {
            target = std.meta.stringToEnum(fs.Platform, args[i]) orelse return error.UnsupportedPlatform;
        } else if (eq(flag, "--out")) {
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
    const platform = @tagName(target);
    const replace = try fs.kind(dest) != null;
    if (replace and (!source or try fs.kind(dest) != .directory or try fs.kind(marker) != .file or !eq(try fs.read(marker), platform))) {
        std.log.err("{s} already exists. Choose a fresh --out directory.", .{dest});
        return error.PathAlreadyExists;
    }
    // Packaging a plugin must work even before the app's first launch.
    const tmp = try fs.temp(out);
    defer fs.removeTree(tmp) catch {};
    const zip = join(app, "assets.zip");
    const shared = if (source) "assets" else if (fs.exists(zip))
        join((try @import("asset_pack").prepare(fs.io, fs.arena, zip, join(tmp, "cache"))).root, "assets")
    else
        join(app, "assets");
    const v: Validator = .{ .check = check, .strict = true, .shared = shared, .baked = !source };
    if (!fs.exists(check) or !fs.exists(v.rig())) {
        std.log.err("Use the matching SDK and app or supply --app.", .{});
        return error.MissingApp;
    }
    const stage = join(tmp, id);
    var assets = try AssetCheck.init(shared, .index);
    // A single source build reports only matches involving the requested game.
    // Standalone SDK packaging has no source catalog.
    if (source) for (try fs.list("games", "")) |other| {
        const peer = join("games", other);
        if (eq(other, id) or try fs.kind(peer) != .directory or !fs.exists(join(peer, "game.json"))) continue;
        try assets.game(peer, .index);
    };
    try assets.game(if (source) args[1] else folder, .warn);
    try v.game(folder, stage, platform);
    const includes = if (source) "include" else join(sdk, "include");
    const unit = join(folder, "game.c");
    const triple: []const Str = if (target == fs.native and target != .@"windows-x64") &.{} else &.{ "-target", switch (target) {
        .@"windows-x64" => "x86_64-windows-gnu",
        .@"linux-x64" => "x86_64-linux-gnu",
        .@"macos-arm64" => "aarch64-macos",
        .@"macos-x64" => "x86_64-macos",
    } };
    var translate: fs.List = .empty;
    try translate.appendSlice(fs.arena, &.{ zig, "translate-c", "-lc", "-I", includes, "-DLC_PACKAGE=1" });
    try translate.appendSlice(fs.arena, triple);
    try translate.appendSlice(fs.arena, &.{ "-cflags", "-std=c11", "--", unit });
    const translated = try translateGame(translate.items, tmp);
    try @import("snapshots.zig").generate(zig, scanner, unit, translated, "licornus_network_snapshot", tmp);
    var cmd: fs.List = .empty;
    try cmd.appendSlice(fs.arena, &.{ zig, "cc", "-std=c11", "-O2", "-DLC_PACKAGE", "-shared", "-I", includes, join(tmp, "game_snapshot.c") });
    try cmd.appendSlice(fs.arena, triple);
    if (target != .@"windows-x64") try cmd.appendSlice(fs.arena, &.{ "-fPIC", "-lm" });
    if (target == .@"linux-x64") try cmd.append(fs.arena, "-Wl,--no-undefined");
    try cmd.appendSlice(fs.arena, &.{ "-o", join(stage, target.library()) });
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
