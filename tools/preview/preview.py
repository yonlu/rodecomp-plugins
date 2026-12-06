"""Live preview of a plugin's window, outside the game (see README.md next to this file).

    python tools/preview/preview.py --client <client folder> --toolchain <dir> [--plugin TalentTree]

Builds build/preview/Preview-<n>.exe and keeps it open: a window with the game's screen in it, on which the plugin's
window is drawn as the client draws it. Save a source file of the plugin and the preview is rebuilt and replaced in
place, one or two seconds later, in the state it was in. A build error is shown in the preview, which keeps showing
the last good build. --client and --toolchain are remembered (build/preview/client.txt, toolchain.txt).

What runs in the preview is the plugin's own code and the game's own UI code:
  - the sources of the plugin and of the plugins it depends on, compiled with the flags scripts/build.py uses;
  - the objects of rodecomp's exe build named in game-objects.txt (windows, buttons, text, fonts, bitmaps, archives),
    the same machine code as in Ragexe.exe;
  - host/*.cpp: the part of the game above those objects that a window needs (a screen to draw on, mouse input, the
    plugin host's hooks and settings) and a stand-in for each game function they call that must answer something.
Everything else those objects reference is generated here (stubs.cpp): a function that reports its name and stops the
action that reached it (a destructor reports and is skipped), and for a global, storage with the bytes the exe starts
with. A function or global of the game that the plugin starts to use is therefore never a link error: the preview
says which one it reached, and the object that defines it is added to game-objects.txt, or a stand-in to host/Game.cpp.

Needs what a plugin build needs: rodecomp's exe built (rodecomp/build/exe) and the plugin exe (build/exe), since the
names of private members and the start values of globals are read from its Ragexe.def, Ragexe.globals and Ragexe.exe.

    --build-only     build and exit (no window)
    --shot FILE      build, run the --run lines, draw once, write FILE (.png or .bmp) and exit
    --run TEXT       line to run at start (repeatable): a chat line as typed in the game, or one of the preview's own
                     (!job N, !move X Y, !click X Y, !rclick X Y, !drag X Y X Y, !wait MS); default: the plugin's Command
    --set KEY=VALUE  a setting of the plugin other than its default (repeatable)
    --screen WxH     size of the game's screen (default 1024x768)
    --backdrop FILE  a .bmp of the screen's size drawn under the windows, to see them over a capture of the game
    --job N          the character's job id (default 7, Knight)
"""

import argparse
import contextlib
import hashlib
import io
import json
import os
import pickle
import re
import struct
import subprocess
import sys
import time
import zlib
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(ROOT / "scripts"))
import build as plugin_build  # noqa: E402  (also puts rodecomp/scripts/exe on sys.path)
import build_exe  # noqa: E402
import relsig  # noqa: E402

RODECOMP = ROOT / "rodecomp"
GAME_OBJECTS = RODECOMP / "build" / "exe"
PLUGIN_EXE = ROOT / "build" / "exe"
HOST = HERE / "host"
UNRESOLVED = re.compile(r'unresolved external symbol (?:"[^"]*" \(([^)\s]+)\)|(\S+))')
MAX_GLOBAL = 1 << 20
# Exit code of a preview that asks to be started afresh (F5).
RESTART = 10


class BuildFailed(Exception):
    pass


def run_captured(function, *args):
    """function(*args) of scripts/build.py, which prints and sys.exit()s: its output, and BuildFailed instead."""
    output = io.StringIO()
    try:
        with contextlib.redirect_stdout(output):
            result = function(*args)
    except SystemExit as error:
        raise BuildFailed((output.getvalue() + "\n" + str(error.code or "")).strip()) from None
    if output.getvalue().strip():
        print(output.getvalue().strip(), flush=True)
    return result


def object_symbols(tc, objects, cache_path: Path) -> dict:
    """object -> (defined names, {undefined name: is_function}), from dumpbin /symbols; cached by size and time."""
    cache = pickle.loads(cache_path.read_bytes()) if cache_path.exists() else {}
    stamps = {str(o): (o.stat().st_size, o.stat().st_mtime_ns) for o in objects}
    stale = [o for o in objects if cache.get(str(o), (None,))[0] != stamps[str(o)]]
    for start in range(0, len(stale), 30):
        batch = stale[start:start + 30]
        result = tc.run("dumpbin.exe", ["/nologo", "/symbols", *map(tc.path, batch)])
        if result.returncode != 0:
            raise BuildFailed(result.stdout)
        current = None
        for line in result.stdout.splitlines():
            if line.startswith("Dump of file "):
                current = line[len("Dump of file "):].strip()
                cache[current] = (stamps[current], set(), {})
                continue
            if "| " not in line or current is None:
                continue
            head, name = line.split("| ", 1)
            name = name.split(" ", 1)[0]
            if " External " not in head:
                continue
            if " UNDEF " in head:
                cache[current][2][name] = "()" in head
            else:
                cache[current][1].add(name)
    if stale:
        cache_path.write_bytes(pickle.dumps(cache))
    return {o: cache[str(o)][1:] for o in objects}


class ExeImage:
    """The plugin exe as the source of what a global holds before the game's code runs."""

    def __init__(self, directory: Path):
        self.addresses = {}
        for line in (directory / "Ragexe.globals").read_text(encoding="ascii").splitlines():
            address, name = line.split(" ", 1)
            self.addresses[name] = int(address, 16)
        self.sorted = sorted(set(self.addresses.values()))
        self.by_address = {}
        for name, address in self.addresses.items():
            self.by_address.setdefault(address, []).append(name)
        # Ragexe.def: `public-form name=real name` for each private or protected function.
        self.function_aliases = {}
        for line in (directory / "Ragexe.def").read_text(encoding="ascii").splitlines():
            if "=" in line and line.startswith("?"):
                alias, target = line.split("=", 1)
                self.function_aliases[alias] = target
        data = (directory / "Ragexe.exe").read_bytes()
        pe = struct.unpack_from("<I", data, 0x3C)[0]
        count = struct.unpack_from("<H", data, pe + 6)[0]
        optional = struct.unpack_from("<H", data, pe + 20)[0]
        self.base = struct.unpack_from("<I", data, pe + 24 + 28)[0]
        self.sections = []
        for index in range(count):
            header = pe + 24 + optional + index * 40
            virtual_size, rva, raw_size, raw = struct.unpack_from("<IIII", data, header + 8)
            self.sections.append((self.base + rva, virtual_size, data[raw:raw + min(raw_size, virtual_size)]))

    def extent(self, name: str) -> bytes | None:
        """The bytes of the global from its address to the next global's, or None for a name the exe has not."""
        address = self.addresses.get(name)
        if address is None:
            return None
        following = [a for a in self.sorted[self.sorted.index(address) + 1:][:1]]
        for start, size, content in self.sections:
            if start <= address < start + size:
                end = min(following[0] if following else start + size, start + size, address + MAX_GLOBAL)
                held = content[address - start:end - start]
                return held + bytes(end - address - len(held))
        return None


def write_stubs(names: dict, image: ExeImage, defined: set, directory: Path):
    """stubs.cpp and stubs.rsp for the unresolved `names` ({name: is_function}): /ALTERNATENAME gives each the
    private or protected member it is the public form of, a function that reports it, or storage for a global."""
    lines = ['// Generated by tools/preview/preview.py. Do not edit.',
             'extern "C" void __cdecl PreviewMissing(const char* decorated);',
             'extern "C" void __cdecl PreviewSkipped(const char* decorated);']
    options = []
    for index, (name, is_function) in enumerate(sorted(names.items())):
        target = image.function_aliases.get(name)
        if target is None and name in image.addresses:
            target = next((other for other in image.by_address[image.addresses[name]] if other in defined), None)
        if target in defined:
            options.append(f"/ALTERNATENAME:{name}={target}")
            continue
        content = None if is_function else image.extent(name)
        if content is None:
            # A destructor cannot be left by an exception and takes nothing from the stack: it is skipped instead.
            report = "PreviewSkipped" if name.startswith("??1") else "PreviewMissing"
            lines.append(f'extern "C" void stub_{index}() {{ {report}("{name}"); }}')
            options.append(f"/ALTERNATENAME:{name}=_stub_{index}")
            continue
        used = content.rstrip(b"\0")
        initial = " = {" + ",".join(map(str, used)) + "}" if used else ""
        # In a block: `extern "C" T name;` on its own would only declare it.
        lines.append(f'extern "C" {{ __declspec(align(16)) unsigned char data_{index}[{max(len(content), 4)}]{initial}; }}')
        options.append(f"/ALTERNATENAME:{name}=_data_{index}")
    (directory / "stubs.cpp").write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")
    (directory / "stubs.rsp").write_text("\n".join(options) + "\n", encoding="ascii", newline="\n")


class Builder:
    def __init__(self, args):
        self.out = ROOT / "build" / "preview"
        self.out.mkdir(parents=True, exist_ok=True)
        remembered = self.out / "toolchain.txt"
        toolchain = args.toolchain or (remembered.read_text(encoding="utf-8").strip() if remembered.exists() else None)
        try:
            self.tc = build_exe.find_toolchain(toolchain)
        except build_exe.ToolchainNotFound as error:
            sys.exit(str(error))
        if args.toolchain:
            remembered.write_text(args.toolchain, encoding="utf-8")
        config = json.loads((RODECOMP / "data" / "compile.json").read_text(encoding="utf-8"))
        self.env = dict(self.tc.env)
        for key, value in config["env"].items():
            self.env[key] = self.tc.expand(value)
        self.tc.env["LIB"] = self.tc.lib_env()
        self.flags = plugin_build.compile_flags(self.tc, config)
        # The plugin and the plugins it depends on, dependencies first: all are compiled into the preview.
        self.plugins = self.find_plugins(args.plugin)
        self.plugin = self.plugins[-1]
        self.exe = None
        for needed in (PLUGIN_EXE / "Ragexe.def", PLUGIN_EXE / "Ragexe.globals", PLUGIN_EXE / "Ragexe.exe"):
            if not needed.exists():
                sys.exit(f"{needed} is missing: build the plugin exe first (python scripts/build.py --toolchain <dir>)")
        self.image = ExeImage(PLUGIN_EXE)
        self.import_libs = build_exe.build_import_libs(self.tc, self.out)
        self.stubs = {}
        saved = self.out / "stubs.json"
        if saved.exists():
            self.stubs = json.loads(saved.read_text(encoding="utf-8"))

    @staticmethod
    def find_plugins(name: str) -> list:
        plugins = {}
        for manifest in sorted(plugin_build.PLUGINS.glob("*/*/plugin.toml")):
            plugin = plugin_build.load_manifest(manifest.parent)
            plugins[plugin.name] = plugin
        if name not in plugins:
            sys.exit(f"--plugin {name}: no Plugins/<Category>/{name}/plugin.toml")
        return plugin_build.resolve(plugins, [name])

    def watched(self) -> list:
        """The files a change of which calls for a new build."""
        files = [*HOST.glob("*.cpp"), *HOST.glob("*.h"), HERE / "game-objects.txt"]
        for plugin in self.plugins:
            files += [*plugin.directory.glob("*.cpp"), *plugin.directory.glob("*.h"), plugin.directory / "plugin.toml"]
        return sorted(files)

    def game_objects(self) -> list:
        """The objects game-objects.txt names: a unit of rodecomp without its extension, or a pattern with *."""
        objects = []
        for line in (HERE / "game-objects.txt").read_text(encoding="utf-8").splitlines():
            name = line.split("#", 1)[0].strip().replace("/", "_")
            if not name:
                continue
            found = sorted(GAME_OBJECTS.glob(name + ".obj" if "*" in name else name + ".c*.obj"))
            if not found:
                raise BuildFailed(f"game-objects.txt: no object {name} in {GAME_OBJECTS} (is rodecomp's exe built?)")
            objects += [o for o in found if o not in objects]
        return objects

    def precompiled(self, flags: list, directory: Path):
        """`flags` with RoPluginAccess.h (force-included in every plugin source, and most of what a small source
        compiles) taken from a precompiled header built with the same flags, and that header's object."""
        tc = self.tc
        header = plugin_build.SDK_DIR / "RoPluginAccess.h"
        directory.mkdir(parents=True, exist_ok=True)
        unit = directory / "Access.cpp"
        if not unit.exists():
            unit.write_text("// The unit of the precompiled RoPluginAccess.h. Generated by tools/preview/preview.py.\n", encoding="ascii")
        # The header's own content is part of the flags: sources that use the .pch do not list it as an include.
        stamp = hashlib.sha1(header.read_bytes()).hexdigest()[:12]
        shared = [*flags, f"/FI{tc.path(header)}", f"/DPREVIEW_ACCESS_{stamp}", f"/Fp{tc.path(directory / 'Access.pch')}"]
        made = run_captured(plugin_build.compile_sources, tc, self.env, [*shared, f"/Yc{tc.path(header)}"], [unit], directory)
        return [*shared, f"/Yu{tc.path(header)}"], made

    def build(self):
        """Compiles what changed and links Preview.exe; raises BuildFailed with the compiler's or linker's words."""
        tc, out = self.tc, self.out
        self.plugins = self.find_plugins(self.plugin.name)
        self.plugin = self.plugins[-1]
        access = [*self.flags, f"/FI{tc.path(plugin_build.SDK_DIR / 'RoPluginAccess.h')}"]
        objects = []
        for plugin in self.plugins:
            # One exe holds every plugin: each gets its own name for RoPlugin_Init, and sees the API of a plugin it
            # depends on as that plugin does (<NAME>_EXPORTS), a function of the same module, not of a DLL.
            flags = [*self.flags, f"/I{tc.path(plugin.directory)}", f"/D{plugin.name.upper()}_EXPORTS", f"/DRoPlugin_Init=RoPlugin_Init_{plugin.name}"]
            for name in sorted(plugin.dependencies):
                flags += [f"/I{tc.path(next(p.directory for p in self.plugins if p.name == name))}", f"/D{name.upper()}_EXPORTS"]
            flags, header = self.precompiled(flags, out / "obj" / plugin.name / "pch")
            objects += header
            objects += run_captured(plugin_build.compile_sources, tc, self.env, flags, sorted(plugin.directory.glob("*.cpp")),
                                    out / "obj" / plugin.name)
        table = out / "plugins.cpp"
        lines = ['// Generated by tools/preview/preview.py. Do not edit.', 'struct RoHostApi;',
                 *(f'extern "C" bool RoPlugin_Init_{p.name}(const RoHostApi*);' for p in self.plugins),
                 'struct PreviewPlugin { const char* name; bool (*init)(const RoHostApi*); };',
                 'extern "C" const PreviewPlugin g_previewPlugins[] = {',
                 *(f'  {{"{p.name}", &RoPlugin_Init_{p.name}}},' for p in self.plugins), '  {nullptr, nullptr}};', '']
        text = "\n".join(lines)
        if not table.exists() or table.read_text(encoding="ascii") != text:
            table.write_text(text, encoding="ascii", newline="\n")
        objects += run_captured(plugin_build.compile_sources, tc, self.env, self.flags, [table], out / "obj" / "tables")
        host_flags = [*access, f"/I{tc.path(plugin_build.HOST_DIR / 'minhook' / 'include')}", "/D_CRT_SECURE_NO_WARNINGS"]
        objects += run_captured(plugin_build.compile_sources, tc, self.env, host_flags, sorted(HOST.glob("*.cpp")), out / "obj" / "host")
        minhook = plugin_build.HOST_DIR / "minhook" / "src"
        c_flags = [flag for flag in self.flags if flag not in ("/TP", "-std:c++20")] + ["/TC"]
        objects += run_captured(plugin_build.compile_sources, tc, self.env, c_flags,
                                [*sorted(minhook.glob("*.c")), minhook / "hde" / "hde32.c"], out / "obj" / "minhook")
        objects += self.game_objects()
        self.write_settings()
        # A name a plugin hands to RoHostApi::Resolve as text must be in the exe like one it links against.
        sources = [source for plugin in self.plugins for source in plugin.directory.glob("*.cpp")]
        self.resolved = sorted(relsig.decorated_literals(sources))

        symbols = object_symbols(tc, objects, out / "symbols.cache")
        defined = set().union(*(names for names, _ in symbols.values()))
        kinds = {}
        for _, undefined in symbols.values():
            kinds.update(undefined)
        for attempt in range(4):
            write_stubs(self.stubs, self.image, defined, out)
            stub_object = run_captured(plugin_build.compile_sources, tc, self.env, [*self.flags, "/Gy"], [out / "stubs.cpp"], out / "obj" / "stubs")
            code, log = self.link([*objects, *stub_object])
            if code == 0:
                (out / "stubs.json").write_text(json.dumps(self.stubs, indent=0, sort_keys=True), encoding="utf-8")
                # resolve.txt: the symbol each run-time resolved name ended up as (itself, or its stand-in).
                aliases = dict(line[len("/ALTERNATENAME:"):].split("=", 1)
                               for line in (out / "stubs.rsp").read_text(encoding="ascii").splitlines() if line)
                lines = [f"{name}\t{name if name in defined else aliases.get(name, name)}" for name in self.resolved]
                (out / "resolve.txt").write_text("\n".join(lines) + "\n", encoding="ascii", newline="\n")
                return
            unresolved = {a or b for a, b in UNRESOLVED.findall(log)} - self.stubs.keys()
            if not unresolved:
                raise BuildFailed(log.strip())
            for name in unresolved:
                self.stubs[name] = kinds.get(name, True)
            print(f"preview: {len(unresolved)} more names of the game get a stand-in ({len(self.stubs)} in all)", flush=True)
        raise BuildFailed(log.strip())

    def link(self, objects):
        """Each build has its own file names: the preview that is running holds its exe and its symbols open."""
        tc, out = self.tc, self.out
        rsp = out / "link.rsp"
        rsp.write_text("\n".join(f'"{tc.path(o)}"' for o in objects), encoding="mbcs" if sys.platform == "win32" else "utf-8")
        exe = out / f"Preview-{int(time.time() * 1000):x}.exe"
        args = ["/nologo", "/MACHINE:X86", "/SUBSYSTEM:WINDOWS", "/LARGEADDRESSAWARE", "/DEBUG:FULL",
                f"/PDB:{tc.path(exe.with_suffix('.pdb'))}", "/INCREMENTAL:NO", "/OPT:REF", "/OPT:NOICF", "/ERRORLIMIT:0",
                "/IGNORE:4199", f"/OUT:{tc.path(exe)}", f"@{tc.path(rsp)}", f"@{tc.path(out / 'stubs.rsp')}",
                *(f"/INCLUDE:{name}" for name in self.resolved),
                *build_exe.SYSTEM_LIBS, *map(tc.path, self.import_libs), *sorted({lib for p in self.plugins for lib in p.libs})]
        result = tc.run("link.exe", args)
        for old in out.glob("Preview-*.*"):
            if old.stem != exe.stem or result.returncode != 0:
                with contextlib.suppress(OSError):
                    old.unlink()
        if result.returncode == 0:
            self.exe = exe
        return result.returncode, result.stdout + result.stderr

    def write_settings(self):
        """settings.txt for the host: `<plugin>\\t<key>\\t<value>` per setting, a list as one line per element."""
        lines = []
        for plugin in self.plugins:
            lines.append(f"{plugin.name}\t@version\t{plugin.version}")
            for key, declaration in plugin.data.get("settings", {}).items():
                value = self.overrides.get(key, declaration["default"]) if plugin is self.plugin else declaration["default"]
                # An empty list is one line with the element \x01, so the host knows the setting.
                for item in (value or ["\x01"]) if isinstance(value, list) else [value]:
                    text = ("true" if item else "false") if isinstance(item, bool) else str(item)
                    lines.append(f"{plugin.name}\t{key}\t{text}")
        (self.out / "settings.txt").write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")

    overrides = {}


def parse_overrides(builder, pairs):
    settings = builder.plugin.data.get("settings", {})
    for pair in pairs:
        key, _, text = pair.partition("=")
        if key not in settings:
            sys.exit(f"--set {pair}: {builder.plugin.name} has no setting {key} (has {', '.join(settings) or 'none'})")
        kind = settings[key]["type"]
        try:
            value = {"bool": lambda t: t.lower() in ("1", "true", "yes", "on"), "int": int, "float": float}.get(kind, str)(text)
        except ValueError:
            sys.exit(f"--set {pair}: {key} is a {kind}")
        builder.overrides[key] = value


def stamps(files):
    result = {}
    for path in files:
        with contextlib.suppress(OSError):
            result[path] = path.stat().st_mtime_ns
    return result


def write_png(bitmap: Path, png: Path):
    """The 32-bit top-down bitmap the preview wrote, as a PNG."""
    data = bitmap.read_bytes()
    offset, = struct.unpack_from("<I", data, 10)
    width, height = struct.unpack_from("<ii", data, 18)
    height = abs(height)
    rows = bytearray()
    for y in range(height):
        row = data[offset + y * width * 4:offset + (y + 1) * width * 4]
        rows.append(0)
        pixels = bytearray(width * 3)
        pixels[0::3], pixels[1::3], pixels[2::3] = row[2::4], row[1::4], row[0::4]
        rows += pixels

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    png.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(bytes(rows), 6)) + chunk(b"IEND", b""))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--plugin", default="TalentTree", help="the plugin whose window is shown (default TalentTree)")
    parser.add_argument("--client", help="client folder: its data folder and GRFs are where the game's bitmaps come from; "
                                         "remembered in build/preview/client.txt")
    parser.add_argument("--toolchain", help="toolchain directory, as for scripts/build.py")
    parser.add_argument("--build-only", action="store_true")
    parser.add_argument("--shot", help="draw once, write this .png (or .bmp) and exit")
    parser.add_argument("--run", action="append", default=[], help="line to run at start (repeatable): a chat line, or !job N, "
                                                                   "!move X Y, !click X Y, !rclick X Y, !wait MS")
    parser.add_argument("--set", action="append", default=[], dest="settings", metavar="KEY=VALUE")
    parser.add_argument("--screen", default="1024x768", help="size of the game's screen (default 1024x768)")
    parser.add_argument("--backdrop", help="a 24 or 32-bit .bmp of the screen's size, drawn under the windows (a capture of the game)")
    parser.add_argument("--job", type=int, default=7, help="the character's job id (default 7, Knight)")
    args = parser.parse_args()

    builder = Builder(args)
    parse_overrides(builder, args.settings)
    remembered = builder.out / "client.txt"
    client = args.client or os.environ.get("RO_CLIENT") or (remembered.read_text(encoding="utf-8").strip() if remembered.exists() else None)
    if not args.build_only:
        if not client or not (Path(client) / "data.ini").exists() and not (Path(client) / "data").is_dir():
            sys.exit("--client <client folder> is needed once (the folder with the game's exe, data.ini and the GRFs)")
        remembered.write_text(str(client), encoding="utf-8")
    command_setting = builder.plugin.data.get("settings", {}).get("Command", {}).get("default", "")
    lines = args.run or [str(builder.overrides.get("Command", command_setting))]

    def launch(extra=()):
        command = [str(builder.exe), "--plugin", builder.plugin.name, "--plugin-dir", str(builder.plugin.directory),
                   "--state", str(builder.out), "--screen", args.screen, "--job", str(args.job), *extra]
        if args.backdrop:
            command += ["--backdrop", str(Path(args.backdrop).resolve())]
        for line in lines:
            if line:
                command += ["--run", line]
        return subprocess.Popen(command, cwd=client)

    def art():
        """The plugins' own data files: a change restarts the preview, which reads them when it starts."""
        return stamps(path for plugin in builder.plugins for path in (plugin.directory / "data").rglob("*") if path.is_file())

    status = builder.out / "status.txt"
    started = time.time()
    try:
        builder.build()
    except BuildFailed as error:
        sys.exit(f"{error}\npreview: build failed")
    print(f"preview: built in {time.time() - started:.1f} s", flush=True)
    status.write_text("", encoding="utf-8")
    if args.build_only:
        return
    if args.shot:
        target = Path(args.shot).resolve()
        bitmap = target.with_suffix(".bmp")
        code = launch(["--shot", str(bitmap)]).wait()
        if bitmap.exists() and target.suffix.lower() == ".png":
            write_png(bitmap, target)
            bitmap.unlink()
        log = builder.out / "preview.log"
        if code != 0 and log.exists():
            print(log.read_text(encoding="utf-8", errors="replace").strip().splitlines()[-1])
        sys.exit(code)

    process = launch()
    seen = stamps(builder.watched())
    seen_art = art()
    print("preview: watching the plugin's sources and data; close the preview window or press Ctrl+C to stop", flush=True)
    # After a preview that ended on its own (a crash in the code being worked on), the next one starts afresh instead
    # of doing again what ended it.
    ended = False
    try:
        while True:
            time.sleep(0.2)
            code = process.poll()
            if code == RESTART:
                process = launch()
                continue
            if code == 0:
                break
            if code is not None and not ended:
                ended = True
                log = builder.out / "preview.log"
                last = log.read_text(encoding="utf-8", errors="replace").strip().splitlines()[-1:] if log.exists() else []
                print(f"preview: the preview ended (exit code {code}){': ' + last[0] if last else ''}\n"
                      "preview: it starts again after the next change", flush=True)
            now = stamps(builder.watched())
            if now == seen:
                if art() != seen_art:
                    time.sleep(0.2)
                    seen_art = art()
                    print("preview: data changed, restarting", flush=True)
                    process = launch([] if ended else ["--replace"])
                    ended = False
                continue
            time.sleep(0.1)  # an editor may still be writing
            now = stamps(builder.watched())
            changed = sorted(path.name for path in now.keys() | seen.keys() if now.get(path) != seen.get(path))
            seen = now
            print(f"preview: {', '.join(changed)} changed, building", flush=True)
            status.write_text("building\n", encoding="utf-8", newline="\n")
            started = time.time()
            try:
                builder.build()
            except BuildFailed as error:
                print(f"{error}\npreview: build failed, still showing the last good build", flush=True)
                status.write_text(f"failed\n{error}\n", encoding="utf-8", newline="\n")
                continue
            print(f"preview: rebuilt in {time.time() - started:.1f} s", flush=True)
            status.write_text("", encoding="utf-8")
            # The new build does again what was done in the old one, takes its place on the screen and closes it.
            process = launch([] if ended else ["--replace"])
            ended = False
    except KeyboardInterrupt:
        pass
    finally:
        if process.poll() is None:
            process.terminate()


if __name__ == "__main__":
    main()
