//! One adapter for the build graph and the standalone SDK. Fieldwork's Zig
//! scanner walks target declarations, then the target C compiler checks each
//! member. No host offsets or padding participate in the snapshot.
const std = @import("std");
const fs = @import("common.zig");
const Str = fs.Str;
const join = fs.join;
const fmt = fs.fmt;
const eq = fs.eq;

// Read the game's own designated initializer, ignoring nested preparation,
// cinematic and practice records (which may each have a different state).
const Tokens = struct {
    rest: Str,
    fn next(t: *Tokens) ?Str {
        while (true) {
            const s = std.mem.trimStart(u8, t.rest, " \t\r\n");
            if (s.len == 0) return null;
            if (fs.starts(s, "//")) {
                t.rest = s[std.mem.findScalar(u8, s, '\n') orelse return null ..];
                continue;
            }
            if (fs.starts(s, "/*")) {
                t.rest = s[(std.mem.findPos(u8, s, 2, "*/") orelse return null) + 2 ..];
                continue;
            }
            var n: usize = 1;
            if (s[0] == '"' or s[0] == '\'') {
                while (n < s.len) {
                    const c = s[n];
                    n += 1;
                    if (c == s[0]) break;
                    if (c == '\\' and n < s.len) n += 1;
                }
            } else if (std.ascii.isAlphanumeric(s[0]) or s[0] == '_') {
                while (n < s.len and (std.ascii.isAlphanumeric(s[n]) or s[n] == '_')) n += 1;
            }
            t.rest = s[n..];
            return s[0..n];
        }
    }
    fn take(t: *Tokens, word: Str) bool {
        return eq(t.next() orelse return false, word);
    }
};

fn gameRecord(input: Str) !Str {
    var tokens = Tokens{ .rest = input };
    var record: ?Str = null;
    while (tokens.next()) |token| {
        if (!eq(token, "LC_GAME") or !tokens.take("(")) continue;
        var depth: usize = 0;
        while (tokens.next()) |item| {
            if (eq(item, "(") or eq(item, "{")) {
                depth += 1;
            } else if (eq(item, ")") or eq(item, "}")) {
                if (depth == 0) break;
                depth -= 1;
            } else if (depth == 0 and eq(item, ".") and tokens.take("state_size")) {
                if (!tokens.take("=") or !tokens.take("sizeof") or !tokens.take("(")) return error.ExpectedNamedState;
                const name = tokens.next() orelse return error.ExpectedNamedState;
                if (!tokens.take(")") or !(std.ascii.isAlphabetic(name[0]) or name[0] == '_')) return error.ExpectedNamedState;
                if (record != null and !eq(record.?, name)) return error.AmbiguousState;
                record = name;
            }
        }
    }
    return record orelse error.ExpectedNamedState;
}

const Field = struct {
    width: usize,
    kind: Str,
    fn parse(tag: Str) !Field {
        if (eq(tag, "bool")) return .{ .width = 1, .kind = "_Bool:1" };
        if (eq(tag, "f32")) return .{ .width = 4, .kind = "float:1" };
        if (eq(tag, "f64")) return .{ .width = 8, .kind = "double:1" };
        for ([_]Str{ "signed", "unsigned" }, [_]u8{ 'i', 'u' }) |sign, prefix| {
            if (tag.len < 2 or tag[0] != prefix) continue;
            const bits = try std.fmt.parseInt(u8, tag[1..], 10);
            switch (bits) {
                8, 16, 32, 64 => {},
                else => return error.UnsupportedType,
            }
            return .{ .width = bits / 8, .kind = fmt("{[s]s} char:1, {[s]s} short:1, {[s]s} int:1, {[s]s} long:1, {[s]s} long long:1{[ch]s}", .{ .s = sign, .ch = if (bits == 8) @as(Str, ", char:1") else "" }) };
        }
        return error.UnsupportedType;
    }
};

const Loop = struct { prefix: Str, bound: usize };
fn emit(root: Str, rows: Str, w: *std.Io.Writer, test_fields: ?Str) !void {
    var code: std.Io.Writer.Allocating = .init(fs.arena);
    const body = &code.writer;
    var checks: std.Io.Writer.Allocating = .init(fs.arena);
    var loops: std.ArrayList(Loop) = .empty;
    var size: usize = 8;
    var schema = std.crypto.hash.sha2.Sha256.init(.{});
    schema.update("fieldwork-snapshot-v1");
    var lines = std.mem.tokenizeAny(u8, rows, "\r\n");
    while (lines.next()) |line| {
        if (fs.ends(line, " registry")) continue;
        const space = std.mem.findScalar(u8, line, ' ') orelse return error.BadField;
        const tag = line[space + 1 ..];
        if (fs.starts(tag, "ref:")) {
            std.log.err("{s}: replace native pointers with IDs in snapshot state", .{line});
            return error.NativePointer;
        }
        if (!fs.starts(line, root) or line[root.len] != '.') continue;
        const field = try Field.parse(tag);
        schema.update("\n");
        schema.update(line);
        var path = line[root.len + 1 .. space];
        var count: usize = 1;
        var depth: usize = 0;
        var expr: Str = "fw_data->";
        var first: Str = "";
        var last: Str = "";
        // Keep shared array loops open across adjacent fields so an array
        // of records is serialized one whole record at a time.
        while (std.mem.findScalar(u8, path, '[')) |pos| {
            const end = std.mem.findScalar(u8, path, ']') orelse return error.BadField;
            const bound = try std.fmt.parseInt(usize, path[pos + 1 .. end], 10);
            if (bound == 0) return error.BadExtent;
            count = try std.math.mul(usize, count, bound);
            const prefix = fmt("{s}{s}", .{ expr, path[0..pos] });
            if (depth < loops.items.len and (!eq(loops.items[depth].prefix, prefix) or loops.items[depth].bound != bound)) {
                while (loops.items.len > depth) {
                    _ = loops.pop();
                    try body.writeAll("}\n");
                }
            }
            if (depth == loops.items.len) {
                try loops.append(fs.arena, .{ .prefix = prefix, .bound = bound });
                try body.print("_Static_assert(sizeof({s})/sizeof(({s})[0]) == {d}, \"snapshot extent\");\n", .{ prefix, prefix, bound });
                try body.print("for (size_t fw_i{d}=0; fw_i{d}<{d}; ++fw_i{d}) {{\n", .{ depth, depth, bound, depth });
            }
            expr = fmt("{s}[fw_i{d}]", .{ prefix, depth });
            first = fmt("{s}{s}[0]", .{ first, path[0..pos] });
            last = fmt("{s}{s}[{d}]", .{ last, path[0..pos], bound - 1 });
            path = path[end + 1 ..];
            depth += 1;
        }
        while (loops.items.len > depth) {
            _ = loops.pop();
            try body.writeAll("}\n");
        }
        expr = fmt("{s}{s}", .{ expr, path });
        try body.print("_Static_assert(sizeof({s}) == {d} && _Generic(({s}), {s}, default:0), \"snapshot field {s}\");\n", .{ expr, field.width, expr, field.kind, line[0..space] });
        if (tag[0] == 'f') try body.print("if (!isfinite((double)({s}))) return false;\n", .{expr});
        try body.print("LC_WIRE_FIELD({s}, uint{d}_t);\n", .{ expr, field.width * 8 });
        size = try std.math.add(usize, size, try std.math.mul(usize, count, field.width));
        try checks.writer.print("CHECK_FIELD({s}{s});\n", .{ first, path });
        if (depth > 0) try checks.writer.print("CHECK_FIELD({s}{s});\n", .{ last, path });
    }
    for (loops.items) |_| try body.writeAll("}\n");
    if (size == 8) return error.EmptyRecord;
    const hash = schema.finalResult();
    const id = std.mem.readInt(u64, hash[0..8], .little);
    try w.writeAll(
        \\#pragma once
        \\#include <stdbool.h>
        \\#include <stdint.h>
        \\#include <stddef.h>
        \\#include <string.h>
        \\#include <math.h>
        \\#define LC_WIRE_FIELD(value, type) do { \
        \\    type bits; uint8_t bytes[sizeof(type)]; \
        \\    memcpy(&bits, &(value), sizeof bits); \
        \\    for (size_t j=0; j<sizeof bits; ++j) bytes[j]=(uint8_t)(bits >> (8*j)); \
        \\    if (!fw_put(fw_context, bytes, sizeof bits)) return false; \
        \\} while (0)
        \\
    );
    try w.print("enum {{ FW_SNAPSHOT_{s}_BYTES = {d} }};\n", .{ root, size });
    try w.print("static inline bool fw_snapshot_{s}(const {s} *fw_data, bool (*fw_put)(void*,const void*,size_t),void *fw_context) {{\n", .{ root, root });
    try w.print("if (!fw_data || !fw_put) return false;\nconst uint64_t schema=UINT64_C(0x{x});\nLC_WIRE_FIELD(schema,uint64_t);\n", .{id});
    try w.writeAll(code.written());
    try w.writeAll("return true;\n}\n#undef LC_WIRE_FIELD\n");
    if (test_fields) |path| try fs.write(path, checks.written());
}

pub fn generate(zig: Str, tools: Str, source: Str, translated: Str, symbol: Str, dir: Str) !void {
    const host = eq(symbol, "-");
    const root = if (host) "LcNetworkState" else gameRecord(try fs.read(source)) catch |err| {
        std.log.err("{s}: LC_GAME requires one named .state_size = sizeof(State)", .{source});
        return err;
    };
    const tmp = try fs.temp(dir);
    defer fs.removeTree(tmp) catch {};
    const state = join(tmp, "state.zig");
    // Only reflect declarations. Translated C function bodies must stay lazy.
    try fs.write(join(tmp, "view.zig"), @embedFile("snapshot_view.zig"));
    const declarations = try std.mem.replaceOwned(u8, fs.arena, translated, "pub export ", "pub ");
    const projection = fmt("\npub const __LcSnapshot = @import(\"view.zig\").view(@This(), {s}, {});\n", .{ root, host });
    try fs.write(state, try std.mem.concat(fs.arena, u8, &.{ declarations, projection }));
    const options = join(tmp, "options.zig");
    const roots: Str = if (host) "__LcSnapshot,LcPlot,LcSprites" else "__LcSnapshot";
    try fs.write(options, fmt("pub const root = \"{s}\";\n", .{roots}));
    const scan = join(tmp, "scan" ++ fs.ext);
    _ = try fs.run(&.{ zig, "build-exe", "-OReleaseSmall", "--dep", "entities", "--dep", "options", fmt("-Mroot={s}", .{join(tools, "world_generate.zig")}), fmt("-Mentities={s}", .{state}), fmt("-Moptions={s}", .{options}), "-lc", fmt("-femit-bin={s}", .{scan}) });
    // Keep the declared name in the schema and in C, regardless of the reflection alias.
    const rows = try std.mem.replaceOwned(u8, fs.arena, try fs.run(&.{scan}), "__LcSnapshot.", fmt("{s}.", .{root}));
    var header: std.Io.Writer.Allocating = .init(fs.arena);
    try emit(root, rows, &header.writer, if (host) null else join(dir, "snapshot_fields.inc"));
    if (host) {
        try emit("LcPlot", rows, &header.writer, null);
        try emit("LcSprites", rows, &header.writer, null);
    }
    try fs.write(join(dir, "fieldwork_snapshots.h"), header.written());
    if (host) return;
    const path = try std.mem.replaceOwned(u8, fs.arena, try fs.absolute(source), "\\", "/");
    try fs.write(join(dir, "game_snapshot.c"), fmt(
        \\#include "{[path]s}"
        \\#include "fieldwork_snapshots.h"
        \\LC_PUBLIC size_t {[symbol]s}(const void *state, bool (*put)(void *, const void *, size_t), void *context) {{
        \\    if (!put) return FW_SNAPSHOT_{[root]s}_BYTES;
        \\    return state && fw_snapshot_{[root]s}(state, put, context) ? FW_SNAPSHOT_{[root]s}_BYTES : 0;
        \\}}
        \\#ifdef LC_VERIFY_SNAPSHOT
        \\typedef {[root]s} LcTestState;
        \\#define test_snapshot {[symbol]s}
        \\#endif
        \\
    , .{ .path = path, .symbol = symbol, .root = root }));
}

pub fn main(process: std.process.Init) !void {
    const args = try fs.init(process);
    try generate(args[1], std.fs.path.dirname(args[2]).?, args[3], try fs.read(args[4]), args[5], args[6]);
}
