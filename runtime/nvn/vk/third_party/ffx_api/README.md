Headers of the AMD FSR SDK 2.4.0 API (github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK, tag v2.4.0, MIT licence in each file):
`Kits/FidelityFX/api/include`, `upscalers/include`, `framegeneration/include` (C headers only). The runtime loads AMD's signed
`amd_fidelityfx_loader_vk.dll` at run time when it is present; no AMD binary is in this repository.
Includes were made relative to this folder (the SDK's tree is flattened); the content is otherwise unchanged.
