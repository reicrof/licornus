//! Shared filesystem and process operations for the short-lived build tools.
//! Paths and parsed metadata live in the process arena. Bulk copies stream via Io.
const std = @import("std");
pub const Str = []const u8;
pub const List = std.ArrayList(Str);
pub const Json = std.json.Value;
pub const win = @import("builtin").os.tag == .windows;
pub const ext = if (win) ".exe" else "";
pub const Platform = enum {
    @"linux-x64",
    @"windows-x64",
    @"macos-arm64",
    @"macos-x64",

    pub fn fromTarget(target: std.Target) !Platform {
        return switch (target.os.tag) {
            .macos => switch (target.cpu.arch) {
                .aarch64 => .@"macos-arm64",
                .x86_64 => .@"macos-x64",
                else => error.UnsupportedPlatform,
            },
            .linux => if (target.cpu.arch == .x86_64) .@"linux-x64" else error.UnsupportedPlatform,
            .windows => if (target.cpu.arch == .x86_64) .@"windows-x64" else error.UnsupportedPlatform,
            else => error.UnsupportedPlatform,
        };
    }

    pub fn library(platform: Platform) Str {
        return switch (platform) {
            .@"windows-x64" => "game.dll",
            .@"linux-x64" => "game.so",
            .@"macos-arm64", .@"macos-x64" => "game.dylib",
        };
    }

    pub fn validShader(platform: Platform, data: Str) bool {
        return switch (platform) {
            .@"macos-arm64", .@"macos-x64" => has(data, "#include <metal_stdlib>"),
            else => starts(data, "\x03\x02\x23\x07"), // SPIR-V magic, little endian
        };
    }

    pub fn shaderExt(platform: Platform) Str {
        return switch (platform) {
            .@"macos-arm64", .@"macos-x64" => ".msl",
            else => ".spv",
        };
    }
};
pub const native = Platform.fromTarget(@import("builtin").target) catch @compileError("Unsupported host");
pub const dll = native.library();
pub var cwd: std.Io.Dir = undefined;
pub var io: std.Io = undefined;
pub var arena: std.mem.Allocator = undefined;

pub fn init(process: std.process.Init) ![]const Str {
    io = process.io;
    cwd = std.Io.Dir.cwd();
    arena = process.arena.allocator();
    return process.minimal.args.toSlice(arena);
}
pub fn eq(a: Str, b: Str) bool {
    return std.mem.eql(u8, a, b);
}
pub fn has(a: Str, b: Str) bool {
    return std.mem.find(u8, a, b) != null;
}
pub fn starts(s: Str, p: Str) bool {
    return std.mem.startsWith(u8, s, p);
}
pub fn ends(s: Str, p: Str) bool {
    return std.mem.endsWith(u8, s, p);
}
pub fn contains(items: []const Str, key: Str) bool {
    for (items) |v| if (eq(v, key)) return true;
    return false;
}
pub fn fmt(comptime format: Str, args: anytype) Str {
    return std.fmt.allocPrint(arena, format, args) catch @panic("out of memory");
}
pub fn join(base: Str, rel: Str) Str {
    return fmt("{s}/{s}", .{ base, rel });
}
pub fn absolute(path: Str) !Str {
    return cwd.realPathFileAlloc(io, path, arena);
}
pub fn read(path: Str) ![]u8 {
    return cwd.readFileAlloc(io, path, arena, .unlimited) catch |err| {
        std.log.err("reading {s}: {t}", .{ path, err });
        return err;
    };
}
pub fn parse(data: Str) !Json {
    return std.json.parseFromSliceLeaky(Json, arena, data, .{});
}
pub fn json(path: Str) !Json {
    return parse(try read(path));
}
pub fn encode(value: anytype) !Str {
    return std.json.Stringify.valueAlloc(arena, value, .{ .whitespace = .indent_2 });
}
pub fn mkdir(path: Str) !void {
    try cwd.createDirPath(io, path);
}
pub fn write(path: Str, data: Str) !void {
    if (std.fs.path.dirname(path)) |parent| try mkdir(parent);
    try cwd.writeFile(io, .{ .sub_path = path, .data = data });
}
pub fn save(path: Str, value: anytype) !void {
    try write(path, try encode(value));
}
pub fn kind(path: Str) !?std.Io.File.Kind {
    const info = cwd.statFile(io, path, .{ .follow_symlinks = false }) catch |err| switch (err) {
        error.FileNotFound => return null,
        else => return err,
    };
    return info.kind;
}
pub fn exists(path: Str) bool {
    cwd.access(io, path, .{}) catch return false;
    return true;
}
pub fn size(path: Str) !u64 {
    return (try cwd.statFile(io, path, .{})).size;
}
pub fn remove(path: Str) !void {
    cwd.deleteFile(io, path) catch |err| if (err != error.FileNotFound) return err;
}
pub fn removeTree(path: Str) !void {
    try cwd.deleteTree(io, path);
}
pub fn move(from: Str, to: Str) !void {
    try cwd.rename(from, cwd, to, io);
}
pub fn temp(parent: Str) !Str {
    try mkdir(parent);
    var id: [12]u8 = undefined;
    io.random(&id);
    const path = join(parent, fmt(".lc-{s}", .{std.fmt.bytesToHex(id, .lower)}));
    try cwd.createDir(io, path, .default_dir);
    return path;
}
pub fn copy(from: Str, to: Str) !void {
    try cwd.copyFile(from, cwd, to, io, .{ .make_path = true });
}
pub fn list(path: Str, suffix: Str) ![]const Str {
    var dir = try cwd.openDir(io, path, .{ .iterate = true });
    defer dir.close(io);
    var names: List = .empty;
    var it = dir.iterate();
    while (try it.next(io)) |entry| {
        if (ends(entry.name, suffix)) try names.append(arena, try arena.dupe(u8, entry.name));
    }
    std.mem.sort(Str, names.items, {}, struct {
        fn lt(_: void, a: Str, b: Str) bool {
            return std.mem.lessThan(u8, a, b);
        }
    }.lt);
    return names.items;
}
pub fn tree(from: Str, to: Str, skip: []const Str) !void {
    try mkdir(to);
    for (try list(from, "")) |name| {
        if (contains(skip, name)) continue;
        const src = join(from, name);
        const dest = join(to, name);
        switch ((try kind(src)).?) {
            .directory => try tree(src, dest, &.{}),
            .file => try copy(src, dest),
            else => return error.UnexpectedFileType,
        }
    }
}
pub fn invoke(argv: []const Str) !?Str {
    const result = try std.process.run(arena, io, .{ .argv = argv });
    if (result.stderr.len > 0) std.debug.print("{s}", .{result.stderr});
    if (result.term == .exited) switch (result.term.exited) {
        0 => return result.stdout,
        1 => return null,
        else => {},
    };
    std.log.err("{s} terminated unexpectedly ({any})", .{ argv[0], result.term });
    return error.CommandFailed;
}
pub fn run(argv: []const Str) !Str {
    return try invoke(argv) orelse {
        std.log.err("failed: {s}", .{try std.mem.join(arena, " ", argv)});
        return error.CommandFailed;
    };
}
