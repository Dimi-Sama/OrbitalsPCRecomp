# Two Ampere fixes for Orbitals 1.0.5

The normal translator in ../xlate_bin stays intact. Only when its exact identity,
shader key, architecture, stage and unsupported instruction match does nxs_front.py
retry in a private directory. The regular persistent host never loads this assembly.
The retry copies the original driver and dependencies, substitutes one SHA-256
checked assembly, and accepts only complete output pairs. Existing cache entries
keep their chain. The ten job digests include the fix assembly hash.

The patch applies to nxnative revision 95f9a6a929ede91ab35177987aa8fa15a7dfa031.
This revision matches the embedded translator front-end digest. That digest does
not identify every Ryujinx source, so this build must remain isolated.

* InstEmitAmpereAlu.APixelCovered translates 0x925 form 3 to the fragment sample index.
  Based on nxnative ccd834e06a3938834bb5579e2ccc6a0ad13d3970.
* InstEmitAmpereMem.AAtomgCas translates register-addressed 32-bit ATOMG.CAS,
  and DecoderAmpere classifies it as a write. Based on nxnative
  04df08d429dc70f8665b0bfa4891057ea30d5d89. Other forms stay unsupported.

Sources from [nxnative](https://github.com/seedds/nxnative), copyright 2026 seedds,
and Ryujinx, copyright Ryujinx Team and Contributors, used under MIT.
Keep both notices [nxnative](../xlate_bin/LICENSE-nxnative.txt) and
[Ryujinx](../xlate_bin/LICENSE-Ryujinx.txt) with the assembly.

## Reproduce

From the repository root with Git, Python 3.12+ and .NET SDK 10.0.405 on Windows,
point NX at a local nxnative checkout containing the pinned commit. The script
uses git archive in a temporary directory, applies only ampere.patch, builds only
the shader project, and checks the output against the bundled DLL.

```powershell
python -B tools/nxshader/fixes/rebuild.py $NX
python -B -m unittest discover -s tests -p test_nxs_prewarm.py
```

For a full comparison use two separate cold caches, identical tools, and the same
decoded game. Verify every previous vk/ and xlate/ file by content, including
CHAIN. Only the ten keys in FIX_KEYS should add modules. Validate each new module
with spirv-val --target-env vulkan1.3. Check sample index and compare-exchange
semantics on hardware before relying on these effects in previously untested areas.
