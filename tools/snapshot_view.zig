//! Compile-time view of the target C declarations for Fieldwork's field walk.
//! Only names and types are used. Generated C still reads the original structs.
const std = @import("std");

fn local(comptime c: type, comptime T: type) bool {
    if (@typeInfo(T) == .array) return local(c, @typeInfo(T).array.child);
    return T == c.LcSandTracks or T == c.LcSandHistory or T == c.LcSandBlast or T == c.LcGait;
}

pub fn view(comptime c: type, comptime T: type, comptime host: bool) type {
    @setEvalBranchQuota(4000000);
    const fields = switch (@typeInfo(T)) {
        .array => |a| return [a.len]view(c, a.child, host),
        .@"struct" => |s| s.fields,
        else => return T,
    };
    var names: [fields.len][]const u8 = undefined;
    var types: [fields.len]type = undefined;
    var n: usize = 0;
    for (fields) |field| {
        const F = field.type;
        // The patch location and width are shared. Per-tick contacts, gait,
        // craters and accumulated trails only drive local rendering/replay.
        if (local(c, F)) continue;
        if (T == c.LcSand and !(std.mem.eql(u8, field.name, "center") or std.mem.eql(u8, field.name, "width"))) continue;
        // The host encodes the active layer in a separate typed record.
        // Keep rejecting every other union via Fieldwork's normal checks.
        if (host and T == c.LcScene and @typeInfo(F) == .@"union" and
            @typeInfo(F).@"union".fields.len == 2 and @hasField(F, "plot") and @hasField(F, "sprites") and
            @FieldType(F, "plot") == c.LcPlot and @FieldType(F, "sprites") == c.LcSprites) continue;
        names[n] = field.name;
        types[n] = view(c, F, host);
        n += 1;
    }
    if (n == fields.len) {
        for (fields, types) |field, projected| {
            if (field.type != projected) break;
        } else return T;
    }
    return @Struct(.auto, null, names[0..n], types[0..n], &@splat(.{}));
}
