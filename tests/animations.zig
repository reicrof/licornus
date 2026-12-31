const std = @import("std");
const t = @import("support.zig");
const fs = t.fs;
const Str = fs.Str;
const expect = t.expect;
const eq = fs.eq;

const m = @import("motion.zig");
const Pose = m.Pose;
const Clip = m.Clip;
const V = m.V;
const dot = m.dot;
const dist = m.dist;
const f = m.f;
const rotate = m.rotate;
const Range = m.Range;
const sides = .{ "Left", "Right" };
const shared = "assets/animations";
fn within(v: f64, lo: f64, hi: f64) !void {
    try expect(lo < v and v < hi);
}
fn span(poses: []const Pose, id: Str, axis: usize) f64 {
    var r: Range = .{};
    for (poses) |p| {
        const v: [4]f64 = p.p(id);
        r.add(v[axis]);
    }
    return r.span();
}
fn travel(poses: []const Pose, id: Str) f64 {
    var r: f64 = 0;
    for (poses) |p| r = @max(r, dist(p.p(id), poses[0].p(id)));
    return r;
}
fn clearance(p: V, a: V, b: V) f64 {
    const axis = b - a;
    return dist(p, a + m.scale(axis, m.clamp(dot(p - a, axis) / dot(axis, axis))));
}
fn hands(poses: []const Pose) !void {
    for (poses) |w| {
        const head = w.p("Head") + rotate(w.q("Head"), .{ 0, 0.058, 0, 0 });
        inline for (sides) |side| {
            inline for (.{ "Hand", "MiddleProximal", "ThumbDistal", "IndexDistal", "MiddleDistal", "LittleDistal" }) |part| {
                const p = w.p(side ++ part);
                try expect(clearance(p, w.p("Hips"), w.p("Neck")) > 0.19 and dist(p, head) > 0.215);
                inline for (sides) |leg| try expect(clearance(p, w.p(leg ++ "UpperLeg"), w.p(leg ++ "LowerLeg")) > 0.14);
            }
        }
    }
}
fn recover(clip: Clip, neutral: Pose) !void {
    const back = eq(clip.name, "recover_back");
    const stomach = eq(clip.name, "recover_stomach");
    const left = eq(clip.name, "recover_side_l");
    try expect(clip.duration == 2.1);
    const poses = try clip.sample(240);
    try hands(poses);
    const hips = poses[0].q("Hips");
    const forward = rotate(hips, m.forward)[1];
    if (stomach) try expect(forward < -0.95) else if (back) {
        try expect(forward > 0.95);
        for (poses) |w| try expect(@abs(w.p("LeftUpperArm")[1] - w.p("RightUpperArm")[1]) < 0.06);
        inline for (sides) |side| try expect(poses[144].p(side ++ "Hand")[2] > 0.45);
    } else try expect(@abs(forward) < 0.1 and rotate(hips, m.right)[1] * @as(f64, if (left) 1 else -1) > 0.95);
    try expect(poses[0].p("Hips")[1] >= 0.14 and poses[0].p("Hips")[1] <= 0.2);
    for (poses[240].joints, neutral.joints) |end, rest| try expect(dist(end.p, rest.p) < 1e-5 and @abs(dot(end.q, rest.q)) > 0.99999);
    const planted: f64 = if (stomach) 0.45 else if (back) 0.34 else 0.33;
    for (poses, 0..) |w, i| {
        if (f(i) / 240 >= planted) try expect(@min(@abs(w.sole("Left")), @abs(w.sole("Right"))) < 0.008);
        if (i > 0) for (w.joints, poses[i - 1].joints) |a, b| try expect(dist(a.p, b.p) < 0.05);
    }
    if (stomach) for (poses[48..104]) |w| try expect(@min(w.p("LeftHand")[1], w.p("RightHand")[1]) < 0.065);
    inline for (sides, 0..) |side, i| {
        const free = !back and !stomach and left != (i == 0);
        const release: f64 = if (stomach) (if (i == 0) @as(f64, 0.43) else 0.46) else 0.34;
        const first: usize = if (free) 0 else @intFromFloat(@ceil(240 * (release + 0.11)));
        const wrist = side ++ "Hand";
        const elbow = side ++ "LowerArm";
        for (poses[first..]) |w| try expect(@abs(dot(w.q(wrist), w.q(elbow))) > @cos(std.math.degreesToRadians(@as(f64, 10))));
        if (free) for (poses[120..154]) |w| try expect(w.p(wrist)[1] < w.p(elbow)[1] - 0.07);
        for (poses[170..212]) |w| {
            try expect(w.p(wrist)[1] < w.p(elbow)[1] - 0.09);
            try expect(w.p(side ++ "MiddleDistal")[1] < w.p(wrist)[1] - 0.09);
        }
        if (!free and !back and !stomach) for (poses[48..78]) |w| try expect(w.p(wrist)[1] < 0.065);
        if (back or (stomach and i == 0) or (!stomach and !free)) {
            const contact = if (back) poses[48..70] else poses[24..48];
            for (contact) |w| try expect(w.p(wrist)[1] < 0.065 and dist(w.p(wrist), contact[0].p(wrist)) < 0.01);
        }
    }
}
fn stumble(clip: Clip, poses: []const Pose) !void {
    try expect(clip.duration == 1);
    try hands(poses);
    const prone = poses[120];
    try expect(poses[0].p("Hips")[1] - prone.p("Hips")[1] > 0.58);
    try within(prone.p("Hips")[1], 0.14, 0.19);
    for (poses) |w| try expect(w.p("Head")[1] > 0.17);
    const landing = try clip.at(0.58);
    try expect(landing.p("RightHand")[1] < 0.06 and landing.p("LeftHand")[1] > 0.1);
    try expect(landing.p("RightFoot")[1] - landing.p("LeftFoot")[1] > 0.12);
    inline for (sides, 0..) |side, i| {
        const hand = side ++ "Hand";
        const tip = side ++ "MiddleDistal";
        for (poses[0..40]) |w| try expect(w.p(hand)[1] < w.p("Hips")[1] + 0.075 and w.p(tip)[1] < w.p(hand)[1]);
        for (poses[47..54]) |w| {
            const head = w.p("Head");
            const wrist = w.p(hand);
            try expect(w.p(side ++ "Toes")[1] > 0.13);
            try within((wrist[0] - head[0]) * (if (i == 0) @as(f64, -1) else 1), 0, 0.17);
            try expect(wrist[1] < head[1] and head[1] < w.p(tip)[1] and wrist[2] > head[2] + 0.2);
        }
        try within(prone.p(hand)[1], 0.035, 0.06);
        for (poses[75..]) |w| try expect(dist(w.p(hand), prone.p(hand)) < 0.005);
        try expect(prone.bend(side, "Arm") > 110);
        for (poses) |w| try expect(w.p(side ++ "LowerLeg")[1] > 0.078);
        try within(prone.p(side ++ "Foot")[1], 0.1, 0.15);
    }
}
fn action(clip: Clip, poses: []const Pose) !void {
    const press = eq(clip.name, "button_press");
    try expect(span(poses, "Hips", 2) > @as(f64, if (press) 0.065 else 0.14));
    try expect(span(poses, "Hips", 1) > 0.035 and travel(poses, "LeftHand") > 0.08);
    inline for (sides) |side| {
        var knees: Range = .{};
        for (poses) |w| {
            knees.add(w.bend(side, "Leg"));
            try expect(w.sole(side) > -0.004);
        }
        try expect(knees.span() > 12);
    }
    if (press) {
        var gap: f64 = 1;
        for (poses, 0..) |w, i| {
            const age = f(i) / 120 * 0.4;
            const top = 1.145 - 0.114 * m.clamp((age - 0.075) / 0.045) * m.clamp((0.20 - age) / 0.08);
            const tip = w.p("RightIndexDistal");
            if (std.math.hypot(tip[0], 2.05 - tip[2]) < 1.59) gap = @min(gap, tip[1] - top);
        }
        try within(gap, 0.018, 0.03);
    } else {
        try expect(clip.duration == 0.7 and span(poses, "LeftFoot", 2) > 0.18);
        const hit = try clip.at(0.2 / 0.7);
        const coil = try clip.at(0.1 / 0.7);
        try expect(@abs(hit.sole("Left")) < 0.004);
        inline for (sides, 0..) |side, i| {
            const hand = side ++ "Hand";
            try expect(hit.p(hand)[2] - coil.p(hand)[2] > 0.55);
            try expect(rotate(hit.q(hand), .{ if (i == 0) -1 else 1, 0, 0, 0 })[1] > 0.95);
            try expect(coil.bend(side, "Arm") > 100 and hit.bend(side, "Arm") < 35 and poses[72].bend(side, "Arm") > 80);
        }
        try expect(@abs(hit.p("LeftHand")[2] - hit.p("RightHand")[2]) < 0.03);
    }
}
fn stride(clip: Clip, poses: []const Pose) !void {
    const running = eq(clip.name, "run");
    const male = eq(clip.name, "walk");
    try expect(clip.duration == @as(f64, if (running) 0.5 else 1));
    var head: Range = .{};
    var chest: Range = .{};
    var width: Range = .{};
    var correlation: f64 = 0;
    for (poses, 0..) |w, i| {
        const low = @min(w.sole("Left"), w.sole("Right"));
        chest.add(w.yaw("Chest"));
        head.add(w.yaw("Head"));
        correlation += w.yaw("Chest") * w.yaw("Hips");
        width.add(w.p("RightFoot")[0] - w.p("LeftFoot")[0]);
        if (running) {
            const torso = w.p("Neck") - w.p("Hips");
            try within(m.degrees(torso[2], torso[1]), 28, 32);
            try within(rotate(w.q("Head"), m.forward)[1], -0.5, -0.32);
            try expect(low > -0.004);
        } else try within(low, -0.003, 0.003);
        inline for (sides, 0..) |side, k| {
            const phase = @mod(f(i) / 120 + f(k) * 0.5, 1);
            if (running) {
                if (phase * 12 >= 2 and phase * 12 <= 4) try expect(@abs(w.sole(side)) < 0.004);
            } else if (phase > 0.04 and phase < 0.48) try expect(@abs(w.sole(side)) < 0.003);
        }
    }
    inline for (sides, 0..) |side, k| {
        const hand = side ++ "Hand";
        const elbow = side ++ "LowerArm";
        const shoulder = side ++ "UpperArm";
        const foot = side ++ "Foot";
        const sign: f64 = if (k == 0) -1 else 1;
        var knee: Range = .{};
        var bend: Range = .{};
        var lift: Range = .{};
        var reach: Range = .{};
        for (poses) |w| {
            knee.add(w.bend(side, "Leg"));
            bend.add(w.bend(side, "Arm"));
            const local = rotate(m.inverse(w.q("Chest")), w.p(shoulder) - w.p("Chest"));
            lift.add(local[1]);
            reach.add(local[2]);
            if (running) {
                try within(sign * w.p(hand)[0], 0.12, 0.26);
                try within(sign * w.p(elbow)[0], 0.12, 0.26);
            } else {
                try expect(sign * w.p(hand)[0] > 0.13 and w.p(elbow)[1] - w.p(hand)[1] > 0.06);
            }
        }
        if (running) {
            const split = poses[k * 60];
            try expect(@min(split.sole("Left"), split.sole("Right")) > 0.15);
            try expect(split.p(side ++ "LowerLeg")[2] - split.p(side ++ "UpperLeg")[2] > 0.27);
            try expect(split.p(elbow)[2] < split.p(shoulder)[2] - 0.18 and @abs(split.p(elbow)[1] - split.p(shoulder)[1]) < 0.08);
            const passing = poses[30 + k * 60];
            const folded = poses[90 - k * 60];
            const front = poses[(1 - k) * 60];
            try expect(passing.bend(side, "Leg") < 12 and folded.bend(side, "Leg") > 105 and folded.p(foot)[1] > 0.45);
            try expect(span(poses, hand, 2) > 0.5 and passing.bend(side, "Arm") < 65);
            try expect(passing.p(hand)[1] < passing.p(elbow)[1] - 0.045);
            try expect(front.bend(side, "Arm") > 85 and front.p(hand)[1] > front.p(elbow)[1] + 0.08);
            try expect(reach.span() > 0.045 and lift.span() > 0.02);
        } else {
            try expect(knee.min < 8 and bend.min < 12 and bend.span() > 12);
            try within(knee.max, 55, 70);
            try within(span(poses, foot, 2), 0.6, 0.8);
            try expect(span(poses, foot, 0) < 0.002 and reach.span() > 0.012);
            try within(lift.span(), 0.003, 0.015);
        }
    }
    if (running) try expect(chest.min < -30 and chest.max > 30) else {
        try expect(head.span() < 4 and correlation < 0);
        if (male) {
            try within(span(poses, "LeftHand", 2), 0.5, 0.7);
            try within(chest.span(), 16, 25);
            try expect(width.min > 0.14);
        } else {
            try within(span(poses, "LeftHand", 2), 0.15, 0.36);
            try within(chest.span(), 4, 10);
            try expect(span(poses, "Hips", 0) > 0.045 and width.max < 0.08);
        }
    }
}

fn tackle(clip: Clip) !void {
    try expect(clip.duration == 0.5);
    for (try clip.sample(clip.frames - 1), 0..) |w, i| {
        const torso = w.p("Neck") - w.p("Hips");
        try within(m.degrees(torso[2], torso[1]), 55, 64);
        try within(rotate(w.q("Head"), m.forward)[1], -0.5, -0.2);
        try expect(rotate(w.q("Chest"), .{ 0, 1, 0, 0 })[2] > 0.95);
        inline for (sides) |side| {
            const hand = w.p(side ++ "Hand");
            const shoulder = w.p(side ++ "UpperArm");
            try expect(hand[2] < shoulder[2] - 0.3 and @abs(hand[1] - shoulder[1]) < 0.075);
        }
        const phase = f(i) / f(clip.frames - 1) * 12;
        const low = @min(w.sole("Left"), w.sole("Right"));
        try expect(low > -0.001);
        if (phase >= 3 and phase <= 5) try expect(@abs(w.sole("Left")) < 0.002);
        if (phase >= 9 and phase <= 11) try expect(@abs(w.sole("Right")) < 0.002);
        if ((phase > 0.8 and phase < 1.2) or (phase > 6.8 and phase < 7.2)) try expect(low > 0.1);
    }
    inline for (sides, 0..) |side, k| {
        const w = try clip.at(f(k) / 2);
        const knee = w.p(side ++ "LowerLeg");
        const hip = w.p(side ++ "UpperLeg");
        try expect(knee[2] - hip[2] > 0.26 and hip[1] - knee[1] < 0.13 and w.bend(side, "Leg") > 135);
        try expect((try clip.at(f(k) / 2 + 0.25)).bend(side, "Leg") < 25);
    }
}
pub fn run() !void {
    try m.loadRig();
    const idle = try Clip.load(shared, "idle");
    const neutral = try idle.at(0);
    for ([_]Str{ "recover_stomach", "recover_back", "recover_side_l", "recover_side_r" }) |name|
        try recover(try Clip.load(shared, name), neutral);
    for ([_]Str{ "idle", "run", "shove", "stumble", "tackle", "walk", "walk_f", "button_press", "ride", "throw" }) |name| {
        errdefer t.log("Motion check failed for {s}\n", .{name});
        const dir: Str = if (eq(name, "button_press"))
            "games/quick_tap/assets/animations"
        else if (fs.contains(&.{ "ride", "throw" }, name))
            "games/neon_rash/assets/animations"
        else
            shared;
        const clip = try Clip.load(dir, name);
        try clip.checkKeys();
        const poses = try clip.sample(120);
        if (eq(name, "stumble")) {
            try stumble(clip, poses);
        } else if (eq(name, "shove") or eq(name, "button_press")) {
            try action(clip, poses);
        } else if (fs.contains(&.{ "walk", "walk_f", "run" }, name)) {
            try stride(clip, poses);
        } else if (eq(name, "tackle")) {
            try tackle(clip);
        } else if (eq(name, "idle")) {
            for (try clip.sample(clip.frames - 1)) |w| try expect(@abs(w.sole("Left")) < 0.009 and @abs(w.sole("Right")) < 0.009);
        } else if (eq(name, "throw")) {
            for ([_]Str{ "LeftHand", "LeftFoot", "RightFoot" }) |id| try expect(travel(poses, id) < 0.002);
            try expect(span(poses, "RightHand", 0) > 0.45 and span(poses, "RightHand", 2) > 0.4);
            var yaw: Range = .{};
            for (poses) |w| yaw.add(w.yaw("Chest"));
            try expect(yaw.span() > 40);
        }
    }
    t.log("PASS  Four recoveries, ten full-body motions, clearance, loops and contacts\n", .{});
}
