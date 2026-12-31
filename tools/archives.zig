//! Deterministic releases, with ZIP64 directory offsets for large catalogs.
//! Buffer one asset at a time and retain only the central directory.
const std = @import("std");
const zip = std.zip;
const fs = @import("common.zig");
const Str = fs.Str;
const join = fs.join;

const Archive = struct {
    output: *std.Io.File.Writer,
    directory: std.Io.Writer.Allocating,
    count: u64 = 0,

    fn add(a: *Archive, name: Str, file: ?Str) !void {
        if (name.len > 65535) return error.NameTooLong;
        const allocator = std.heap.page_allocator;
        const data = if (file) |f| try fs.cwd.readFileAlloc(fs.io, f, allocator, .limited(0xfffffffe)) else "";
        defer allocator.free(data);
        var compressed = try std.Io.Writer.Allocating.initCapacity(allocator, 4096);
        defer compressed.deinit();
        if (data.len > 0 and !fs.ends(name, ".zip")) {
            var window: [std.compress.flate.max_window_len]u8 = undefined;
            var codec = try std.compress.flate.Compress.init(&compressed.writer, &window, .raw, .level_5);
            try codec.writer.writeAll(data);
            try codec.finish();
        }
        const deflated = compressed.written().len > 0 and compressed.written().len < data.len;
        const bytes = if (deflated) compressed.written() else data;
        const start = a.output.logicalPos();
        const large = start >= std.math.maxInt(u32);
        const local: zip.LocalFileHeader = .{
            .signature = zip.local_file_header_sig,
            .version_needed_to_extract = if (large) 45 else 20,
            .flags = @bitCast(@as(u16, 1 << 11)),
            .compression_method = if (deflated) .deflate else .store,
            .last_modification_time = 0,
            .last_modification_date = 33,
            .crc32 = std.hash.Crc32.hash(data),
            .compressed_size = @intCast(bytes.len),
            .uncompressed_size = @intCast(data.len),
            .filename_len = @intCast(name.len),
            .extra_len = 0,
        };
        const w = &a.output.interface;
        try w.writeStruct(local, .little);
        try w.writeAll(name);
        try w.writeAll(bytes);
        const permissions: u32 = if (file == null) 0o40755 else if (fs.contains(&.{ "app/licornus", "sdk/check", "sdk/package" }, name)) 0o100755 else 0o100644;
        try a.directory.writer.writeStruct(zip.CentralDirectoryFileHeader{
            .signature = zip.central_file_header_sig,
            .version_made_by = if (large) 0x032d else 0x0314,
            .version_needed_to_extract = local.version_needed_to_extract,
            .flags = local.flags,
            .compression_method = local.compression_method,
            .last_modification_time = local.last_modification_time,
            .last_modification_date = local.last_modification_date,
            .crc32 = local.crc32,
            .compressed_size = local.compressed_size,
            .uncompressed_size = local.uncompressed_size,
            .filename_len = local.filename_len,
            .extra_len = if (large) 12 else 0,
            .comment_len = 0,
            .disk_number = 0,
            .internal_file_attributes = 0,
            .external_file_attributes = permissions << 16,
            .local_file_header_offset = @intCast(@min(start, std.math.maxInt(u32))),
        }, .little);
        try a.directory.writer.writeAll(name);
        if (large) {
            try a.directory.writer.writeInt(u16, @intFromEnum(zip.ExtraHeader.zip64_info), .little);
            try a.directory.writer.writeInt(u16, 8, .little);
            try a.directory.writer.writeInt(u64, start, .little);
        }
        a.count += 1;
    }

    fn walk(a: *Archive, dir: Str, prefix: Str) !void {
        for (try fs.list(dir, "")) |name| {
            const entry = join(prefix, name);
            if (fs.eq(entry, "app/installed")) {
                try a.add("app/installed/", null);
                continue;
            }
            if (fs.eq(entry, "app/exports")) continue;
            const file = join(dir, name);
            switch ((try fs.kind(file)).?) {
                .directory => try a.walk(file, entry),
                .file => try a.add(entry, file),
                else => return error.UnexpectedFileType,
            }
        }
    }

    fn create(dest: Str, root: Str, prefix: Str) !void {
        const file = try fs.cwd.createFile(fs.io, dest, .{});
        defer file.close(fs.io);
        var buffer: [65536]u8 = undefined;
        var output = file.writer(fs.io, &buffer);
        var a: Archive = .{ .output = &output, .directory = .init(fs.arena) };
        try a.walk(root, prefix);
        try a.finish();
    }

    fn finish(a: *Archive) !void {
        const out = &a.output.interface;
        const start = a.output.logicalPos();
        const directory = a.directory.written();
        try out.writeAll(directory);
        const end = a.output.logicalPos();
        const last: zip.EndRecord = .{
            .signature = zip.end_record_sig,
            .disk_number = 0,
            .central_directory_disk_number = 0,
            .record_count_disk = @intCast(@min(a.count, std.math.maxInt(u16))),
            .record_count_total = @intCast(@min(a.count, std.math.maxInt(u16))),
            .central_directory_size = @intCast(@min(directory.len, std.math.maxInt(u32))),
            .central_directory_offset = @intCast(@min(start, std.math.maxInt(u32))),
            .comment_len = 0,
        };
        if (last.need_zip64()) {
            try out.writeStruct(zip.EndRecord64{
                .signature = zip.end_record64_sig,
                .end_record_size = @sizeOf(zip.EndRecord64) - 12,
                .version_made_by = 0x032d,
                .version_needed_to_extract = 45,
                .disk_number = 0,
                .central_directory_disk_number = 0,
                .record_count_disk = a.count,
                .record_count_total = a.count,
                .central_directory_size = directory.len,
                .central_directory_offset = start,
            }, .little);
            try out.writeStruct(zip.EndLocator64{
                .signature = zip.end_locator64_sig,
                .zip64_disk_count = 0,
                .record_file_offset = end,
                .total_disk_count = 1,
            }, .little);
        }
        try out.writeStruct(last, .little);
        try out.flush();
    }
};

pub fn package(out: Str, platform: Str) !void {
    if (!fs.eq(try fs.read(join(out, ".licornus-build")), platform)) return error.WrongPlatform;
    const tmp = try fs.temp(out);
    defer fs.removeTree(tmp) catch {};
    const dest = join(out, "archives");
    const suffix = fs.fmt("-{s}.zip", .{platform});
    try Archive.create(join(tmp, fs.fmt("licornus{s}", .{suffix})), join(out, "app"), "app");
    try Archive.create(join(tmp, fs.fmt("licornus-sdk{s}", .{suffix})), join(out, "sdk"), "sdk");
    const games = join(out, "packages");
    for (try fs.list(games, "")) |name| {
        const folder = join(games, name);
        const m = try fs.json(join(folder, "game.json"));
        if (!fs.eq(m.object.get("id").?.string, name) or !fs.eq(m.object.get("platform").?.string, platform)) return error.WrongPackage;
        try Archive.create(join(tmp, fs.fmt("{s}{s}", .{ name, suffix })), folder, name);
    }
    if (try fs.kind(dest) == .sym_link) return error.UnsafeProductDirectory;
    try fs.mkdir(dest);
    for (try fs.list(dest, suffix)) |name| {
        if (!fs.exists(join(tmp, name))) try fs.remove(join(dest, name));
    }
    for (try fs.list(tmp, suffix)) |name| {
        try fs.move(join(tmp, name), join(dest, name));
        std.debug.print("{s}\n", .{join(dest, name)});
    }
}

test "ZIP64 preserves offsets beyond 4 GiB" {
    // A sparse file exercises the boundary without a multi-gigabyte fixture.
    if (@import("builtin").os.tag != .linux) return error.SkipZigTest;
    const io = std.testing.io;
    var dir = std.testing.tmpDir(.{});
    defer dir.cleanup();
    const file = try dir.dir.createFile(io, "large.zip", .{ .read = true });
    defer file.close(io);
    var buffer: [4096]u8 = undefined;
    var output = file.writer(io, &buffer);
    const offset = 0x100000010;
    try output.seekTo(offset);
    var a: Archive = .{ .output = &output, .directory = .init(std.testing.allocator) };
    defer a.directory.deinit();
    try a.add("app/installed/", null);
    try a.finish();
    var reader = file.reader(io, &buffer);
    var it = try zip.Iterator.init(&reader);
    const entry = (try it.next()).?;
    try std.testing.expectEqual(offset, entry.file_offset);
    try std.testing.expect(try it.next() == null);
}
