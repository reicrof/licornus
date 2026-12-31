//! SDK helper. Vendor this file in a client, like world_build.zig.
//! Only use source() for source directories available at configuration.
//! A generated tree must be tied to its inputs through a build dependency.
const std = @import("std");
const Build = std.Build;
const Path = Build.LazyPath;
const Run = Build.Step.Run;

pub fn pack(b: *Build, sdk: Path, label: []const u8) *Run {
    const r = Run.create(b, label);
    r.addFileArg(sdk.path(b, if (b.graph.host.result.os.tag == .windows) "tools/fieldwork-assets.exe" else "tools/fieldwork-assets"));
    r.addArg("pack");
    return r;
}

/// Cache the diagnostics alongside the ZIP. A cached Run skips the native
/// tool, so forward the warnings from a separate step on every build.
pub fn output(job: *Run, basename: []const u8) Path {
    const b = job.step.owner;
    const zip = job.addOutputFileArg(basename);
    job.addArg("--warnings");
    const report = job.addOutputFileArg("asset-warnings.txt");
    const check = b.allocator.create(AssetReport) catch @panic("OOM");
    check.* = .{
        .step = Build.Step.init(.{ .owner = b, .id = .custom, .name = "Check duplicate assets", .makeFn = AssetReport.make }),
        .zip = zip,
        .report = report,
        .result = .{ .step = &check.step },
    };
    check.step.dependOn(&job.step);
    return .{ .generated = .{ .file = &check.result } };
}

const AssetReport = struct {
    step: Build.Step,
    zip: Path,
    report: Path,
    result: Build.GeneratedFile,

    fn make(step: *Build.Step, _: Build.Step.MakeOptions) !void {
        const self: *AssetReport = @fieldParentPtr("step", step);
        const b = step.owner;
        step.result_stderr = try std.Io.Dir.cwd().readFileAlloc(b.graph.io, self.report.getPath2(b, step), b.allocator, .unlimited);
        self.result.path = self.zip.getPath2(b, step);
        step.result_cached = self.zip.generated.file.step.result_cached;
    }
};

pub fn source(b: *Build, r: *Run, prefix: []const u8, dir: []const u8) !void {
    r.addArg(prefix);
    r.addDirectoryArg(b.path(dir));
    try track(b, r, dir);
}

pub fn track(b: *Build, r: *Run, root: []const u8) !void {
    const io = b.graph.io;
    var dir = try b.build_root.handle.openDir(io, root, .{ .iterate = true, .follow_symlinks = false });
    defer dir.close(io);
    var it = dir.iterate();
    var names: std.ArrayList([]const u8) = .empty;
    while (try it.next(io)) |e| {
        if (e.name[0] == '.' or std.ascii.eqlIgnoreCase(e.name, "Thumbs.db")) continue;
        try names.append(b.allocator, b.dupe(e.name));
    }
    std.mem.sort([]const u8, names.items, {}, struct {
        fn lt(_: void, a: []const u8, c: []const u8) bool {
            return std.mem.lessThan(u8, a, c);
        }
    }.lt);
    for (names.items) |name| {
        const path = b.pathJoin(&.{ root, name });
        switch ((try dir.statFile(io, name, .{ .follow_symlinks = false })).kind) {
            .file => r.addFileInput(b.path(path)),
            .directory => try track(b, r, path),
            else => return error.UnsupportedAsset,
        }
    }
}
