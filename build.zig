const std = @import("std");
const Platform = @import("tools/common.zig").Platform;
const Build = std.Build;
const assets = @import("tools/assets_build.zig");
const Target = Build.ResolvedTarget;
const Mode = std.builtin.OptimizeMode;
const Compile = Build.Step.Compile;
const Run = Build.Step.Run;
const Str = []const u8;
const flags = &[_]Str{ "-std=c11", "-Wall", "-Wextra", "-Wno-nullability-completeness" };
fn eq(a: Str, b: Str) bool {
    return std.mem.eql(u8, a, b);
}
fn contains(names: []const Str, id: Str) bool {
    for (names) |name| if (eq(name, id)) return true;
    return false;
}

fn files(b: *Build, root: Str, kind: std.Io.File.Kind, suffix: Str) ![]const Str {
    var d = b.build_root.handle.openDir(b.graph.io, root, .{ .iterate = true }) catch |err| {
        if (err == error.FileNotFound and eq(root, "games")) return &.{};
        return err;
    };
    defer d.close(b.graph.io);
    var names: std.ArrayList(Str) = .empty;
    var it = d.iterate();
    while (try it.next(b.graph.io)) |entry| {
        if (entry.kind == kind and std.mem.endsWith(u8, entry.name, suffix))
            try names.append(b.allocator, b.dupe(entry.name));
    }
    std.mem.sort(Str, names.items, {}, struct {
        fn lt(_: void, x: Str, y: Str) bool {
            return std.mem.lessThan(u8, x, y);
        }
    }.lt);
    return names.items;
}

// Keep the SDK requirements on the targets that use them. Pure animation
// checks and 'zig build --help' can run before an SDK has been exported.
fn requireSdk(b: *Build, step: *Build.Step, sdk: Str) void {
    for ([_][2]Str{
        .{ "features.h", "#define FW_HAS_NETWORK 1" },
        .{ "overlays.h", "fw_overlays_t" },
        .{ "ui.h", "fw_ui_scroll_clip" },
        .{ "surface_layer.h", "fw_overlays_t overlays" },
        .{ "snapshot.h", "fw_snapshot_begin" },
        .{ "recovery.h", "fw_recovery_align" },
        .{ "ragdoll.h", "fw_ragdoll_pose_shapes" },
        .{ "audio.h", "fw_audio_load_async" },
        .{ "audio.h", "fw_audio_pause(" },
        .{ "paths.h", "fw_asset_pack_start" },
    }) |feature| {
        const file = b.pathJoin(&.{ sdk, "include/fieldwork", feature[0] });
        const header = std.Io.Dir.cwd().readFileAlloc(b.graph.io, file, b.allocator, .limited(1024 * 1024)) catch "";
        if (std.mem.find(u8, header, feature[1]) == null) {
            const msg = b.fmt("Missing {s} in {s}. Select a matching Fieldwork SDK with -Dsdk or -Dhost-sdk (see README).", .{ feature[1], file });
            step.dependOn(&b.addFail(msg).step);
            return;
        }
    }
}

fn cModule(b: *Build, target: Target, mode: Mode) *Build.Module {
    const m = b.createModule(.{ .target = target, .optimize = mode, .link_libc = true });
    m.addIncludePath(b.path("include"));
    m.linkSystemLibrary("m", .{ .use_pkg_config = .no });
    return m;
}

fn fieldwork(b: *Build, m: *Build.Module, sdk: Str) void {
    const os = m.resolved_target.?.result.os.tag;
    const win = os == .windows;
    m.link_libcpp = true;
    m.addIncludePath(.{ .cwd_relative = b.pathJoin(&.{ sdk, "include" }) });
    for ([_]Str{ "SDL3", "fieldwork", "fieldwork_net", "fieldwork_tls", "fieldwork_voice" }) |lib| {
        const file = if (win) b.fmt("{s}.lib", .{lib}) else b.fmt("lib{s}.a", .{lib});
        const path = b.pathJoin(&.{ sdk, "lib", file });
        if (eq(lib, "fieldwork_voice")) b.build_root.handle.access(b.graph.io, path, .{}) catch continue;
        m.addObjectFile(.{ .cwd_relative = path });
    }
    if (os == .macos) {
        // Match the frameworks of the static SDL3 build in the Fieldwork SDK.
        for ([_]Str{
            "CoreMedia",  "CoreVideo",    "Cocoa",        "IOKit",      "ForceFeedback",  "Carbon",
            "CoreAudio",  "AudioToolbox", "AVFoundation", "Foundation", "GameController", "Metal",
            "QuartzCore",
        }) |name| m.linkFramework(name, .{});
        m.linkFramework("UniformTypeIdentifiers", .{ .weak = true });
        m.linkFramework("CoreHaptics", .{ .weak = true });
        return;
    }
    const system: []const Str = if (win) &.{
        "ws2_32",
        "bcrypt",
        "ole32",
        "version",
        "imm32",
        "gdi32",
        "winmm",
        "setupapi",
        "shell32",
        "oleaut32",
        "uuid",
        "advapi32",
        "user32",
        "cfgmgr32",
        "dinput8",
    } else &.{ "dl", "pthread" };
    for (system) |name| m.linkSystemLibrary(name, .{ .use_pkg_config = .no });
}

fn checker(b: *Build, target: Target, sdk: Str) *Compile {
    const m = cModule(b, target, .ReleaseFast);
    fieldwork(b, m, sdk);
    m.addCSourceFiles(.{ .files = &.{ "tools/check.c", "src/animation.c", "src/model_export.c", "src/manifest.c", "src/face.c", "src/palette.c", "src/decals.c" }, .flags = flags });
    const check = b.addExecutable(.{ .name = "check", .root_module = m });
    requireSdk(b, &check.step, sdk);
    return check;
}

fn tool(b: *Build, target: Target, name: Str, source: Str) *Compile {
    return b.addExecutable(.{ .name = name, .root_module = b.createModule(.{
        .root_source_file = b.path(source),
        .target = target,
        .optimize = .ReleaseSafe,
        .strip = true,
    }) });
}

const TextureProfile = enum { auto, off, astc, bc7 };
const Config = struct {
    target: Target,
    platform: Platform,
    shader_compiler: Str,
    sdk: Str,
    host_sdk: Str,
    external: []const Str,
    native_check: *Compile,
    sdk_check: *Compile,
    packager: *Compile,
    stager: *Compile,
    generator: *Compile,
    out: ?Str,
    use_pack: bool,
    source_zip: Build.LazyPath,
    textures: TextureProfile,
    python: Str,

    fn output(c: Config, b: *Build, mode: Mode) Str {
        return c.out orelse b.fmt("build/{s}{s}", .{ @tagName(c.platform), if (mode == .Debug) @as(Str, "") else "-release" });
    }

    fn snapshots(c: Config, b: *Build, mode: Mode, source: Build.LazyPath, symbol: Str, entry: ?Str) Build.LazyPath {
        const translate = b.addTranslateC(.{ .root_source_file = source, .target = c.target, .optimize = mode });
        translate.addIncludePath(b.path("include"));
        if (mode != .Debug) translate.defineCMacro("LC_RELEASE", "1");
        if (eq(symbol, "-")) {
            translate.addIncludePath(.{ .cwd_relative = b.pathJoin(&.{ c.sdk, "include" }) });
        } else if (entry) |name| translate.defineCMacro("LC_ENTRY", name) else translate.defineCMacro("LC_PACKAGE", "1");
        const run = b.addRunArtifact(c.generator);
        run.addArg(b.graph.zig_exe);
        const tools: Build.LazyPath = .{ .cwd_relative = b.pathJoin(&.{ c.host_sdk, "tools/zig" }) };
        run.addFileArg(tools.path(b, "world_generate.zig"));
        run.addFileInput(tools.path(b, "reflect_common.zig"));
        run.addFileArg(source);
        run.addFileArg(translate.getOutput());
        run.addArg(symbol);
        return run.addOutputDirectoryArg("snapshot");
    }

    // Decide before creating the Run step. The chosen profile is part of
    // its cache key, even when build dependencies change between runs.
    fn textureProfile(c: Config, b: *Build, mode: Mode) !TextureProfile {
        if (mode == .Debug or !c.use_pack or c.textures == .off) return .off;
        for ([_]Str{ c.host_sdk, c.sdk }) |sdk| {
            const cooker = b.pathJoin(&.{ sdk, "tools/fieldwork_textures.py" });
            std.Io.Dir.cwd().access(b.graph.io, cooker, .{}) catch {
                if (c.textures == .auto) return .off;
                std.log.err("GPU textures require an updated Fieldwork SDK at {s}", .{sdk});
                return error.MissingTextureSdk;
            };
        }
        if (c.textures != .auto) return c.textures;
        const astc = c.platform == .@"macos-arm64";
        const encoder = if (astc) @as(Str, "astc_encoder") else "ispc_texcomp";
        const probe = "import importlib.util as u, sys; sys.exit(any(u.find_spec(m) is None for m in sys.argv[1:]))";
        var code: u8 = undefined;
        _ = b.runAllowFail(&.{ c.python, "-B", "-c", probe, "PIL", "numpy", encoder }, &code, .ignore) catch return .off;
        return if (astc) .astc else .bc7;
    }

    fn product(c: Config, b: *Build, mode: Mode, checks: ?*Build.Step, compress: ?*Run) !*Run {
        const m = cModule(b, c.target, mode);
        fieldwork(b, m, c.sdk);
        m.addIncludePath(c.snapshots(b, mode, b.path("src/network_state.h"), "-", null));
        if (mode != .Debug) m.addCMacro("LC_RELEASE", "1");
        m.addCSourceFiles(.{ .root = b.path("src"), .files = try files(b, "src", .file, ".c"), .flags = flags });
        const host = b.addExecutable(.{ .name = "licornus", .root_module = m });
        requireSdk(b, &host.step, c.sdk);
        const stage = b.addRunArtifact(c.stager);
        stage.addArgs(&.{ "stage", c.output(b, mode), @tagName(c.platform), if (mode == .Debug) "dev" else "release", c.sdk, c.host_sdk });
        stage.addArtifactArg(c.native_check);
        stage.addArtifactArg(c.sdk_check);
        stage.addArtifactArg(c.packager);
        stage.addArtifactArg(host);
        stage.addArg(c.shader_compiler);

        // These two branches have no dependency on the game executables.
        const sdk_path: Build.LazyPath = .{ .cwd_relative = c.host_sdk };
        const prepare = b.addRunArtifact(c.stager);
        prepare.addArgs(&.{ "prepare-assets", if (mode == .Debug) "dev" else "release" });
        prepare.addArtifactArg(c.native_check);
        const prepared = prepare.addOutputDirectoryArg("prepared");
        const profile = try c.textureProfile(b, mode);
        prepare.addArg(@tagName(profile));
        if (profile != .off) {
            prepare.addArg(c.python);
            prepare.addFileArg(b.path("tools/texture_pack.py"));
            prepare.addFileArg(sdk_path.path(b, "tools/fieldwork_textures.py"));
            prepare.addArg(b.cache_root.join(b.allocator, &.{"texture-blocks"}) catch @panic("OOM"));
        }
        try assets.track(b, prepare, "assets");
        const finish = assets.pack(b, sdk_path, "Finalize validated assets");
        const pack = assets.output(finish, "assets.zip");
        finish.addArg("--reuse");
        finish.addFileArg(c.source_zip);
        finish.addArg("assets");
        finish.addDirectoryArg(prepared.path(b, "assets"));
        if (c.use_pack) stage.addFileArg(pack) else stage.addArg("-");
        stage.addDirectoryArg(prepared);

        // Discover only the fields needed to plan compilation. The native checker
        // owns manifest validation, asset resolution and the runtime contract.
        var catalog: std.Io.Writer.Allocating = .init(b.allocator);
        try catalog.writer.print("#define PLATFORM \"{s}\"\n#define LIBRARY \"{s}\"\n", .{ @tagName(c.platform), c.platform.library() });
        var rows: std.Io.Writer.Allocating = .init(b.allocator);
        var studio: ?Str = null;
        for (try files(b, "games", .directory, "")) |id| {
            const manifest = b.fmt("games/{s}/game.json", .{id});
            const raw = b.build_root.handle.readFileAlloc(b.graph.io, manifest, b.allocator, .limited(1024 * 1024)) catch |err| switch (err) {
                error.FileNotFound => continue,
                else => return err,
            };
            const meta = std.json.parseFromSliceLeaky(struct { id: Str, distribution: Str, role: Str = "game" }, b.allocator, raw, .{ .ignore_unknown_fields = true }) catch |err| {
                std.log.err("{s}: {t}", .{ manifest, err });
                return err;
            };
            if (!eq(meta.id, id) or std.mem.findNone(u8, id, "abcdefghijklmnopqrstuvwxyz0123456789_") != null) {
                std.log.err("{s}: invalid or mismatched game ID", .{manifest});
                return error.InvalidGame;
            }
            // Compile each game with the public include directory alone.
            const module = cModule(b, c.target, mode);
            if (mode != .Debug) module.addCMacro("LC_RELEASE", "1");
            const dynamic = eq(meta.distribution, "package") or contains(c.external, id);
            if (!dynamic) {
                const root = b.fmt("games/{s}/assets", .{id});
                const prefix = b.fmt("bundled/{s}/assets", .{id});
                prepare.addArg(id);
                prepare.addFileInput(b.path(manifest));
                if (b.build_root.handle.access(b.graph.io, root, .{})) |_| {
                    if (compress) |job| try assets.source(b, job, prefix, root);
                    try assets.track(b, prepare, root);
                } else |err| if (err != error.FileNotFound) return err;
                finish.addArg(prefix);
                finish.addDirectoryArg(prepared.path(b, prefix));
            }
            const entry = b.fmt("lc_entry_{s}", .{id});
            const symbol: Str = if (dynamic) "licornus_network_snapshot" else b.fmt("{s}_snapshot", .{entry});
            const unit = b.path(b.fmt("games/{s}/game.c", .{id}));
            const generated = c.snapshots(b, mode, unit, symbol, if (dynamic) null else entry);
            module.addCSourceFile(.{ .file = generated.path(b, "game_snapshot.c"), .flags = flags });
            if (checks) |group| {
                const test_mod = cModule(b, c.target, .Debug);
                test_mod.addIncludePath(generated);
                test_mod.addCMacro("LC_TEST_GAME", b.fmt("\"{s}\"", .{id}));
                if (mode != .Debug) test_mod.addCMacro("LC_RELEASE", "1");
                if (dynamic) {
                    test_mod.addCMacro("LC_PACKAGE", "1");
                } else {
                    test_mod.addCMacro("LC_ENTRY", entry);
                    test_mod.addCSourceFile(.{ .file = b.path("src/runtime.c"), .flags = flags });
                }
                test_mod.addCSourceFile(.{ .file = b.path("tests/snapshots.c"), .flags = &.{"-std=c11"} });
                const verify = b.addRunArtifact(b.addExecutable(.{ .name = b.fmt("snapshot_{s}", .{id}), .root_module = test_mod }));
                offscreen(verify);
                group.dependOn(&verify.step);
            }
            stage.addArg(id);
            if (dynamic) {
                module.addCMacro("LC_PACKAGE", "1");
                const lib = b.addLibrary(.{ .name = id, .root_module = module, .linkage = .dynamic });
                lib.linker_allow_shlib_undefined = false;
                stage.addArtifactArg(lib);
            } else {
                const is_studio = eq(meta.distribution, "studio") or eq(meta.role, "studio");
                if (is_studio) {
                    if (studio) |previous| {
                        std.log.err("Only one Model Studio game can be bundled: {s}, {s}", .{ previous, id });
                        return error.DuplicateStudio;
                    }
                    studio = id;
                }
                stage.addArg("-");
                module.addCMacro("LC_ENTRY", entry);
                m.addObject(b.addObject(.{ .name = id, .root_module = module }));
                try catalog.writer.print("extern const LcGame *lc_entry_{s}(const LcHost*);\n", .{id});
                try catalog.writer.print("extern size_t {s}(const void*, bool (*)(void*,const void*,size_t), void*);\n", .{symbol});
                try rows.writer.print("{{\"{s}\",{s},{},{s}}},\n", .{ id, entry, is_studio, symbol });
            }
        }
        try catalog.writer.print("static const Built built[]={{\n{s}{{NULL,NULL,false,NULL}}}};\n", .{rows.written()});
        const generated = b.addWriteFiles();
        _ = generated.add("catalog.inc", catalog.written());
        m.addIncludePath(generated.getDirectory());
        stage.has_side_effects = true;
        return stage;
    }
};

fn offscreen(run: *Run) void {
    run.has_side_effects = true;
    run.setEnvironmentVariable("FW_TEST_OFFSCREEN", "1");
    run.setEnvironmentVariable("SDL_AUDIO_DRIVER", "dummy");
}

fn ruleTest(b: *Build, group: *Build.Step, name: Str, sources: []const Str, sdk: ?Str) void {
    // Use debug C compilation even for a release host so assert() stays active.
    const m = cModule(b, b.graph.host, .Debug);
    if (sdk) |dir| m.addIncludePath(.{ .cwd_relative = b.pathJoin(&.{ dir, "include" }) });
    m.addCSourceFiles(.{ .files = sources, .flags = &.{"-std=c11"} });
    const run = b.addRunArtifact(b.addExecutable(.{ .name = name, .root_module = m }));
    offscreen(run);
    group.dependOn(&run.step);
}

fn rules(b: *Build, sdk: Str) !*Build.Step {
    const group = b.step("test-rules", "Check host components and discovered game rules");
    for ([_]Str{ "pregame", "audio", "replay_scene", "controller", "network_codec" }) |name| {
        const source = if (eq(name, "controller")) "src/runtime.c" else b.fmt("src/{s}.c", .{name});
        ruleTest(b, group, name, &.{ source, b.fmt("tests/{s}.c", .{name}) }, if (eq(name, "audio")) sdk else null);
    }
    for (try files(b, "games", .directory, "")) |id| {
        const unit = b.fmt("games/{s}/tests.c", .{id});
        b.build_root.handle.access(b.graph.io, unit, .{}) catch |err| switch (err) {
            error.FileNotFound => continue,
            else => return err,
        };
        ruleTest(b, group, b.fmt("rules_{s}", .{id}), &.{ "src/runtime.c", unit }, null);
    }
    return group;
}

fn defaultSdk(os: std.Target.Os.Tag) Str {
    return switch (os) {
        .macos => "build/fw-integrated-macos/engine",
        .windows => "build/fw-integrated-windows/engine",
        .linux => "build/fw-integrated-linux/engine",
        else => unreachable,
    };
}

pub fn build(b: *Build) !void {
    const target = b.standardTargetOptions(.{});
    const native = b.graph.host;
    const mode = b.standardOptimizeOption(.{});
    const platform = try Platform.fromTarget(target.result);
    const host = try Platform.fromTarget(native.result);
    const cross = platform != host;
    const env = b.graph.environ_map;
    const local = env.get("FIELDWORK_SDK") orelse defaultSdk(native.result.os.tag);
    const target_sdk = if (platform == .@"windows-x64") env.get("FIELDWORK_WINDOWS_SDK") else null;
    const sdk = b.option(Str, "sdk", "Target Fieldwork SDK (engine directory)") orelse
        if (cross) target_sdk orelse defaultSdk(target.result.os.tag) else local;
    const host_sdk = b.option(Str, "host-sdk", "Native SDK for checker and snapshot tools") orelse if (cross) local else sdk;
    // Fieldwork fixes the output format when compiling its host shader tool.
    const shader_name = b.fmt("fieldwork-shader{s}", .{native.result.exeFileExt()});
    const shader_compiler = b.option(Str, "shader-compiler", "Host Fieldwork shader compiler for the target GPU format") orelse
        if (eq(platform.shaderExt(), host.shaderExt()))
            b.pathJoin(&.{ host_sdk, "tools", shader_name })
        else
            b.pathJoin(&.{ std.fs.path.dirname(sdk) orelse ".", "bin", shader_name });
    const check = checker(b, native, host_sdk);
    const pack = tool(b, native, "package", "tools/package.zig");
    const stager = tool(b, native, "stage", "tools/stage.zig");
    const package_target = if (cross) tool(b, target, "package", "tools/package.zig") else pack;
    const pack_module = b.createModule(.{ .root_source_file = .{ .cwd_relative = b.pathJoin(&.{ host_sdk, "tools/zig/asset_pack.zig" }) } });
    pack.root_module.addImport("asset_pack", pack_module);
    if (cross) package_target.root_module.addImport("asset_pack", pack_module);
    // Debug, release and packaging share the same source compression job.
    const compress = assets.pack(b, .{ .cwd_relative = host_sdk }, "Compress source assets");
    // Stage reports source duplicates across all games, including those
    // outside the ZIP. Keep the narrower packer report in the build cache.
    const source_zip = compress.addOutputFileArg("source.zip");
    compress.addArg("--warnings");
    _ = compress.addOutputFileArg("asset-warnings.txt");
    try assets.source(b, compress, "assets", "assets");
    const c: Config = .{
        .source_zip = source_zip,
        .textures = b.option(TextureProfile, "textures", "Release GPU textures: auto, off, astc, bc7") orelse .auto,
        .python = b.option(Str, "texture-python", "Python with the offline texture encoders") orelse "python3",
        .use_pack = b.option(bool, "packed", "Ship game data in assets.zip") orelse true,
        .target = target,
        .platform = platform,
        .shader_compiler = shader_compiler,
        .sdk = sdk,
        .host_sdk = host_sdk,
        .out = b.option(Str, "out", "Generated product directory"),
        .external = b.option([]const Str, "external", "Package a bundled game separately (repeatable)") orelse &.{},
        .native_check = check,
        .sdk_check = if (cross) checker(b, target, sdk) else check,
        .packager = package_target,
        .stager = stager,
        .generator = tool(b, native, "snapshots", "tools/snapshots.zig"),
    };
    const fields = b.step("test-snapshot-fields", "Check each game snapshot field without launching the host");
    const product = try c.product(b, mode, fields, compress);
    b.getInstallStep().dependOn(&product.step);
    const launch = b.addSystemCommand(&.{b.pathFromRoot(b.fmt("{s}/app/licornus{s}", .{ c.output(b, mode), target.result.exeFileExt() }))});
    launch.step.dependOn(&product.step);
    if (b.args) |args| launch.addArgs(args);
    b.step("run", "Build and launch Licornus").dependOn(&launch.step);

    const game = b.option(Str, "game", "Single game ID to package from source") orelse "";
    const game_out = b.option(Str, "game-out", "Destination for a single game") orelse b.fmt("build/games/{s}", .{@tagName(platform)});
    const single_step = b.step("game", "Build one game with -Dgame=<id>");
    if (game.len > 0 and std.mem.findNone(u8, game, "abcdefghijklmnopqrstuvwxyz0123456789_") == null) {
        const id = game;
        const single = b.addRunArtifact(pack);
        single.addArgs(&.{ b.fmt("games/{s}", .{id}), "--source", "--zig", b.graph.zig_exe, "--check" });
        single.addArtifactArg(check);
        single.addArgs(&.{ "--out", game_out, "--scanner", b.pathJoin(&.{ host_sdk, "tools/zig" }) });
        if (cross) single.addArgs(&.{ "--target", @tagName(platform) });
        single_step.dependOn(&single.step);
    } else single_step.dependOn(&b.addFail("Supply a game ID, e.g. zig build game -Dgame=neon_rash").step);

    const release = if (mode == .Debug) try c.product(b, .ReleaseFast, null, null) else product;
    const archive = b.addRunArtifact(stager);
    archive.addArgs(&.{ "archive", c.output(b, .ReleaseFast), @tagName(platform) });
    archive.step.dependOn(&release.step);
    b.step("package", "Build a release and create app, SDK and game ZIPs").dependOn(&archive.step);
    const zip_tests = b.addRunArtifact(b.addTest(.{ .root_module = b.createModule(.{
        .root_source_file = b.path("tools/archives.zig"),
        .target = native,
        .optimize = .Debug,
    }) }));
    const unit_tests = try rules(b, host_sdk);
    const runner = b.addExecutable(.{ .name = "licornus-tests", .root_module = b.createModule(.{
        .root_source_file = b.path("tests/runner.zig"),
        .target = native,
        .optimize = .Debug,
    }) });
    runner.root_module.addImport("common", b.createModule(.{ .root_source_file = b.path("tools/common.zig") }));
    const render = b.option(bool, "render", "Include offscreen render checks") orelse false;
    const capture = b.option(Str, "capture", "Pregame screenshot directory") orelse "";
    const art = b.option(usize, "art", "Additional Studio libraries to measure") orelse 0;
    const populate = b.option(bool, "populate", "Measure a full 400-game catalog") orelse false;
    for ([_][2]Str{
        .{ "test", "Run the native reference suite" },
        .{ "test-network", "Check impaired loopback, private state and 20-seat rounds" },
        .{ "test-packets", "Measure replication for 2 and 20 participants" },
        .{ "test-online", "Exercise two applications through rematch and reconnect" },
        .{ "test-snapshots", "Check every game state field and the installed encoder" },
        .{ "test-reference", "Check the reference lineup and host interactions" },
        .{ "test-render", "Run only offscreen reference rendering checks" },
        .{ "test-pregame", "Run tutorial, input, synchronization and practice fixtures" },
        .{ "test-conformance", "Exercise SDK compatibility, assets and native packages" },
        .{ "test-archives", "Extract releases and test guide examples on native hosts" },
        .{ "test-discovery", "Rebuild disposable source trees with different games" },
        .{ "test-animations", "Check authored motion and contacts" },
        .{ "test-export", "Verify wardrobe parts and cumulative GLB exports" },
        .{ "profile", "Profile a scripted playtest with -- tank_rumble or -- frontline_arcade" },
        .{ "measure", "Measure the offscreen runtime and catalog" },
    }) |desc| {
        const name = desc[0];
        const test_run = b.addRunArtifact(runner);
        const zip = eq(name, "test-archives");
        test_run.addArgs(&.{
            name,
            c.output(b, if (zip) .ReleaseFast else mode),
            host_sdk,
            b.graph.zig_exe,
            if (render) "render" else "headless",
            if (mode == .Debug) "dev" else "release",
            @tagName(platform),
        });
        if (eq(name, "test-network") or eq(name, "test-packets")) {
            for ([_]Str{ "network_live", "online_live", "online_packets" }) |unit| {
                if (eq(name, "test-packets") != eq(unit, "online_packets")) continue;
                const mod = cModule(b, native, .Debug);
                fieldwork(b, mod, host_sdk);
                mod.addCSourceFiles(.{ .files = &.{ "src/network.c", "src/network_codec.c", b.fmt("tests/{s}.c", .{unit}) }, .flags = flags });
                if (!eq(unit, "network_live")) mod.addCSourceFiles(.{ .files = &.{ "src/online.c", "src/pregame.c", "src/runtime.c" }, .flags = flags });
                const bin = b.addExecutable(.{ .name = unit, .root_module = mod });
                requireSdk(b, &bin.step, host_sdk);
                test_run.addArtifactArg(bin);
            }
        } else if (eq(name, "test-export")) {
            for ([_]Str{ "model_export", "faces" }) |unit| {
                const mod = cModule(b, native, .Debug);
                mod.addIncludePath(b.path("src"));
                fieldwork(b, mod, host_sdk);
                const sources: []const Str = if (eq(unit, "faces")) &.{
                    "tests/faces.c",
                    "src/face.c",
                    "src/palette.c",
                } else &.{
                    "tests/model_export.c",
                    "src/model_export.c",
                    "src/animation.c",
                };
                mod.addCSourceFiles(.{ .files = sources, .flags = flags });
                test_run.addArtifactArg(b.addExecutable(.{ .name = unit, .root_module = mod }));
            }
        } else if (zip) {
            test_run.step.dependOn(&archive.step);
            test_run.step.dependOn(&zip_tests.step);
        } else if (!contains(&.{ "test-discovery", "test-animations" }, name)) {
            test_run.step.dependOn(&product.step);
        }
        if (eq(name, "profile")) {
            if (b.args) |args| test_run.addArgs(args);
        } else if (eq(name, "measure")) test_run.addArgs(&.{ b.fmt("{d}", .{art}), if (populate) "populate" else "normal" }) else test_run.addArg(capture);
        offscreen(test_run);
        const group = b.step(name, desc[1]);
        group.dependOn(&test_run.step);
        if (eq(name, "test-snapshots") or eq(name, "test")) group.dependOn(fields);
        if (eq(name, "test")) group.dependOn(unit_tests);
    }

    // Optional Unity expression importer generates only the input table.
    const face_table = b.option(Str, "expressions", "Directory containing generated expressions.inc") orelse "build";
    const face_mod = cModule(b, native, .ReleaseFast);
    face_mod.addIncludePath(b.path("src"));
    face_mod.addIncludePath(.{ .cwd_relative = face_table });
    fieldwork(b, face_mod, host_sdk);
    face_mod.addCSourceFiles(.{ .files = &.{ "tools/face_bake.c", "src/face.c", "src/palette.c" }, .flags = flags });
    const bake = b.addRunArtifact(b.addExecutable(.{ .name = "face_bake", .root_module = face_mod }));
    if (b.args) |args| bake.addArgs(args);
    b.step("bake-faces", "Bake a generated Unity expression table").dependOn(&bake.step);
}
