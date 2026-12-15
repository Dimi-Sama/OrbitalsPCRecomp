"""build_fg_linux.py SDK PERMUTATIONS OUT: libliftoff_fg.so (FSR 3.1 frame interpolation with its optical flow; derived from build_linux.py, which builds libamd_fidelityfx_vk.so for Linux (FSR 3.1 upscaling only) from the FidelityFX SDK 1.1.4 (MIT),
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
sources = [here / "fg_wrapper.cpp",
           s / "components/fsr3/ffx_fsr3.cpp", s / "components/fsr3upscaler/ffx_fsr3upscaler.cpp", s / "components/frameinterpolation/ffx_frameinterpolation.cpp", s / "components/opticalflow/ffx_opticalflow.cpp",
           s / "shared/ffx_assert.cpp", s / "shared/ffx_message.cpp", s / "shared/ffx_object_management.cpp", s / "shared/ffx_breadcrumbs_list.cpp",
           s / "backends/vk/ffx_vk.cpp", s / "backends/shared/ffx_shader_blobs.cpp", s / "backends/shared/blob_accessors/ffx_fsr3upscaler_shaderblobs.cpp",
           s / "backends/shared/blob_accessors/ffx_frameinterpolation_shaderblobs.cpp", s / "backends/shared/blob_accessors/ffx_opticalflow_shaderblobs.cpp"]
flags = ["-target", "x86_64-linux-gnu.2.34", "-std=c++17", "-O2", "-ferror-limit=0", "-fPIC", "-fvisibility=default", "-isystem", str(sysroot / "include"),
         "-DFFX_BACKEND_VK", "-DFFX_FSR3UPSCALER", "-DFFX_FRAMEINTERPOLATION", "-DFFX_OPTICALFLOW", "-DFFX_FSR3", "-DFFXDLL_VERSION_MAJOR=1", "-DFFXDLL_VERSION_MINOR=0", "-DFFXDLL_VERSION_PATCH=1",
         "-DFFXDLL_VERSION_API=VK", "-DCI_PIPELINE_ID=0", "-D_DISABLE_CONSTEXPR_MUTEX_CONSTRUCTOR", "-D__declspec(x)=",
         "-I" + str(here / "override"), "-I" + str(sdk / "ffx-api/include"), "-I" + str(sdk / "sdk/include"), "-I" + str(api), "-I" + str(s), "-I" + str(s / "backends/shared"), "-I" + str(s / "shared"), "-I" + str(s / "components"),
         "-include", str(here / "ffx_linux_compat.h"), "-I" + str(perms), "-I" + str(tree / "runtime/edenvk/deps/vulkan-headers/include"), "-w"]
UI64 = re.compile(r"([0-9A-Fa-fxX']+)ui64\b")


def fix(text):
    # The backend calls vkGetBufferMemoryRequirements2KHR without a null check; the driver returns NULL for that name when the
    # extension was not enabled on the device (core in Vulkan 1.1, which the runtime requires), so ask for the core name.
    text = text.replace('"vkGetBufferMemoryRequirements2KHR")', '"vkGetBufferMemoryRequirements2")')
    # The backend lays its arrays out in the scratch buffer at multiples of 4 bytes, and clang stores to them with aligned SSE moves (movdqa): the
    # arrays are put at multiples of 16 (the scratch size and the layout use the same expression)
    text = text.replace(", sizeof(uint32_t))", ", 16)")
    # RADV (Steam Deck) crashed creating the optical flow's wave64 / 16-bit compute pipelines: the plain 32-lane, 32-bit permutations are asked for
    text = text.replace("deviceCapabilities->fp16Supported = (bool)shaderFloat18Int8Features.shaderFloat16;", "deviceCapabilities->fp16Supported = false;")
    text = text.replace("deviceCapabilities->waveLaneCountMin = subgroupSizeControlProperties.minSubgroupSize;", "deviceCapabilities->waveLaneCountMin = 32;")
    text = text.replace("deviceCapabilities->waveLaneCountMax = subgroupSizeControlProperties.maxSubgroupSize;", "deviceCapabilities->waveLaneCountMax = 32;")
    text = text.replace("uint8_t* pMem = (uint8_t*)((BackendContext_VK*)(backendContext + 1));",
                        "uint8_t* pMem = (uint8_t*)(((uintptr_t)(backendContext + 1) + 15) & ~(uintptr_t)15);")
    text = text.replace("return FFX_ALIGN_UP(sizeof(BackendContext_VK) + extensionPropArraySize", "return FFX_ALIGN_UP(16 + sizeof(BackendContext_VK) + extensionPropArraySize")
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
so = out / "libliftoff_fg.so"
r = subprocess.run([str(zig), "c++", "-target", "x86_64-linux-gnu.2.34", "-shared", "-Wl,-Bsymbolic", "-o", str(so), *objs, "-L" + str(sysroot / "lib/x86_64-linux-gnu"), "-ldl", "-lpthread"],
                   capture_output=True, text=True)
print("link", "ok" if r.returncode == 0 else "FAILED\n" + (r.stdout + r.stderr)[-3000:])
