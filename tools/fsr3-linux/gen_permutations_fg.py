"""gen_permutations_fg.py SDK OUT: the Vulkan shader permutation headers of FidelityFX SDK 1.1.4's frame interpolation and optical flow
(MIT), as the SDK's CMake makes them (sdk/include/FidelityFX/gpu/{frameinterpolation,opticalflow}/CMakeCompile*Shaders.txt, GLSL through
glslang). Runs AMD's FidelityFX_SC.exe from the SDK's sdk/tools/binary_store, like gen_permutations.py does for the FSR 3.1 upscaler."""
import subprocess, sys
from pathlib import Path
sdk, out = Path(sys.argv[1]), Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)
sc = sdk / 'sdk/tools/binary_store/FidelityFX_SC.exe'
gpu = sdk / 'sdk/include/FidelityFX/gpu'
api = ['-compiler=glslang', '-e', 'CS', '--target-env', 'vulkan1.2', '-S', 'comp', '-Os', '-DFFX_GLSL=1']
sets = {
    'frameinterpolation': (['-reflection', '-deps=gcc', '-DFFX_GPU=1',
                            '-DFFX_FRAMEINTERPOLATION_OPTION_UPSAMPLE_SAMPLERS_USE_DATA_HALF=0', '-DFFX_FRAMEINTERPOLATION_OPTION_ACCUMULATE_SAMPLERS_USE_DATA_HALF=0',
                            '-DFFX_FRAMEINTERPOLATION_OPTION_REPROJECT_SAMPLERS_USE_DATA_HALF=1', '-DFFX_FRAMEINTERPOLATION_OPTION_POSTPROCESSLOCKSTATUS_SAMPLERS_USE_DATA_HALF=0',
                            '-DFFX_FRAMEINTERPOLATION_OPTION_UPSAMPLE_USE_LANCZOS_TYPE=2'],
                           ['-DFFX_FRAMEINTERPOLATION_OPTION_LOW_RES_MOTION_VECTORS={0,1}', '-DFFX_FRAMEINTERPOLATION_OPTION_JITTER_MOTION_VECTORS={0,1}',
                            '-DFFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH={0,1}']),
    'opticalflow': (['-reflection', '-deps=gcc', '-DFFX_GPU=1'], ['-DFFX_OPTICALFLOW_OPTION_HDR_COLOR_INPUT={0,1}']),
}
bad = 0
for tech, (base, perms) in sets.items():
    inc = ['-I' + str(gpu), '-I' + str(gpu / tech)]
    for shader in sorted((sdk / 'sdk/src/backends/vk/shaders' / tech).glob('*.glsl')):
        name = shader.stem
        for suffix, half in (('', 0), ('_wave64', 0), ('_16bit', 1), ('_wave64_16bit', 1)):
            cmd = [str(sc), *base, *api, *perms, f'-name={name}{suffix}', f'-DFFX_HALF={half}', *inc, f'-output={out}', str(shader)]
            r = subprocess.run(cmd, cwd=str(sc.parent), capture_output=True, text=True)
            ok = r.returncode == 0
            bad += not ok
            print(name + suffix, 'ok' if ok else 'FAILED ' + (r.stdout + r.stderr)[-600:], flush=True)
print('failed:', bad)
