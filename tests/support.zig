//! Disposable test roots and a sanitized environment for every child process.
const std = @import("std");
pub const fs = @import("common");
pub const Str = fs.Str;
pub const join = fs.join;
pub const fmt = fs.fmt;
pub const expect = std.testing.expect;
pub const log = std.debug.print;
pub const exe_name = "licornus" ++ fs.ext;
pub const check_name = "check" ++ fs.ext;
pub const package_name = "package" ++ fs.ext;

pub var root: Str = undefined;
pub var app: Str = undefined;
pub var installed: Str = undefined;
pub var exe: Str = undefined;
pub var kit: Str = undefined;
pub var check: Str = undefined;
pub var out: Str = undefined;
pub var sdk: Str = undefined;
pub var zig: Str = undefined;
pub var render: bool = undefined;
pub var dev: bool = undefined;
pub var platform: Str = undefined;
pub var env: std.process.Environ.Map = undefined;

pub fn initialize(process: std.process.Init, args: []const Str) !void {
    out = if (fs.exists(args[2])) try fs.absolute(args[2]) else args[2];
    sdk = if (fs.exists(args[3])) try fs.absolute(args[3]) else args[3];
    zig = args[4];
    render = fs.eq(args[5], "render");
    dev = fs.eq(args[6], "dev");
    platform = args[7];
    root = try fs.absolute(try fs.temp("build/tests"));
    app = join(root, "app");
    installed = join(app, "installed");
    kit = join(out, "sdk");
    exe = join(app, exe_name);
    check = join(out, check_name);
    env = try process.environ_map.clone(fs.arena);
    var n = env.keys().len;
    while (n > 0) {
        n -= 1;
        const key = env.keys()[n];
        if (fs.starts(key, "LC_") or fs.starts(key, "LICORNUS_")) _ = env.swapRemove(key);
    }
    try env.put("FW_TEST_OFFSCREEN", "1");
    try env.put("FW_ASSET_CACHE", join(root, "asset-cache"));
    try env.put("SDL_AUDIO_DRIVER", "dummy");
    try env.put("LICORNUS_PROFILE", join(root, "profile.sav"));
    try env.put("LICORNUS_EXPORT_DIR", join(root, "export"));
    try env.put("LICORNUS_DECALS", join(app, "assets/characters/decals.cfg"));
}

pub fn disposable() !void {
    try fs.tree(join(out, "app"), app, &.{ "installed", "exports" });
    // These fixtures deliberately edit and remove files in their private copy.
    // Archive and discovery tests exercise the actual immutable runtime.
    const zip = join(app, "assets.zip");
    if (fs.exists(zip)) {
        try @import("archives.zig").extract(zip, app);
        try fs.remove(zip);
    }
    try fs.mkdir(installed);
}

pub fn command(args: []const Str, vars: anytype, reject: bool, dir: ?Str) !Str {
    var e = try env.clone(fs.arena);
    defer e.deinit();
    inline for (std.meta.fields(@TypeOf(vars))) |f| try e.put(f.name, @field(vars, f.name));
    const result = try std.process.run(fs.arena, fs.io, .{
        .argv = args,
        .cwd = if (dir) |p| .{ .path = p } else .inherit,
        .environ_map = &e,
        .timeout = .{ .duration = .{ .raw = .fromSeconds(240), .clock = .awake } },
    });
    const output = try std.mem.concat(fs.arena, u8, &.{ result.stdout, result.stderr });
    if (result.term != .exited or result.term.exited != @as(u8, @intFromBool(reject))) {
        log("Command {s} returned {any}\n{s}\n", .{ try std.mem.join(fs.arena, " ", args), result.term, output });
        return error.UnexpectedExit;
    }
    return output;
}
pub fn run(args: []const Str) !Str {
    return command(args, .{}, false, null);
}
pub fn play(mode: Str, vars: anytype) !Str {
    return command(&.{ exe, mode }, vars, false, null);
}
pub fn assertText(output: Str, needle: Str) !void {
    if (!fs.has(output, needle)) {
        log("Missing '{s}' in\n{s}\n", .{ needle, output });
        return error.MissingOutput;
    }
}
pub fn probe(mode: Str, vars: anytype, needle: Str) !void {
    try assertText(try play(mode, vars), needle);
}
pub fn pack(folder: Str) !void {
    _ = try run(&.{ join(kit, package_name), folder, "--zig", zig, "--app", app, "--out", installed });
}
pub fn count(text: Str, needle: Str) usize {
    return std.mem.count(u8, text, needle);
}
pub fn replace(text: Str, find: Str, repl: Str) !Str {
    try assertText(text, find);
    return std.mem.replaceOwned(u8, fs.arena, text, find, repl);
}
pub fn put(obj: *fs.Json, key: Str, val: anytype) !void {
    try obj.object.put(fs.arena, key, try fs.parse(try fs.encode(val)));
}
pub fn append(list: *fs.Json, val: anytype) !void {
    try list.array.append(try fs.parse(try fs.encode(val)));
}
pub fn get(obj: fs.Json, key: Str) fs.Json {
    return obj.object.get(key).?;
}
pub fn field(obj: *fs.Json, key: Str) *fs.Json {
    return obj.object.getPtr(key).?;
}
pub fn index(obj: fs.Json, key: Str) usize {
    return @intCast(get(obj, key).integer);
}
pub fn number(v: fs.Json) f64 {
    return if (v == .integer) @floatFromInt(v.integer) else v.float;
}
pub fn u32le(bytes: Str, at: usize) u32 {
    return std.mem.readInt(u32, bytes[at..][0..4], .little);
}
pub fn float(bytes: Str, at: usize) f32 {
    return @bitCast(u32le(bytes, at));
}
pub fn glb(bytes: Str) !fs.Json {
    return fs.parse(bytes[20 .. 20 + u32le(bytes, 12)]);
}
pub fn walker() !fs.Json {
    return fs.parse(
        \\{"id":"walker","title":"Walker","instructions":"Pick a player","controls":"{primary} pick",
        \\"version":"1.0","manifestVersion":1,"distribution":"bundled","min":2,"max":2,
        \\"input":{"look":"off","primary":"none"},
        \\"requires":{"licornusApi":6,"features":["character.controller","skin.hits"],"assets":[]}}
    );
}
pub fn compile(name: Str, flags: []const Str) !Str {
    const bin = join(root, fmt("{s}" ++ fs.ext, .{name}));
    var cmd: fs.List = .empty;
    try cmd.appendSlice(fs.arena, &.{ zig, "cc", "-std=c11", "-I", join(kit, "include") });
    try cmd.appendSlice(fs.arena, flags);
    try cmd.appendSlice(fs.arena, &.{ "-lm", "-o", bin });
    _ = try run(cmd.items);
    return bin;
}
