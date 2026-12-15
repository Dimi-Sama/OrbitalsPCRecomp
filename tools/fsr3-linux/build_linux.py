"""build_linux.py SDK PERMUTATIONS OUT: libamd_fidelityfx_vk.so for Linux (FSR 3.1 upscaling only) from the FidelityFX SDK 1.1.4 (MIT),
with the project's zig cross compiler and the Linux sysroot (tools/linux-cross). AMD's sources are compiled from copies made portable
(fix(): MSVC-only spellings); the logic is unchanged."""
import os
import re
import subprocess
import sys
from pathlib import Path

sdk, perms, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
here = Path(__file__).resolve().parent
tree = here.parent.parent
cross = next(p for p in (Path(os.environ["ORBITALS_LINUX_CROSS"]) if os.environ.get("ORBITALS_LINUX_CROSS") else tree / "tools/linux-cross", tree / "tools/linux-cross") if (p / "zig-x86_64-windows-0.15.2").is_dir())
zig = cross / "zig-x86_64-windows-0.15.2/zig.exe"
sysroot = cross / "sysroot/usr"
api, s = sdk / "ffx-api/src", sdk / "sdk/src"
sources = [api / "ffx_api.cpp", api / "ffx_provider_fsr3upscale.cpp", api / "backends.cpp", api / "validation.cpp", here / "ffx_provider_fsr3only.cpp",
           s / "components/fsr3upscaler/ffx_fsr3upscaler.cpp",
           s / "shared/ffx_assert.cpp", s / "shared/ffx_message.cpp", s / "shared/ffx_object_management.cpp", s / "shared/ffx_breadcrumbs_list.cpp",
           s / "backends/vk/ffx_vk.cpp", s / "backends/shared/ffx_shader_blobs.cpp", s / "backends/shared/blob_accessors/ffx_fsr3upscaler_shaderblobs.cpp"]
flags = ["-target", "x86_64-linux-gnu.2.34", "-std=c++17", "-O2", "-ferror-limit=0", "-fPIC", "-fvisibility=default", "-isystem", str(sysroot / "include"),
         "-DFFX_BACKEND_VK", "-DFFX_FSR3UPSCALER", "-DFFXDLL_VERSION_MAJOR=1", "-DFFXDLL_VERSION_MINOR=0", "-DFFXDLL_VERSION_PATCH=1",
         "-DFFXDLL_VERSION_API=VK", "-DCI_PIPELINE_ID=0", "-D_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR", "-D__declspec(x)=",
         "-I" + str(here / "override"), "-I" + str(sdk / "ffx-api/include"), "-I" + str(sdk / "sdk/include"), "-I" + str(api), "-I" + str(s), "-I" + str(s / "backends/shared"), "-I" + str(s / "shared"), "-I" + str(s / "components"),
         "-include", str(here / "ffx_linux_compat.h"), "-I" + str(perms), "-I" + str(tree / "runtime/edenvk/deps/vulkan-headers/include"), "-w"]
UI64 = re.compile(r"([0-9A-Fa-fxX']+)ui64\b")


def fix(text):
    # The backend calls vkGetBufferMemoryRequirements2KHR without a null check; the driver returns NULL for that name when the
    # extension was not enabled on the device (core in Vulkan 1.1, which the runtime requires), so ask for the core name.
    text = text.replace('"vkGetBufferMemoryRequirements2KHR")', '"vkGetBufferMemoryRequirements2")')
    return UI64.sub(lambda m: m.group(1) + "ull", text)


out.mkdir(parents=True, exist_ok=True)
patched = out / "src"
patched.mkdir(exist_ok=True)
objs = []
for src in sources:
    obj = out / (src.stem + ".o")
    copy = patched / src.name
    copy.write_text(fix(src.read_text(encoding="utf-8", errors="replace")), encoding="utf-8")
    r = subprocess.run([str(zig), "c++", *flags, "-I" + str(src.parent), "-c", str(copy), "-o", str(obj)], capture_output=True, text=True)
    errors = sorted({line.split("error: ", 1)[1] for line in (r.stdout + r.stderr).splitlines() if "error: " in line})
    print(src.name, "ok" if r.returncode == 0 else "FAILED\n  " + "\n  ".join(errors[:60]), flush=True)
    if r.returncode:
        sys.exit(1)
    objs.append(str(obj))
so = out / "libamd_fidelityfx_vk.so"
r = subprocess.run([str(zig), "c++", "-target", "x86_64-linux-gnu.2.34", "-shared", "-o", str(so), *objs, "-L" + str(sysroot / "lib/x86_64-linux-gnu"), "-ldl", "-lpthread"],
                   capture_output=True, text=True)
print("link", "ok" if r.returncode == 0 else "FAILED\n" + (r.stdout + r.stderr)[-3000:])
