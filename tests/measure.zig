const std = @import("std");
const t = @import("support.zig");
const fs = t.fs;
const Str = fs.Str;
const join = t.join;
const fmt = t.fmt;
const expect = t.expect;
const eq = fs.eq;

const Sample = struct { output: Str, rss: usize };
fn measure(mode: Str, log: Str, vars: anytype) !Sample {
    var env = try t.env.clone(fs.arena);
    defer env.deinit();
    inline for (std.meta.fields(@TypeOf(vars))) |key| try env.put(key.name, @field(vars, key.name));
    const err_path = join(t.root, "metrics.stderr");
    const rss = measured: {
        const file = try fs.cwd.createFile(fs.io, log, .{});
        defer file.close(fs.io);
        const err = try fs.cwd.createFile(fs.io, err_path, .{});
        defer err.close(fs.io);
        var child = try std.process.spawn(fs.io, .{
            .argv = &.{ t.exe, mode },
            .environ_map = &env,
            .stdout = .{ .file = file },
            .stderr = .{ .file = err },
            .request_resource_usage_statistics = true,
        });
        defer child.kill(fs.io);
        const status = try child.wait(fs.io);
        if (status != .exited or status.exited != 0) break :measured null;
        break :measured @as(?usize, child.resource_usage_statistics.getMaxRss() orelse 0);
    };
    if (rss == null) {
        t.log("Measurement failed. {s}\n{s}\n", .{ log, try fs.read(err_path) });
        return error.MeasurementFailed;
    }
    return .{ .output = try fs.read(log), .rss = rss.? };
}
fn median(values: []f64) f64 {
    std.mem.sort(f64, values, {}, std.sort.asc(f64));
    return (values[values.len / 2] + values[(values.len - 1) / 2]) / 2;
}
fn number(word: ?Str) !f64 {
    return std.fmt.parseFloat(f64, word orelse return error.MissingNumber);
}
fn integer(word: ?Str) !usize {
    return std.fmt.parseInt(usize, word orelse return error.MissingNumber, 10);
}
fn sample(mode: Str, vars: anytype) !Str {
    const s = try measure(mode, join(t.root, "metrics.out"), vars);
    t.log("{s} peak_kib {d}\n", .{ mode, s.rss / 1024 });
    return s.output;
}

fn populate() !void {
    const list = try sample("--catalog", .{});
    const start = (std.mem.find(u8, list, "Catalog: ") orelse return error.NoCatalog) + 9;
    const n = try integer(list[start..std.mem.findScalarPos(u8, list, start, ' ').?]);
    try expect(n < 400);
    const original = try fs.read("games/quick_tap/game.c");
    var m = try fs.json(join(t.app, "bundled/quick_tap/game.json"));
    try t.put(&m, "distribution", "package");
    try t.put(&m, "platform", t.platform);
    for (0..400 - n) |i| {
        const id = fmt("probe_{d}", .{i});
        const dir = join(t.installed, id);
        try fs.tree(join(t.app, "bundled/quick_tap/assets"), join(dir, "assets"), &.{});
        try t.put(&m, "title", fmt("Fixture {d}", .{i}));
        try t.put(&m, "id", id);
        try fs.save(join(dir, "game.json"), m);
        const entry = join(t.root, "probe.c");
        try fs.write(entry, try t.replace(original, "\"quick_tap\"", try fs.encode(id)));
        _ = try t.run(&.{ t.zig, "cc", "-std=c11", "-shared", "-fPIC", "-DLC_PACKAGE", "-I", join(t.kit, "include"), "-Igames/quick_tap", entry, "-lm", "-o", join(dir, fs.dll) });
    }
    try t.assertText(try sample("--scale", .{}), "Selected 400 unique");
    const last = fmt("probe_{d}", .{399 - n});
    try t.assertText(try sample("--test", .{ .LC_ONLY = last }), fmt("Finished {s}", .{last}));
}
fn libraries(count: usize) !void {
    var sources: fs.List = .empty;
    const pool = join(t.app, "bundled");
    const neon = join(t.installed, "neon_rash");
    for ([_]Str{ pool, t.installed }) |dir| {
        for (try fs.list(dir, "")) |id| {
            const assets = join(join(dir, id), "assets");
            if (!fs.exists(assets)) continue;
            for (try fs.list(assets, ".glb")) |file| try sources.append(fs.arena, join(assets, file));
        }
    }
    var m = try fs.json(join(neon, "game.json"));
    for (0..count) |i| {
        const src = sources.items[i % sources.items.len];
        const id = fmt("art_{d}", .{i});
        const dest = join(t.installed, id);
        for ([_]Str{ "", ".parts" }) |ext| {
            const file = fmt("{s}{s}", .{ src, ext });
            if (fs.exists(file)) try fs.copy(file, join(join(dest, "assets"), std.fs.path.basename(file)));
        }
        try t.put(&m, "id", id);
        try t.put(&m, "requires", .{ .licornusApi = 6, .features = [_]Str{}, .assets = [_]Str{fmt("props.{s}", .{std.fs.path.stem(src)})} });
        try fs.save(join(dest, "game.json"), m);
        try fs.write(join(dest, fs.dll), "catalog only");
    }
    for (0..2) |_| {
        var rows = std.mem.tokenizeAny(u8, try sample("--smoke", .{ .LC_MEASURE = "neon_rash" }), "\r\n");
        while (rows.next()) |row| {
            if (fs.starts(row, "studio ")) {
                t.log("{s}\n", .{row});
                break;
            }
        } else return error.NoStudioTiming;
    }
}
pub fn run(args: []const Str) !void {
    try fs.tree(join(t.out, "packages/neon_rash"), join(t.installed, "neon_rash"), &.{});
    const party = try sample("--party", .{ .LC_MODE = "0", .LC_BOTS = "11" });
    var lines = std.mem.tokenizeAny(u8, party, "\r\n");
    while (lines.next()) |line| if (fs.has(line, "Champion")) {
        t.log("{s}\n", .{line});
    };
    if (eq(args[1], "populate")) try populate();
    const count = try integer(args[0]);
    if (count > 0) return libraries(count);
    var frames: std.ArrayList(f64) = .empty;
    var props: std.ArrayList(f64) = .empty;
    var batches: std.StringHashMapUnmanaged(void) = .empty;
    var reduced = false;
    var rows = std.mem.tokenizeAny(u8, try sample("--smoke", .{ .LC_MEASURE = "neon_rash" }), "\r\n");
    while (rows.next()) |row| {
        var cols = std.mem.tokenizeScalar(u8, row, ' ');
        const tag = cols.next() orelse continue;
        if (eq(tag, "props")) {
            const n = try integer(cols.next());
            const b = try integer(cols.next());
            try batches.put(fs.arena, fmt("{d}/{d}", .{ n, b }), {});
            reduced = reduced or b < n;
            try props.append(fs.arena, try number(cols.next()));
        } else if (eq(tag, "present")) {
            const tick = try integer(cols.next());
            if (tick == 1 or tick == 2 or tick == 11 or tick == 32) t.log("{s} ms\n", .{row});
            if (tick >= 12 and tick <= 52 and tick != 32) try frames.append(fs.arena, try number(cols.next()));
        } else if (fs.contains(&.{ "catalog", "outfit", "studio", "prepare" }, tag)) t.log("{s} ms\n", .{row});
    }
    try expect(reduced and props.items.len > 0 and frames.items.len > 0);
    var keys = batches.keyIterator();
    while (keys.next()) |key| t.log("instances/batches {s}\n", .{key.*});
    t.log("median prop submission {d:.3} us\nmedian practice frame {d:.3} ms\n", .{ median(props.items), median(frames.items) });
}
