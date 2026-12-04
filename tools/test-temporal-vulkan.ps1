# Builds the optional Windows Vulkan test. CameraMotionGlslang runs only the camera reprojection test.
param(
    [Parameter(Mandatory)][string]$Zig,
    [Parameter(Mandatory)][string]$AmdSdk,
    [string]$NvidiaSdk,
    [string]$ValidationLayerDir,
    [string]$CameraMotionGlslang
)
$ErrorActionPreference = 'Stop'
$zigExe = (Resolve-Path -LiteralPath $Zig).Path
$amd = (Resolve-Path -LiteralPath $AmdSdk).Path
$amdBinaries = Join-Path $amd 'signedbin'
$nvidia = if ($NvidiaSdk) { (Resolve-Path -LiteralPath $NvidiaSdk).Path }
$nvidiaBinaries = if ($nvidia) { Join-Path $nvidia 'bin/x64' }
$layers = if ($ValidationLayerDir) { (Resolve-Path -LiteralPath $ValidationLayerDir).Path }
$glslang = if ($CameraMotionGlslang) { (Resolve-Path -LiteralPath $CameraMotionGlslang).Path }
$repo = Split-Path -Parent $PSScriptRoot

function Confirm-SdkSignatures($directory, $files, $publisher) {
    foreach ($name in $files) {
        $file = Join-Path $directory $name
        $sig = Get-AuthenticodeSignature -LiteralPath $file
        if ($sig.Status -ne 'Valid' -or $sig.SignerCertificate.Subject -notmatch $publisher) {
            throw "Could not verify the publisher of $file"
        }
    }
}

if (-not $glslang) {
    Confirm-SdkSignatures $amdBinaries @('amd_fidelityfx_loader_vk.dll', 'amd_fidelityfx_upscaler_vk.dll',
                                        'amd_fidelityfx_framegeneration_vk.dll') 'CN=Advanced Micro Devices'
    if ($nvidia) {
        # Streamline enumerates the DLLs in this directory before selecting plugins.
        $files = @(Get-ChildItem -LiteralPath $nvidiaBinaries -Filter '*.dll' -File | Select-Object -ExpandProperty Name)
        if ('sl.interposer.dll' -notin $files) { throw 'Streamline Vulkan interposer is missing' }
        Confirm-SdkSignatures $nvidiaBinaries $files 'CN=NVIDIA Corporation'
    }
}

Push-Location -LiteralPath $repo
$oldLayerPath = $env:VK_LAYER_PATH
$oldLayers = $env:VK_INSTANCE_LAYERS
try {
    $output = (New-Item -ItemType Directory -Force -Path 'build/temporal-vulkan-test').FullName
    $vulkan = 'runtime/edenvk/deps/vulkan-headers/include'
    $object = Join-Path $output 'vk_fn.o'
    $exe = Join-Path $output 'temporal-vulkan-test.exe'
    & $zigExe cc -target x86_64-windows-gnu -O1 "-I$vulkan" -c runtime/nvn/vk/vk_fn.c -o $object
    if ($LASTEXITCODE) { throw 'Vulkan loader build failed' }

    $cpp = @("-I$vulkan", "-I$amd/api/include", "-I$amd/framegeneration/include", "-I$amd/upscalers/include",
             'runtime/nvn/vk/temporal/fsr.cpp', 'runtime/nvn/vk/tests/t_temporal_vulkan.cpp', $object)
    $testArgs = @($amdBinaries)
    if ($nvidia -and -not $glslang) {
        $cpp += '-DLIFTOFF_TEST_DLSS', "-I$nvidia/include", 'runtime/nvn/vk/temporal/dlss.cpp'
        $testArgs += $nvidiaBinaries
    }
    if ($glslang) {
        $header = Join-Path $output 'camera_motion_spv.h'
        & $glslang -V --target-env vulkan1.2 --vn camera_motion_spv -o $header runtime/nvn/vk/temporal/camera_motion.comp
        if ($LASTEXITCODE) { throw 'Camera motion shader build failed' }
        $cpp += '-DLIFTOFF_TEST_CAMERA_MOTION', "-I$output"
        $testArgs = @('--camera-motion')
    }
    & $zigExe c++ -target x86_64-windows-gnu -std=c++17 -O1 -municode @cpp -o $exe
    if ($LASTEXITCODE) { throw 'Temporal Vulkan smoke-test build failed' }

    if ($layers) {
        $env:VK_LAYER_PATH = $layers
        $env:VK_INSTANCE_LAYERS = 'VK_LAYER_KHRONOS_validation'
    }
    $report = Join-Path $output $(if ($glslang) { 'camera-motion.log' } else { 'run.log' })
    & $exe @testArgs *> $report
    $code = $LASTEXITCODE
    Get-Content -LiteralPath $report
    if ($code -or (Select-String -Quiet -LiteralPath $report -Pattern 'Validation Error|VUID-|Undefined-Value-StorageImage-FormatMismatch-ImageView')) {
        throw "Temporal Vulkan smoke test failed. See $report"
    }
} finally {
    $env:VK_LAYER_PATH = $oldLayerPath
    $env:VK_INSTANCE_LAYERS = $oldLayers
    Pop-Location
}
