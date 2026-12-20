#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only WITH GPL-3.0-linking-exception
"""Build EAR TRAINING (FM1 Open; code name TIMBRE) on Linux with the JieLi Linux toolchain.

This follows sdk/Build.ps1 step for step: the same compiler and linker flags,
the same SDK checks on the linked image, and the same package format.

  linux/build.py                      build build/dx7/generated/FM1_OFFICIAL_OPEN.fwsc
  linux/build.py --updater            also write build/ear-training-updater.html (M-VAVE's
                                      Web MIDI updater page with this firmware inside)
  linux/build.py --toolchain DIR      toolchain folder (else $JIELI_TOOLCHAIN,
                                      $FM1_PI32_TOOLCHAIN or ~/.jieli/toolchain)

The toolchain is JieLi's PI32v2 clang 4.0.1 for Linux: the folder that has
pi32v2/bin/clang (JieLi's Linux package) or bin/clang.
"""
import argparse
import base64
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SDK = ROOT / "sdk"
BUILD = ROOT / "build" / "dx7"
sys.path.insert(0, str(Path(__file__).resolve().parent))
import fm1_package  # noqa: E402

USER_BYTES, UPDATE_FAMILY = 536576, 7
STOCK_LOADER = "ef1f2db89b011fa53e71df363f0122de0ea896618c53fb53e8da676322004541"


def die(msg):
    sys.exit(f"build: {msg}")


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def run(cmd, cwd=None, capture=False):
    r = subprocess.run([str(c) for c in cmd], cwd=cwd, text=True,
                       stdout=subprocess.PIPE if capture else None, stderr=None)
    if r.returncode:
        die(f"{Path(str(cmd[0])).name} failed ({r.returncode})")
    return r.stdout


# ---------------------------------------------------------------- toolchain --
def find_toolchain(arg):
    cands = [arg, os.environ.get("JIELI_TOOLCHAIN"), os.environ.get("FM1_PI32_TOOLCHAIN"),
             str(Path.home() / ".jieli" / "toolchain"), "/opt/jieli"]
    for c in filter(None, cands):
        c = Path(c).expanduser().resolve()
        for bin_dir in (c / "pi32v2" / "bin", c / "bin", c):
            if (bin_dir / "clang").is_file():
                return c, bin_dir
    die("JieLi Linux toolchain not found. Pass --toolchain or set JIELI_TOOLCHAIN to the folder "
        "containing pi32v2/bin/clang (see README.md, 'Building on Linux').")


def pick(top, bin_dir, names, what):
    for d in (bin_dir, top / "pi32v2" / "bin", top / "common" / "bin", top / "bin"):
        for n in names:
            if (d / n).is_file():
                return d / n
    die(f"toolchain has no {what} (looked for {', '.join(names)})")


# ----------------------------------------------------------------- checks ---
def check_inputs():
    version = (ROOT / "app" / "version.h").read_text()
    m = re.search(r'(?m)^#define FM1_RELEASE_VERSION "(V(?:0[1-9]|[1-9][0-9]{1,2}))"\s*$', version)
    if not m:
        die("set FM1_RELEASE_VERSION in app/version.h")
    p = re.search(r'(?m)^#define FM1_UPDATE_PRODUCT "(FM-1_8[0-9]{6})"\s*$', version)
    if not p:
        die("set a compatible FM1_UPDATE_PRODUCT in app/version.h")
    v = re.search(r'(?m)^#define EAR_TRAINING_VERSION "([0-9])\.([0-9])\.([0-9])"\s*$', version)
    if not v:
        die('set EAR_TRAINING_VERSION "MAJOR.MINOR.PATCH" (each 0-9) in app/version.h')
    digits = "".join(v.groups())
    if m.group(1) != "V" + digits:
        die(f"app/version.h: for {'.'.join(v.groups())}, FM1_RELEASE_VERSION must be \"V{digits}\"")
    if p.group(1) != "FM-1_8710021":
        die("app/version.h: FM1_UPDATE_PRODUCT is EAR TRAINING's fixed identity, FM-1_8710021")
    manifest = json.loads((SDK / "manifest.json").read_text(encoding="utf-8"))
    if manifest.get("abi") != 131072:
        die("this application requires the matching 128-frame SDK")
    for name, digest in manifest["files"].items():
        f = ROOT / name
        if not f.is_file() or sha(f) != digest:
            die(f"SDK payload changed: {name}")
    synth = json.loads((SDK / "synth.json").read_text(encoding="utf-8"))
    if (synth["schema"] != 4 or synth["api"] != 8 or synth["kernel_abi"] != 3 or synth["block_frames"] != 128
            or synth["sample_rate"] != 44100 or synth["sdk_block_sha256"] != sha(SDK / "include" / "fm1_block.h")
            or synth["native_sha256"] != sha(SDK / "lib" / "libfm1_engine.a")):
        die("native DSP kernels and SDK audio contracts do not match")
    if not re.search(r"(?m)^#define FM1_DSP_ABI 3U\s*$", (ROOT / "app" / "synth" / "engine.h").read_text()):
        die("unsupported native DSP ABI")
    for name, digest in synth["portable_contracts"].items():
        if sha(ROOT / "app" / "synth" / name) != digest:
            die("fixed DSP coefficients differ from the native kernels")
    return m[1], p[1], manifest, synth


def parse_nm(text):
    info = {}
    for line in text.splitlines():
        m = re.match(r"^([0-9a-fA-F]+)[ \t]+(([0-9a-fA-F]+)[ \t]+)?([A-Za-z])[ \t]+(\S+)", line)
        if m:
            info[m[5]] = (int(m[1], 16), int(m[3], 16) if m[3] else None, m[4])
    return info


def test_firmware(elf, mapfile, nm, synth, extra):
    """The checks of Build.ps1 Test-Firmware that do not depend on the vendor nm's symbol letters."""
    info = parse_nm(run([nm, "--print-size", elf], capture=True))
    for name in info:
        if re.match(r"^(__fat_|fat_sdfile_fat_ops$|jl_fat_vfs_ops$|nor_sdfile_vfs_ops$|sdfile_ext_vfs_ops$)", name):
            die(f"unused filesystem entered the fixed Flash runtime: {name}")
        if name.startswith("lv_"):
            die(f"unexpected LVGL runtime: {name}")
    for name, minimum, step in [("initcall", 4, 4), ("early_initcall", 16, 4), ("late_initcall", 4, 4),
                                ("platform_initcall", 4, 4), ("module_initcall", 4, 4), ("sys_event_handler", 12, 12),
                                ("syscfg_ops", 84, 28), ("lp_target", 72, 8), ("sys_cpu_timer", 16, 16),
                                ("clock_critical_handler", 16, 8), ("vfs_ops", 120, 120),
                                ("audio_decoder", 56, 56), ("audio_hwaccel", 32, 32)]:
        b, e = f"_{name}_begin", f"_{name}_end"
        if b not in info or e not in info:
            b, e = f"{name}_begin", f"{name}_end"
        if b not in info or e not in info:
            die(f"runtime registration range missing: {name}")
        size = info[e][0] - info[b][0]
        if size < minimum or size % step or (name == "vfs_ops" and size != 120):
            die(f"runtime registration table invalid: {name}")
    required = ["fm1_update_init", "fm1_update_message", "fm1_update_busy", "fm1_build_id", "fm1_flash_init",
                "sdfile_vfs_ops", "sdfile_init", "syscfg_vm_init", "syscfg_btif_init", "connectivity_wl82_bluetooth_start",
                "ble_profile_init", "att_server_init", "fm1_ble_set_role", "fm1_ble_scan", "fm1_ble_connect",
                "audio_app_usb_microphone_enable", "audio_app_usb_speaker_enable", "audio_app_bluetooth_open",
                "sbc_decoder", "bt_get_local_name", "bt_get_mac_addr", "fm1_bluetooth_configure",
                "groove_tuning_capture", "groove_tuning_apply", "groove_project_apply_edit", "fm1_app_sysex",
                "fm1_io_trs_midi_enabled", "groove_screen_init", "groove_screen_control", "tb_synth_render",
                "fm1_update_identity", "acl_tx_pool", "acl_rx_pool"]
    missing = [n for n in required if n not in info]
    if missing:
        die("required runtime symbols absent: " + ", ".join(missing))
    if info["fm1_build_id"][1] != 32 or info["fm1_update_identity"][1] != 27:
        die("build identity symbols have the wrong size")
    if not any(re.search(r"usb.*midi|midi.*usb", n) for n in info):
        die("USB MIDI runtime is missing")
    for name in ("CurrentTCB", "highCurrentTCB", "xIdleTaskHandle"):
        if name not in info or info[name][1] != 4:
            die(f"platform RTOS ABI is invalid: {name}")
    text = Path(mapfile).read_text(errors="replace")
    if "sdk/lib/libfm1_engine.a(" not in text:
        die("fixed native SDK archive missing from the link")
    for bad in ("libfm1_runtime.a(", "/system.a(", "audio_server.a(", "media_app.a(", "btstack.a(", "lib_ui.a("):
        if bad in text:
            die(f"unsupported FM1 link input: {bad}")
    for d in ("tx", "rx"):
        b, e = f"acl_{d}_pool", f"acl_{d}_pool_end"
        if b not in info or e not in info:
            die(f"required controller pool missing: {b}")
    if info["acl_tx_pool_end"][0] - info["acl_tx_pool"][0] < 1024 or info["acl_rx_pool_end"][0] - info["acl_rx_pool"][0] < 4096:
        die("classic ACL pools too small")
    m = re.search(r"0x([0-9a-fA-F]+)[^\r\n]*_MALLOC_SIZE[ ]*=", text)
    if not m:
        die("cannot find the runtime heap in the link map")
    heap = int(m[1], 16)
    if heap < 49152:
        die(f"runtime heap is {heap} bytes; the SDK needs at least 49152 (TIMBRE's RAM is too large: halve DL_LEN)")
    sram = ["fm1_audio_irq", "fm1_flash_worker_prepare", "fm1_engine_render", "fm1_engine_output_level", "fm1_audio_copy",
            "fm1_output_mix", "fm1_usb_audio_read", "fm1_bluetooth_audio_read", "fm1_usb_audio_write",
            "connectivity_audio_get_speaker_volume", "connectivity_audio_get_mic_volume",
            "cpu_enter_sfc_critical", "cpu_exit_sfc_critical", "enter_spi_code", "exit_spi_code", "sfc_drop_cache",
            "tb_synth_render"] + list(extra)
    sram += [n for n in list(synth["sram_optional"]) + list(synth.get("native_sram_optional", [])) if n in info]
    absent = [n for n in sram if n not in info]
    if absent:
        die("audio callbacks absent: " + ", ".join(absent))
    outside = [n for n in sram if not 0x01C00000 <= info[n][0] < 0x01C80000]
    if outside:
        die("audio callbacks outside internal SRAM: " + ", ".join(outside))
    for name in ("fm1_input_tick", "fm1_scan_decode", "fm1_key_pin", "fm1_encoder_pin", "fm1_quadrature"):
        if name not in info or not 0x01C00000 <= info[name][0] < 0x01C80000:
            die(f"panel scan code or wiring table is outside internal SRAM: {name}")
    # ELF: entry and allocated sections
    b = Path(elf).read_bytes()
    if b[:6] != b"\x7fELF\x01\x01":
        die("expected ELF32 little endian")
    u16 = lambda o: int.from_bytes(b[o:o + 2], "little")
    u32 = lambda o: int.from_bytes(b[o:o + 4], "little")
    if u32(24) != 0x02000120 or info.get("_start", (0,))[0] != 0x02000120:
        die("firmware startup must match the fixed ROM entry")
    table, stride, count, strings = u32(32), u16(46), u16(48), u16(50)
    so = u32(table + strings * stride + 16)
    image = 0
    for i in range(count):
        h = table + i * stride
        name_off, typ, flags, size = u32(h), u32(h + 4), u32(h + 8), u32(h + 20)
        if not flags & 2 or not size:
            continue
        end = b.index(b"\0", so + name_off)
        name = b[so + name_off:end].decode()
        if not re.fullmatch(r"\.(text|data|bss|ram0_data|ram0_bss|boot_info|cache_ram_data|cache_ram_bss)", name):
            die(f"unsupported allocated section: {name}")
        if typ != 8 and name in (".text", ".data", ".ram0_data", ".cache_ram_data"):
            image += size
    print(f"FM1: {image} bytes app image; SRAM, BLE and USB checks passed; runtime heap {heap} bytes")


# ------------------------------------------------------------------ build ---
def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--toolchain")
    ap.add_argument("--updater", action="store_true", help="also write build/ear-training-updater.html")
    ap.add_argument("--source-url", default=os.environ.get("FM1_SOURCE_URL", ""),
                    help="HTTPS link to this source, shown in the updater page (GPL)")
    a = ap.parse_args()

    release, product, manifest, synth = check_inputs()
    top, bin_dir = find_toolchain(a.toolchain)
    clang = bin_dir / "clang"
    ld = pick(top, bin_dir, ["pi32v2-ld", "ld"], "linker")
    gold = pick(top, bin_dir, ["LLVMgold.so"], "LTO plugin")
    nm = pick(top, bin_dir, ["llvm-nm", "nm"], "nm")
    objcopy = pick(top, bin_dir, ["llvm-objcopy", "objcopy"], "objcopy")
    shown = re.search(r'EAR_TRAINING_VERSION "([^"]+)"', (ROOT / "app" / "version.h").read_text()).group(1)
    print(f"Build EAR TRAINING V{shown} (SDK {release}, {product}) with {clang}")
    ver = subprocess.run([str(clang), "--version"], text=True, capture_output=True).stdout.splitlines()
    print("  " + (ver[0] if ver else "clang (version unknown)"))

    obj, gen = BUILD / "obj", BUILD / "generated"
    shutil.rmtree(obj, ignore_errors=True)
    obj.mkdir(parents=True)
    gen.mkdir(parents=True, exist_ok=True)
    for old in (gen / "FM1_OFFICIAL_OPEN.fwsc", BUILD / "sdk.elf", BUILD / "sdk.map"):
        old.unlink(missing_ok=True)

    flags = ["-target", "pi32v2", "-integrated-as", "-mcpu=r3", "-mfprev1", "-Wuninitialized",
             "-Wno-invalid-noreturn", "-fno-common", "-flto", "-fallow-pointer-null", "-fprefer-gnu-section",
             "-femulated-tls", "-Wno-shift-negative-value", "-Wframe-larger-than=2560", "-fms-extensions",
             "-fno-unwind-tables", "-ffunction-sections", "-fdata-sections", "-fmessage-length=0",
             "-cl-single-precision-constant", "-mllvm", "-pi32v2-large-program=true", "-D__GCC_PI32V2__", "-O2"]
    flags += [f"-I{ROOT / d}" for d in ("sdk/include", "sdk/include/libc", "app/synth", "sdk/config", "app", "app/board")]

    sources = sorted((p for p in (ROOT / "app").rglob("*") if p.suffix in (".c", ".S")
                      and (ROOT / "app" / "synth") not in p.parents), key=lambda p: str(p).lower())
    objects = []
    for i, src in enumerate(sources):
        rel = src.relative_to(ROOT).as_posix()
        out = f"obj/{i}_{re.sub(r'[^a-zA-Z0-9._-]', '_', rel)}.obj"
        opts = list(flags)
        if rel in ("app/screen.c", "app/transfer.c", "app/midi_router.c"):
            opts.append("-fno-lto")   # keep user entry units native (PI32 LTO and weak SDK defaults)
        if rel == "app/board/panel.c":
            opts += ["-fno-lto", "-fno-pic"]
        opts += ["-fwrapv", "-fno-fast-math", "-ffp-contract=off"]
        if rel in ("app/project.c", "app/transfer.c", "app/samples.c", "app/screen.c", "app/presets.c",
                   "app/midi_router.c", "app/fm_factory.c", "app/fm_library.c"):
            opts.append("-Oz")
        if rel.startswith("app/timbre/") and rel != "app/timbre/keep_sdk.c":
            # Compiled natively, not through the link-time optimiser: the link step enables the PI32
            # vector unit (-pi32v2-enable-simd), whose loads fault on data that isn't 32-byte aligned.
            opts += ["-fno-lto", "-fno-vectorize", "-fno-slp-vectorize"]
        if rel in ("app/timbre/gfx.c", "app/timbre/lessons.c", "app/timbre/match.c", "app/timbre/params.c",
                   "app/timbre/progress.c", "app/timbre/keep_sdk.c", "app/timbre/crumb.c", "app/timbre/selftest.c",
                   "app/timbre/synth.c"):  # V12: synth.c for size too, to make room for the self test
            opts.append("-Oz")  # TIMBRE's control-task code: optimise for flash size (synth.c stays -O2)
        if rel == "app/screen.c":
            opts.append("-fno-inline-functions")
        print(f"Compile {rel}")
        run([clang, *opts, "-MMD", "-MF", out + ".d", "-c", src, "-o", out], cwd=BUILD)
        objects.append(out)

    # The FM-1 reboots on the compiler's int<->float conversion instructions in TIMBRE's code (found with
    # V05's test modes). TIMBRE uses bit-pattern helpers (tb_i2f, tb_f2i_round) instead; stop if one crept in.
    print("Check TIMBRE for int/float conversions and divisions")
    found = []
    for src in sorted((ROOT / "app" / "timbre").glob("*.c")) + [ROOT / "app" / "screen.c"]:
        rel = src.relative_to(ROOT).as_posix()
        opt = "-Oz" if rel not in ("app/timbre/synth.c",) else "-O2"
        ir = run([clang, *flags, "-fno-lto", "-fno-vectorize", "-fno-slp-vectorize", opt,
                  "-S", "-emit-llvm", "-o", "-", src], cwd=BUILD, capture=True)
        fn = "?"
        for line in ir.splitlines():
            if line.startswith("define "):
                m = re.search(r"@([\w.]+)\(", line)
                fn = m[1] if m else "?"
            elif re.search(r"= (sitofp|uitofp|fptosi|fptoui) |fcmp (oeq|une|ueq|one|uno|ord) ", line):
                found.append(f"{rel}: {fn}")
            elif (re.search(r"= fdiv .*, %[\w.]+\s*$", line) and rel != "app/timbre/selftest.c"):
                # a division by a variable: the FM-1 resets on 1/0, and the compiler computes divisions on
                # paths that never run (V13). Use tb_recip(), which only multiplies.
                found.append(f"{rel}: {fn} (division by a variable)")
    if found:
        die("int/float conversion, float ==/!= or division by a variable in TIMBRE "
            "(use tb_i2f, tb_f2i_round, tb_nonzero, tb_isnan, tb_recip): "
            + ", ".join(sorted(set(found))))

    # Which compiler runtime helpers does TIMBRE's compiled code call? The stock engine (Windows compiler)
    # calls none of the single-precision ones (__*sf*); on the FM-1 they crash. Stop before linking if any appear.
    # keep_sdk.c is built with LTO (bitcode nm can't read) and holds no float code: skip it.
    timbre_objs = [o for o in objects if ("_app_timbre_" in o or "_app_screen.c" in o) and "keep_sdk" not in o]
    nm_tool = pick(top, bin_dir, ["llvm-nm", "nm"], "nm")
    helpers = {}
    for o in timbre_objs:
        r = subprocess.run([str(nm_tool), o], cwd=BUILD, text=True, stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
        if r.returncode:
            print(f"  warning: nm could not read {o}; its runtime helpers were not checked")
            continue
        for line in r.stdout.splitlines():
            parts = line.split()
            if len(parts) >= 2 and parts[-2] == "U" and parts[-1].startswith("__"):
                helpers.setdefault(parts[-1], set()).add(o.split("_app_", 1)[-1].rsplit(".obj", 1)[0])
    if helpers:
        print("  runtime helpers called by TIMBRE: " + ", ".join(f"{h} ({'/'.join(sorted(f))})" for h, f in sorted(helpers.items())))
    bad = sorted(h for h in helpers if re.match(r"^__\w*sf", h))
    if bad:
        die("TIMBRE calls single-precision runtime helpers that crash the FM-1: " + ", ".join(bad))

    ids = ["dx7", sha(SDK / "manifest.json")]
    for f in sorted((p for p in (ROOT / "app").rglob("*") if p.is_file()), key=lambda p: str(p).lower()):
        ids.append(f.relative_to(ROOT).as_posix() + ":" + sha(f))
    build_id = hashlib.sha256("\n".join(ids).encode()).hexdigest()
    id_bytes = ",".join("0x" + build_id[i:i + 2] for i in range(0, 64, 2))
    (gen / "build_identity.c").write_text(
        '#include "layout.h"\n'
        f"const struct fm1_firmware_layout fm1_layout = {{{USER_BYTES}U,{UPDATE_FAMILY}U}};\n"
        f"const unsigned char fm1_build_id[32] = {{{id_bytes}}};\n"
        f'const unsigned char fm1_update_identity[27] = "{product}";\n')
    run([clang, *flags, "-c", "generated/build_identity.c", "-o", "obj/build_identity.obj"], cwd=BUILD)
    objects.append("obj/build_identity.obj")
    (BUILD / "build-identity.json").write_text(json.dumps({"profile": "dx7", "family": "release",
                                                         "release_version": release, "build_id": build_id}, indent=2))

    linker = ((SDK / "config" / "linker.ld.in").read_text().replace("@SBC_DECODER@", "sbc_decoder\n")
              .replace("@ACL_TX_EXTRA@", " + 1024").replace("@ACL_RX_EXTRA@", " + 4096"))
    (gen / "linker").write_text(linker)
    link = ["--plugin", gold, "-o", "sdk.elf", *objects,
            "-flto", "--plugin-opt=-pi32v2-always-use-itblock=false", "--plugin-opt=-enable-ipra=true",
            "--plugin-opt=-pi32v2-merge-max-offset=4096", "--plugin-opt=-pi32v2-enable-simd=true", "--plugin-opt=mcpu=r3",
            "--plugin-opt=-global-merge-on-const", "--plugin-opt=-inline-threshold=5", "--plugin-opt=-inline-max-allocated-size=32",
            "--plugin-opt=-inline-normal-into-special-section=true",
            "--plugin-opt=-dont-used-symbol-list=malloc,free,sprintf,printf,puts,putchar",
            "--plugin-opt=-pi32v2-enable-rep-memop", "--plugin-opt=-emulated-tls", "--sort-common",
            "--plugin-opt=-pi32v2-large-program=true", "--plugin-opt=-pi32v2-csync-before-rti=true", "--start-group",
            "--whole-archive", "../../sdk/lib/libfm1_engine.a", "--no-whole-archive",
            "../../sdk/lib/libc.a", "../../sdk/lib/libcompiler_rt.a", "--end-group", "--gc-sections",
            "-Tgenerated/linker", "-M=sdk.map", "--undefined=connectivity_wl82_bluetooth_start",
            "--undefined=audio_app_bluetooth_open", "--undefined=bt_get_local_name", "--undefined=bt_get_mac_addr"]
    # Functions TIMBRE never calls but the SDK's checks require: --undefined makes them garbage-collection
    # roots, so the linker keeps them however keep_sdk.c is compiled.
    keep = re.findall(r"\(const void \*\)(\w+)", (ROOT / "app" / "timbre" / "keep_sdk.c").read_text())
    if len(keep) < 10:
        die("app/timbre/keep_sdk.c lists too few functions")
    link += [f"--undefined={name}" for name in keep]
    print("Link using the prebuilt FM1 SDK")
    run([ld, *link], cwd=BUILD)

    extra = ["groove_sequence_render", "groove_sequence_clock", "groove_sequence_position", "groove_sequence_transport",
             "fm1_sea_decode_groups", "fm1_codec_sea_mono_s16_run", *synth["sram_required"]]
    test_firmware(BUILD / "sdk.elf", BUILD / "sdk.map", nm, synth, extra)

    app = b""
    for section in ("text", "data", "ram0_data", "cache_ram_data"):
        part = gen / f"{section}.bin"
        run([objcopy, "-O", "binary", "-j", f".{section}", "sdk.elf", f"generated/{section}.bin"], cwd=BUILD)
        app += part.read_bytes()
        part.unlink()
    limit = (fm1_package.FLASH_LIMIT - fm1_package.USER_SIZE - fm1_package.BT_SIZE - fm1_package.MIN_VM
             - fm1_package.AREA - fm1_package.APP_DATA - 383 - 64)
    print(f"Flash: {len(app)} of {limit} bytes ({limit - len(app)} free)")
    if len(app) > limit:
        die(f"the firmware is {len(app) - limit} bytes too big for the FM-1's flash layout")
    out = gen / "FM1_OFFICIAL_OPEN.fwsc"
    report = fm1_package.create(app, SDK / "tools" / "pack", out, product)
    (BUILD / "package-report.json").write_text(json.dumps(report, indent=2))
    shutil.copyfile(out, ROOT / "build" / "ear-training.fwsc")
    print(f"Package fits: image {report['FLASH_BIN_SIZE']} bytes, settings {report['VM_REAL_SIZE']} bytes")
    print(f"Firmware: {ROOT / 'build' / 'ear-training.fwsc'}")

    if a.updater:
        make_updater(out, release, product, build_id, a.source_url)


def make_updater(package, release, product, build_id, source_url):
    """M-VAVE's Web MIDI updater page (sdk/Update.html.in), with this firmware inside."""
    data = Path(package).read_bytes()
    stock_file = SDK / "firmware" / "FM-1_015.fwsc"
    stock_hash = "db1642b2b6fa5c2cccb11ffd13878068bb28601678d3644049f99dc40e7edb8a"
    if sha(stock_file) != stock_hash:
        die("SDK's original V15 recovery firmware is missing or changed")
    stock = {"schema": 1, "kind": "stock", "product": "FM-1_015", "profile": "M-VAVE Original V15", "family": 7,
             "release_version": "V15", "build_id": stock_hash, "sha256": stock_hash, "bytes": stock_file.stat().st_size,
             "loader_sha256": STOCK_LOADER, "data": base64.b64encode(stock_file.read_bytes()).decode()}
    pkg = {"schema": 1, "product": product, "profile": "dx7", "family": UPDATE_FAMILY, "release_version": release,
           "build_id": build_id, "sha256": hashlib.sha256(data).hexdigest(), "bytes": len(data),
           "loader_sha256": sha(SDK / "tools" / "pack" / "ota.bin"), "hardware_validated": False,
           "data": base64.b64encode(data).decode(), "stock": stock}
    # The page's browser preview simulates the stock groovebox, not TIMBRE, so it is left out:
    # use sim/index.html for TIMBRE. Its tab shows an error if opened.
    sim = {"schema": 1, "release_version": release, "sha256": hashlib.sha256(b"").hexdigest(),
           "source_sha256": "0" * 64, "sample_bank": "none", "data": ""}
    url = source_url or "https://github.com/m-vave/fm1_open"
    html_escape = lambda s: s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;").replace('"', "&quot;")
    notices = [f"APP: GPLv3 with the FM1 SDK linking exception; no warranty. SDK and firmware resources have separate "
               f"redistribution terms in THIRD_PARTY.md. Source: {url}",
               "FM-1 V15 recovery firmware: https://www.m-vave.com/download (PC Firmware / FM-1 V15). Distributed by "
               "M-VAVE under Apache-2.0. Retain applicable licenses and notices; components with separate licenses "
               "retain their terms. See THIRD_PARTY.md."]
    for f in ("THIRD_PARTY.md", "LICENSE.md"):
        notices.append(f"\n===== {f} =====\n" + (ROOT / f).read_text(encoding="utf-8"))
    page = (SDK / "Update.html.in").read_text(encoding="utf-8")
    for key, value in {
        "/*FM1_SOURCE_URL*/": html_escape(url),
        "/*FM1_PAYLOAD*/": "const FM1_PACKAGE = " + json.dumps(pkg, separators=(",", ":")) + ";",
        "/*FM1_SIMULATOR*/": "const FM1_SIMULATOR = " + json.dumps(sim, separators=(",", ":")) + ";",
        "/*FM1_I18N*/": (SDK / "I18n.js").read_text(encoding="utf-8"),
        "/*FM1_SCRIPT*/": (SDK / "WebUpdate.js").read_text(encoding="utf-8"),
        "/*FM1_SIM_SCRIPT*/": (SDK / "Simulator.js").read_text(encoding="utf-8"),
        "/*FM1_SAMPLE_SCRIPT*/": (SDK / "Samples.js").read_text(encoding="utf-8"),
        "/*FM1_NOTICES*/": html_escape("\n".join(notices)),
    }.items():
        page = page.replace(key, value)
    if re.search(r"/\*FM1_[A-Z_]+\*/", page):
        die("unexpanded placeholder in the updater page")
    out = ROOT / "build" / "ear-training-updater.html"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(page, encoding="utf-8")
    print(f"Updater page: {out}  (open in Chrome or Edge, connect the FM-1 by USB)")


if __name__ == "__main__":
    main()
