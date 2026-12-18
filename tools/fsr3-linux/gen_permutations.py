"""gen_permutations.py SDK OUT: FSR 3.1's Vulkan shader permutation headers (FidelityFX SDK 1.1.4, MIT), as the SDK's CMake makes them
(sdk/include/FidelityFX/gpu/CMakeCompileShaders.txt + fsr3upscaler/CMakeCompileFSR3UpscalerShaders.txt, GLSL through glslang).
Runs AMD's FidelityFX_SC.exe from the SDK's sdk/tools/binary_store."""
import subprocess, sys
from pathlib import Path
sdk, out = Path(sys.argv[1]), Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
sc = sdk / 'sdk/tools/binary_store/FidelityFX_SC.exe'
gpu = sdk / 'sdk/include/FidelityFX/gpu'
base = ['-reflection', '-deps=gcc', '-DFFX_GPU=1',
        '-DFFX_FSR3UPSCALER_OPTION_UPSAMPLE_SAMPLERS_USE_DATA_HALF=0', '-DFFX_FSR3UPSCALER_OPTION_ACCUMULATE_SAMPLERS_USE_DATA_HALF=0',
        '-DFFX_FSR3UPSCALER_OPTION_REPROJECT_SAMPLERS_USE_DATA_HALF=1', '-DFFX_FSR3UPSCALER_OPTION_POSTPROCESSLOCKSTATUS_SAMPLERS_USE_DATA_HALF=0',
        '-DFFX_FSR3UPSCALER_OPTION_UPSAMPLE_USE_LANCZOS_TYPE=2']
api = ['-compiler=glslang', '-e', 'CS', '--target-env', 'vulkan1.2', '-S', 'comp', '-Os', '-DFFX_GLSL=1']
perms = ['-DFFX_FSR3UPSCALER_OPTION_REPROJECT_USE_LANCZOS_TYPE={0,1}', '-DFFX_FSR3UPSCALER_OPTION_HDR_COLOR_INPUT={0,1}',
         '-DFFX_FSR3UPSCALER_OPTION_LOW_RESOLUTION_MOTION_VECTORS={0,1}', '-DFFX_FSR3UPSCALER_OPTION_JITTERED_MOTION_VECTORS={0,1}',
         '-DFFX_FSR3UPSCALER_OPTION_INVERTED_DEPTH={0,1}', '-DFFX_FSR3UPSCALER_OPTION_APPLY_SHARPENING={0,1}']
inc = ['-I' + str(gpu), '-I' + str(gpu / 'fsr3upscaler')]
for shader in sorted((sdk / 'sdk/src/backends/vk/shaders/fsr3upscaler').glob('*.glsl')):
    name = shader.stem
    for suffix, half in (('', 0), ('_wave64', 0), ('_16bit', 1), ('_wave64_16bit', 1)):
        cmd = [str(sc), *base, *api, *perms, f'-name={name}{suffix}', f'-DFFX_HALF={half}', *inc, f'-output={out}', str(shader)]
        r = subprocess.run(cmd, cwd=str(sc.parent), capture_output=True, text=True)
        print(name + suffix, 'ok' if r.returncode == 0 else 'FAILED ' + (r.stdout + r.stderr)[-800:], flush=True)
