//! Local-only peers. Keep credentials and profiles in the disposable test root.
const std = @import("std");
const t = @import("support.zig");
const fs = t.fs;
const Str = t.Str;
const Io = std.Io;
const net = Io.net;
const Atomic = std.atomic.Value(bool);

fn now() i64 {
    return Io.Timestamp.now(fs.io, .awake).toMilliseconds();
}
fn socket() !net.Socket {
    const addr: net.IpAddress = .{ .ip4 = .loopback(0) };
    return addr.bind(fs.io, .{ .mode = .dgram, .protocol = .udp });
}

// One guest goes through a bidirectional proxy. The remaining peers use
// direct loopback so their traffic cannot mask a reconnect or private baseline.
const Relay = struct {
    sock: net.Socket,
    host: net.IpAddress,
    blocked: Atomic = .init(false),
    dropped: usize = 0,
    delayed: usize = 0,

    fn pump(self: *Relay) !void {
        const Packet = struct { due: i64, to: net.IpAddress, bytes: []u8 };
        const alloc = std.heap.smp_allocator;
        var queue: std.ArrayList(Packet) = .empty;
        defer {
            for (queue.items) |p| alloc.free(p.bytes);
            queue.deinit(alloc);
        }
        var client: ?net.IpAddress = null;
        var count: usize = 0;
        var buf: [65536]u8 = undefined;
        while (true) {
            const time = now();
            const blocked = self.blocked.load(.acquire);
            var i: usize = 0;
            while (i < queue.items.len) {
                if (!blocked and queue.items[i].due > time) {
                    i += 1;
                    continue;
                }
                const p = queue.orderedRemove(i);
                defer alloc.free(p.bytes);
                if (!blocked) try self.sock.send(fs.io, &p.to, p.bytes);
            }
            const msg = self.sock.receiveTimeout(fs.io, &buf, .{ .duration = .{ .raw = .fromMilliseconds(2), .clock = .awake } }) catch |err| switch (err) {
                error.Timeout => continue,
                else => return err,
            };
            const from_host = msg.from.getPort() == self.host.getPort();
            if (!from_host) client = msg.from;
            const to = if (from_host) client orelse continue else self.host;
            count += 1;
            if (self.blocked.load(.acquire) or (count > 20 and count % 11 == 0)) {
                self.dropped += 1;
                continue;
            }
            const reorder = count > 20 and count % 7 == 0;
            if (reorder) self.delayed += 1;
            try queue.ensureUnusedCapacity(alloc, 1);
            queue.appendAssumeCapacity(.{ .due = now() + @as(i64, if (reorder) 33 else 8), .to = to, .bytes = try alloc.dupe(u8, msg.data) });
        }
    }
};

fn checkApps(logs: [2]Str, reconnect: bool) !void {
    var results: [2][2]Str = undefined;
    for (logs, 0..) |path, seat| {
        const log = try fs.read(path);
        try t.assertText(log, "PASS online application");
        var lines = std.mem.tokenizeAny(u8, log, "\r\n");
        var rounds: usize = 0;
        var identity: ?Str = null;
        var links: usize = 0;
        while (lines.next()) |line| {
            if (fs.starts(line, "ONLINE_LINK state=1 id=")) {
                const id = line["ONLINE_LINK state=1 id=".len..];
                if (fs.eq(id, "0")) continue;
                if (identity) |first| try t.expect(fs.eq(first, id));
                identity = id;
                links += 1;
            }
            if (!fs.starts(line, "ONLINE_RESULT ")) continue;
            try t.expect(rounds < 2);
            try t.assertText(line, t.fmt("run={d} winner=1 ", .{rounds + 1}));
            try t.assertText(line, t.fmt("local={d} count=2 ", .{seat}));
            const prefix = std.mem.find(u8, line, " local=") orelse return error.MissingSlot;
            const suffix = std.mem.find(u8, line, t.fmt(" wins={d} hud=", .{rounds + 1})) orelse return error.IncorrectStandings;
            results[seat][rounds] = t.fmt("{s}{s}", .{ line[0..prefix], line[suffix..] });
            rounds += 1;
        }
        try t.expect(rounds == 2);
        if (seat == 1 and reconnect) {
            try t.assertText(log, "ONLINE_LINK state=2 ");
            try t.expect(links >= 2);
        }
    }
    for (0..2) |i| try t.expect(fs.eq(results[0][i], results[1][i]));
}

fn apps(relay: *Relay, ports: [2]Str, cert: Str, key: Str, reconnect: bool) !void {
    const dir = "build/test-logs/multiplayer";
    try fs.mkdir(dir);
    var logs: [2]Str = undefined;
    var peers: [2]std.process.Child = undefined;
    var started: usize = 0;
    defer for (peers[0..started]) |*p| p.kill(fs.io);
    const Event = union(enum) { exit: std.process.Child.WaitError!std.process.Child.Term, timer: Io.Cancelable!void };
    var buffer: [3]Event = undefined;
    var events = Io.Select(Event).init(fs.io, &buffer);
    defer events.cancelDiscard();
    for ([_]Str{ "host", "join" }, 0..) |role, i| {
        const name = t.fmt("{s}{s}{s}", .{ role, if (reconnect) "-reconnect" else "", if (t.render) "-render" else "" });
        logs[i] = t.fmt("{s}/{s}.log", .{ dir, name });
        const file = try Io.Dir.cwd().createFile(fs.io, logs[i], .{});
        defer file.close(fs.io);
        var env = try t.env.clone(fs.arena);
        defer env.deinit();
        try env.put("LICORNUS_PROFILE", t.join(t.root, name));
        if (reconnect) try env.put("LC_NET_REALTIME", "1");
        if (t.render) {
            const captures = t.join(dir, name);
            try fs.mkdir(captures);
            try env.put("LC_CAPTURE_DIR", try fs.absolute(captures));
        }
        const args = [_]Str{
            t.join(t.out, "app/" ++ t.exe_name), "--players", "20",                                                "--address",             "127.0.0.1",
            "--roots",                           cert,        if (t.render) "--net-test-render" else "--net-test", t.fmt("--{s}", .{role}), "quick_tap",
            "--name",                            role,        "--port",                                            ports[i],                "--cert",
            cert,                                "--key",     key,
        };
        peers[i] = try std.process.spawn(fs.io, .{ .argv = args[0..if (i == 0) args.len else args.len - 4], .environ_map = &env, .stdout = .{ .file = file }, .stderr = .{ .file = file } });
        started += 1;
        try events.concurrent(.exit, std.process.Child.wait, .{ &peers[i], fs.io });
        if (i == 0) try Io.sleep(fs.io, .fromMilliseconds(500), .awake);
    }
    errdefer t.log("Check {s} and {s}\n", .{ logs[0], logs[1] });
    const deadline = now() + 220000;
    var blackout: ?i64 = null;
    var finished: usize = 0;
    try events.concurrent(.timer, Io.sleep, .{ fs.io, .fromMilliseconds(100), .awake });
    while (finished < 2) switch (try events.await()) {
        .exit => |term| {
            const status = try term;
            try t.expect(status == .exited and status.exited == 0);
            finished += 1;
        },
        .timer => |tick| {
            try tick;
            if (now() > deadline) return error.OnlineTimeout;
            if (reconnect and blackout == null and fs.has(try fs.read(logs[1]), "ONLINE_PHASE run=1 phase=3")) {
                blackout = now();
                relay.blocked.store(true, .release);
            }
            if (blackout) |start| if (now() - start >= 6000) {
                relay.blocked.store(false, .release);
            };
            try events.concurrent(.timer, Io.sleep, .{ fs.io, .fromMilliseconds(100), .awake });
        },
    };
    try checkApps(logs, reconnect);
}

pub fn run(step: Str, args: []const Str) !void {
    const cert = t.join(t.root, "cert.pem");
    const key = t.join(t.root, "key.pem");
    _ = try t.run(&.{ "openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "1", "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost,IP:127.0.0.1", "-keyout", key, "-out", cert });
    const live = fs.eq(step, "test-network");
    for (0..2) |i| {
        const reserve = try socket();
        const host = reserve.address;
        const port = t.fmt("{d}", .{host.getPort()});
        reserve.close(fs.io);
        if (fs.eq(step, "test-packets")) {
            for ([_]Str{ "2", "20", "pool", "reordered" }, 0..) |layout, k| {
                const argv = [_]Str{ args[0], cert, key, port, port, if (k < 2) layout else "2", layout };
                t.log("{s}", .{try t.run(argv[0..if (k < 2) 6 else 7])});
            }
            return;
        }
        var relay: Relay = .{ .sock = try socket(), .host = host };
        defer relay.sock.close(fs.io);
        const proxy = t.fmt("{d}", .{relay.sock.address.getPort()});
        var service = try fs.io.concurrent(Relay.pump, .{&relay});
        errdefer _ = service.cancel(fs.io) catch {};
        if (live) {
            t.log("{s}", .{try t.run(&.{ args[i], cert, key, port, proxy })});
        } else try apps(&relay, .{ port, proxy }, cert, key, i == 1);
        service.cancel(fs.io) catch |err| if (err != error.Canceled) return err;
        try t.expect(relay.dropped > 0 and relay.delayed > 0);
        t.log("PASS {s} phase {d} impaired loopback ({d} dropped, {d} delayed)\n", .{ step, i + 1, relay.dropped, relay.delayed });
    }
}
