const std = @import("std");
const t = @import("support.zig");
const fs = t.fs;
const Str = fs.Str;
const fmt = t.fmt;
const expect = t.expect;
const eq = fs.eq;
const get = t.get;

// Independent, double-precision reference for authored poses. Positions use
// a zero fourth component so vector operations work on either kind of track.
pub const V = @Vector(4, f64);
const identity: V = .{ 0, 0, 0, 1 };
pub const forward: V = .{ 0, 0, 1, 0 };
pub const right: V = .{ 1, 0, 0, 0 };
pub fn dot(a: V, b: V) f64 {
    return @reduce(.Add, a * b);
}
pub fn scale(a: V, k: f64) V {
    return a * @as(V, @splat(k));
}
pub fn length(a: V) f64 {
    return @sqrt(dot(a, a));
}
pub fn dist(a: V, b: V) f64 {
    return length(a - b);
}
pub fn unit(a: V) V {
    return scale(a, 1 / length(a));
}
pub fn inverse(q: V) V {
    return q * @as(V, .{ -1, -1, -1, 1 });
}
fn mul(a: V, b: V) V {
    return .{
        a[3] * b[0] + b[3] * a[0] + a[1] * b[2] - a[2] * b[1],
        a[3] * b[1] + b[3] * a[1] + a[2] * b[0] - a[0] * b[2],
        a[3] * b[2] + b[3] * a[2] + a[0] * b[1] - a[1] * b[0],
        a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2],
    };
}
pub fn rotate(q: V, v: V) V {
    return mul(mul(q, v), inverse(q));
}
pub fn f(i: usize) f64 {
    return @floatFromInt(i);
}
pub fn clamp(x: f64) f64 {
    return std.math.clamp(x, 0, 1);
}
pub fn degrees(a: f64, b: f64) f64 {
    return std.math.radiansToDegrees(std.math.atan2(a, b));
}
pub const Range = struct {
    min: f64 = std.math.inf(f64),
    max: f64 = -std.math.inf(f64),
    pub fn add(self: *Range, value: f64) void {
        self.min = @min(self.min, value);
        self.max = @max(self.max, value);
    }
    pub fn span(self: Range) f64 {
        return self.max - self.min;
    }
};

const Joint = struct { p: V = @splat(0), q: V = identity };
const Node = struct { name: Str = "", parent: ?usize = null, rest: Joint = .{} };
var nodes: []Node = undefined;
var indices: std.StringHashMapUnmanaged(usize) = .empty;
fn index(name: Str) usize {
    return indices.get(name) orelse std.debug.panic("Unknown joint {s}", .{name});
}
var neutral: Pose = undefined;

pub fn loadRig() !void {
    const rig = try t.glb(try fs.read("assets/characters/humanoid.glb"));
    const rows = get(rig, "nodes").array.items;
    nodes = try fs.arena.alloc(Node, rows.len);
    @memset(nodes, .{});
    for (rows, 0..) |row, i| {
        if (row.object.get("name")) |name| {
            nodes[i].name = name.string;
            try indices.putNoClobber(fs.arena, name.string, i);
        }
        if (row.object.get("translation")) |p| for (p.array.items, 0..) |v, j| {
            var position: [4]f64 = nodes[i].rest.p;
            position[j] = t.number(v);
            nodes[i].rest.p = position;
        };
        if (row.object.get("children")) |kids| for (kids.array.items) |child| {
            nodes[@intCast(child.integer)].parent = i;
        };
    }
    neutral = try (Clip{ .name = "rest", .frames = 1, .duration = 1, .tracks = &.{} }).at(0);
}

pub const Pose = struct {
    joints: []Joint,
    pub fn p(self: Pose, id: Str) V {
        return self.joints[index(id)].p;
    }
    pub fn q(self: Pose, id: Str) V {
        return self.joints[index(id)].q;
    }
    pub fn yaw(self: Pose, id: Str) f64 {
        const v = rotate(self.q(id), forward);
        return degrees(v[0], v[2]);
    }
    pub fn bend(self: Pose, comptime side: Str, comptime limb: Str) f64 {
        const first = self.p(side ++ "Upper" ++ limb);
        const mid = self.p(side ++ "Lower" ++ limb);
        const last = self.p(if (comptime eq(limb, "Leg")) side ++ "Foot" else side ++ "Hand");
        return std.math.radiansToDegrees(std.math.acos(std.math.clamp(dot(unit(mid - first), unit(last - mid)), -1, 1)));
    }
    pub fn sole(self: Pose, comptime side: Str) f64 {
        const foot = self.joints[index(side ++ "Foot")];
        const height = neutral.p(side ++ "Foot")[1];
        const toe = nodes[index(side ++ "Toes")].rest.p[2];
        return foot.p[1] + @min(rotate(foot.q, .{ 0, -height, -toe * 0.35, 0 })[1], rotate(foot.q, .{ 0, -height, toe, 0 })[1]);
    }
    fn world(self: Pose, id: usize, done: []bool) void {
        if (done[id]) return;
        if (nodes[id].parent) |parent| {
            self.world(parent, done);
            const ancestor = self.joints[parent];
            const j = &self.joints[id];
            j.p = ancestor.p + rotate(ancestor.q, j.p);
            j.q = mul(ancestor.q, j.q);
        }
        done[id] = true;
    }
};

pub const Track = struct { node: usize, position: bool, values: []V };
pub const Clip = struct {
    name: Str,
    frames: usize,
    duration: f64,
    tracks: []const Track,

    pub fn load(folder: Str, name: Str) !Clip {
        var lines = std.mem.tokenizeAny(u8, try fs.read(fmt("{s}/{s}.clip", .{ folder, name })), "\r\n");
        var header = std.mem.tokenizeScalar(u8, lines.next().?, ' ');
        const duration = try std.fmt.parseFloat(f64, header.next().?);
        const frames = try std.fmt.parseInt(usize, header.next().?, 10);
        try expect(frames >= 1 and frames <= 48);
        var tracks: std.ArrayList(Track) = .empty;
        while (lines.next()) |line| {
            var row = std.mem.tokenizeAny(u8, line, " \t");
            const token = row.next().?;
            const position = eq(token, "@translation");
            const id = index(if (position) row.next().? else token);
            const parent: Str = if (nodes[id].parent) |i| nodes[i].name else "-";
            try expect(eq(parent, row.next().?));
            const values = try fs.arena.alloc(V, frames);
            for (values) |*value| {
                value.* = @splat(0);
                for (0..@as(usize, if (position) 3 else 4)) |k| {
                    const v = try std.fmt.parseFloat(f64, row.next() orelse return error.TruncatedTrack);
                    try expect(std.math.isFinite(v));
                    var vector: [4]f64 = value.*;
                    vector[k] = v;
                    value.* = vector;
                }
                if (!position) try expect(@abs(dot(value.*, value.*) - 1) < 1e-5);
            }
            try expect(row.next() == null);
            try tracks.append(fs.arena, .{ .node = id, .position = position, .values = values });
        }
        return .{ .name = name, .frames = frames, .duration = duration, .tracks = tracks.items };
    }

    pub fn at(self: Clip, phase: f64) !Pose {
        const pose: Pose = .{ .joints = try fs.arena.alloc(Joint, nodes.len) };
        for (nodes, pose.joints) |node, *j| j.* = node.rest;
        const frame = phase * f(self.frames - 1);
        const k: usize = @intFromFloat(frame);
        const weight = frame - f(k);
        for (self.tracks) |track| {
            const a = track.values[k];
            const b = track.values[@min(k + 1, self.frames - 1)];
            const j = &pose.joints[track.node];
            if (track.position) j.p = scale(a, 1 - weight) + scale(b, weight) else j.q = unit(scale(a, 1 - weight) + scale(b, if (dot(a, b) < 0) -weight else weight));
        }
        const done = try fs.arena.alloc(bool, nodes.len);
        @memset(done, false);
        for (0..nodes.len) |i| pose.world(i, done);
        return pose;
    }

    pub fn sample(self: Clip, n: usize) ![]Pose {
        const poses = try fs.arena.alloc(Pose, n + 1);
        for (poses, 0..) |*p, i| p.* = try self.at(f(i) / f(n));
        return poses;
    }
    pub fn checkKeys(self: Clip) !void {
        try expect(self.frames >= 24);
        for (self.tracks) |track| {
            const keys = track.values;
            if (!eq(self.name, "stumble")) try expect(dist(keys[0], keys[keys.len - 1]) < 1e-5);
            if (!track.position and fs.contains(&.{ "shove", "stumble" }, self.name)) {
                for (keys[1..], keys[0 .. keys.len - 1]) |a, b| try expect(@abs(dot(a, b)) > 0.92);
            }
        }
        for ([_]Str{ "Hips", "Spine", "Chest", "Head", "LeftUpperArm", "RightUpperArm", "LeftLowerArm", "RightLowerArm", "LeftUpperLeg", "RightUpperLeg" }) |name| {
            for (self.tracks) |track| {
                if (track.position or track.node != index(name)) continue;
                var peak: f64 = 0;
                for (track.values) |v| peak = @max(peak, dist(v, track.values[0]));
                try expect(peak > 0.0001);
                break;
            } else return error.MissingTrack;
        }
    }
};
