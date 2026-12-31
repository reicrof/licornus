const std = @import("std");
const t = @import("support.zig");
const fs = t.fs;

pub fn main(process: std.process.Init) !void {
    const args = try fs.init(process);
    try t.initialize(process, args);
    defer fs.removeTree(t.root) catch |err| std.log.warn("cleaning {s}: {t}", .{ t.root, err });
    const step = args[1];
    if (fs.eq(step, "test-archives")) return @import("archives.zig").run();
    if (fs.eq(step, "test-discovery")) return @import("discovery.zig").run();
    if (fs.eq(step, "test-export")) return @import("export.zig").run(args[8], args[9]);
    if (fs.eq(step, "test-animations")) return @import("animations.zig").run();
    if (fs.eq(step, "test-network") or fs.eq(step, "test-packets") or fs.eq(step, "test-online"))
        return @import("network.zig").run(step, args[8..]);
    try t.disposable();
    if (fs.eq(step, "test-snapshots")) {
        const packages = t.join(t.out, "packages");
        const ids = try fs.list(packages, "");
        for (ids) |id| try t.pack(t.join("games", id));
        const log = try t.play("--snapshot-check", .{});
        try t.assertText(log, "PASS snapshot host menu:");
        for (ids) |id| try t.assertText(log, t.fmt("PASS snapshot host {s}:", .{id}));
        t.log("{s}", .{log});
        return;
    }
    if (fs.eq(step, "test-conformance")) return @import("conformance.zig").run();
    if (fs.eq(step, "profile")) return @import("measure.zig").profile(args[8..]);
    if (fs.eq(step, "measure")) return @import("measure.zig").run(args[8..]);
    if (fs.eq(step, "test-pregame")) return @import("pregame.zig").run(args[8]);
    if (fs.eq(step, "test-render")) {
        try fs.tree(t.join(t.out, "packages/neon_rash"), t.join(t.installed, "neon_rash"), &.{});
        return @import("render.zig").run();
    }
    if (fs.eq(step, "test-reference")) {
        return @import("reference.zig").run();
    }
    try @import("animations.zig").run();
    try @import("pregame.zig").run(args[8]);
    try @import("reference.zig").run();
}
